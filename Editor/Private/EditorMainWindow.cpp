// EditorMainWindow.cpp — ventana principal del editor (ver EditorMainWindow.h).
#include "EditorMainWindow.h"

#include <windows.h>

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "AccessibleControls.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Serialization/Serialization.h"
#include "SystemSettings.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t MainClassName[] = L"FaroEditorMainWindow";
        constexpr std::string_view LayoutPath = "/Saved/Config/EditorLayout.json";
        constexpr float ResizeStepDip = 16.0f;
        constexpr int ToolbarId = 10;
        constexpr int StatusBarId = 11;
        constexpr int FirstTabId = 20;      // + zona
        constexpr int FirstSplitterId = 30; // + separador

        // Identificadores de órdenes. Empiezan lejos de IDOK/IDCANCEL (1 y 2), que IsDialogMessage
        // envía al pulsar Intro o Esc en un control que no los usa.
        enum ECommand : int
        {
            CmdNewLevel = 40001,
            CmdOpenLevel,
            CmdSave,
            CmdExit,
            CmdUndo,
            CmdRedo,
            CmdPreferences,
            CmdAddActor,
            CmdBuildAll,
            CmdPlay,
            CmdCommandPalette,
            CmdShortcuts,
            CmdAbout,
            CmdNextPanel,
            CmdPreviousPanel,
            CmdNextTab,
            CmdPreviousTab,
            CmdResetLayout,
            CmdWiden,
            CmdNarrow,
            CmdTaller,
            CmdShorter,
            CmdTogglePanelFirst = 40100, // + panel
            CmdMoveActiveFirst = 40120,  // + zona
            CmdTabHide = 40140,
            CmdTabMoveFirst = 40150, // + zona
        };

        constexpr int ZoneIndex(EDockZone Zone) { return static_cast<int>(Zone); }
        constexpr int PanelIndex(EEditorPanelId Panel) { return static_cast<int>(Panel); }

        LRESULT CALLBACK MainWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* Editor = reinterpret_cast<FEditorMainWindow*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            if (Editor != nullptr && Editor->GetHandle() == Window)
            {
                return Editor->HandleMessage(Message, WParam, LParam);
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }

        // Subclase para pestañas y barra de herramientas: su indicador de foco nativo es una línea
        // punteada de 1 px. Encima se pinta un marco de 3 px (a 100 %) con el color de resaltado
        // alrededor de la pestaña seleccionada o del botón activo, solo cuando tienen el foco.
        LRESULT CALLBACK FocusFrameSubclassProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR, DWORD_PTR)
        {
            switch (Message)
            {
            case WM_PAINT:
            {
                const LRESULT Result = DefSubclassProc(Window, Message, WParam, LParam);
                if (GetFocus() != Window)
                {
                    return Result;
                }
                wchar_t ClassName[32] = {};
                GetClassNameW(Window, ClassName, 32);
                RECT Item = {};
                bool bHasItem = false;
                if (lstrcmpiW(ClassName, WC_TABCONTROLW) == 0)
                {
                    const LRESULT Selected = SendMessageW(Window, TCM_GETCURSEL, 0, 0);
                    bHasItem = Selected >= 0 &&
                               SendMessageW(Window, TCM_GETITEMRECT, static_cast<WPARAM>(Selected), reinterpret_cast<LPARAM>(&Item));
                }
                else
                {
                    const LRESULT Hot = SendMessageW(Window, TB_GETHOTITEM, 0, 0);
                    bHasItem = Hot >= 0 &&
                               SendMessageW(Window, TB_GETITEMRECT, static_cast<WPARAM>(Hot), reinterpret_cast<LPARAM>(&Item));
                }
                if (bHasItem)
                {
                    const int Thickness = MulDiv(3, static_cast<int>(GetDpiForWindow(Window)), 96);
                    HDC Dc = GetDC(Window);
                    HBRUSH Brush = GetSysColorBrush(COLOR_HIGHLIGHT);
                    const RECT Edges[4] = {
                        {Item.left, Item.top, Item.right, Item.top + Thickness},
                        {Item.left, Item.bottom - Thickness, Item.right, Item.bottom},
                        {Item.left, Item.top, Item.left + Thickness, Item.bottom},
                        {Item.right - Thickness, Item.top, Item.right, Item.bottom},
                    };
                    for (const RECT& Edge : Edges)
                    {
                        FillRect(Dc, &Edge, Brush);
                    }
                    ReleaseDC(Window, Dc);
                }
                return Result;
            }
            case WM_SETFOCUS:
            {
                // Al llegar con Tab a la barra, un botón queda activo (si no, no se ve dónde está).
                wchar_t ClassName[32] = {};
                GetClassNameW(Window, ClassName, 32);
                if (lstrcmpiW(ClassName, TOOLBARCLASSNAMEW) == 0 && SendMessageW(Window, TB_GETHOTITEM, 0, 0) < 0)
                {
                    SendMessageW(Window, TB_SETHOTITEM, 0, 0);
                }
                const LRESULT Result = DefSubclassProc(Window, Message, WParam, LParam);
                InvalidateRect(Window, nullptr, TRUE);
                return Result;
            }
            case WM_KILLFOCUS:
            case WM_KEYDOWN:
            case WM_KEYUP:
            {
                const LRESULT Result = DefSubclassProc(Window, Message, WParam, LParam);
                InvalidateRect(Window, nullptr, TRUE);
                return Result;
            }
            case WM_NCDESTROY:
                RemoveWindowSubclass(Window, FocusFrameSubclassProc, 1);
                break;
            default:
                break;
            }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }

        void AppendItem(HMENU Menu, int Id, const FText& Label)
        {
            AppendMenuW(Menu, MF_STRING, static_cast<UINT_PTR>(Id), Label.ToString().ToWide().c_str());
        }

        void AppendSubmenu(HMENU Menu, HMENU Submenu, const FText& Label)
        {
            AppendMenuW(Menu, MF_POPUP, reinterpret_cast<UINT_PTR>(Submenu), Label.ToString().ToWide().c_str());
        }

        // Textos de la barra de herramientas: etiqueta visible + descripción (información sobre
        // herramientas y texto de ayuda para lectores).
        struct FToolbarEntry
        {
            int Command;
            FText Label;
            FText Tooltip;
        };

        std::vector<FToolbarEntry> GetToolbarEntries()
        {
            return {
                {CmdSave, FARO_TEXT("Editor", "TbGuardar", "Guardar"),
                 FARO_TEXT("Editor", "TbGuardarAyuda", "Guarda el nivel actual (Ctrl+S).")},
                {CmdUndo, FARO_TEXT("Editor", "TbDeshacer", "Deshacer"),
                 FARO_TEXT("Editor", "TbDeshacerAyuda", "Deshace el último cambio (Ctrl+Z).")},
                {CmdRedo, FARO_TEXT("Editor", "TbRehacer", "Rehacer"),
                 FARO_TEXT("Editor", "TbRehacerAyuda", "Rehace el último cambio deshecho (Ctrl+Y).")},
                {0, FText(), FText()},
                {CmdPlay, FARO_TEXT("Editor", "TbReproducir", "Reproducir"),
                 FARO_TEXT("Editor", "TbReproducirAyuda", "Prueba el nivel dentro del editor.")},
                {CmdBuildAll, FARO_TEXT("Editor", "TbConstruir", "Construir"),
                 FARO_TEXT("Editor", "TbConstruirAyuda", "Construye iluminación, navegación y scripts.")},
                {0, FText(), FText()},
                {CmdResetLayout, FARO_TEXT("Editor", "TbRestablecer", "Restablecer distribución"),
                 FARO_TEXT("Editor", "TbRestablecerAyuda", "Vuelve a colocar los paneles como al instalar el editor.")},
            };
        }
    }

    FEditorMainWindow::FEditorMainWindow(FMemoryLogSink& LogSink)
    {
        Context.Layout = &Layout;
        Context.LogSink = &LogSink;
        Context.SetStatus = [this](const FString& Text, bool bAnnounce) { SetStatus(Text, bAnnounce); };
    }

    FEditorMainWindow::~FEditorMainWindow()
    {
        if (Hwnd != nullptr)
        {
            DestroyWindow(Hwnd);
        }
        if (Font != nullptr)
        {
            DeleteObject(Font);
        }
    }

    // ---------------------------------------------------------------------------------------
    // Creación
    // ---------------------------------------------------------------------------------------

    bool FEditorMainWindow::Create(int ShowCommand)
    {
        WNDCLASSEXW Class = {};
        Class.cbSize = sizeof(Class);
        Class.lpfnWndProc = MainWindowProc;
        Class.hInstance = GetModuleHandleW(nullptr);
        Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        Class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        Class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        Class.lpszClassName = MainClassName;
        if (RegisterClassExW(&Class) == 0)
        {
            return false;
        }

        LoadLayout();

        // Posición guardada, solo si sigue cayendo en algún monitor (pudo desconectarse).
        int X = CW_USEDEFAULT;
        int Y = CW_USEDEFAULT;
        int Width = CW_USEDEFAULT;
        int Height = CW_USEDEFAULT;
        if (Layout.WindowWidth > 0 && Layout.WindowHeight > 0)
        {
            const RECT Saved = {Layout.WindowX, Layout.WindowY, Layout.WindowX + Layout.WindowWidth,
                                Layout.WindowY + Layout.WindowHeight};
            if (MonitorFromRect(&Saved, MONITOR_DEFAULTTONULL) != nullptr)
            {
                X = Layout.WindowX;
                Y = Layout.WindowY;
                Width = Layout.WindowWidth;
                Height = Layout.WindowHeight;
            }
        }

        const std::wstring Title = FARO_TEXT("Editor", "TituloVentana", "Faro Editor").ToString().ToWide();
        // WS_EX_CONTROLPARENT: Tab entra en los paneles (que también lo tienen) como en un diálogo.
        HWND Window = CreateWindowExW(WS_EX_CONTROLPARENT, MainClassName, Title.c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                      X, Y, Width, Height, nullptr, nullptr, GetModuleHandleW(nullptr), this);
        if (Window == nullptr)
        {
            return false;
        }
        Hwnd = Window;
        AccessibleRoot = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(Hwnd);
        AccessibleRoot->SetName(FString::FromWide(Title));

        Context.DpiScale = static_cast<float>(GetDpiForWindow(Hwnd)) / 96.0f;
        UpdateFont();
        CreateMenuBar();
        CreateToolbar();
        CreateStatusBar();
        CreateZonesAndPanels();
        UpdateFont(); // aplica la fuente a todo lo recién creado
        ApplyLayout();

        const bool bDefaultShow = ShowCommand == SW_SHOWNORMAL || ShowCommand == SW_SHOWDEFAULT || ShowCommand == SW_SHOW;
        ShowWindow(Hwnd, (Layout.bMaximized && bDefaultShow) ? SW_SHOWMAXIMIZED : ShowCommand);
        UpdateWindow(Hwnd);

        FocusPanel(EEditorPanelId::Viewport);
        SetStatus(FARO_TEXT("Editor", "EstadoListo", "Listo. F6 recorre los paneles; Ayuda > Atajos de teclado.").ToString(), false);
        FARO_LOG(LogEditor, Log, "Editor iniciado con {} paneles.", EditorPanelCount);
        return true;
    }

    void FEditorMainWindow::UpdateFont()
    {
        // Fuente de los mensajes del sistema a los PPP de este monitor: respeta la escala y la
        // fuente que el usuario haya elegido en Windows.
        const UINT Dpi = GetDpiForWindow(Hwnd);
        NONCLIENTMETRICSW Metrics = {};
        Metrics.cbSize = sizeof(Metrics);
        SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(Metrics), &Metrics, 0, Dpi);
        // "Tamaño del texto" de Windows (Accesibilidad > Tamaño del texto): Windows no lo aplica
        // a la fuente de mensajes de las aplicaciones Win32; hay que multiplicarla a mano.
        const float TextScale = FSystemSettings::Get().GetTextScale();
        Metrics.lfMessageFont.lfHeight = static_cast<LONG>(std::lround(static_cast<float>(Metrics.lfMessageFont.lfHeight) * TextScale));
        HFONT NewFont = CreateFontIndirectW(&Metrics.lfMessageFont);
        HFONT OldFont = Font;
        Font = NewFont;
        Context.Font = NewFont;
        Context.DpiScale = static_cast<float>(Dpi) / 96.0f;

        for (HWND Control : {Toolbar, StatusBar})
        {
            if (Control != nullptr)
            {
                SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(Font), TRUE);
            }
        }
        if (Toolbar != nullptr)
        {
            // Con otra fuente cambia el tamaño de los botones de texto.
            SendMessageW(Toolbar, TB_SETBUTTONSIZE, 0, 0);
            SendMessageW(Toolbar, TB_AUTOSIZE, 0, 0);
        }
        for (HWND Tab : ZoneTabs)
        {
            if (Tab != nullptr)
            {
                SendMessageW(Tab, WM_SETFONT, reinterpret_cast<WPARAM>(Font), TRUE);
            }
        }
        for (const auto& Panel : Panels)
        {
            if (Panel)
            {
                Panel->ApplyFont();
            }
        }
        if (OldFont != nullptr)
        {
            DeleteObject(OldFont);
        }
        if (StatusBar != nullptr)
        {
            Relayout();
        }
    }

    void FEditorMainWindow::CreateMenuBar()
    {
        HMENU Bar = CreateMenu();

        HMENU File = CreatePopupMenu();
        AppendItem(File, CmdNewLevel, FARO_TEXT("Editor", "MenuNuevoNivel", "&Nuevo nivel\tCtrl+N"));
        AppendItem(File, CmdOpenLevel, FARO_TEXT("Editor", "MenuAbrirNivel", "&Abrir nivel...\tCtrl+O"));
        AppendItem(File, CmdSave, FARO_TEXT("Editor", "MenuGuardar", "&Guardar\tCtrl+S"));
        AppendMenuW(File, MF_SEPARATOR, 0, nullptr);
        AppendItem(File, CmdExit, FARO_TEXT("Editor", "MenuSalir", "&Salir\tAlt+F4"));
        AppendSubmenu(Bar, File, FARO_TEXT("Editor", "MenuArchivo", "&Archivo"));

        HMENU Edit = CreatePopupMenu();
        AppendItem(Edit, CmdUndo, FARO_TEXT("Editor", "MenuDeshacer", "&Deshacer\tCtrl+Z"));
        AppendItem(Edit, CmdRedo, FARO_TEXT("Editor", "MenuRehacer", "&Rehacer\tCtrl+Y"));
        AppendMenuW(Edit, MF_SEPARATOR, 0, nullptr);
        AppendItem(Edit, CmdPreferences, FARO_TEXT("Editor", "MenuPreferencias", "&Preferencias..."));
        AppendSubmenu(Bar, Edit, FARO_TEXT("Editor", "MenuEditar", "&Editar"));

        ViewMenu = CreatePopupMenu();
        for (int Index = 0; Index < EditorPanelCount; ++Index)
        {
            AppendMenuW(ViewMenu, MF_STRING, static_cast<UINT_PTR>(CmdTogglePanelFirst + Index),
                        GetPanelDisplayName(static_cast<EEditorPanelId>(Index)).ToString().ToWide().c_str());
        }
        AppendMenuW(ViewMenu, MF_SEPARATOR, 0, nullptr);
        HMENU Move = CreatePopupMenu();
        for (int Index = 0; Index < DockZoneCount; ++Index)
        {
            AppendMenuW(Move, MF_STRING, static_cast<UINT_PTR>(CmdMoveActiveFirst + Index),
                        GetZoneDisplayName(static_cast<EDockZone>(Index)).ToString().ToWide().c_str());
        }
        AppendSubmenu(ViewMenu, Move, FARO_TEXT("Editor", "MenuMoverPanel", "&Mover panel activo a"));
        HMENU Size = CreatePopupMenu();
        AppendItem(Size, CmdWiden, FARO_TEXT("Editor", "MenuEnsanchar", "&Ensanchar\tAlt+Mayús+Flecha derecha"));
        AppendItem(Size, CmdNarrow, FARO_TEXT("Editor", "MenuEstrechar", "E&strechar\tAlt+Mayús+Flecha izquierda"));
        AppendItem(Size, CmdTaller, FARO_TEXT("Editor", "MenuAlargar", "&Alargar\tAlt+Mayús+Flecha arriba"));
        AppendItem(Size, CmdShorter, FARO_TEXT("Editor", "MenuAcortar", "A&cortar\tAlt+Mayús+Flecha abajo"));
        AppendSubmenu(ViewMenu, Size, FARO_TEXT("Editor", "MenuTamanoPanel", "&Tamaño del panel activo"));
        AppendMenuW(ViewMenu, MF_SEPARATOR, 0, nullptr);
        AppendItem(ViewMenu, CmdNextPanel, FARO_TEXT("Editor", "MenuPanelSiguiente", "Panel &siguiente\tF6"));
        AppendItem(ViewMenu, CmdPreviousPanel, FARO_TEXT("Editor", "MenuPanelAnterior", "Panel &anterior\tMayús+F6"));
        AppendItem(ViewMenu, CmdNextTab, FARO_TEXT("Editor", "MenuPestanaSiguiente", "Pestaña siguiente\tCtrl+Tab"));
        AppendItem(ViewMenu, CmdPreviousTab, FARO_TEXT("Editor", "MenuPestanaAnterior", "Pestaña anterior\tCtrl+Mayús+Tab"));
        AppendMenuW(ViewMenu, MF_SEPARATOR, 0, nullptr);
        AppendItem(ViewMenu, CmdResetLayout, FARO_TEXT("Editor", "MenuRestablecer", "&Restablecer distribución"));
        AppendSubmenu(Bar, ViewMenu, FARO_TEXT("Editor", "MenuVer", "&Ver"));

        HMENU Actors = CreatePopupMenu();
        AppendItem(Actors, CmdAddActor, FARO_TEXT("Editor", "MenuAnadirActor", "&Añadir actor vacío"));
        AppendSubmenu(Bar, Actors, FARO_TEXT("Editor", "MenuActores", "Ac&tores"));

        HMENU Build = CreatePopupMenu();
        AppendItem(Build, CmdBuildAll, FARO_TEXT("Editor", "MenuConstruirTodo", "&Construir todo"));
        AppendItem(Build, CmdPlay, FARO_TEXT("Editor", "MenuReproducir", "&Reproducir en el editor"));
        AppendSubmenu(Bar, Build, FARO_TEXT("Editor", "MenuConstruir", "&Construir"));

        HMENU Tools = CreatePopupMenu();
        AppendItem(Tools, CmdCommandPalette, FARO_TEXT("Editor", "MenuPaleta", "&Paleta de comandos...\tCtrl+Mayús+P"));
        AppendSubmenu(Bar, Tools, FARO_TEXT("Editor", "MenuHerramientas", "&Herramientas"));

        HMENU Help = CreatePopupMenu();
        AppendItem(Help, CmdShortcuts, FARO_TEXT("Editor", "MenuAtajos", "&Atajos de teclado"));
        AppendItem(Help, CmdAbout, FARO_TEXT("Editor", "MenuAcercaDe", "A&cerca de Faro Editor"));
        AppendSubmenu(Bar, Help, FARO_TEXT("Editor", "MenuAyuda", "A&yuda"));

        SetMenu(Hwnd, Bar);
    }

    void FEditorMainWindow::CreateToolbar()
    {
        Toolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr,
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBSTYLE_FLAT | TBSTYLE_LIST | TBSTYLE_TOOLTIPS | CCS_TOP,
                                  0, 0, 0, 0, Hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ToolbarId)),
                                  GetModuleHandleW(nullptr), nullptr);
        SendMessageW(Toolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
        // MIXEDBUTTONS: texto visible y, además, información sobre herramientas con la descripción.
        SendMessageW(Toolbar, TB_SETEXTENDEDSTYLE, 0, TBSTYLE_EX_MIXEDBUTTONS);
        SendMessageW(Toolbar, TB_SETBITMAPSIZE, 0, MAKELPARAM(0, 0));
        AccessibilityKit::SetAccessibleName(Toolbar, FARO_TEXT("Editor", "BarraHerramientas", "Barra de herramientas").ToString());

        // Las cadenas deben vivir mientras se añaden: TB_ADDBUTTONS las copia.
        const std::vector<FToolbarEntry> Entries = GetToolbarEntries();
        std::vector<std::wstring> Labels;
        Labels.reserve(Entries.size());
        std::vector<TBBUTTON> Buttons;
        for (const FToolbarEntry& Entry : Entries)
        {
            TBBUTTON Button = {};
            if (Entry.Command == 0)
            {
                Button.fsStyle = BTNS_SEP;
            }
            else
            {
                Labels.push_back(Entry.Label.ToString().ToWide());
                Button.iBitmap = I_IMAGENONE;
                Button.idCommand = Entry.Command;
                Button.fsState = TBSTATE_ENABLED;
                Button.fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT;
                Button.iString = reinterpret_cast<INT_PTR>(Labels.back().c_str());
            }
            Buttons.push_back(Button);
        }
        SendMessageW(Toolbar, TB_ADDBUTTONSW, Buttons.size(), reinterpret_cast<LPARAM>(Buttons.data()));
        SendMessageW(Toolbar, TB_AUTOSIZE, 0, 0);
        // La descripción no puede quedarse solo en la información sobre herramientas (que solo
        // sale con el ratón): se da también como descripción accesible de cada botón (MSAA: hijo
        // N = botón N, contando separadores).
        for (size_t Index = 0; Index < Entries.size(); ++Index)
        {
            if (Entries[Index].Command != 0)
            {
                AccessibilityKit::SetAccessibleHelpText(Toolbar, Entries[Index].Tooltip.ToString(), static_cast<int32>(Index + 1));
            }
        }
        SetWindowSubclass(Toolbar, FocusFrameSubclassProc, 1, 0);
    }

    void FEditorMainWindow::CreateStatusBar()
    {
        StatusBar = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr, WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0, Hwnd,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(StatusBarId)), GetModuleHandleW(nullptr),
                                    nullptr);
        AccessibilityKit::SetAccessibleName(StatusBar, FARO_TEXT("Editor", "BarraEstado", "Barra de estado").ToString());
    }

    void FEditorMainWindow::CreateZonesAndPanels()
    {
        // Una pestaña por zona, aunque tenga un solo panel: da el nombre visible del panel, es
        // donde se abre su menú contextual (mover/ocultar) y se mantiene el mismo modelo siempre.
        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            ZoneTabs[Zone] = CreateWindowExW(0, WC_TABCONTROLW, nullptr, WS_CHILD | WS_TABSTOP | WS_CLIPSIBLINGS, 0, 0, 0, 0, Hwnd,
                                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(FirstTabId + Zone)),
                                             GetModuleHandleW(nullptr), nullptr);
            const FString Name = FormatText(FARO_TEXT("Editor", "PestanasZona", "Paneles de la zona {}"),
                                            GetZoneDisplayName(static_cast<EDockZone>(Zone)));
            AccessibilityKit::SetAccessibleName(ZoneTabs[Zone], Name);
            SetWindowSubclass(ZoneTabs[Zone], FocusFrameSubclassProc, 1, 0);
        }

        const FString SplitterHelp =
            FARO_TEXT("Editor", "AyudaSeparador",
                      "Flechas para mover el separador; Re Pág y Av Pág en pasos grandes; Inicio y Fin a los extremos.")
                .ToString();
        for (int Index = 0; Index < SplitterCount; ++Index)
        {
            AccessibilityKit::FSplitterDesc Desc;
            Desc.Parent = Hwnd;
            Desc.ControlId = FirstSplitterId + Index;
            Desc.Orientation = static_cast<ESplitterId>(Index) == ESplitterId::TopBottom
                                   ? AccessibilityKit::ESplitterOrientation::Horizontal
                                   : AccessibilityKit::ESplitterOrientation::Vertical;
            Desc.HelpText = SplitterHelp;
            Splitters[Index].Create(Desc);
            Splitters[Index].SetSteps(ResizeStepDip, ResizeStepDip * 4.0f);
            Splitters[Index].OnValueRequested = [this, Index](float Value)
            {
                Layout.SetSplitterValue(static_cast<ESplitterId>(Index), Value);
                Relayout();
            };
        }

        for (int Index = 0; Index < EditorPanelCount; ++Index)
        {
            Panels[Index] = CreateEditorPanel(static_cast<EEditorPanelId>(Index), Context);
            Panels[Index]->Create(Hwnd);
        }
    }

    // ---------------------------------------------------------------------------------------
    // Distribución
    // ---------------------------------------------------------------------------------------

    void FEditorMainWindow::LoadLayout()
    {
        Layout = FEditorLayout::MakeDefault();
        FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        if (!FileSystem.Exists(LayoutPath))
        {
            return;
        }
        FString Text;
        FEditorLayout Loaded;
        FString Error;
        if (FileSystem.ReadTextFile(LayoutPath, Text) && FJsonSerializer::FromString(Text.View(), Loaded, &Error))
        {
            Loaded.Sanitize();
            Layout = Loaded;
            FARO_LOG(LogEditor, Log, "Distribución de paneles restaurada desde {}.", LayoutPath);
        }
        else
        {
            FARO_LOG(LogEditor, Warning, "No se pudo leer la distribución guardada ({}); se usa la predeterminada.", Error);
        }
    }

    void FEditorMainWindow::SaveLayout()
    {
        WINDOWPLACEMENT Placement = {};
        Placement.length = sizeof(Placement);
        if (GetWindowPlacement(Hwnd, &Placement))
        {
            const RECT& Normal = Placement.rcNormalPosition;
            Layout.WindowX = Normal.left;
            Layout.WindowY = Normal.top;
            Layout.WindowWidth = Normal.right - Normal.left;
            Layout.WindowHeight = Normal.bottom - Normal.top;
            Layout.bMaximized = Placement.showCmd == SW_SHOWMAXIMIZED;
        }
        const FString Json = FJsonSerializer::ToString(Layout);
        if (!FVirtualFileSystem::Get().WriteTextFile(LayoutPath, Json.View()))
        {
            FARO_LOG(LogEditor, Error, "No se pudo guardar la distribución de paneles en {}.", LayoutPath);
        }
    }

    FEditorPanel* FEditorMainWindow::GetPanel(EEditorPanelId Id) const
    {
        const int Index = PanelIndex(Id);
        return (Index >= 0 && Index < EditorPanelCount) ? Panels[Index].get() : nullptr;
    }

    FString FEditorMainWindow::DescribeZonePanels(EDockZone Zone) const
    {
        EEditorPanelId Selected = EEditorPanelId::Viewport;
        if (Layout.GetSelectedPanel(Zone, Selected))
        {
            return GetPanelDisplayName(Selected).ToString();
        }
        return GetZoneDisplayName(Zone).ToString();
    }

    void FEditorMainWindow::ApplyLayout(std::optional<EEditorPanelId> FocusTarget)
    {
        // El foco se lee ANTES de ocultar nada: ocultar la ventana enfocada lo pierde en silencio.
        HWND Focus = GetFocus();
        const bool bFocusInside = Focus != nullptr && (Focus == Hwnd || IsChild(Hwnd, Focus));

        // 1) Pestañas: se reconstruyen solo si cambia la lista de la zona. Rehacerlas destruye sus
        //    elementos UIA y el lector pierde la pestaña enfocada; para cambiar de pestaña basta
        //    con TCM_SETCURSEL.
        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            HWND Tab = ZoneTabs[Zone];
            const TArray<EEditorPanelId> Visible = Layout.GetVisiblePanels(static_cast<EDockZone>(Zone));
            if (Visible != ZoneTabPanels[Zone])
            {
                SendMessageW(Tab, TCM_DELETEALLITEMS, 0, 0);
                for (size_t Index = 0; Index < Visible.size(); ++Index)
                {
                    std::wstring Label = GetPanelDisplayName(Visible[Index]).ToString().ToWide();
                    TCITEMW Item = {};
                    Item.mask = TCIF_TEXT | TCIF_PARAM;
                    Item.pszText = Label.data();
                    Item.lParam = PanelIndex(Visible[Index]);
                    SendMessageW(Tab, TCM_INSERTITEMW, Index, reinterpret_cast<LPARAM>(&Item));
                }
                ZoneTabPanels[Zone] = Visible;
            }
            int SelectedIndex = 0;
            for (size_t Index = 0; Index < Visible.size(); ++Index)
            {
                if (const FPanelPlacement* Placement = Layout.Find(Visible[Index]); Placement != nullptr && Placement->bSelected)
                {
                    SelectedIndex = static_cast<int>(Index);
                }
            }
            if (!Visible.empty() && SendMessageW(Tab, TCM_GETCURSEL, 0, 0) != SelectedIndex)
            {
                SendMessageW(Tab, TCM_SETCURSEL, SelectedIndex, 0);
            }
            if (!Visible.empty())
            {
                ShowWindow(Tab, SW_SHOWNA);
            }
        }

        // 2) Se muestran y colocan los paneles que deben verse...
        for (const auto& Panel : Panels)
        {
            const FPanelPlacement* Placement = Layout.Find(Panel->GetId());
            if (Placement != nullptr && Placement->bVisible && Placement->bSelected)
            {
                ShowWindow(Panel->GetHandle(), SW_SHOWNA);
            }
        }
        Relayout();

        // 3) ...se mueve el foco al destino (un solo cambio de foco: el lector habla una vez)...
        if (FocusTarget.has_value())
        {
            if (FEditorPanel* Target = GetPanel(*FocusTarget); Target != nullptr && IsWindowVisible(Target->GetHandle()))
            {
                if (const FPanelPlacement* Placement = Layout.Find(*FocusTarget))
                {
                    ActiveZone = Placement->Zone;
                }
                Target->FocusContent();
            }
        }

        // 4) ...y solo entonces se oculta lo que sobra.
        for (const auto& Panel : Panels)
        {
            const FPanelPlacement* Placement = Layout.Find(Panel->GetId());
            if (!(Placement != nullptr && Placement->bVisible && Placement->bSelected))
            {
                ShowWindow(Panel->GetHandle(), SW_HIDE);
            }
        }
        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            if (ZoneTabPanels[Zone].empty())
            {
                ShowWindow(ZoneTabs[Zone], SW_HIDE);
            }
        }
        UpdateZOrder();

        // 5) Si el foco estaba dentro y lo que lo tenía ya no se ve, se lleva a un panel visible.
        HWND Now = GetFocus();
        if (bFocusInside && (Now == nullptr || Now == Hwnd || !IsWindowVisible(Now)))
        {
            FocusAnyPanel();
        }
    }

    void FEditorMainWindow::FocusAnyPanel()
    {
        // Primero la pestaña seleccionada de la zona activa; si está vacía, la primera zona con
        // paneles; si no queda ninguno, la barra de herramientas (el foco nunca se pierde).
        EEditorPanelId Target = EEditorPanelId::Viewport;
        if (Layout.GetSelectedPanel(ActiveZone, Target))
        {
            FocusPanel(Target);
            return;
        }
        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            if (Layout.GetSelectedPanel(static_cast<EDockZone>(Zone), Target))
            {
                FocusPanel(Target);
                return;
            }
        }
        SetFocus(Toolbar);
    }

    FLayoutRect FEditorMainWindow::GetLayoutClient() const
    {
        RECT Client;
        GetClientRect(Hwnd, &Client);
        RECT ToolbarRect = {};
        RECT StatusRect = {};
        GetWindowRect(Toolbar, &ToolbarRect);
        GetWindowRect(StatusBar, &StatusRect);
        const int Top = ToolbarRect.bottom - ToolbarRect.top;
        const int Bottom = StatusRect.bottom - StatusRect.top;
        return {0, Top, Client.right, std::max(0, static_cast<int>(Client.bottom) - Top - Bottom)};
    }

    void FEditorMainWindow::Relayout()
    {
        if (Hwnd == nullptr || StatusBar == nullptr || Toolbar == nullptr)
        {
            return;
        }
        SendMessageW(Toolbar, TB_AUTOSIZE, 0, 0);
        SendMessageW(StatusBar, WM_SIZE, 0, 0);
        RECT Client;
        GetClientRect(Hwnd, &Client);
        const int Parts[2] = {std::max(0, static_cast<int>(Client.right) - Context.Px(260.0f)), -1};
        SendMessageW(StatusBar, SB_SETPARTS, 2, reinterpret_cast<LPARAM>(Parts));

        const FLayoutRect Area = GetLayoutClient();
        const FLayoutGeometry Geometry = Layout.ComputeGeometry(Area, Context.DpiScale);

        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            if (!Geometry.bZoneVisible[Zone])
            {
                continue;
            }
            const FLayoutRect& Rect = Geometry.Zones[Zone];
            // La pestaña ocupa solo su tira (sin solaparse con el panel, que va debajo).
            RECT Display = {0, 0, Rect.Width, Rect.Height};
            SendMessageW(ZoneTabs[Zone], TCM_ADJUSTRECT, FALSE, reinterpret_cast<LPARAM>(&Display));
            const int StripHeight = std::clamp(static_cast<int>(Display.top) - Context.Px(2.0f), 0, Rect.Height);
            MoveWindow(ZoneTabs[Zone], Rect.X, Rect.Y, Rect.Width, StripHeight, TRUE);

            for (const FPanelPlacement& Placement : Layout.Panels)
            {
                if (ZoneIndex(Placement.Zone) == Zone)
                {
                    MoveWindow(GetPanel(Placement.Panel)->GetHandle(), Rect.X, Rect.Y + StripHeight, Rect.Width,
                               Rect.Height - StripHeight, TRUE);
                }
            }
        }

        for (int Index = 0; Index < SplitterCount; ++Index)
        {
            const FSplitterGeometry& Split = Geometry.Splitters[Index];
            AccessibilityKit::FAccessibleSplitter& Splitter = Splitters[Index];
            HWND SplitterWindow = static_cast<HWND>(Splitter.GetHandle());
            if (!Split.bVisible)
            {
                if (GetFocus() == SplitterWindow)
                {
                    CyclePanels(true);
                }
                ShowWindow(SplitterWindow, SW_HIDE);
                continue;
            }
            // Nombre según lo que dimensiona: "Ancho de World Outliner", "Alto de Output Log…".
            FString Name;
            if (static_cast<ESplitterId>(Index) == ESplitterId::TopBottom)
            {
                FString Bottom = DescribeZonePanels(EDockZone::Bottom);
                if (Layout.IsZoneOccupied(EDockZone::Bottom) && Layout.IsZoneOccupied(EDockZone::BottomRight))
                {
                    Bottom = FormatText(FARO_TEXT("Editor", "YConjuncion", "{} y {}"), Bottom, DescribeZonePanels(EDockZone::BottomRight));
                }
                else if (!Layout.IsZoneOccupied(EDockZone::Bottom))
                {
                    Bottom = DescribeZonePanels(EDockZone::BottomRight);
                }
                Name = FormatText(FARO_TEXT("Editor", "SeparadorAlto", "Alto de {}"), Bottom);
            }
            else
            {
                const EDockZone Sized = Split.bSizesAfter ? Split.After : Split.Before;
                Name = FormatText(FARO_TEXT("Editor", "SeparadorAncho", "Ancho de {}"), DescribeZonePanels(Sized));
            }
            Splitter.SetName(Name);
            Splitter.SetInverted(Split.bSizesAfter);
            Splitter.SetRange(Split.MinValue, Split.MaxValue, Split.Value);
            MoveWindow(SplitterWindow, Split.Rect.X, Split.Rect.Y, Split.Rect.Width, Split.Rect.Height, TRUE);
            ShowWindow(SplitterWindow, SW_SHOWNA);
        }
    }

    void FEditorMainWindow::UpdateZOrder()
    {
        // El orden Z de los hermanos es el orden de Tab: se rehace para que siga el orden visual
        // (izquierda, centro, derecha, abajo, abajo a la derecha) tras mover paneles.
        std::vector<HWND> Order;
        Order.push_back(Toolbar);
        auto AddZone = [&](EDockZone Zone)
        {
            Order.push_back(ZoneTabs[ZoneIndex(Zone)]);
            for (const FPanelPlacement& Placement : Layout.Panels)
            {
                if (Placement.Zone == Zone)
                {
                    Order.push_back(GetPanel(Placement.Panel)->GetHandle());
                }
            }
        };
        auto AddSplitter = [&](ESplitterId Id) { Order.push_back(static_cast<HWND>(Splitters[static_cast<int>(Id)].GetHandle())); };
        AddZone(EDockZone::Left);
        AddSplitter(ESplitterId::LeftCenter);
        AddZone(EDockZone::Center);
        AddSplitter(ESplitterId::CenterRight);
        AddZone(EDockZone::Right);
        AddSplitter(ESplitterId::TopBottom);
        AddZone(EDockZone::Bottom);
        AddSplitter(ESplitterId::BottomSplit);
        AddZone(EDockZone::BottomRight);
        Order.push_back(StatusBar);

        HWND Previous = HWND_TOP;
        for (HWND Window : Order)
        {
            SetWindowPos(Window, Previous, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            Previous = Window;
        }
    }

    // ---------------------------------------------------------------------------------------
    // Foco, paneles y teclado
    // ---------------------------------------------------------------------------------------

    bool FEditorMainWindow::GetActivePanel(EEditorPanelId& OutPanel) const
    {
        return Layout.GetSelectedPanel(ActiveZone, OutPanel);
    }

    void FEditorMainWindow::FocusPanel(EEditorPanelId Id)
    {
        FEditorPanel* Panel = GetPanel(Id);
        const FPanelPlacement* Placement = Layout.Find(Id);
        if (Panel == nullptr || Placement == nullptr || !Placement->bVisible)
        {
            return;
        }
        ActiveZone = Placement->Zone;
        if (!Placement->bSelected)
        {
            Layout.SelectPanel(Id);
            ApplyLayout(Id); // muestra la pestaña y enfoca su contenido
            return;
        }
        Panel->FocusContent();
    }

    void FEditorMainWindow::CyclePanels(bool bForward)
    {
        // Destinos de F6 en orden visual; nullptr = barra de herramientas.
        std::vector<FEditorPanel*> Targets;
        Targets.push_back(nullptr);
        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            EEditorPanelId Selected = EEditorPanelId::Viewport;
            if (Layout.GetSelectedPanel(static_cast<EDockZone>(Zone), Selected))
            {
                Targets.push_back(GetPanel(Selected));
            }
        }

        HWND Focus = GetFocus();
        int Current = -1;
        for (int Index = 0; Index < static_cast<int>(Targets.size()); ++Index)
        {
            const bool bHere = Targets[Index] == nullptr ? Focus == Toolbar : Targets[Index]->Contains(Focus);
            if (bHere)
            {
                Current = Index;
                break;
            }
        }
        if (Current < 0)
        {
            // Foco en una pestaña o un separador: se parte de la zona activa.
            EEditorPanelId Active = EEditorPanelId::Viewport;
            if (GetActivePanel(Active))
            {
                const auto It = std::find(Targets.begin(), Targets.end(), GetPanel(Active));
                Current = It != Targets.end() ? static_cast<int>(It - Targets.begin()) : 0;
            }
            else
            {
                Current = 0;
            }
        }

        const int Count = static_cast<int>(Targets.size());
        const int Next = (Current + (bForward ? 1 : Count - 1)) % Count;
        if (Targets[Next] == nullptr)
        {
            SetFocus(Toolbar);
            if (SendMessageW(Toolbar, TB_GETHOTITEM, 0, 0) < 0)
            {
                SendMessageW(Toolbar, TB_SETHOTITEM, 0, 0);
            }
            SetStatus(FARO_TEXT("Editor", "BarraHerramientas", "Barra de herramientas").ToString(), false);
        }
        else
        {
            FocusPanel(Targets[Next]->GetId());
        }
    }

    void FEditorMainWindow::CycleTabs(bool bForward)
    {
        const TArray<EEditorPanelId> Visible = Layout.GetVisiblePanels(ActiveZone);
        EEditorPanelId Selected = EEditorPanelId::Viewport;
        if (Visible.size() < 2 || !Layout.GetSelectedPanel(ActiveZone, Selected))
        {
            SetStatus(FARO_TEXT("Editor", "SinMasPestanas", "Esta zona solo tiene un panel.").ToString(), true);
            return;
        }
        const auto It = std::find(Visible.begin(), Visible.end(), Selected);
        const int Count = static_cast<int>(Visible.size());
        const int Current = static_cast<int>(It - Visible.begin());
        const int Next = (Current + (bForward ? 1 : Count - 1)) % Count;
        Layout.SelectPanel(Visible[static_cast<size_t>(Next)]);
        ApplyLayout(Visible[static_cast<size_t>(Next)]);
    }

    void FEditorMainWindow::ResizeActivePanel(bool bHorizontal, float DeltaDip)
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        if (!GetActivePanel(Active))
        {
            return;
        }
        const FString PanelName = GetPanelDisplayName(Active).ToString();
        const FResizeResult Result =
            Layout.ResizeZone(ActiveZone, bHorizontal, DeltaDip, GetLayoutClient(), Context.DpiScale);
        if (!Result.bFound)
        {
            SetStatus(FormatText(bHorizontal ? FARO_TEXT("Editor", "SinBordeAncho", "{} no tiene ningún borde que mover a lo ancho.")
                                             : FARO_TEXT("Editor", "SinBordeAlto", "{} no tiene ningún borde que mover a lo alto."),
                                 PanelName),
                      true);
            return;
        }
        if (!Result.bChanged)
        {
            SetStatus(FormatText(FARO_TEXT("Editor", "TamanoLimite", "{}: límite de tamaño alcanzado."), PanelName), true);
            return;
        }
        Relayout();
        const FLayoutGeometry Geometry = Layout.ComputeGeometry(GetLayoutClient(), Context.DpiScale);
        const FLayoutRect& Rect = Geometry.Zones[ZoneIndex(ActiveZone)];
        const int32 SizeDip = static_cast<int32>(std::lround(static_cast<float>(bHorizontal ? Rect.Width : Rect.Height) /
                                                             Context.DpiScale));
        SetStatus(FormatText(bHorizontal ? FARO_TEXT("Editor", "NuevoAncho", "{}: ancho {}.")
                                         : FARO_TEXT("Editor", "NuevoAlto", "{}: alto {}."),
                             PanelName, SizeDip),
                  true);
    }

    void FEditorMainWindow::MovePanel(EEditorPanelId Panel, EDockZone Zone)
    {
        Layout.MovePanel(Panel, Zone);
        ApplyLayout(Panel);
        SetStatus(FormatText(FARO_TEXT("Editor", "PanelMovido", "{} movido a la zona {}."), GetPanelDisplayName(Panel),
                             GetZoneDisplayName(Zone)),
                  true);
    }

    void FEditorMainWindow::MoveActivePanel(EDockZone Zone)
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        if (GetActivePanel(Active))
        {
            MovePanel(Active, Zone);
        }
    }

    void FEditorMainWindow::SetPanelVisible(EEditorPanelId Panel, bool bVisible)
    {
        Layout.SetPanelVisible(Panel, bVisible);
        ApplyLayout(bVisible ? std::optional<EEditorPanelId>(Panel) : std::nullopt);
        SetStatus(FormatText(bVisible ? FARO_TEXT("Editor", "PanelMostrado", "{} visible.")
                                      : FARO_TEXT("Editor", "PanelOculto", "{} oculto. Vuelve a mostrarlo desde el menú Ver."),
                             GetPanelDisplayName(Panel)),
                  true);
    }

    void FEditorMainWindow::ResetLayout()
    {
        FEditorLayout Default = FEditorLayout::MakeDefault();
        // La posición de la ventana no forma parte de la distribución de paneles.
        Default.WindowX = Layout.WindowX;
        Default.WindowY = Layout.WindowY;
        Default.WindowWidth = Layout.WindowWidth;
        Default.WindowHeight = Layout.WindowHeight;
        Default.bMaximized = Layout.bMaximized;
        Layout = Default;
        ApplyLayout(EEditorPanelId::Viewport);
        for (const auto& Panel : Panels)
        {
            Panel->Relayout();
        }
        SetStatus(FARO_TEXT("Editor", "DistribucionRestablecida", "Distribución de paneles restablecida.").ToString(), true);
    }

    void FEditorMainWindow::PressToolbarHotItem()
    {
        const LRESULT Hot = SendMessageW(Toolbar, TB_GETHOTITEM, 0, 0);
        TBBUTTON Button = {};
        if (Hot >= 0 && SendMessageW(Toolbar, TB_GETBUTTON, static_cast<WPARAM>(Hot), reinterpret_cast<LPARAM>(&Button)) &&
            Button.idCommand != 0)
        {
            OnCommand(Button.idCommand);
        }
    }

    bool FEditorMainWindow::PreTranslateMessage(const MSG& Message)
    {
        if (Hwnd == nullptr || (Message.hwnd != Hwnd && !IsChild(Hwnd, Message.hwnd)))
        {
            return false;
        }
        const bool bShift = GetKeyState(VK_SHIFT) < 0;
        const bool bControl = GetKeyState(VK_CONTROL) < 0;
        const bool bRepeat = (Message.lParam & (1 << 30)) != 0; // tecla mantenida (autorrepetición)

        // Esc durante un arrastre con ratón: el foco sigue en el panel, así que la tecla no llega
        // al separador. Se le reenvía para que restaure el valor inicial y suelte la captura.
        if (Message.message == WM_KEYDOWN && Message.wParam == VK_ESCAPE)
        {
            HWND Capture = GetCapture();
            for (const auto& Splitter : Splitters)
            {
                if (Capture != nullptr && Capture == Splitter.GetHandle())
                {
                    SendMessageW(Capture, WM_KEYDOWN, VK_ESCAPE, 0);
                    return true;
                }
            }
        }

        if (Message.message == WM_KEYDOWN && HandleShortcut(Message, bShift, bControl))
        {
            return true;
        }

        if (Message.message == WM_KEYDOWN)
        {
            if (Message.wParam == VK_F6 && !bControl)
            {
                CyclePanels(!bShift);
                return true;
            }
            if (Message.wParam == VK_TAB && bControl)
            {
                CycleTabs(!bShift);
                return true;
            }
            if (Message.hwnd == Toolbar && (Message.wParam == VK_RETURN || Message.wParam == VK_SPACE))
            {
                // Mantener la tecla no repite la orden (y se consume: el control no la duplica).
                if (!bRepeat)
                {
                    PressToolbarHotItem();
                }
                return true;
            }
        }
        // Con Alt pulsado las teclas llegan como WM_SYSKEYDOWN.
        if (Message.message == WM_SYSKEYDOWN && bShift)
        {
            switch (Message.wParam)
            {
            case VK_RIGHT: ResizeActivePanel(true, ResizeStepDip); return true;
            case VK_LEFT: ResizeActivePanel(true, -ResizeStepDip); return true;
            case VK_UP: ResizeActivePanel(false, ResizeStepDip); return true;
            case VK_DOWN: ResizeActivePanel(false, -ResizeStepDip); return true;
            default: break;
            }
        }
        return false;
    }

    bool FEditorMainWindow::HandleShortcut(const MSG& Message, bool bShift, bool bControl)
    {
        // Atajos que los menús ya muestran. Hasta 03B (Comandos) se resuelven aquí; las órdenes
        // aún sin implementar responden "no disponible" en vez de callar.
        if (!bControl || (Message.lParam & (1 << 30)) != 0)
        {
            return false;
        }
        // En un cuadro de texto, Ctrl+Z/Ctrl+Y son del propio cuadro (deshacer lo escrito).
        wchar_t ClassName[32] = {};
        GetClassNameW(Message.hwnd, ClassName, 32);
        const bool bInEdit = lstrcmpiW(ClassName, L"Edit") == 0;

        int Command = 0;
        switch (Message.wParam)
        {
        case 'N': Command = bShift ? 0 : CmdNewLevel; break;
        case 'O': Command = bShift ? 0 : CmdOpenLevel; break;
        case 'S': Command = bShift ? 0 : CmdSave; break;
        case 'Z': Command = (bShift || bInEdit) ? 0 : CmdUndo; break;
        case 'Y': Command = (bShift || bInEdit) ? 0 : CmdRedo; break;
        case 'P': Command = bShift ? CmdCommandPalette : 0; break;
        default: break;
        }
        if (Command == 0)
        {
            return false;
        }
        OnCommand(Command);
        return true;
    }

    void FEditorMainWindow::TrackFocus()
    {
        HWND Focus = GetFocus();
        if (Focus == LastTrackedFocus || Hwnd == nullptr)
        {
            return;
        }
        LastTrackedFocus = Focus;
        if (Focus == nullptr || (Focus != Hwnd && !IsChild(Hwnd, Focus)))
        {
            return; // otra ventana (un menú, un cuadro de mensaje)
        }

        // Zona activa: la del panel o la pestaña que tiene el foco.
        bool bFound = false;
        for (const auto& Panel : Panels)
        {
            if (Panel->Contains(Focus))
            {
                Panel->RememberFocus(Focus);
                if (const FPanelPlacement* Placement = Layout.Find(Panel->GetId()))
                {
                    ActiveZone = Placement->Zone;
                    bFound = true;
                }
            }
        }
        for (int Zone = 0; Zone < DockZoneCount && !bFound; ++Zone)
        {
            if (ZoneTabs[Zone] == Focus)
            {
                ActiveZone = static_cast<EDockZone>(Zone);
                bFound = true;
            }
        }

        EEditorPanelId Active = EEditorPanelId::Viewport;
        const bool bHasActive = GetActivePanel(Active);
        for (const auto& Panel : Panels)
        {
            Panel->SetActive(bHasActive && Panel->GetId() == Active && bFound);
        }
        if (bHasActive && bFound)
        {
            const FString Text = FormatText(FARO_TEXT("Editor", "PanelActivo", "Panel activo: {}"), GetPanelDisplayName(Active));
            SendMessageW(StatusBar, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
        }
    }

    // ---------------------------------------------------------------------------------------
    // Mensajes y órdenes
    // ---------------------------------------------------------------------------------------

    void FEditorMainWindow::SetStatus(const FString& Text, bool bAnnounce)
    {
        LastStatus = Text;
        if (StatusBar != nullptr)
        {
            SendMessageW(StatusBar, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
        }
        if (bAnnounce && AccessibleRoot)
        {
            AccessibleRoot->Announce(Text, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Editor.Estado");
        }
    }

    void FEditorMainWindow::ReportNotAvailable(const FText& What)
    {
        // Las órdenes de etapas futuras ya están en menús y barra (para que la estructura sea la
        // definitiva), pero dicen claramente que aún no hacen nada.
        SetStatus(FormatText(FARO_TEXT("Editor", "NoDisponible", "«{}» todavía no está disponible: llegará en una etapa posterior."),
                             What),
                  true);
    }

    void FEditorMainWindow::ShowShortcutsHelp()
    {
        const FString Text = FARO_TEXT(
            "Editor", "TextoAtajos",
            "F6 / Mayús+F6: panel siguiente / anterior (incluye la barra de herramientas).\n"
            "Tab / Mayús+Tab: control siguiente / anterior.\n"
            "Ctrl+Tab / Ctrl+Mayús+Tab: pestaña siguiente / anterior de la zona activa.\n"
            "Alt+Mayús+Flecha derecha / izquierda: ensanchar / estrechar el panel activo.\n"
            "Alt+Mayús+Flecha arriba / abajo: alargar / acortar el panel activo.\n"
            "Sobre un separador: flechas, Re Pág, Av Pág, Inicio y Fin para moverlo.\n"
            "Mayús+F10 sobre una pestaña: mover u ocultar ese panel.\n"
            "Alt o F10: barra de menús. La distribución se guarda al cerrar.")
                                 .ToString();
        const FString Title = FARO_TEXT("Editor", "TituloAtajos", "Atajos de teclado").ToString();
        MessageBoxW(Hwnd, Text.ToWide().c_str(), Title.ToWide().c_str(), MB_OK | MB_ICONINFORMATION);
    }

    void FEditorMainWindow::OnCommand(int CommandId)
    {
        if (CommandId >= CmdTogglePanelFirst && CommandId < CmdTogglePanelFirst + EditorPanelCount)
        {
            const auto Panel = static_cast<EEditorPanelId>(CommandId - CmdTogglePanelFirst);
            const FPanelPlacement* Placement = Layout.Find(Panel);
            SetPanelVisible(Panel, Placement == nullptr || !Placement->bVisible);
            return;
        }
        if (CommandId >= CmdMoveActiveFirst && CommandId < CmdMoveActiveFirst + DockZoneCount)
        {
            MoveActivePanel(static_cast<EDockZone>(CommandId - CmdMoveActiveFirst));
            return;
        }

        switch (CommandId)
        {
        case CmdExit: PostMessageW(Hwnd, WM_CLOSE, 0, 0); break;
        case CmdNextPanel: CyclePanels(true); break;
        case CmdPreviousPanel: CyclePanels(false); break;
        case CmdNextTab: CycleTabs(true); break;
        case CmdPreviousTab: CycleTabs(false); break;
        case CmdResetLayout: ResetLayout(); break;
        case CmdWiden: ResizeActivePanel(true, ResizeStepDip); break;
        case CmdNarrow: ResizeActivePanel(true, -ResizeStepDip); break;
        case CmdTaller: ResizeActivePanel(false, ResizeStepDip); break;
        case CmdShorter: ResizeActivePanel(false, -ResizeStepDip); break;
        case CmdShortcuts: ShowShortcutsHelp(); break;
        case CmdAbout:
        {
            const FString Text = FARO_TEXT("Editor", "TextoAcercaDe", "Faro Editor: editor accesible del motor Faro.").ToString();
            const FString Title = FARO_TEXT("Editor", "MenuAcercaDeTitulo", "Acerca de Faro Editor").ToString();
            MessageBoxW(Hwnd, Text.ToWide().c_str(), Title.ToWide().c_str(), MB_OK | MB_ICONINFORMATION);
            break;
        }
        case CmdNewLevel: ReportNotAvailable(FARO_TEXT("Editor", "OrdenNuevoNivel", "Nuevo nivel")); break;
        case CmdOpenLevel: ReportNotAvailable(FARO_TEXT("Editor", "OrdenAbrirNivel", "Abrir nivel")); break;
        case CmdSave: ReportNotAvailable(FARO_TEXT("Editor", "TbGuardar", "Guardar")); break;
        case CmdUndo: ReportNotAvailable(FARO_TEXT("Editor", "TbDeshacer", "Deshacer")); break;
        case CmdRedo: ReportNotAvailable(FARO_TEXT("Editor", "TbRehacer", "Rehacer")); break;
        case CmdPreferences: ReportNotAvailable(FARO_TEXT("Editor", "OrdenPreferencias", "Preferencias")); break;
        case CmdAddActor: ReportNotAvailable(FARO_TEXT("Editor", "OrdenAnadirActor", "Añadir actor vacío")); break;
        case CmdBuildAll: ReportNotAvailable(FARO_TEXT("Editor", "TbConstruir", "Construir")); break;
        case CmdPlay: ReportNotAvailable(FARO_TEXT("Editor", "TbReproducir", "Reproducir")); break;
        case CmdCommandPalette: ReportNotAvailable(FARO_TEXT("Editor", "OrdenPaleta", "Paleta de comandos")); break;
        default: break;
        }
    }

    LRESULT FEditorMainWindow::OnNotify(const NMHDR* Header)
    {
        if (Header->hwndFrom == Toolbar && Header->code == TBN_HOTITEMCHANGE)
        {
            InvalidateRect(Toolbar, nullptr, TRUE);
            return 0;
        }
        if (Header->hwndFrom == Toolbar && Header->code == TBN_GETINFOTIPW)
        {
            auto* Tip = reinterpret_cast<NMTBGETINFOTIPW*>(const_cast<NMHDR*>(Header));
            for (const FToolbarEntry& Entry : GetToolbarEntries())
            {
                if (Entry.Command == Tip->iItem && Entry.Command != 0)
                {
                    const std::wstring Text = Entry.Tooltip.ToString().ToWide();
                    lstrcpynW(Tip->pszText, Text.c_str(), Tip->cchTextMax);
                }
            }
            return 0;
        }
        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            if (Header->hwndFrom == ZoneTabs[Zone] && Header->code == TCN_SELCHANGE)
            {
                const LRESULT Index = SendMessageW(ZoneTabs[Zone], TCM_GETCURSEL, 0, 0);
                const TArray<EEditorPanelId> Visible = Layout.GetVisiblePanels(static_cast<EDockZone>(Zone));
                if (Index >= 0 && static_cast<size_t>(Index) < Visible.size())
                {
                    Layout.SelectPanel(Visible[static_cast<size_t>(Index)]);
                    ActiveZone = static_cast<EDockZone>(Zone);
                    ApplyLayout(); // el foco sigue en la pestaña: se puede seguir con las flechas
                }
                return 0;
            }
        }
        return 0;
    }

    void FEditorMainWindow::OnTabContextMenu(HWND Tab, LPARAM LParam)
    {
        int Zone = -1;
        for (int Index = 0; Index < DockZoneCount; ++Index)
        {
            Zone = ZoneTabs[Index] == Tab ? Index : Zone;
        }
        if (Zone < 0)
        {
            return;
        }

        // Ratón: la pestaña bajo el cursor. Teclado (Mayús+F10, LParam = -1): la seleccionada.
        POINT Screen = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
        int TabIndex = static_cast<int>(SendMessageW(Tab, TCM_GETCURSEL, 0, 0));
        if (GET_X_LPARAM(LParam) == -1 && GET_Y_LPARAM(LParam) == -1)
        {
            RECT ItemRect = {};
            SendMessageW(Tab, TCM_GETITEMRECT, static_cast<WPARAM>(std::max(TabIndex, 0)), reinterpret_cast<LPARAM>(&ItemRect));
            Screen = {ItemRect.left, ItemRect.bottom};
            ClientToScreen(Tab, &Screen);
        }
        else
        {
            TCHITTESTINFO Hit = {};
            Hit.pt = Screen;
            ScreenToClient(Tab, &Hit.pt);
            const int HitIndex = static_cast<int>(SendMessageW(Tab, TCM_HITTEST, 0, reinterpret_cast<LPARAM>(&Hit)));
            TabIndex = HitIndex >= 0 ? HitIndex : TabIndex;
        }
        const TArray<EEditorPanelId> Visible = Layout.GetVisiblePanels(static_cast<EDockZone>(Zone));
        if (TabIndex < 0 || static_cast<size_t>(TabIndex) >= Visible.size())
        {
            return;
        }
        const EEditorPanelId Panel = Visible[static_cast<size_t>(TabIndex)];

        HMENU Menu = CreatePopupMenu();
        HMENU Move = CreatePopupMenu();
        for (int Index = 0; Index < DockZoneCount; ++Index)
        {
            const UINT Flags = MF_STRING | (Index == Zone ? (MF_CHECKED | MF_GRAYED) : 0);
            AppendMenuW(Move, Flags, static_cast<UINT_PTR>(CmdTabMoveFirst + Index),
                        GetZoneDisplayName(static_cast<EDockZone>(Index)).ToString().ToWide().c_str());
        }
        AppendSubmenu(Menu, Move, FARO_TEXT("Editor", "MenuMoverA", "&Mover a"));
        AppendItem(Menu, CmdTabHide, FARO_TEXT("Editor", "MenuOcultarPanel", "&Ocultar panel"));

        const int Chosen = TrackPopupMenu(Menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, Screen.x, Screen.y, 0, Hwnd, nullptr);
        DestroyMenu(Menu); // destruye también el submenú
        if (Chosen == CmdTabHide)
        {
            SetPanelVisible(Panel, false);
        }
        else if (Chosen >= CmdTabMoveFirst && Chosen < CmdTabMoveFirst + DockZoneCount)
        {
            MovePanel(Panel, static_cast<EDockZone>(Chosen - CmdTabMoveFirst));
        }
    }

    void FEditorMainWindow::OnInitMenuPopup(HMENU Menu)
    {
        if (Menu == ViewMenu)
        {
            // Marcas de verificación: qué paneles están visibles (los lectores dicen "marcado").
            for (int Index = 0; Index < EditorPanelCount; ++Index)
            {
                const FPanelPlacement* Placement = Layout.Find(static_cast<EEditorPanelId>(Index));
                CheckMenuItem(ViewMenu, static_cast<UINT>(CmdTogglePanelFirst + Index),
                              MF_BYCOMMAND | ((Placement != nullptr && Placement->bVisible) ? MF_CHECKED : MF_UNCHECKED));
            }
            return;
        }
        // Submenú "Mover panel activo a": la zona actual aparece marcada y desactivada.
        for (int Index = 0; Index < DockZoneCount; ++Index)
        {
            const UINT Id = static_cast<UINT>(CmdMoveActiveFirst + Index);
            if (GetMenuState(Menu, Id, MF_BYCOMMAND) != static_cast<UINT>(-1))
            {
                const bool bCurrent = ZoneIndex(ActiveZone) == Index;
                CheckMenuItem(Menu, Id, MF_BYCOMMAND | (bCurrent ? MF_CHECKED : MF_UNCHECKED));
                EnableMenuItem(Menu, Id, MF_BYCOMMAND | (bCurrent ? MF_GRAYED : MF_ENABLED));
            }
        }
    }

    LRESULT FEditorMainWindow::HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam)
    {
        intptr_t UiaResult = 0;
        if (AccessibleRoot && AccessibleRoot->HandleMessage(Message, WParam, LParam, UiaResult))
        {
            return UiaResult;
        }

        switch (Message)
        {
        case WM_SIZE:
            Relayout();
            return 0;
        case WM_GETMINMAXINFO:
        {
            auto* Info = reinterpret_cast<MINMAXINFO*>(LParam);
            Info->ptMinTrackSize = {Context.Px(640.0f), Context.Px(480.0f)};
            return 0;
        }
        case WM_DPICHANGED:
        {
            // Per-Monitor v2: se aplica el rectángulo propuesto y se rehace la fuente a los
            // nuevos PPP; los paneles se recolocan con la nueva escala.
            const RECT* Suggested = reinterpret_cast<const RECT*>(LParam);
            Context.DpiScale = static_cast<float>(HIWORD(WParam)) / 96.0f;
            SetWindowPos(Hwnd, nullptr, Suggested->left, Suggested->top, Suggested->right - Suggested->left,
                         Suggested->bottom - Suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            UpdateFont();
            return 0;
        }
        case WM_SETTINGCHANGE:
        case WM_SYSCOLORCHANGE:
        case WM_THEMECHANGED:
        {
            // Alto contraste, fuentes o tamaño de texto cambiados en Windows: los controles
            // comunes necesitan que la ventana superior les reenvíe el aviso.
            FSystemSettings::Get().Refresh();
            MSG Forward = {};
            Forward.message = Message;
            Forward.wParam = WParam;
            Forward.lParam = LParam;
            EnumChildWindows(
                Hwnd,
                [](HWND Child, LPARAM Packed) -> BOOL
                {
                    const MSG* Original = reinterpret_cast<const MSG*>(Packed);
                    SendMessageW(Child, Original->message, Original->wParam, Original->lParam);
                    return TRUE;
                },
                reinterpret_cast<LPARAM>(&Forward));
            if (Message == WM_SETTINGCHANGE)
            {
                UpdateFont();
            }
            RedrawWindow(Hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
            break;
        }
        case WM_COMMAND:
            // Menú (LParam 0) o botón de la barra de herramientas. IDOK/IDCANCEL (Intro/Esc vía
            // IsDialogMessage) no coinciden con ninguna orden y se ignoran.
            if (LParam == 0 || reinterpret_cast<HWND>(LParam) == Toolbar)
            {
                OnCommand(LOWORD(WParam));
            }
            return 0;
        case WM_NOTIFY:
            return OnNotify(reinterpret_cast<const NMHDR*>(LParam));
        case WM_CONTEXTMENU:
            OnTabContextMenu(reinterpret_cast<HWND>(WParam), LParam);
            return 0;
        case WM_INITMENUPOPUP:
            OnInitMenuPopup(reinterpret_cast<HMENU>(WParam));
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(WParam) == WA_INACTIVE)
            {
                HWND Focus = GetFocus();
                SavedFocus = (Focus != nullptr && IsChild(Hwnd, Focus)) ? Focus : SavedFocus;
            }
            break;
        case WM_SETFOCUS:
            // Al volver a la ventana (Alt+Tab, clic en la barra de título) el foco regresa al
            // control donde estaba, no a la ventana vacía.
            if (SavedFocus != nullptr && IsWindow(SavedFocus) && IsWindowVisible(SavedFocus))
            {
                SetFocus(SavedFocus);
            }
            else if (Panels[0])
            {
                FocusPanel(EEditorPanelId::Viewport);
            }
            return 0;
        case WM_CLOSE:
            SaveLayout();
            DestroyWindow(Hwnd);
            return 0;
        case WM_DESTROY:
            for (HWND Control : {Toolbar, StatusBar})
            {
                AccessibilityKit::ClearAccessibleProperties(Control);
            }
            for (HWND Tab : ZoneTabs)
            {
                AccessibilityKit::ClearAccessibleProperties(Tab);
            }
            PostQuitMessage(0);
            break;
        case WM_NCDESTROY:
        {
            HWND Window = Hwnd;
            SetWindowLongPtrW(Window, GWLP_USERDATA, 0);
            Hwnd = nullptr;
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
        default:
            break;
        }
        return DefWindowProcW(Hwnd, Message, WParam, LParam);
    }
}
