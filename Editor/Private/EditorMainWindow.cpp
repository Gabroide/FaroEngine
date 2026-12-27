// EditorMainWindow.cpp — ventana principal del editor (ver EditorMainWindow.h).
#include "EditorMainWindow.h"
#include "AudioEngine.h"
#include "Sound/SoundPump.h"

#include <windows.h>

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "AccessibleControls.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Preferences/EditorTheme.h"
#include "PlatformTime.h"
#include "Profiler.h"
#include "Transactions/TransactionHistory.h"
#include "Serialization/Serialization.h"
#include "SystemSettings.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t MainClassName[] = L"FaroEditorMainWindow";
        constexpr std::string_view LayoutPath = "/Saved/Config/EditorLayout.json";
        constexpr std::string_view PreferencesPath = "/Saved/Config/EditorAccessibility.json";
        constexpr float ResizeStepDip = 16.0f;
        constexpr int ToolbarId = 10;
        constexpr int StatusBarId = 11;
        constexpr int FirstTabId = 20;      // + zona
        constexpr int FirstSplitterId = 30; // + separador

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
        // punteada de 1 px. Encima se pinta un marco del grosor de foco elegido (3 px o más) con el color de resaltado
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
                    HDC Dc = GetDC(Window);
                    // Pestañas y barra conservan el aspecto de Windows: resaltado del sistema.
                    Theme::DrawFocusFrame(Dc, Item, Theme::GetFocusThickness(Window), GetSysColorBrush(COLOR_HIGHLIGHT));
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

        // Botones de la barra de herramientas: orden del registro + etiqueta corta visible. La
        // descripción y el atajo salen del propio comando (una única fuente).
        struct FToolbarEntry
        {
            FName Command; // None = separador
            FText Label;
        };

        std::vector<FToolbarEntry> GetToolbarEntries()
        {
            return {
                {"Archivo.Guardar", FARO_TEXT("Editor", "TbGuardar", "Guardar")},
                {"Editar.Deshacer", FARO_TEXT("Editor", "TbDeshacer", "Deshacer")},
                {"Editar.Rehacer", FARO_TEXT("Editor", "TbRehacer", "Rehacer")},
                {FName(), FText()},
                {"Juego.Jugar", FARO_TEXT("Juego", "TbJugar", "Jugar")},
                {"Juego.Simular", FARO_TEXT("Juego", "TbSimular", "Simular")},
                {"Juego.Pausar", FARO_TEXT("Juego", "TbPausar", "Pausar")},
                {"Juego.Detener", FARO_TEXT("Juego", "TbDetener", "Detener")},
                {"Construir.Todo", FARO_TEXT("Editor", "TbConstruir", "Construir")},
                {FName(), FText()},
                {"Ver.Restablecer", FARO_TEXT("Editor", "TbRestablecer", "Restablecer distribución")},
            };
        }

        bool HasClass(HWND Window, const wchar_t* ClassName)
        {
            wchar_t Name[64] = {};
            return Window != nullptr && GetClassNameW(Window, Name, 64) > 0 && lstrcmpiW(Name, ClassName) == 0;
        }

        // Cuadro de texto (también el de un cuadro combinado editable): ahí Ctrl+Z/Ctrl+Y son
        // del propio cuadro.
        bool IsTextInput(HWND Window)
        {
            return HasClass(Window, L"Edit") || HasClass(Window, L"RichEdit20W") || HasClass(Window, L"RICHEDIT50W");
        }

        // Casos en que Esc pertenece al control: cerrar la lista desplegada de un cuadro
        // combinado o cancelar la edición del nombre de un elemento de una lista o un árbol.
        bool ShouldLeaveKeyToControl(const FKeyChord& Chord, HWND Window)
        {
            // En un cuadro de solo lectura se lee: ir por palabras, al principio o al final y seleccionar son del texto.
            const bool bReading = (Chord.Key >= VK_END && Chord.Key <= VK_DOWN) && (Chord.Modifiers & FKeyChord::Control) != 0 && (Chord.Modifiers & FKeyChord::Alt) == 0;
            if (bReading && HasClass(Window, L"Edit") && (GetWindowLongPtrW(Window, GWL_STYLE) & ES_READONLY) != 0)
            {
                return true;
            }
            if (Chord.Key != VK_ESCAPE || Chord.Modifiers != 0 || Window == nullptr)
            {
                return false;
            }
            HWND Parent = GetParent(Window);
            for (HWND Candidate : {Window, Parent})
            {
                if (HasClass(Candidate, WC_COMBOBOXW) && SendMessageW(Candidate, CB_GETDROPPEDSTATE, 0, 0) != 0)
                {
                    return true;
                }
            }
            return HasClass(Window, L"Edit") && (HasClass(Parent, WC_LISTVIEWW) || HasClass(Parent, WC_TREEVIEWW));
        }
    }

    FEditorMainWindow::FEditorMainWindow(FMemoryLogSink& LogSink)
    {
        Context.Layout = &Layout;
        Context.LogSink = &LogSink;
        Context.Assets = &Assets;
        Context.Preferences = &Preferences;
        Context.SavePreferences = [this] { SavePreferences(); };
        Context.SetStatus = [this](const FString& Text, bool bAnnounce) { SetStatus(Text, bAnnounce); };
        Context.ShowPanel = [this](EEditorPanelId Panel) { GoToPanel(Panel); };
        Context.GetPanelFocus = [this]() -> HWND
        {
            HWND Focus = GetFocus();
            return Focus != nullptr ? Focus : (IsWindow(SavedFocus) ? SavedFocus : nullptr);
        };
        Context.SetPanelFocus = [this](HWND Control)
        {
            if (GetActiveWindow() == Hwnd)
            {
                SetFocus(Control);
            }
            else
            {
                SavedFocus = Control; // sin robar el foco al otro programa
            }
        };
        Context.Announce = [this](const AccessibilityKit::FAnnounceRequest& Request) { Notify(Request); };
        Context.NotifyWhenReady = [this](const AccessibilityKit::FAnnounceRequest& Request) { NotifyWhenReady(Request); };
        Context.ReimportAsset = [this](const FGuid& Asset)
        {
            ReimportAll({Asset}, FARO_TEXT("Editor", "ReimportadoUno", "Reimportado {}."),
                        FARO_TEXT("Editor", "ReimportadoVarios", "{} assets reimportados."), true);
        };
    }

    FEditorMainWindow::~FEditorMainWindow()
    {
        PlayView.reset(); // su ventana cuelga de un panel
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

        LoadLayout(); // las preferencias y el tema ya los ha puesto ChooseProject
        Context.LevelPath = Project.StartLevel;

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

        // El proyecto primero: es lo que distingue dos editores abiertos.
        const std::wstring Title = MakeWindowTitle().ToWide();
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
        AccessibilityKit::SetAnnounceTarget(AccessibleRoot.get()); // destino de AccessibilityKit::Announce

        Context.DpiScale = static_cast<float>(GetDpiForWindow(Hwnd)) / 96.0f;
        UpdateFont();
        StartAudio();
        RegisterCommands();
        LoadShortcuts();
        CreateMenuBar();
        CreateToolbar();
        CreateStatusBar();
        CreateZonesAndPanels();
        UpdateFont(); // aplica la fuente a todo lo recién creado
        ApplyPreferences();
        ApplyLayout();

        const bool bDefaultShow = ShowCommand == SW_SHOWNORMAL || ShowCommand == SW_SHOWDEFAULT || ShowCommand == SW_SHOW;
        ShowWindow(Hwnd, (Layout.bMaximized && bDefaultShow) ? SW_SHOWMAXIMIZED : ShowCommand);
        UpdateWindow(Hwnd);

        FocusPanel(EEditorPanelId::Viewport);
        SetStatus(FARO_TEXT("Editor", "EstadoListo",
                            "Listo. F6 recorre los paneles, Ctrl+Mayús+P abre la paleta de comandos y F1 muestra los atajos.")
                      .ToString(),
                  false);
        if (!ShortcutProblems.empty())
        {
            // Conflictos o errores en el archivo de atajos: se dicen al empezar, no en silencio.
            Notify({.Text = FormatText(FARO_TEXT("Editor", "AtajosConAvisos", "Atajos de teclado con {} avisos (Ayuda > Atajos los muestra). {}"),
                                       ShortcutProblems.size(), ShortcutProblems.front()),
                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                    .Cue = AccessibilityKit::EAnnounceCue::Warning});
        }
        ScanAssets();
        StartScripting();
        FARO_LOG(LogEditor, Log, "Editor iniciado con {} paneles.", EditorPanelCount);
        return true;
    }

    HFONT CreateEditorFont(const FEditorPreferences& Preferences, UINT Dpi)
    {
        // Fuente de los mensajes del sistema a los PPP de este monitor: respeta la escala y la
        // fuente que el usuario haya elegido en Windows.
        NONCLIENTMETRICSW Metrics = {};
        Metrics.cbSize = sizeof(Metrics);
        SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(Metrics), &Metrics, 0, Dpi);
        // "Tamaño del texto" de Windows (Accesibilidad > Tamaño del texto): Windows no lo aplica
        // a la fuente de mensajes de las aplicaciones Win32; hay que multiplicarla a mano.
        // Encima, el tamaño de las preferencias del editor (100 % a 200 %).
        const float TextScale = FSystemSettings::Get().GetTextScale() * static_cast<float>(Preferences.FontScalePercent) / 100.0f;
        Metrics.lfMessageFont.lfHeight = static_cast<LONG>(std::lround(static_cast<float>(Metrics.lfMessageFont.lfHeight) * TextScale));
        if (!Preferences.FontFace.IsEmpty())
        {
            // Familia elegida en preferencias (Sanitize garantiza que cabe en lfFaceName).
            lstrcpynW(Metrics.lfMessageFont.lfFaceName, Preferences.FontFace.ToWide().c_str(), LF_FACESIZE);
        }
        return CreateFontIndirectW(&Metrics.lfMessageFont);
    }

    void FEditorMainWindow::UpdateFont()
    {
        const UINT Dpi = GetDpiForWindow(Hwnd);
        HFONT NewFont = CreateEditorFont(Preferences, Dpi);
        HFONT OldFont = Font;
        Font = NewFont;
        Context.Font = NewFont;
        Context.DpiScale = static_cast<float>(Dpi) / 96.0f;
        if (PlayView != nullptr)
        {
            PlayView->Refresh();
        }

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
        // La barra de menús se genera entera desde el registro de comandos.
        SetMenu(Hwnd, BuildMenu(FCommandRegistry::RootMenu, false));
    }

    void FEditorMainWindow::CreateToolbar()
    {
        Toolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, nullptr,
                                  // WRAPABLE: con letra grande o ventana estrecha, los botones pasan a otra fila en vez de quedar fuera.
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBSTYLE_FLAT | TBSTYLE_LIST | TBSTYLE_TOOLTIPS | TBSTYLE_WRAPABLE | CCS_TOP,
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
            const int32 Index = Entry.Command.IsNone() ? INDEX_NONE : Commands.FindIndex(Entry.Command);
            if (Index == INDEX_NONE)
            {
                Button.fsStyle = BTNS_SEP;
            }
            else
            {
                Labels.push_back(Entry.Label.ToString().ToWide());
                Button.iBitmap = I_IMAGENONE;
                Button.idCommand = CommandIdBase + Index;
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
            const int32 Command = Entries[Index].Command.IsNone() ? INDEX_NONE : Commands.FindIndex(Entries[Index].Command);
            if (Command != INDEX_NONE)
            {
                AccessibilityKit::SetAccessibleHelpText(Toolbar, Commands.GetTooltip(Command), static_cast<int32>(Index + 1));
            }
        }
        SetWindowSubclass(Toolbar, FocusFrameSubclassProc, 1, 0);
        UpdateToolbarState();
    }

    void FEditorMainWindow::UpdateToolbarState()
    {
        // Mismo estado que los menús: un botón cuya orden no se puede ejecutar sale desactivado
        // (los lectores dicen "no disponible") y uno conmutado, pulsado.
        if (Toolbar == nullptr)
        {
            return;
        }
        const int Count = static_cast<int>(SendMessageW(Toolbar, TB_BUTTONCOUNT, 0, 0));
        for (int Position = 0; Position < Count; ++Position)
        {
            TBBUTTON Button = {};
            SendMessageW(Toolbar, TB_GETBUTTON, static_cast<WPARAM>(Position), reinterpret_cast<LPARAM>(&Button));
            const int32 Index = Button.idCommand - CommandIdBase;
            if ((Button.fsStyle & BTNS_SEP) != 0 || Index < 0 || Index >= Commands.Num())
            {
                continue;
            }
            const bool bEnabled = Commands.IsEnabled(Index);
            const bool bChecked = Commands.IsChecked(Index);
            if (((Button.fsState & TBSTATE_ENABLED) != 0) != bEnabled)
            {
                SendMessageW(Toolbar, TB_ENABLEBUTTON, static_cast<WPARAM>(Button.idCommand), MAKELPARAM(bEnabled ? TRUE : FALSE, 0));
            }
            if (((Button.fsState & TBSTATE_CHECKED) != 0) != bChecked)
            {
                SendMessageW(Toolbar, TB_CHECKBUTTON, static_cast<WPARAM>(Button.idCommand), MAKELPARAM(bChecked ? TRUE : FALSE, 0));
            }
        }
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

    void FEditorMainWindow::LoadPreferences()
    {
        FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        FString Text;
        FString Error;
        FEditorPreferences Loaded;
        if (!FileSystem.Exists(PreferencesPath))
        {
            Preferences = FEditorPreferences();
            return; // primera vez: valores iniciales; se guarda al aceptar el diálogo
        }
        if (!FileSystem.ReadTextFile(PreferencesPath, Text) || !FJsonSerializer::FromString(Text.View(), Loaded, &Error))
        {
            FARO_LOG(LogEditor, Warning, "No se pudieron leer las preferencias ({}); se usan las iniciales.", Error);
            Preferences = FEditorPreferences();
            return;
        }
        if (Loaded.Sanitize())
        {
            FARO_LOG(LogEditor, Warning, "Algunas preferencias de {} estaban fuera de rango y se han ajustado.", PreferencesPath);
        }
        Preferences = Loaded;
    }

    void FEditorMainWindow::SavePreferences()
    {
        const FString Json = FJsonSerializer::ToString(Preferences);
        if (!FVirtualFileSystem::Get().WriteTextFile(PreferencesPath, Json.View()))
        {
            FARO_LOG(LogEditor, Warning, "No se pudieron guardar las preferencias en {}.", PreferencesPath);
        }
    }

    void FEditorMainWindow::ApplyPreferences()
    {
        AccessibilityKit::FAnnouncer& Announcer = AccessibilityKit::FAnnouncer::Get();
        Announcer.SetVerbosity(Preferences.Verbosity);
        Announcer.SetSoundsEnabled(Preferences.bUiSounds);
        Theme::Apply(Preferences, FSystemSettings::Get().IsHighContrast(), FSystemSettings::Get().ShouldReduceMotion());
        UpdateFont(); // familia y tamaño; recoloca todo
        for (const auto& Panel : Panels)
        {
            if (Panel)
            {
                Panel->Relayout(); // el margen interior depende del grosor del foco
            }
        }
        Theme::ApplyToWindowTree(Hwnd);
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

    bool FEditorMainWindow::OwnsTextUndo(HWND Window) const
    {
        // Un cuadro de solo lectura no tiene nada que deshacer, y un campo de Detalles solo mientras
        // haya algo escrito sin aplicar.
        if (!IsTextInput(Window) || (GetWindowLongPtrW(Window, GWL_STYLE) & ES_READONLY) != 0)
        {
            return false;
        }
        for (const auto& Panel : Panels)
        {
            if (Panel && Panel->Contains(Window))
            {
                return Panel->OwnsTextUndo(Window);
            }
        }
        return true;
    }

    bool FEditorMainWindow::PreTranslateMessage(const MSG& Message)
    {
        // Tecla mantenida, o botón de subir/bajar mantenido (el control repite con un temporizador).
        const bool bKeyDown = Message.message == WM_KEYDOWN || Message.message == WM_SYSKEYDOWN;
        Context.bInputRepeat = (bKeyDown && (Message.lParam & (1 << 30)) != 0) || Message.message == WM_TIMER;

        const bool bPlayWindow = PlayView != nullptr && (Message.hwnd == PlayView->GetHandle() || IsChild(PlayView->GetHandle(), Message.hwnd));
        if (Hwnd == nullptr || (Message.hwnd != Hwnd && !IsChild(Hwnd, Message.hwnd) && !bPlayWindow))
        {
            return false;
        }
        // Jugando, las teclas del juego no son órdenes: Ctrl puede ser agacharse, y Ctrl+S, agacharse y retroceder.
        if (bPlayWindow && bKeyDown && PlayView->WantsKey(static_cast<UINT>(Message.wParam), GetKeyState(VK_MENU) < 0))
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

        // Arrastre o vuelo en el viewport (06A): las teclas son suyas (W, A, S, D mueven la
        // cámara y Esc cancela), no atajos del editor.
        const bool bViewportCapturing = Context.IsViewportCapturingInput && Context.IsViewportCapturingInput();
        if (bViewportCapturing && Message.message == WM_KEYDOWN && Message.wParam == VK_ESCAPE && GetCapture() != nullptr)
        {
            // Directo a la ventana con la captura (la vista): IsDialogMessage se comería el Esc.
            SendMessageW(GetCapture(), WM_KEYDOWN, VK_ESCAPE, 0);
            return true;
        }

        // Arrastre dentro de un panel (08B), también con Ctrl o Mayús aún pulsados de haber elegido varios.
        if (Message.message == WM_KEYDOWN && std::ranges::any_of(Panels, [&Message](const auto& Panel)
                                                                 { return Panel && Panel->HandleDragKey(static_cast<UINT>(Message.wParam)); }))
        {
            return true;
        }

        // Esc en un panel que tiene algo que cancelar (07A: lo escrito en un campo de Detalles).
        if (Message.message == WM_KEYDOWN && Message.wParam == VK_ESCAPE && !bShift && !bControl &&
            !ShouldLeaveKeyToControl({VK_ESCAPE, 0}, Message.hwnd))
        {
            for (const auto& Panel : Panels)
            {
                if (Panel && Panel->Contains(Message.hwnd) && Panel->HandleEscape())
                {
                    return true;
                }
            }
        }

        // Atajos del registro de comandos. Con Alt pulsado las teclas llegan como WM_SYSKEYDOWN.
        if (!bViewportCapturing && (Message.message == WM_KEYDOWN || Message.message == WM_SYSKEYDOWN))
        {
            const UINT Key = static_cast<UINT>(Message.wParam);
            const bool bModifierKey = Key == VK_SHIFT || Key == VK_CONTROL || Key == VK_MENU || Key == VK_LWIN || Key == VK_RWIN;
            if (!bModifierKey)
            {
                FKeyChord Chord;
                Chord.Key = static_cast<uint16>(Key);
                Chord.Modifiers = static_cast<uint8>((bControl ? FKeyChord::Control : 0) | (bShift ? FKeyChord::Shift : 0) |
                                                     (GetKeyState(VK_MENU) < 0 ? FKeyChord::Alt : 0));
                const int32 Index = Commands.FindByChord(Chord, GetActiveContext(), OwnsTextUndo(Message.hwnd));
                // Una tecla de Windows prestada (F10 da un paso en la prueba de un grafo, 11D) solo se toma si la
                // orden se puede usar: si no, sigue abriendo la barra de menús. Mantenida no hace ninguna de las
                // dos cosas, o el último paso acabaría en el menú.
                const bool bBorrowed = Index != INDEX_NONE && IsReservedChord(Chord) && !Commands.Get(Index).bNativeChord && Chord.Key == VK_F10;
                if (bBorrowed && !Commands.IsEnabled(Index))
                {
                    return bRepeat;
                }
                if (Index != INDEX_NONE && !ShouldLeaveKeyToControl(Chord, Message.hwnd))
                {
                    // Mantener la tecla solo repite las órdenes que lo admiten (F6, tamaño);
                    // en las demás se consume la repetición para que no llegue al control.
                    if (!bRepeat || Commands.Get(Index).bAllowRepeat)
                    {
                        ExecuteCommand(Index);
                    }
                    return true;
                }
            }
        }

        if (Message.message == WM_KEYDOWN && Message.hwnd == Toolbar && (Message.wParam == VK_RETURN || Message.wParam == VK_SPACE))
        {
            // Mantener la tecla no repite la orden (y se consume: el control no la duplica).
            if (!bRepeat)
            {
                PressToolbarHotItem();
            }
            return true;
        }
        return false;
    }

    DWORD FEditorMainWindow::Tick()
    {
        const FProfileFrameScope ProfileFrame;
        const double Now = FPlatformTime::Seconds();
        // Tras una espera larga (ventana minimizada, menú abierto) no se da un salto de golpe.
        const double Delta = LastTickSeconds > 0.0 ? std::min(Now - LastTickSeconds, 0.1) : 0.0;
        LastTickSeconds = Now;
        // Al minimizar, Windows quita el foco antes de avisar con WM_ACTIVATE: se recuerda de antemano.
        if (HWND Focus = GetFocus(); Hwnd != nullptr && Focus != nullptr && IsChild(Hwnd, Focus))
        {
            SavedFocus = Focus;
        }
        if (Audio::FAudioEngine::Get().HasSounds())
        {
            PumpAudio(); // un tono pedido por un panel: a partir de aquí sigue solo
        }
        const DWORD PlayWait = TickPlay(Delta); // también minimizada: la partida puede estar en su propia ventana
        if (Hwnd == nullptr || IsIconic(Hwnd))
        {
            // Minimizada no se dibuja nada (WM_SIZE despertará el bucle), pero los archivos de origen se
            // siguen vigilando: es cuando se trabaja en el otro programa. Lo que pase se dirá al volver.
            return Hwnd == nullptr ? INFINITE : std::min({PlayWait, TickAssets(Now), TickScripting(), TickPackage(), FlushPendingNotices(Now)});
        }
        DWORD Wait = PlayWait;
        // Guardado diferido de las preferencias (modos visuales del viewport, 04C): mantener
        // pulsado un atajo repetible no escribe el archivo en cada repetición.
        if (PendingPreferencesSaveAt > 0.0)
        {
            if (Now >= PendingPreferencesSaveAt)
            {
                PendingPreferencesSaveAt = 0.0;
                SavePreferences();
            }
            else
            {
                Wait = static_cast<DWORD>((PendingPreferencesSaveAt - Now) * 1000.0) + 1;
            }
        }
        Wait = std::min(Wait, TickAssets(Now));
        Wait = std::min(Wait, TickScripting());
        Wait = std::min(Wait, TickPackage());
        Wait = std::min(Wait, FlushPendingNotices(Now));
        for (const std::unique_ptr<FEditorPanel>& Panel : Panels)
        {
            if (Panel != nullptr)
            {
                Wait = std::min(Wait, Panel->Tick(Delta));
            }
        }
        if (const uint64 Revision = Context.History != nullptr ? Context.History->GetRevision() : 0; Revision != LastHistoryRevision)
        {
            LastHistoryRevision = Revision;
            UpdateToolbarState(); // un arrastre o un campo no pasan por ExecuteCommand
        }
        return Wait;
    }

    void FEditorMainWindow::TrackFocus()
    {
        HWND Focus = GetFocus();
        if (Focus == LastTrackedFocus || Hwnd == nullptr)
        {
            return;
        }
        LastTrackedFocus = Focus;
        UpdateToolbarState(); // el panel activo puede cambiar qué órdenes están disponibles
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
            // Detalles enseña lo último en lo que se ha trabajado: el nivel, la interfaz o el efecto.
            if (Active == EEditorPanelId::Widget)
            {
                Context.DetailsSource = EDetailsSource::Widget;
            }
            else if (Active == EEditorPanelId::Effects)
            {
                Context.DetailsSource = EDetailsSource::Effect;
            }
            else if (Active == EEditorPanelId::Viewport || Active == EEditorPanelId::Outliner)
            {
                Context.DetailsSource = EDetailsSource::Level;
            }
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
        if (bAnnounce)
        {
            AccessibilityKit::Announce({.Text = Text, .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .ActivityId = "Faro.Editor.Estado"});
        }
    }

    void FEditorMainWindow::Notify(const AccessibilityKit::FAnnounceRequest& Request)
    {
        SetStatus(Request.Text, false);
        AccessibilityKit::Announce(Request);
    }

    void FEditorMainWindow::ReportNotAvailable(const FString& What)
    {
        // Las órdenes de etapas futuras ya están en menús y barra (para que la estructura sea la
        // definitiva), pero dicen claramente que aún no hacen nada.
        Notify({.Text = FormatText(FARO_TEXT("Editor", "NoDisponible", "«{}» todavía no está disponible: llegará en una etapa posterior."),
                                   What),
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                .Cue = AccessibilityKit::EAnnounceCue::Info,
                .ActivityId = "Faro.Editor.Estado"});
    }

    void FEditorMainWindow::OnCommand(int CommandId)
    {
        // Menú (barra o contextual) y barra de herramientas usan base + índice del comando.
        const int32 Index = CommandId - CommandIdBase;
        if (Index >= 0 && Index < Commands.Num())
        {
            ExecuteCommand(Index);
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
            const int32 Index = Tip->iItem - CommandIdBase;
            if (Index >= 0 && Index < Commands.Num())
            {
                const std::wstring Text = Commands.GetTooltip(Index).ToWide();
                lstrcpynW(Tip->pszText, Text.c_str(), Tip->cchTextMax);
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

    void FEditorMainWindow::OnContextMenu(HWND Source, LPARAM LParam)
    {
        // Llega aquí lo que ningún control atendió: pestañas, fondo de los paneles y controles
        // sin menú propio. Se muestra el menú "Panel" del registro sobre el panel de origen.
        const bool bKeyboard = GET_X_LPARAM(LParam) == -1 && GET_Y_LPARAM(LParam) == -1;
        POINT Screen = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};

        int Zone = -1;
        const char* Menu = "Panel";
        for (int Index = 0; Index < DockZoneCount; ++Index)
        {
            Zone = ZoneTabs[Index] == Source ? Index : Zone;
        }
        if (Zone >= 0)
        {
            // Pestaña: ratón = la que está bajo el cursor; teclado = la seleccionada. Esa
            // pestaña pasa a ser el panel activo, y el menú actúa sobre él.
            HWND Tab = Source;
            int TabIndex = static_cast<int>(SendMessageW(Tab, TCM_GETCURSEL, 0, 0));
            if (!bKeyboard)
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
            ActiveZone = static_cast<EDockZone>(Zone);
            if (const FPanelPlacement* Placement = Layout.Find(Panel); Placement != nullptr && !Placement->bSelected)
            {
                Layout.SelectPanel(Panel);
                ApplyLayout();
            }
            if (bKeyboard)
            {
                RECT ItemRect = {};
                SendMessageW(Tab, TCM_GETITEMRECT, static_cast<WPARAM>(std::max(TabIndex, 0)), reinterpret_cast<LPARAM>(&ItemRect));
                Screen = {ItemRect.left, ItemRect.bottom};
                ClientToScreen(Tab, &Screen);
            }
        }
        else
        {
            const FEditorPanel* Owner = nullptr;
            for (const auto& Panel : Panels)
            {
                Owner = (Panel && Panel->Contains(Source)) ? Panel.get() : Owner;
            }
            if (Owner == nullptr)
            {
                // Barra de herramientas, de estado o separador: no hay menú, pero se dice; si no,
                // parecería que Mayús+F10 o la tecla Aplicación no funcionan.
                SetStatus(FARO_TEXT("Editor", "SinMenuContextual", "Este elemento no tiene menú contextual.").ToString(), true);
                return;
            }
            if (const FPanelPlacement* Placement = Layout.Find(Owner->GetId()))
            {
                ActiveZone = Placement->Zone;
            }
            Menu = Owner->GetId() == EEditorPanelId::Viewport  ? "Viewport"
                   : Owner->GetId() == EEditorPanelId::Details ? "Details"
                   : Owner->GetId() == EEditorPanelId::History ? "History"
                   : Owner->GetId() == EEditorPanelId::Outliner ? "Outliner"
                   : Owner->GetId() == EEditorPanelId::ContentBrowser ? "ContentBrowser"
                   : Owner->GetId() == EEditorPanelId::Graph ? "Graph"
                   : Owner->GetId() == EEditorPanelId::Widget ? "Widget"
                   : Owner->GetId() == EEditorPanelId::Animation ? "Animation"
                   : Owner->GetId() == EEditorPanelId::Effects ? "Effects"
                   : Owner->GetId() == EEditorPanelId::Sequencer ? "Sequencer"
                   : Owner->GetId() == EEditorPanelId::Performance ? "Performance"
                                                               : "Panel";
            if (bKeyboard)
            {
                RECT Rect = {};
                GetWindowRect(Source, &Rect);
                Screen = {Rect.left + Context.Px(8.0f), Rect.top + Context.Px(8.0f)};
            }
        }
        // Viewport, Detalles, Historial, World Outliner, Content Browser, Grafo, Interfaz, Animación, Efectos y Secuenciador tienen su propio menú (sus órdenes y, al final, las del panel).
        ShowPopupMenu(Menu, Screen);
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
            // Alto contraste encendido o apagado: el tema decide de nuevo (con alto contraste
            // mandan los colores de Windows) y "seguir a Windows" en animaciones se actualiza.
            Theme::Apply(Preferences, FSystemSettings::Get().IsHighContrast(), FSystemSettings::Get().ShouldReduceMotion());
            if (Message == WM_SETTINGCHANGE)
            {
                UpdateFont();
            }
            Theme::ApplyToWindowTree(Hwnd); // después de la fuente: al ponerla, un cuadro de texto enriquecido olvida su color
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
            OnContextMenu(reinterpret_cast<HWND>(WParam), LParam);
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
            else if (Toolbar != nullptr && StatusBar != nullptr && FSystemSettings::Get().Refresh())
            {
                // Windows no siempre avisa al cambiar el tamaño del texto: se relee al volver de Configuración.
                ApplyPreferences();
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
            if (!ConfirmCloseAll())
            {
                NextProject.clear();
                return 0; // se ha elegido seguir editando
            }
            StopPlay(false);
            SaveLayout();
            if (PendingPreferencesSaveAt > 0.0)
            {
                PendingPreferencesSaveAt = 0.0;
                SavePreferences();
            }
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
            if (AccessibilityKit::GetAnnounceTarget() == AccessibleRoot.get())
            {
                AccessibilityKit::SetAnnounceTarget(nullptr);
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
