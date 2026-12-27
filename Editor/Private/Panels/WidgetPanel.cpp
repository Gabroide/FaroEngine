// WidgetPanel.cpp — panel Interfaz: diseñar pantallas de juego con ratón o con teclado (etapa 12C).
//
// Reparto: FWidgetDesigner (puro, con pruebas) sabe qué hay y qué hace el ratón; este archivo lo dibuja con el
// mismo FUIRenderer del juego, abre los diálogos, guarda y lo cuenta al lector de pantalla.
//
//  - Tres vistas de una sola selección: el árbol (un TreeView nativo, lo más cómodo sin ver la pantalla), el lienzo
//    y el panel Detalles. Las órdenes valen igual desde todas.
//  - La paleta es una lista nativa: se arrastra al lienzo, o Intro, doble clic o el botón Añadir.
//  - En el lienzo cada widget es un hijo UIA (FAccessibleScene). Lo elegido se distingue por un marco grueso con
//    tiradores; un problema, por un signo de exclamación; dónde caerá lo que se arrastra, por un recuadro de rayas.
//  - La prueba usa una COPIA de la interfaz en el mismo lienzo, con el navegador de foco del juego y su grafo en un
//    mundo aparte. Esc la termina si la interfaz no lo usa, y F6 sale del lienzo: no es una trampa de foco.
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>

#include "Accessibility/GameAnnouncer.h"
#include "AccessibleControls.h"
#include "AccessibleElements.h"
#include "AccessibleScene.h"
#include "Assets/AssetRegistry.h"
#include "Dialogs/NameDialog.h"
#include "Graph/GraphAsset.h"
#include "Graph/GraphSession.h"
#include "Graph/WidgetGraphBinding.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"
#include "UI/WidgetNavigation.h"
#include "WidgetAccessibility.h"
#include "Widgets/WidgetDesigner.h"

namespace Faro::Editor
{
    using namespace Faro::Scripting;
    using AccessibilityKit::EAnnounceCue;

    namespace
    {
        constexpr wchar_t CanvasClassName[] = L"FaroEditorWidgetCanvas";
        constexpr int IdCanvas = 700;
        constexpr int IdTree = 701;
        constexpr int IdPalette = 702;
        constexpr int IdProblems = 703;
        constexpr int FirstButtonId = 710;
        constexpr float ZoomFactor = 1.25f;
        constexpr float PanStepDip = 60.0f;

        LRESULT CALLBACK CanvasWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);

        bool RegisterCanvasClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_DBLCLKS;
                Class.lpfnWndProc = CanvasWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.lpszClassName = CanvasClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }

        [[nodiscard]] FColor ToColor(COLORREF Color) { return {GetRValue(Color), GetGValue(Color), GetBValue(Color)}; }
        [[nodiscard]] FColor GetThemeColor(EThemeColor Color) { return ToColor(Theme::GetColor(Color)); }
        [[nodiscard]] FVector2 GetMouse(LPARAM LParam) { return {static_cast<float>(GET_X_LPARAM(LParam)), static_cast<float>(GET_Y_LPARAM(LParam))}; }

        [[nodiscard]] bool IsHighContrast()
        {
            HIGHCONTRASTW Info = {};
            Info.cbSize = sizeof(Info);
            return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(Info), &Info, 0) != FALSE && (Info.dwFlags & HCF_HIGHCONTRASTON) != 0;
        }

        // El marco de foco de los botones y las listas lo dibuja el panel, alrededor: hay que repintarlo tanto al
        // llegar el foco como al irse.
        LRESULT CALLBACK FocusFrameProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR)
        {
            if (Message == WM_SETFOCUS || Message == WM_KILLFOCUS)
            {
                InvalidateRect(GetParent(Window), nullptr, FALSE);
            }
            else if (Message == WM_NCDESTROY)
            {
                RemoveWindowSubclass(Window, FocusFrameProc, SubclassId);
            }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }

        class FWidgetPanel final : public FEditorPanel, public AccessibilityKit::ISceneItemSource
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FWidgetPanel() override
            {
                Context.DesignAction = nullptr;
                Context.CanDesignAction = nullptr;
                Context.IsDesignChecked = nullptr;
                Context.DescribeDesignProblem = nullptr;
                Context.GetDesignStepLabel = nullptr;
                Context.EditWidget = nullptr;
                Context.NewWidget = nullptr;
                Context.ConfirmCloseWidget = nullptr;
                Context.GetDetailsWidget = nullptr;
                Context.BeginWidgetEdit = nullptr;
                Context.EndWidgetEdit = nullptr;
                Context.OnAssetsChanged.Remove(AssetsHandle);
                Context.OnGameCodeUnloading.Remove(UnloadHandle);
                Context.OnGameCodeReloaded.Remove(ReloadHandle);
                StopTest();
                // Las ventanas sobreviven a esta parte del objeto (las destruye la clase base).
                for (HWND Window : {CanvasWindow, Tree, Palette})
                {
                    if (Window != nullptr && IsWindow(Window))
                    {
                        DestroyWindow(Window);
                    }
                }
            }

            bool HandleEscape() override
            {
                if (Held != 0 || bTreeDrag)
                {
                    CancelDrag();
                    Report(FARO_TEXT("Editor", "GrafoCancelado", "Cancelado.").ToString());
                    return true;
                }
                if (IsTesting() && GetFocus() == CanvasWindow)
                {
                    PlayerAction(EWidgetAction::Cancel); // si la interfaz no lo usa, termina la prueba
                    return true;
                }
                return false;
            }

            // Esc a medio arrastre, tenga quien tenga el foco.
            bool HandleDragKey(UINT Key) override { return Key == VK_ESCAPE && (Held != 0 || bTreeDrag) && HandleEscape(); }

            void ApplyFont() override
            {
                FEditorPanel::ApplyFont();
                SendMessageW(Palette, LB_SETITEMHEIGHT, 0, GetLineHeight());
                SendMessageW(ProblemList, LB_SETITEMHEIGHT, 0, GetLineHeight());
                Theme::ApplyToWindowTree(Hwnd);
                ApplyGameTheme();
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }

            void RememberFocus(HWND Focused) override
            {
                if (Focused == Tree || Focused == CanvasWindow)
                {
                    bTreeView = Focused == Tree;
                }
                FEditorPanel::RememberFocus(Focused);
            }

            DWORD Tick(double DeltaSeconds) override
            {
                if (!IsTesting())
                {
                    return INFINITE;
                }
                // Un lector también pulsa y cambia valores, sin pasar por el teclado ni el ratón: se mira de vez en cuando.
                TestWait -= DeltaSeconds;
                if (TestWait <= 0.0)
                {
                    TestWait = 0.1;
                    LayoutTest();
                    SyncScene();
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                }
                if (!Session.IsRunning())
                {
                    return 100;
                }
                Session.Tick(static_cast<float>(DeltaSeconds)); // las esperas del grafo
                if (Session.HasReport())
                {
                    ReportTest(FString());
                }
                return 15;
            }

            // --- AccessibilityKit::ISceneItemSource -------------------------------------------------
            int32 GetSceneItemCount() override { return static_cast<int32>(Items.size()); }
            uint64 GetSceneItemId(int32 Index) override
            {
                return Index >= 0 && static_cast<size_t>(Index) < Items.size() ? Items[static_cast<size_t>(Index)].Id : 0;
            }
            bool CanSceneItemsHaveFocus() override { return true; }
            uint64 GetFocusedSceneItem() override
            {
                const UWidget* const Current = Designer.GetSelected();
                const auto Found = Current != nullptr ? std::ranges::find(Items, Current->GetName(), &FItem::Name) : Items.end();
                return Found != Items.end() ? Found->Id : 0;
            }

            bool GetSceneItemInfo(uint64 Item, AccessibilityKit::FSceneItemInfo& OutInfo) override
            {
                UWidget* const Widget = FindItem(Item);
                if (Widget == nullptr)
                {
                    return false;
                }
                const FString Label = Widget->GetAccessibleName();
                OutInfo.Name = Label.IsEmpty() ? Widget->GetName().ToString() : FString::Printf("{}, «{}»", Widget->GetName(), Label);
                OutInfo.TypeName = Widget->GetClass().GetDisplayName().ToString();
                OutInfo.HelpText = Designer.DescribeDetails(*Widget);
                OutInfo.bSelected = Widget == Designer.GetSelected();
                const FWidgetRect Rect = Designer.ToScreen(Designer.GetDesignRect(*Widget));
                const FWidgetRect Seen = Rect.Intersect({0.0f, 0.0f, Designer.GetViewSize().X, Designer.GetViewSize().Y});
                OutInfo.bOnScreen = IsWindowVisible(CanvasWindow) && Seen.Width >= 1.0f && Seen.Height >= 1.0f;
                if (OutInfo.bOnScreen)
                {
                    POINT Origin{0, 0};
                    ClientToScreen(CanvasWindow, &Origin);
                    OutInfo.Left = Origin.x + static_cast<int32>(Seen.X);
                    OutInfo.Top = Origin.y + static_cast<int32>(Seen.Y);
                    OutInfo.Width = static_cast<int32>(Seen.Width);
                    OutInfo.Height = static_cast<int32>(Seen.Height);
                }
                return true;
            }

            void SelectSceneItem(uint64 Item, AccessibilityKit::ESceneSelectOp Op) override
            {
                UWidget* const Widget = FindItem(Item);
                if (Widget == nullptr || Op == AccessibilityKit::ESceneSelectOp::Remove || Held != 0)
                {
                    return; // siempre hay uno elegido
                }
                Designer.Select(Widget->GetName());
                Designer.RevealSelection();
                Refresh();
            }

            // Mensajes del lienzo. Falso si los debe tratar Windows.
            bool HandleCanvasMessage(UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult)
            {
                intptr_t UiaResult = 0;
                if (TestElements ? TestElements->HandleMessage(Message, WParam, LParam, UiaResult) : Scene && Scene->HandleMessage(Message, WParam, LParam, UiaResult))
                {
                    OutResult = UiaResult;
                    return true;
                }
                OutResult = 0;
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                    OutResult = DLGC_WANTARROWS;
                    if (Pressed != nullptr && Pressed->message == WM_KEYDOWN &&
                        (Pressed->wParam == VK_RETURN || (IsTesting() && Pressed->wParam == VK_TAB && GetKeyState(VK_CONTROL) >= 0)))
                    {
                        OutResult |= DLGC_WANTMESSAGE; // en la prueba, el tabulador es el del juego
                    }
                    return true;
                }
                case WM_ERASEBKGND: OutResult = 1; return true;
                case WM_SETTINGCHANGE:
                case WM_SYSCOLORCHANGE:
                case WM_THEMECHANGED:
                    ApplyGameTheme(); // alto contraste activado o quitado en Windows
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    return false;
                case WM_PAINT: PaintCanvas(); return true;
                case WM_SIZE:
                    Designer.SetPixelScale(Context.DpiScale);
                    Designer.SetViewSize({static_cast<float>(LOWORD(LParam)), static_cast<float>(HIWORD(LParam))});
                    Designer.Pan({}); // vuelve a ajustar los límites
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    return true;
                case WM_SETFOCUS:
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    if (IsTesting())
                    {
                        SyncScene();
                    }
                    else if (Scene)
                    {
                        Scene->NotifyFocusChanged(); // el lector va al widget actual y no se queda en el lienzo
                    }
                    return false;
                case WM_KILLFOCUS: InvalidateRect(CanvasWindow, nullptr, FALSE); return false;
                case WM_KEYDOWN: return OnCanvasKey(static_cast<UINT>(WParam), (LParam & (1 << 30)) != 0);
                case WM_LBUTTONDOWN:
                case WM_LBUTTONDBLCLK: OnLeftDown(GetMouse(LParam), Message == WM_LBUTTONDBLCLK); return true;
                case WM_LBUTTONUP: OnLeftUp(GetMouse(LParam)); return true;
                case WM_RBUTTONDOWN:
                case WM_MBUTTONDOWN:
                    SetFocus(CanvasWindow);
                    if (IsOpen() && Held == 0)
                    {
                        Held = Message == WM_RBUTTONDOWN ? VK_RBUTTON : VK_MBUTTON;
                        PanFrom = GetMouse(LParam);
                        bPanned = false;
                        SetCapture(CanvasWindow);
                    }
                    return true;
                case WM_RBUTTONUP:
                case WM_MBUTTONUP:
                    if (Held != (Message == WM_RBUTTONUP ? VK_RBUTTON : VK_MBUTTON))
                    {
                        return IsOpen(); // sin interfaz, el menú contextual sigue valiendo
                    }
                    EndButton();
                    if (bPanned || Message == WM_MBUTTONUP)
                    {
                        return true;
                    }
                    if (UWidget* const Widget = IsTesting() ? nullptr : Designer.HitTest(Designer.ToDesign(PanFrom)))
                    {
                        Designer.Select(Widget->GetName());
                        Refresh();
                    }
                    return false; // Windows pide entonces el menú contextual
                case WM_MOUSEMOVE: OnMouseMove(GetMouse(LParam)); return true;
                case WM_CAPTURECHANGED:
                    if (Held != 0) // la ha quitado otra ventana, no nosotros
                    {
                        Held = 0;
                        Designer.CancelGesture();
                        Refresh();
                    }
                    return true;
                case WM_MOUSEWHEEL:
                case WM_MOUSEHWHEEL: OnWheel(Message, WParam, LParam); return true;
                case WM_CONTEXTMENU:
                    if (LParam == -1 && !IsTesting() && Designer.GetSelected() != nullptr)
                    {
                        // Con el teclado, junto a lo elegido y no en la esquina del lienzo.
                        const FWidgetRect Rect = Designer.ToScreen(Designer.GetDesignRect(*Designer.GetSelected()))
                                                     .Intersect({0.0f, 0.0f, Designer.GetViewSize().X, Designer.GetViewSize().Y});
                        POINT Corner{static_cast<LONG>(Rect.X), static_cast<LONG>(Rect.Bottom())};
                        ClientToScreen(CanvasWindow, &Corner);
                        OutResult = DefWindowProcW(CanvasWindow, Message, WParam, MAKELPARAM(Corner.x, Corner.y));
                        return true;
                    }
                    return false;
                case WM_SETCURSOR:
                    if (LOWORD(LParam) == HTCLIENT)
                    {
                        POINT Mouse = {};
                        GetCursorPos(&Mouse);
                        ScreenToClient(CanvasWindow, &Mouse);
                        SetCursor(LoadCursorW(nullptr, ChooseCursor({static_cast<float>(Mouse.x), static_cast<float>(Mouse.y)})));
                        OutResult = TRUE;
                        return true;
                    }
                    return false;
                default: return false;
                }
            }

        protected:
            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "DisPanelAyuda",
                                 "Diseña menús y pantallas de juego. Con el ratón: arrastra un tipo desde la paleta hasta el lienzo, arrastra los widgets para "
                                 "moverlos y sus tiradores para cambiarlos de tamaño; el botón derecho abre el menú. Con el teclado: Ctrl+E añade un widget, las "
                                 "flechas recorren el árbol, Ctrl+flechas mueven lo elegido, Alt+flechas cambian su tamaño, Ctrl+Re Pág y Ctrl+Av Pág su orden, "
                                 "e Intro va a sus propiedades en Detalles. Ctrl+Intro enlaza su evento con un grafo y F5 prueba la interfaz. Todas las órdenes "
                                 "están en el menú Interfaz.");
            }

            void OnCreate() override
            {
                Status = CreateLabel(FString());
                struct FButton
                {
                    EDesignAction Action;
                    FText Label;
                    FText Help;
                };
                const FButton ButtonItems[] = {
                    {EDesignAction::New, FARO_TEXT("Editor", "DisBtnNueva", "Interfaz nueva"), FARO_TEXT("Editor", "DescDisNueva", "Empieza una interfaz de juego vacía.")},
                    {EDesignAction::EditDetails, FARO_TEXT("Editor", "DisBtnDetalles", "Editar en Detalles"),
                     FARO_TEXT("Editor", "DescDisDetalles", "Lleva el foco al panel Detalles, con las propiedades del widget elegido.")},
                    {EDesignAction::BindEvent, FARO_TEXT("Editor", "DisBtnEvento", "Enlazar evento"),
                     FARO_TEXT("Editor", "DescDisEnlazar", "Elige qué evento del grafo se lanza al usar el widget elegido, o crea uno nuevo.")},
                    {EDesignAction::Check, FARO_TEXT("Editor", "GrafoBtnCompilar", "Comprobar"),
                     FARO_TEXT("Editor", "DescDisComprobar", "Busca widgets sin nombre para los lectores de pantalla y eventos mal enlazados, y los enseña en una lista.")},
                    {EDesignAction::Save, FARO_TEXT("Editor", "GrafoBtnGuardar", "Guardar"),
                     FARO_TEXT("Editor", "DisBtnGuardarAyuda", "Guarda la interfaz como recurso del juego.")},
                    {EDesignAction::Test, FARO_TEXT("Editor", "DisBtnProbar", "Probar"),
                     FARO_TEXT("Editor", "DescDisProbar",
                               "Usa la interfaz en el mismo lienzo como lo haría el jugador, con el teclado o el ratón, y ejecuta su grafo sin tocar el nivel.")},
                    {EDesignAction::TestStop, FARO_TEXT("Editor", "GrafoBtnDetener", "Detener la prueba"),
                     FARO_TEXT("Editor", "DescDisDetener", "Termina la prueba y vuelve al diseño. También con Esc en el lienzo.")},
                };
                for (const FButton& Item : ButtonItems)
                {
                    AddButton(Item.Action, Item.Label.ToString(), Item.Help.ToString());
                }

                const FString PaletteName = FARO_TEXT("Editor", "DisPaleta", "Paleta de widgets").ToString();
                PaletteLabel = CreateLabel(PaletteName);
                Palette = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, IdPalette, PaletteName);
                AccessibilityKit::SetContextHelp(Palette, FARO_TEXT("Editor", "DisPaletaAyuda",
                                                                    "Los tipos de widget que se pueden añadir. Arrastra uno hasta el lienzo para ponerlo donde lo sueltes; "
                                                                    "Intro, un doble clic o el botón Añadir lo ponen dentro del panel elegido.")
                                                              .ToString());
                SetWindowSubclass(Palette, FocusFrameProc, 1, 0);
                SetWindowSubclass(Palette, ListProc, 2, reinterpret_cast<DWORD_PTR>(this));
                AddWidgetButton = AddButton(EDesignAction::Add, FARO_TEXT("Editor", "GrafoAnadir", "Añadir").ToString(),
                                            FARO_TEXT("Editor", "DisBtnAnadirAyuda", "Añade el tipo elegido en la paleta dentro del panel elegido o detrás del widget elegido.").ToString());

                // El árbol va antes que el lienzo, también con Tab.
                const FString TreeName = FARO_TEXT("Editor", "DisArbol", "Árbol de la interfaz").ToString();
                TreeLabel = CreateLabel(TreeName);
                Tree = CreateChild(WC_TREEVIEWW, WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS, 0, IdTree, TreeName);
                AccessibilityKit::SetContextHelp(
                    Tree, FARO_TEXT("Editor", "DisArbolAyuda",
                                    "Los widgets de la interfaz, cada uno dentro del panel que lo contiene y en el orden en que se leen y se recorren con el tabulador. "
                                    "Las flechas recorren, despliegan y pliegan. Intro edita sus propiedades en Detalles, Ctrl+E añade, Supr elimina, F2 cambia el nombre, "
                                    "Ctrl+Re Pág y Ctrl+Av Pág cambian el orden, Ctrl+M lo mete en otro panel y Ctrl+Mayús+M lo saca. Con el ratón, arrastra una fila "
                                    "sobre un panel para meterla en él, o sobre otro widget para ponerla detrás.")
                              .ToString());
                SetWindowSubclass(Tree, TreeProc, 1, reinterpret_cast<DWORD_PTR>(this));

                const FString Name = FARO_TEXT("Editor", "DisLienzo", "Lienzo de la interfaz").ToString();
                if (RegisterCanvasClass())
                {
                    CanvasWindow = CreateWindowExW(0, CanvasClassName, Name.ToWide().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, Hwnd,
                                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdCanvas)), GetModuleHandleW(nullptr), this);
                }
                AccessibilityKit::SetContextHelp(
                    CanvasWindow,
                    FARO_TEXT("Editor", "DisLienzoAyuda",
                              "La pantalla del juego. Ratón: clic elige; arrastrar mueve el widget, también a otro panel; los tiradores cuadrados cambian el tamaño; doble "
                              "clic edita sus propiedades. Con un panel elegido, arrastrar desde dentro lo mueve entero. La rueda acerca y aleja, y con Mayús desplaza a los "
                              "lados; el botón central o el derecho arrastrados desplazan la vista. Teclado: las flechas recorren los widgets, Retroceso va al panel que lo "
                              "contiene e Intro edita sus propiedades; Ctrl+flechas mueven 10 unidades y Mayús+flechas una; Alt+flechas cambian el tamaño; "
                              "Ctrl+Mayús+flechas desplazan la vista. Esc cancela un arrastre. Al probar, todas las teclas son las del juego: Esc termina la prueba "
                              "y F6 va a otro panel.")
                        .ToString());
                Scene = std::make_unique<AccessibilityKit::FAccessibleScene>(CanvasWindow, *this);
                Scene->SetName(Name);
                Scene->SetLocalizedType(FARO_TEXT("Editor", "DisTipoUia", "interfaz de juego").ToString());

                const FString ListName = FARO_TEXT("Editor", "DisProblemas", "Problemas de la interfaz").ToString();
                ProblemsLabel = CreateLabel(ListName);
                ProblemList = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, IdProblems, ListName);
                AccessibilityKit::SetContextHelp(ProblemList, FARO_TEXT("Editor", "DisProblemasAyuda",
                                                                        "Lo que ha encontrado la última comprobación. Al recorrerla se elige el widget de cada problema; "
                                                                        "Intro o un doble clic llevan además el foco a él.")
                                                                  .ToString());
                SetWindowSubclass(ProblemList, FocusFrameProc, 1, 0);
                SetWindowSubclass(ProblemList, ListProc, 2, reinterpret_cast<DWORD_PTR>(this));
                RememberFocus(Tree); // al entrar en el panel, al árbol y no al primer botón

                Designer.SetMeasurer(&Renderer);
                Designer.SetTextureLoader([this](const FString& Path)
                                          { return Context.Assets != nullptr ? LoadTextureAsset(*Context.Assets, Path) : std::shared_ptr<const Renderer::FTextureData>(); });
                ApplyGameTheme();
                FillPalette();

                Context.DesignAction = [this](EDesignAction Action) { Act(Action); };
                Context.CanDesignAction = [this](EDesignAction Action) { return CanAct(Action); };
                Context.IsDesignChecked = [this](EDesignAction Action) { return Designer.GetScreenSize() == GetScreen(Action); };
                Context.DescribeDesignProblem = [this](EDesignAction Action) { return DescribeCannot(Action); };
                Context.GetDesignStepLabel = [this](bool bRedo) { return bRedo ? Designer.GetRedoLabel() : Designer.GetUndoLabel(); };
                Context.EditWidget = [this](const FGuid& ItemId) { OpenAsset(ItemId); };
                Context.NewWidget = [this](const FString& Folder) { NewDocument(Folder); };
                Context.ConfirmCloseWidget = [this] { return ConfirmDiscard(); };
                Context.GetDetailsWidget = [this]
                {
                    ResumeDesigner(); // al recargar el código, Detalles puede preguntar antes de que le toque a este panel
                    return Designer.GetSelected();
                };
                Context.BeginWidgetEdit = [this](const FString& Label, bool bMerge) { Designer.BeginChange(Label, bMerge); };
                Context.EndWidgetEdit = [this]
                {
                    if (Designer.EndChange())
                    {
                        Refresh();
                        if (!Note.IsEmpty())
                        {
                            ReportLater(FString()); // el foco está en Detalles: aquí no hay otro mensaje que lo lleve
                        }
                    }
                };
                AssetsHandle = Context.OnAssetsChanged.Add(
                    [this]
                    {
                        if (IsOpen() && AssetId.IsValid() && Context.Assets->Find(AssetId) == nullptr)
                        {
                            // Se ha eliminado el archivo de lo que hay abierto: lo que queda aquí es la única copia.
                            AssetId = {};
                            Designer.MarkUnsaved();
                            ReportLater(FARO_TEXT("Editor", "DisArchivoEliminado", "Se ha eliminado el archivo de la interfaz abierta. Sigue abierta y sin guardar.").ToString(),
                                        EAnnounceCue::Warning);
                        }
                        UpdateStatus();
                    });
                UnloadHandle = Context.OnGameCodeUnloading.Add(
                    [this]
                    {
                        const bool bTesting = IsTesting();
                        CancelDrag();
                        StopTest();
                        Designer.Suspend();
                        PaletteClasses.clear();
                        bResumeFailed = false;
                        if (bTesting)
                        {
                            Relayout();
                            ReportLater(FARO_TEXT("Editor", "GrafoPruebaRecarga", "La prueba se ha detenido porque se recarga el código del juego.").ToString());
                        }
                    });
                ReloadHandle = Context.OnGameCodeReloaded.Add(
                    [this]
                    {
                        FillPalette();
                        ResumeDesigner();
                        Refresh();
                    });
                UpdateProblems();
                Refresh();
            }

            void OnPaint(HDC Dc) override
            {
                const HWND Focus = GetFocus();
                if (Focus == nullptr || Focus == CanvasWindow || Focus == Tree || GetParent(Focus) != Hwnd)
                {
                    return; // el lienzo y el árbol dibujan el suyo
                }
                RECT Rect = {};
                GetWindowRect(Focus, &Rect);
                MapWindowPoints(nullptr, Hwnd, reinterpret_cast<POINT*>(&Rect), 2);
                const int Frame = Theme::GetFocusThickness(Hwnd);
                InflateRect(&Rect, Frame, Frame);
                Theme::DrawFocusFrame(Dc, Rect, Frame);
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Gap = Frame + Px(2.0f); // cabe el marco de foco sin tapar nada
                const int Left = static_cast<int>(Inner.left);
                const int Width = static_cast<int>(Inner.right - Inner.left);
                MoveWindow(Status, Left, Inner.top, Width, Line, TRUE);
                // En las filas que hagan falta: con letra grande o panel estrecho no se corta ningún botón.
                int X = Frame;
                int Y = static_cast<int>(Inner.top) + Line + Frame;
                const int ButtonHeight = std::max(Line + Px(4.0f), Px(24.0f));
                for (const auto& [Button, Action] : Buttons)
                {
                    if (Button == AddWidgetButton)
                    {
                        continue; // va con la paleta
                    }
                    const bool bShown = Action == EDesignAction::TestStop ? IsTesting() : Action != EDesignAction::Test || !IsTesting();
                    if (!bShown && GetFocus() == Button)
                    {
                        SetFocus(CanvasWindow);
                    }
                    ShowWindow(Button, bShown ? SW_SHOW : SW_HIDE);
                    if (!bShown)
                    {
                        continue;
                    }
                    const int ButtonWidth = std::min(TextWidth(Button) + Px(20.0f), std::max(0, Width - 2 * Frame));
                    if (X > Frame && X + ButtonWidth > Width - Frame)
                    {
                        X = Frame;
                        Y += ButtonHeight + Gap;
                    }
                    MoveWindow(Button, Left + X, Y, ButtonWidth, ButtonHeight, TRUE);
                    X += ButtonWidth + Gap;
                }
                Y += ButtonHeight + Gap;
                int Bottom = static_cast<int>(Inner.bottom);
                if (!Problems.empty())
                {
                    const int Rows = std::min(static_cast<int>(Problems.size()), 4);
                    const int ListHeight = std::clamp(Line * Rows + Px(6.0f), 0, std::max(0, (Bottom - Y) / 3));
                    Bottom -= Frame + ListHeight;
                    MoveWindow(ProblemList, Left + Frame, Bottom, std::max(0, Width - 2 * Frame), ListHeight, TRUE);
                    Bottom -= Frame + Line;
                    MoveWindow(ProblemsLabel, Left, Bottom, Width, Line, TRUE);
                }

                // La paleta y el árbol en una columna, y el lienzo al lado; en un panel estrecho, debajo.
                const bool bBeside = Width >= Px(520.0f);
                const int ColumnWidth = bBeside ? std::clamp(Width * 3 / 10, Px(180.0f), Px(360.0f)) : Width;
                const int ColumnBottom = bBeside ? Bottom : Y + (Bottom - Y) / 2;
                const int Column = std::max(0, ColumnBottom - Y);
                MoveWindow(PaletteLabel, Left, Y, ColumnWidth, Line, TRUE);
                const int PaletteTop = Y + Line + Frame;
                const int PaletteHeight = std::max(0, std::min(Column * 2 / 5, Line * 12) - Line);
                const int AddWidth = std::min(TextWidth(AddWidgetButton) + Px(20.0f), ColumnWidth - 2 * Frame);
                int TreeTop = PaletteTop + PaletteHeight + Gap;
                if (bBeside)
                {
                    MoveWindow(Palette, Left + Frame, PaletteTop, std::max(0, ColumnWidth - 2 * Frame), PaletteHeight, TRUE);
                    MoveWindow(AddWidgetButton, Left + Frame, TreeTop, AddWidth, ButtonHeight, TRUE);
                    TreeTop += ButtonHeight + Gap;
                }
                else
                {
                    MoveWindow(Palette, Left + Frame, PaletteTop, std::max(0, ColumnWidth - AddWidth - 3 * Frame - Gap), PaletteHeight, TRUE);
                    MoveWindow(AddWidgetButton, Left + ColumnWidth - Frame - AddWidth, PaletteTop, AddWidth, ButtonHeight, TRUE);
                    TreeTop = std::max(TreeTop, PaletteTop + ButtonHeight + Gap);
                }
                MoveWindow(TreeLabel, Left, TreeTop, ColumnWidth, Line, TRUE);
                TreeTop += Line;
                MoveWindow(Tree, Left, TreeTop, ColumnWidth, std::max(0, ColumnBottom - TreeTop), TRUE);
                const int CanvasLeft = bBeside ? Left + ColumnWidth + Px(4.0f) : Left;
                const int CanvasTop = bBeside ? Y : ColumnBottom + Px(4.0f);
                MoveWindow(CanvasWindow, CanvasLeft, CanvasTop, std::max(0, Left + Width - CanvasLeft), std::max(0, Bottom - CanvasTop), TRUE);
                // Filas más altas que el texto: el marco de foco cabe sin tapar letras.
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(-1), 0);
                const auto RowHeight = static_cast<int>(SendMessageW(Tree, TVM_GETITEMHEIGHT, 0, 0));
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(RowHeight + 2 * Frame), 0);
                if (const HTREEITEM Caret = GetTreeNext(TVGN_CARET))
                {
                    SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, reinterpret_cast<LPARAM>(Caret)); // el árbol puede haber encogido
                }
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled) override
            {
                bHandled = false;
                if (Message == WM_NOTIFY && reinterpret_cast<const NMHDR*>(LParam)->hwndFrom == Tree)
                {
                    return OnTreeNotify(LParam, bHandled);
                }
                if (Message != WM_COMMAND)
                {
                    return 0;
                }
                const int ItemId = LOWORD(WParam);
                const int Code = HIWORD(WParam);
                if (ItemId >= FirstButtonId && ItemId < FirstButtonId + static_cast<int>(Buttons.size()) && Code == BN_CLICKED)
                {
                    bHandled = true;
                    const EDesignAction Action = Buttons[static_cast<size_t>(ItemId - FirstButtonId)].second;
                    Action == EDesignAction::Add ? AddFromPalette() : Act(Action);
                }
                else if (ItemId == IdPalette && Code == LBN_DBLCLK)
                {
                    bHandled = true;
                    AddFromPalette();
                }
                else if (ItemId == IdProblems && (Code == LBN_SELCHANGE || Code == LBN_DBLCLK))
                {
                    bHandled = true;
                    const auto Row = static_cast<size_t>(SendMessageW(ProblemList, LB_GETCURSEL, 0, 0));
                    if (Row < Problems.size() && !IsTesting())
                    {
                        Designer.Select(FName(Problems[Row].Widget));
                        Designer.RevealSelection();
                        Refresh();
                    }
                    if (Code == LBN_DBLCLK)
                    {
                        SetFocus(GetView());
                    }
                }
                return 0;
            }

        private:
            struct FItem
            {
                uint64 Id = 0;
                FName Name;
                friend bool operator==(const FItem&, const FItem&) = default;
            };

            [[nodiscard]] bool IsOpen() const { return Designer.IsOpen(); }
            [[nodiscard]] bool IsTesting() const { return Navigator != nullptr; }
            [[nodiscard]] HWND GetView() const { return bTreeView && !IsTesting() ? Tree : CanvasWindow; }
            [[nodiscard]] HWND GetOwner() const { return GetAncestor(Hwnd, GA_ROOT); }

            HWND AddButton(EDesignAction Action, const FString& Label, const FString& Help)
            {
                HWND Button = CreateChild(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON, 0, FirstButtonId + static_cast<int>(Buttons.size()), Label, Label);
                AccessibilityKit::SetContextHelp(Button, Help);
                SetWindowSubclass(Button, FocusFrameProc, 1, 0);
                Buttons.push_back({Button, Action});
                return Button;
            }

            [[nodiscard]] int TextWidth(HWND Control) const
            {
                wchar_t Text[128] = {};
                const int Length = GetWindowTextW(Control, Text, 128);
                HDC Dc = GetDC(Hwnd);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                SIZE Size = {};
                GetTextExtentPoint32W(Dc, Text, Length, &Size);
                SelectObject(Dc, Old);
                ReleaseDC(Hwnd, Dc);
                return Size.cx;
            }

            // --- Voz --------------------------------------------------------------------------------
            [[nodiscard]] static AccessibilityKit::FAnnounceRequest MakeRequest(const FString& Text, EAnnounceCue Cue)
            {
                return {.Text = Text,
                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                        .Cue = Cue,
                        .ActivityId = "Faro.Interfaz"};
            }
            // Lo que ha pasado sin pedirlo va detrás del siguiente mensaje.
            [[nodiscard]] FString TakeNote(const FString& Message)
            {
                const FString Extra = std::exchange(Note, FString());
                return Extra.IsEmpty() ? Message : Message.IsEmpty() ? Extra : FString::Printf("{} {}", Message, Extra);
            }
            void Report(const FString& Message, EAnnounceCue Cue = EAnnounceCue::None)
            {
                const FString Text = TakeNote(Message);
                Context.SetStatus(Text, false);
                Context.Announce(MakeRequest(Text, Cue));
            }
            // Tras un diálogo: el lector va a decir antes adónde vuelve el foco.
            void ReportLater(const FString& Message, EAnnounceCue Cue = EAnnounceCue::None)
            {
                const FString Text = TakeNote(Message);
                Context.SetStatus(Text, false);
                Context.NotifyWhenReady(MakeRequest(Text, Cue));
            }
            // Lo elegido. Si el lector ya lo está leyendo (una fila del árbol, o el foco del lienzo), solo se escribe.
            void ReportSelection()
            {
                if (Designer.GetSelected() == nullptr)
                {
                    return;
                }
                const FString Text = FWidgetDesigner::DescribeShort(*Designer.GetSelected());
                if ((GetFocus() == Tree || bFocusSpoken) && Note.IsEmpty())
                {
                    Context.SetStatus(Text, false);
                    return;
                }
                Report(Text);
            }
            // El resultado de una orden del diseñador, con sus propias palabras.
            void Finish(bool bDone)
            {
                const FString Message = Designer.GetMessage(); // Refresh puede cambiarlo
                Refresh();
                Report(Message, bDone ? EAnnounceCue::None : EAnnounceCue::Warning);
            }

            // --- Al día -----------------------------------------------------------------------------
            void Refresh()
            {
                InvalidateRect(CanvasWindow, nullptr, FALSE);
                UpdateStatus();
                bFocusSpoken = false;
                if (Designer.IsDragging())
                {
                    return; // los lectores se enteran al terminar, no en cada píxel
                }
                if (!Problems.empty() && CheckedState != Designer.GetState())
                {
                    FindProblems(); // uno ya arreglado no puede seguir señalado
                    if (Problems.empty())
                    {
                        Note = FARO_TEXT("Editor", "GrafoSinProblemas", "Ya no quedan problemas.").ToString();
                    }
                }
                if (FaultyState != Designer.GetState())
                {
                    FaultyState = Designer.GetState();
                    Faulty.clear();
                    if (IsOpen())
                    {
                        ForEachWidget(*Designer.GetRoot(),
                                      [this](UWidget& Widget)
                                      {
                                          if (!GetWidgetAccessibilityProblem(Widget).IsEmpty())
                                          {
                                              Faulty.push_back(Widget.GetName());
                                          }
                                      });
                    }
                }
                SyncTree();
                SyncScene();
            }

            void UpdateStatus()
            {
                FString Text = FARO_TEXT("Editor", "DisNinguna", "Ninguna interfaz abierta").ToString();
                if (IsOpen())
                {
                    Text = Designer.IsModified() ? FormatText(FARO_TEXT("Editor", "DisEstadoCambios", "{}, con cambios sin guardar"), GetAssetName()) : GetAssetName();
                    if (const FAssetInfo* const Info = GetGraphInfo())
                    {
                        Text += FString(". ") + FormatText(FARO_TEXT("Editor", "DisEstadoGrafo", "Grafo: {}"), Info->GetName());
                    }
                    if (IsTesting())
                    {
                        Text = FString::Printf("{} {}", FARO_TEXT("Editor", "DisEstadoPrueba", "Probando.").ToString(), Text);
                    }
                }
                if (Text != ShownStatus)
                {
                    ShownStatus = Text;
                    SetWindowTextW(Status, Text.ToWide().c_str());
                }
            }

            [[nodiscard]] FString GetEmptyText() const
            {
                if (IsOpen())
                {
                    return {};
                }
                return (Designer.IsSuspended() ? FARO_TEXT("Editor", "DisSinRehacer",
                                                           "La interfaz usa un tipo de widget del juego que ya no existe. Vuelve a añadirlo al código y recárgalo.")
                                               : FARO_TEXT("Editor", "DisSinAbrir",
                                                           "No hay ninguna interfaz abierta. Crea una con el botón Interfaz nueva, o abre una desde el Content Browser."))
                    .ToString();
            }

            [[nodiscard]] FString GetAssetName() const
            {
                const FAssetInfo* const Info = AssetId.IsValid() && Context.Assets != nullptr ? Context.Assets->Find(AssetId) : nullptr;
                return Info != nullptr ? Info->GetName() : FARO_TEXT("Editor", "DisSinNombre", "Interfaz sin guardar").ToString();
            }
            [[nodiscard]] const FAssetInfo* GetGraphInfo() const
            {
                return Designer.GetGraph().IsValid() && Context.Assets != nullptr ? Context.Assets->Find(Designer.GetGraph()) : nullptr;
            }

            // El tema del juego, con los colores de Windows si está el alto contraste.
            void ApplyGameTheme()
            {
                Designer.SetTheme(IsHighContrast() ? FWidgetTheme::MakeHighContrast(ToColor(GetSysColor(COLOR_WINDOW)), ToColor(GetSysColor(COLOR_WINDOWTEXT)),
                                                                                   ToColor(GetSysColor(COLOR_HIGHLIGHT)), ToColor(GetSysColor(COLOR_HIGHLIGHTTEXT)),
                                                                                   ToColor(GetSysColor(COLOR_GRAYTEXT)))
                                                   : FWidgetTheme());
            }

            void ResumeDesigner()
            {
                if (!Designer.IsSuspended() || bResumeFailed)
                {
                    return;
                }
                FString Error;
                if (!Designer.Resume(Error))
                {
                    bResumeFailed = true; // hasta la próxima recarga
                    ReportLater(FString::Printf("{} {}", GetEmptyText(), Error), EAnnounceCue::Error);
                }
            }

            // --- Elementos UIA ------------------------------------------------------------------------
            [[nodiscard]] UWidget* FindItem(uint64 ItemId) const
            {
                const auto Found = std::ranges::find(Items, ItemId, &FItem::Id);
                UWidget* const Root = Designer.GetRoot();
                return Found != Items.end() && Root != nullptr ? FindWidgetByName(*Root, Found->Name) : nullptr;
            }

            [[nodiscard]] FString GetItemName(uint64 ItemId)
            {
                AccessibilityKit::FSceneItemInfo Info;
                return GetSceneItemInfo(ItemId, Info) ? Info.Name : FString();
            }

            // Lo que dice el lector por su cuenta al cambiar el foco o un valor: repetirlo sería oírlo dos veces.
            [[nodiscard]] bool IsReaderOnCanvas() const { return GetFocus() == CanvasWindow && AccessibilityKit::FAccessibleElements::IsReaderListening(); }

            // Al probar, el lienzo es la pantalla del juego: los mismos roles y patrones UIA que en el Runtime (12B).
            void SyncTestElements()
            {
                POINT Corner{0, 0};
                ClientToScreen(CanvasWindow, &Corner);
                const FVector2 Origin(static_cast<float>(Corner.x), static_cast<float>(Corner.y));
                const FVector2 View = Designer.GetViewSize();
                TestSource->SetView(Origin + Designer.ToScreen(FVector2()), Designer.GetScale(), {Origin.X, Origin.Y, View.X, View.Y});
                TestElements->Sync();
            }

            void SyncScene()
            {
                if (IsTesting())
                {
                    SyncTestElements();
                    return;
                }
                TArray<FItem> Now;
                UWidget* const Root = Designer.GetRoot();
                if (Root != nullptr)
                {
                    ForEachWidget(*Root,
                                  [&](UWidget& Widget)
                                  {
                                      uint64& ItemId = KnownIds[Widget.GetName()];
                                      ItemId = ItemId != 0 ? ItemId : ++LastId;
                                      Now.push_back({ItemId, Widget.GetName()});
                                  });
                }
                if (Now != Items)
                {
                    Items = std::move(Now);
                    Scene->NotifyStructureChanged();
                }
                const FString Empty = GetEmptyText();
                if (Empty != ShownEmpty)
                {
                    ShownEmpty = Empty;
                    Scene->SetDescription(Empty);
                }
                if (const uint64 Focused = GetFocusedSceneItem(); Focused != KnownFocus)
                {
                    const uint64 Old = std::exchange(KnownFocus, Focused);
                    Scene->NotifySelectionChanged();
                    for (const uint64 Changed : {Old, Focused})
                    {
                        if (std::ranges::find(Items, Changed, &FItem::Id) != Items.end())
                        {
                            Scene->NotifyItemChanged(Changed, true, false);
                        }
                    }
                    KnownName = GetItemName(Focused);
                    bFocusSpoken = GetFocus() == CanvasWindow && Scene->NotifyFocusChanged(); // lo último: el lector ya sabe si está elegido
                }
                else if (Focused != 0)
                {
                    const FString Name = GetItemName(Focused);
                    Scene->NotifyItemChanged(Focused, false, true, Name != KnownName); // su texto se cambia en Detalles
                    KnownName = Name;
                }
            }

            // --- Árbol --------------------------------------------------------------------------------
            [[nodiscard]] HTREEITEM GetTreeNext(UINT Relation, HTREEITEM From = nullptr) const
            {
                return reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_GETNEXTITEM, Relation, reinterpret_cast<LPARAM>(From)));
            }
            [[nodiscard]] const FDesignRow* FindTreeRow(HTREEITEM Item) const
            {
                const auto Found = std::ranges::find(TreeItems, Item);
                return Item != nullptr && Found != TreeItems.end() ? &TreeRows[static_cast<size_t>(Found - TreeItems.begin())] : nullptr;
            }

            void SyncTree()
            {
                if (!bTreeFilled || TreeState != Designer.GetState())
                {
                    bTreeFilled = true;
                    TreeState = Designer.GetState();
                    TArray<FDesignRow> Rows = Designer.GetRows();
                    if (Rows.empty())
                    {
                        Rows.push_back({FName(), 0, GetEmptyText()}); // un árbol vacío no diría nada
                    }
                    FillTree(std::move(Rows));
                }
                const FDesignRow* const Current = FindTreeRow(GetTreeNext(TVGN_CARET));
                if (Current == nullptr || Current->Name != Designer.GetSelectedName())
                {
                    const auto Found = std::ranges::find(TreeRows, Designer.GetSelectedName(), &FDesignRow::Name);
                    MoveTreeCaret(Found != TreeRows.end() ? static_cast<size_t>(Found - TreeRows.begin()) : 0);
                }
            }

            void MoveTreeCaret(size_t Row)
            {
                const auto Item = reinterpret_cast<LPARAM>(TreeItems[Row]);
                const bool bOld = std::exchange(bSyncingTree, true);
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, Item); // despliega lo que haga falta
                SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, Item);
                bSyncingTree = bOld;
                InvalidateRect(Tree, nullptr, FALSE);
            }

            void FillTree(TArray<FDesignRow> Rows)
            {
                const bool bOld = std::exchange(bSyncingTree, true);
                if (std::ranges::equal(TreeRows, Rows, [](const FDesignRow& A, const FDesignRow& B) { return A.Name == B.Name && A.Depth == B.Depth; }))
                {
                    // Solo los textos que cambian: rehacer el árbol haría que el lector perdiera el sitio.
                    for (size_t Row = 0; Row < Rows.size(); ++Row)
                    {
                        if (TreeRows[Row].Text != Rows[Row].Text)
                        {
                            std::wstring Text = Rows[Row].Text.ToWide();
                            TVITEMW Item = {};
                            Item.mask = TVIF_TEXT;
                            Item.hItem = TreeItems[Row];
                            Item.pszText = Text.data();
                            SendMessageW(Tree, TVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                        }
                    }
                    TreeRows = std::move(Rows);
                    bSyncingTree = bOld;
                    return;
                }
                TArray<FName> Folded; // lo plegado sigue plegado
                for (size_t Row = 0; Row < TreeItems.size(); ++Row)
                {
                    const auto State = SendMessageW(Tree, TVM_GETITEMSTATE, reinterpret_cast<WPARAM>(TreeItems[Row]), TVIS_EXPANDED);
                    if (GetTreeNext(TVGN_CHILD, TreeItems[Row]) != nullptr && (State & TVIS_EXPANDED) == 0)
                    {
                        Folded.push_back(TreeRows[Row].Name);
                    }
                }
                SendMessageW(Tree, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Tree, TVM_DELETEITEM, 0, reinterpret_cast<LPARAM>(TVI_ROOT));
                TreeRows = std::move(Rows);
                TreeItems.clear();
                TArray<HTREEITEM> Parents; // el último de cada nivel
                for (const FDesignRow& Row : TreeRows)
                {
                    const auto Depth = static_cast<size_t>(Row.Depth);
                    std::wstring Text = Row.Text.ToWide();
                    TVINSERTSTRUCTW Insert = {};
                    Insert.hParent = Depth == 0 ? TVI_ROOT : Parents[Depth - 1];
                    Insert.hInsertAfter = TVI_LAST;
                    Insert.item.mask = TVIF_TEXT;
                    Insert.item.pszText = Text.data();
                    TreeItems.push_back(reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert))));
                    Parents.resize(Depth);
                    Parents.push_back(TreeItems.back());
                }
                for (size_t Row = 0; Row < TreeRows.size(); ++Row)
                {
                    if (std::ranges::find(Folded, TreeRows[Row].Name) == Folded.end())
                    {
                        SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(TreeItems[Row]));
                    }
                }
                // Directamente a lo elegido: pasar antes por otra fila haría que el lector dijera las dos.
                const auto Found = std::ranges::find(TreeRows, Designer.GetSelectedName(), &FDesignRow::Name);
                MoveTreeCaret(Found != TreeRows.end() ? static_cast<size_t>(Found - TreeRows.begin()) : 0);
                SendMessageW(Tree, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Tree, nullptr, TRUE);
                bSyncingTree = bOld;
            }

            LRESULT OnTreeNotify(LPARAM LParam, bool& bHandled)
            {
                bHandled = true;
                switch (reinterpret_cast<const NMHDR*>(LParam)->code)
                {
                case NM_CUSTOMDRAW: return OnTreeDraw(*reinterpret_cast<NMTVCUSTOMDRAW*>(LParam));
                case NM_SETFOCUS:
                case NM_KILLFOCUS:
                    InvalidateRect(Tree, nullptr, FALSE); // el marco ocupa toda la fila
                    bHandled = false;
                    return 0;
                case TVN_SELCHANGEDW:
                    InvalidateRect(Tree, nullptr, FALSE);
                    if (const FDesignRow* const Row = bSyncingTree || Designer.IsGesturing() ? nullptr : FindTreeRow(GetTreeNext(TVGN_CARET)))
                    {
                        Designer.Select(FName(Row->Name));
                        Designer.RevealSelection();
                        Refresh();
                        ReportSelection();
                    }
                    return 0;
                case TVN_BEGINDRAGW:
                    if (CanAct(EDesignAction::MoveInto) || CanAct(EDesignAction::MoveEarlier) || CanAct(EDesignAction::MoveLater) || CanAct(EDesignAction::MoveOut))
                    {
                        const HTREEITEM Item = reinterpret_cast<const NMTREEVIEWW*>(LParam)->itemNew.hItem;
                        SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Item));
                        bTreeDrag = true;
                        SetCapture(Tree);
                    }
                    return 0;
                case NM_DBLCLK:
                    if (UWidget* const Widget = Designer.GetSelected(); Widget != nullptr && Widget->GetChildCount() == 0)
                    {
                        Act(EDesignAction::EditDetails);
                        return 1;
                    }
                    return 0; // despliega o pliega, como en cualquier árbol
                default: bHandled = false; return 0;
                }
            }

            // Como en el World Outliner: la fila elegida, con los colores de selección también sin foco, y un marco de
            // foco del grosor de las preferencias.
            LRESULT OnTreeDraw(NMTVCUSTOMDRAW& Draw) const
            {
                const auto Item = reinterpret_cast<HTREEITEM>(Draw.nmcd.dwItemSpec);
                const bool bTarget = bTreeDrag && Item == GetTreeNext(TVGN_DROPHILITE);
                switch (Draw.nmcd.dwDrawStage)
                {
                case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
                case CDDS_ITEMPREPAINT:
                    if (Item == GetTreeNext(TVGN_CARET) || bTarget)
                    {
                        Draw.clrText = Theme::GetColor(EThemeColor::HighlightText);
                        Draw.clrTextBk = Theme::GetColor(EThemeColor::Highlight);
                    }
                    return CDRF_NOTIFYPOSTPAINT;
                case CDDS_ITEMPOSTPAINT:
                    if (bTarget || (GetFocus() == Tree && Item == GetTreeNext(TVGN_CARET) && !bTreeDrag))
                    {
                        RECT Text = {};
                        *reinterpret_cast<HTREEITEM*>(&Text) = Item;
                        SendMessageW(Tree, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Text));
                        RECT Row = Draw.nmcd.rc;
                        const int Frame = Theme::GetFocusThickness(Tree);
                        Row.left = std::max(Row.left, Text.left - Frame - 2);
                        Theme::DrawFocusFrame(Draw.nmcd.hdc, Row, Frame, EThemeColor::WindowText);
                    }
                    return CDRF_DODEFAULT;
                default: return CDRF_DODEFAULT;
                }
            }

            [[nodiscard]] HTREEITEM TreeItemAt(LPARAM LParam) const
            {
                TVHITTESTINFO Hit = {};
                Hit.pt = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                SendMessageW(Tree, TVM_HITTEST, 0, reinterpret_cast<LPARAM>(&Hit));
                return (Hit.flags & (TVHT_ONITEM | TVHT_ONITEMRIGHT | TVHT_ONITEMINDENT | TVHT_ONITEMBUTTON)) != 0 ? Hit.hItem : nullptr;
            }

            void EndTreeDrag()
            {
                if (std::exchange(bTreeDrag, false))
                {
                    SendMessageW(Tree, TVM_SELECTITEM, TVGN_DROPHILITE, 0);
                    if (GetCapture() == Tree)
                    {
                        ReleaseCapture();
                    }
                }
            }

            static LRESULT CALLBACK TreeProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FWidgetPanel*>(Data);
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                    const bool bReturn = Pressed != nullptr && Pressed->message == WM_KEYDOWN && Pressed->wParam == VK_RETURN;
                    return DefSubclassProc(Window, Message, WParam, LParam) | (bReturn ? DLGC_WANTMESSAGE : 0);
                }
                case WM_KEYDOWN:
                    if (WParam == VK_RETURN)
                    {
                        if ((LParam & (1 << 30)) == 0)
                        {
                            Panel->Act(EDesignAction::EditDetails);
                        }
                        return 0;
                    }
                    if (WParam == VK_DELETE || WParam == VK_F2)
                    {
                        if ((LParam & (1 << 30)) == 0 && GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_SHIFT) >= 0)
                        {
                            Panel->Act(WParam == VK_F2 ? EDesignAction::Rename : EDesignAction::Delete);
                        }
                        return 0;
                    }
                    break;
                case WM_CHAR:
                    if (WParam == VK_RETURN)
                    {
                        return 0; // ya atendida; el árbol pitaría
                    }
                    break;
                case WM_MOUSEMOVE:
                    if (Panel->bTreeDrag)
                    {
                        const HTREEITEM Item = Panel->TreeItemAt(LParam);
                        SendMessageW(Window, TVM_SELECTITEM, TVGN_DROPHILITE, reinterpret_cast<LPARAM>(Item));
                        SetCursor(LoadCursorW(nullptr, Item != nullptr ? IDC_SIZEALL : IDC_NO));
                        InvalidateRect(Window, nullptr, FALSE);
                        return 0;
                    }
                    break;
                case WM_LBUTTONUP:
                    if (Panel->bTreeDrag)
                    {
                        const FDesignRow* const Row = Panel->FindTreeRow(Panel->TreeItemAt(LParam));
                        const FName Target = Row != nullptr ? Row->Name : FName();
                        Panel->EndTreeDrag();
                        if (!Target.IsNone() && Target != Panel->Designer.GetSelectedName())
                        {
                            Panel->Finish(Panel->Designer.MoveNextTo(Target));
                        }
                        return 0;
                    }
                    break;
                case WM_CAPTURECHANGED:
                    if (Panel->bTreeDrag && reinterpret_cast<HWND>(LParam) != Window)
                    {
                        Panel->EndTreeDrag();
                    }
                    break;
                case WM_RBUTTONDOWN:
                    // El menú contextual actúa sobre lo pulsado.
                    SetFocus(Window);
                    if (const HTREEITEM Item = Panel->TreeItemAt(LParam))
                    {
                        SendMessageW(Window, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Item));
                    }
                    return 0;
                case WM_CONTEXTMENU:
                    if (LParam == -1)
                    {
                        // Con el teclado, junto a la fila y no en la esquina del árbol.
                        RECT Rect = {};
                        *reinterpret_cast<HTREEITEM*>(&Rect) = Panel->GetTreeNext(TVGN_CARET);
                        if (Panel->GetTreeNext(TVGN_CARET) != nullptr && SendMessageW(Window, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Rect)) != 0)
                        {
                            POINT Corner{Rect.left, Rect.bottom};
                            ClientToScreen(Window, &Corner);
                            LParam = MAKELPARAM(Corner.x, Corner.y);
                        }
                    }
                    break;
                case WM_NCDESTROY: RemoveWindowSubclass(Window, TreeProc, SubclassId); break;
                default: break;
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            // --- Paleta y lista de problemas ------------------------------------------------------------
            void FillPalette()
            {
                const auto Row = static_cast<int>(SendMessageW(Palette, LB_GETCURSEL, 0, 0));
                PaletteClasses = FWidgetDesigner::GetPalette();
                SendMessageW(Palette, LB_RESETCONTENT, 0, 0);
                for (const UClass* const Class : PaletteClasses)
                {
                    SendMessageW(Palette, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(MakeTypeName(*Class).ToWide().c_str()));
                }
                SendMessageW(Palette, LB_SETCURSEL, static_cast<WPARAM>(std::clamp(Row, 0, static_cast<int>(PaletteClasses.size()) - 1)), 0);
            }

            [[nodiscard]] static FString MakeTypeName(const UClass& Class)
            {
                std::wstring Wide = Class.GetDisplayName().ToString().ToWide();
                if (!Wide.empty())
                {
                    CharUpperBuffW(Wide.data(), 1);
                }
                return FString::FromWide(Wide);
            }

            [[nodiscard]] const UClass* GetPaletteClass() const
            {
                const auto Row = static_cast<size_t>(SendMessageW(Palette, LB_GETCURSEL, 0, 0));
                return Row < PaletteClasses.size() ? PaletteClasses[Row] : nullptr;
            }

            void AddFromPalette()
            {
                if (const UClass* const Class = GetPaletteClass(); Class == nullptr || !CanAct(EDesignAction::Add))
                {
                    ReportCannot(EDesignAction::Add);
                }
                else
                {
                    AddWidget(*Class);
                }
            }

            void AddWidget(const UClass& Class)
            {
                const bool bAdded = Designer.Add(Class);
                const FString Message = Designer.GetMessage();
                Designer.RevealSelection();
                Refresh();
                Report(Message, bAdded ? EAnnounceCue::Success : EAnnounceCue::Warning);
            }

            // Intro como el doble clic y, en la paleta, arrastrar un tipo hasta el lienzo.
            static LRESULT CALLBACK ListProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FWidgetPanel*>(Data);
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                    const bool bReturn = Pressed != nullptr && Pressed->message == WM_KEYDOWN && Pressed->wParam == VK_RETURN;
                    return DefSubclassProc(Window, Message, WParam, LParam) | (bReturn ? DLGC_WANTMESSAGE : 0);
                }
                case WM_KEYDOWN:
                    if (WParam == VK_RETURN)
                    {
                        if ((LParam & (1 << 30)) == 0)
                        {
                            SendMessageW(GetParent(Window), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(Window), LBN_DBLCLK), reinterpret_cast<LPARAM>(Window));
                        }
                        return 0;
                    }
                    break;
                case WM_LBUTTONDOWN:
                    if (Window == Panel->Palette)
                    {
                        const LRESULT Hit = SendMessageW(Window, LB_ITEMFROMPOINT, 0, LParam);
                        Panel->PalettePress = HIWORD(Hit) == 0 ? std::optional<POINT>({GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)}) : std::nullopt;
                    }
                    break;
                case WM_MOUSEMOVE:
                    if (Window == Panel->Palette && Panel->PalettePress)
                    {
                        if ((WParam & MK_LBUTTON) == 0)
                        {
                            Panel->PalettePress.reset();
                        }
                        else
                        {
                            const bool bFar = std::abs(GET_X_LPARAM(LParam) - Panel->PalettePress->x) >= GetSystemMetrics(SM_CXDRAG) ||
                                              std::abs(GET_Y_LPARAM(LParam) - Panel->PalettePress->y) >= GetSystemMetrics(SM_CYDRAG);
                            if (bFar)
                            {
                                Panel->PalettePress.reset();
                                DefSubclassProc(Window, WM_LBUTTONUP, 0, LParam); // la lista deja de seguir al ratón
                                Panel->StartCreate();
                            }
                            return 0; // mientras tanto, la fila elegida no cambia bajo el ratón
                        }
                    }
                    break;
                case WM_LBUTTONUP: Panel->PalettePress.reset(); break;
                case WM_NCDESTROY: RemoveWindowSubclass(Window, ListProc, SubclassId); break;
                default: break;
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            void StartCreate()
            {
                const UClass* const Class = GetPaletteClass();
                if (Class == nullptr || Held != 0 || !CanAct(EDesignAction::Add))
                {
                    ReportCannot(EDesignAction::Add);
                    return;
                }
                Designer.BeginCreate(*Class);
                Held = VK_LBUTTON;
                SetCapture(CanvasWindow);
            }

            void FindProblems()
            {
                CheckedState = Designer.GetState();
                Problems.clear();
                if (IsOpen())
                {
                    ForEachWidget(*Designer.GetRoot(),
                                  [this](UWidget& Widget)
                                  {
                                      if (const FString Text = GetWidgetAccessibilityProblem(Widget); !Text.IsEmpty())
                                      {
                                          Problems.push_back({Widget.GetName(), Text});
                                      }
                                  });
                    if (!Designer.GetBindings().empty())
                    {
                        FGraph Graph;
                        FString Error;
                        const bool bRead = Designer.GetGraph().IsValid() && Context.ReadGraph && Context.ReadGraph(Designer.GetGraph(), Graph, Error);
                        const TArray<FWidgetBindingProblem> Broken = CheckWidgetBindings(*Designer.GetRoot(), Designer.GetBindings(), bRead ? &Graph : nullptr);
                        Problems.insert(Problems.end(), Broken.begin(), Broken.end());
                    }
                }
                UpdateProblems();
            }

            void UpdateProblems()
            {
                const int Command = Problems.empty() ? SW_HIDE : SW_SHOW;
                if (Problems.empty() && GetFocus() == ProblemList)
                {
                    SetFocus(GetView());
                }
                const auto Row = static_cast<int>(SendMessageW(ProblemList, LB_GETCURSEL, 0, 0));
                SendMessageW(ProblemList, LB_RESETCONTENT, 0, 0);
                HDC Dc = GetDC(ProblemList);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                LONG Widest = 0;
                for (const FWidgetBindingProblem& Problem : Problems)
                {
                    const std::wstring Text = Problem.Text.ToWide();
                    SendMessageW(ProblemList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.c_str()));
                    SIZE Size = {};
                    GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
                    Widest = std::max(Widest, Size.cx);
                }
                SelectObject(Dc, Old);
                ReleaseDC(ProblemList, Dc);
                if (Row != LB_ERR && !Problems.empty())
                {
                    SendMessageW(ProblemList, LB_SETCURSEL, static_cast<WPARAM>(std::min(Row, static_cast<int>(Problems.size()) - 1)), 0);
                }
                SendMessageW(ProblemList, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(Widest + Px(8.0f)), 0);
                ShowWindow(ProblemList, Command);
                ShowWindow(ProblemsLabel, Command);
                Relayout();
            }

            // --- Dibujo -------------------------------------------------------------------------------
            void PaintCanvas()
            {
                PAINTSTRUCT Paint = {};
                HDC Dc = BeginPaint(CanvasWindow, &Paint);
                Renderer::FUIDrawList List;
                const FVector2 View = Designer.GetViewSize();
                if (IsOpen())
                {
                    DrawScreen(List);
                }
                else
                {
                    Renderer::FUITextStyle Style;
                    LOGFONTW Font = {};
                    GetObjectW(Context.Font, sizeof(Font), &Font);
                    Style.Family = FString::FromWide(Font.lfFaceName);
                    Style.Size = static_cast<float>(std::abs(Font.lfHeight));
                    List.Text(FWidgetRect{0.0f, 0.0f, View.X, View.Y}.Inflate(static_cast<float>(-Px(16.0f))), GetEmptyText(), Style, GetThemeColor(EThemeColor::WindowText));
                }
                if (GetFocus() == CanvasWindow)
                {
                    List.StrokeRect({0.0f, 0.0f, View.X, View.Y}, GetThemeColor(EThemeColor::Highlight), static_cast<float>(Theme::GetFocusThickness(CanvasWindow)));
                }
                if (!Renderer.RenderToWindow(CanvasWindow, List, GetThemeColor(EThemeColor::Window)))
                {
                    RECT Client = {};
                    GetClientRect(CanvasWindow, &Client);
                    FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
                    SetBkMode(Dc, TRANSPARENT);
                    SetTextColor(Dc, Theme::GetColor(EThemeColor::WindowText));
                    HGDIOBJ Old = SelectObject(Dc, Context.Font);
                    const std::wstring Text = FARO_TEXT("Editor", "DisSinDirect2D", "No se puede dibujar la interfaz: Direct2D no está disponible.").ToString().ToWide();
                    DrawTextW(Dc, Text.c_str(), -1, &Client, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
                    SelectObject(Dc, Old);
                }
                EndPaint(CanvasWindow, &Paint);
            }

            // Con filete a los dos lados, como el foco del juego: se distingue sobre cualquier fondo.
            void DrawFrame(Renderer::FUIDrawList& List, const FWidgetRect& Rect, float Thickness, bool bDashed) const
            {
                const FWidgetTheme& Game = Designer.GetTheme();
                List.StrokeRect(Rect.Inflate(Thickness + 1.5f), Game.GetFocusOutlineColor(), Thickness + 3.0f);
                List.StrokeRect(Rect.Inflate(Thickness), Game.Focus, Thickness, 0.0f, bDashed);
            }

            void DrawScreen(Renderer::FUIDrawList& List)
            {
                const FWidgetTheme& Game = Designer.GetTheme();
                const FVector2 Origin = Designer.ToScreen(FVector2());
                const float Scale = Designer.GetScale();
                const FWidgetRect ScreenRect = Designer.ToScreen(FWidgetRect{0.0f, 0.0f, Designer.GetScreenSize().X, Designer.GetScreenSize().Y});
                List.StrokeRect(ScreenRect.Inflate(1.0f), GetThemeColor(EThemeColor::WindowText), 1.0f);
                List.FillRect(ScreenRect, Game.Panel);
                List.PushClip(ScreenRect);
                Renderer::FUIDrawList Content;
                if (IsTesting())
                {
                    Navigator->Paint(MakeTestContext(), Content);
                    List.Append(Content, Origin, Scale);
                    List.PopClip();
                    return;
                }
                Designer.Paint(Content);
                List.Append(Content, Origin, Scale);
                List.PopClip();

                const UWidget* const Selected = Designer.GetSelected();
                const auto Thickness = static_cast<float>(Theme::GetFocusThickness(CanvasWindow));
                ForEachWidget(*Designer.GetRoot(),
                              [&](UWidget& Widget)
                              {
                                  const FWidgetRect Rect = Designer.ToScreen(Designer.GetDesignRect(Widget));
                                  if (Rect.IsEmpty())
                                  {
                                      return;
                                  }
                                  if (Widget.IsA<UPanelWidget>() && Widget.GetParent() != nullptr)
                                  {
                                      List.StrokeRect(Rect, Game.Border, 1.0f, 0.0f, true); // los paneles no se ven en el juego
                                  }
                                  if (std::ranges::find(Faulty, Widget.GetName()) != Faulty.end())
                                  {
                                      const auto Side = static_cast<float>(Px(18.0f));
                                      const FWidgetRect Sign{Rect.X, Rect.Y, Side, Side}; // lejos de los tiradores
                                      Renderer::FUITextStyle Style;
                                      Style.Size = Side * 0.8f;
                                      Style.bBold = true;
                                      List.FillRect(Sign, Game.Text);
                                      List.StrokeRect(Sign, Game.Panel, 1.0f);
                                      List.Text(Sign, "!", Style, Game.Panel, Renderer::EUITextAlign::Center);
                                  }
                              });
                if (Selected != nullptr && !Designer.IsDragging())
                {
                    const FWidgetRect Rect = Designer.ToScreen(Designer.GetDesignRect(*Selected));
                    if (!Rect.IsEmpty())
                    {
                        // El de fuera ocupa toda la pantalla: su marco va por dentro para que se vea entero.
                        DrawFrame(List, Selected->GetParent() == nullptr ? Rect.Inflate(-Thickness) : Rect, Thickness, false);
                        if (Designer.CanResize())
                        {
                            for (const FVector2& Handle : {FVector2(Rect.Right(), Rect.Bottom()), FVector2(Rect.Right(), Rect.Center().Y), FVector2(Rect.Center().X, Rect.Bottom())})
                            {
                                const FWidgetRect Square = FWidgetRect{Handle.X, Handle.Y, 0.0f, 0.0f}.Inflate(Designer.GetHandlePixels() * 0.5f);
                                List.FillRect(Square.Inflate(2.0f), Game.GetFocusOutlineColor());
                                List.FillRect(Square, Game.Focus);
                            }
                        }
                    }
                }
                if (const std::optional<FDesignDrop>& Drop = Designer.GetDrop())
                {
                    DrawFrame(List, Designer.ToScreen(Drop->Marker), 3.0f, Drop->bCanvas);
                    if (const UWidget* const Panel = FindWidgetByName(*Designer.GetRoot(), Drop->Panel))
                    {
                        List.StrokeRect(Designer.ToScreen(Designer.GetDesignRect(*Panel)), Game.Focus, 2.0f); // en qué panel caerá
                    }
                }
                if (const std::optional<FWidgetRect>& Ghost = Designer.GetResizeGhost())
                {
                    DrawFrame(List, Designer.ToScreen(*Ghost), 3.0f, true);
                }
            }

            // --- Ratón y teclado del lienzo -----------------------------------------------------------
            void EndButton()
            {
                if (Held != 0)
                {
                    Held = 0; // antes de soltar la captura: WM_CAPTURECHANGED no debe cancelar nada
                    ReleaseCapture();
                }
            }

            void CancelDrag()
            {
                Designer.CancelGesture();
                EndTreeDrag();
                EndButton();
                Refresh();
            }

            void OnLeftDown(FVector2 Mouse, bool bDouble)
            {
                SetFocus(CanvasWindow);
                if (!IsOpen() || Held != 0)
                {
                    return;
                }
                if (IsTesting())
                {
                    Held = VK_LBUTTON;
                    SetCapture(CanvasWindow);
                    const FVector2 Point = Designer.ToDesign(Mouse);
                    Player([Point](FWidgetNavigator& Nav) { Nav.PointerDown(Point); });
                    return;
                }
                if (bDouble)
                {
                    Act(EDesignAction::EditDetails); // el primer clic ya lo ha elegido
                    return;
                }
                Held = VK_LBUTTON;
                SetCapture(CanvasWindow);
                Designer.MouseDown(Mouse);
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }

            void OnLeftUp(FVector2 Mouse)
            {
                if (Held != VK_LBUTTON)
                {
                    return;
                }
                EndButton();
                if (IsTesting())
                {
                    const FVector2 Point = Designer.ToDesign(Mouse);
                    Player([Point](FWidgetNavigator& Nav) { Nav.PointerUp(Point); });
                    return;
                }
                const bool bDragged = Designer.IsDragging();
                const uint64 Before = Designer.GetState();
                if (!Designer.MouseUp(Mouse))
                {
                    Refresh();
                    return;
                }
                const FString Message = Designer.GetMessage();
                if (Designer.GetState() != Before)
                {
                    SetFocus(CanvasWindow); // al soltar algo de la paleta, se sigue en el lienzo
                }
                Refresh();
                bDragged ? Report(Message, Designer.GetState() != Before ? EAnnounceCue::None : EAnnounceCue::Warning) : ReportSelection();
            }

            void OnMouseMove(FVector2 Mouse)
            {
                if (!IsOpen())
                {
                    return;
                }
                if (Held == VK_RBUTTON || Held == VK_MBUTTON)
                {
                    const FVector2 Delta = Mouse - PanFrom;
                    // Un temblor de la mano al pulsar el derecho no debe impedir que salga el menú.
                    if (bPanned || std::hypot(Delta.X, Delta.Y) >= static_cast<float>(Px(6.0f)))
                    {
                        bPanned = true;
                        Designer.Pan(Delta);
                        PanFrom = Mouse;
                        InvalidateRect(CanvasWindow, nullptr, FALSE);
                    }
                    return;
                }
                if (IsTesting())
                {
                    const FVector2 Point = Designer.ToDesign(Mouse);
                    Held == VK_LBUTTON ? Player([Point](FWidgetNavigator& Nav) { Nav.PointerMove(Point); }) : Navigator->PointerMove(Point);
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    return;
                }
                if (Designer.MouseMove(Mouse))
                {
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    SetCursor(LoadCursorW(nullptr, ChooseCursor(Mouse))); // con la captura no llega WM_SETCURSOR
                }
            }

            [[nodiscard]] LPCWSTR ChooseCursor(FVector2 Mouse)
            {
                if (!IsOpen() || IsTesting())
                {
                    return IDC_ARROW;
                }
                if (Designer.IsDragging() && !Designer.GetResizeGhost())
                {
                    return Designer.GetDrop() ? IDC_SIZEALL : IDC_NO;
                }
                if (Designer.IsDragging())
                {
                    return IDC_SIZENWSE;
                }
                if (bPanned && Held != 0)
                {
                    return IDC_SIZEALL;
                }
                switch (Designer.HitHandle(Mouse))
                {
                case EDesignHandle::Right: return IDC_SIZEWE;
                case EDesignHandle::Bottom: return IDC_SIZENS;
                case EDesignHandle::Corner: return IDC_SIZENWSE;
                case EDesignHandle::None: break;
                }
                return IDC_ARROW;
            }

            void OnWheel(UINT Message, WPARAM WParam, LPARAM LParam)
            {
                if (!IsOpen() || Designer.IsGesturing())
                {
                    return;
                }
                const float Notches = static_cast<float>(GET_WHEEL_DELTA_WPARAM(WParam)) / WHEEL_DELTA;
                POINT Point{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                ScreenToClient(CanvasWindow, &Point);
                const FVector2 Mouse{static_cast<float>(Point.x), static_cast<float>(Point.y)};
                if (IsTesting())
                {
                    const FVector2 Place = Designer.ToDesign(Mouse);
                    Player([Place, Notches](FWidgetNavigator& Nav) { Nav.Wheel(Place, Notches); });
                    return;
                }
                if (Message == WM_MOUSEHWHEEL || (GET_KEYSTATE_WPARAM(WParam) & MK_SHIFT) != 0)
                {
                    const float Step = static_cast<float>(Px(PanStepDip)) * Notches;
                    Designer.Pan({Message == WM_MOUSEHWHEEL ? -Step : Step, 0.0f});
                }
                else
                {
                    Designer.SetZoom(Designer.GetZoom() * std::pow(ZoomFactor, Notches), Mouse);
                }
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }

            bool OnCanvasKey(UINT Key, bool bRepeat)
            {
                if (GetKeyState(VK_MENU) < 0 || GetKeyState(VK_CONTROL) < 0 || Held != 0)
                {
                    return false;
                }
                const bool bShift = GetKeyState(VK_SHIFT) < 0;
                if (IsTesting())
                {
                    return OnPlayerKey(Key, bShift, bRepeat);
                }
                if (bShift)
                {
                    switch (Key)
                    {
                    case VK_LEFT: Act(EDesignAction::FineLeft); return true;
                    case VK_RIGHT: Act(EDesignAction::FineRight); return true;
                    case VK_UP: Act(EDesignAction::FineUp); return true;
                    case VK_DOWN: Act(EDesignAction::FineDown); return true;
                    default: return false;
                    }
                }
                switch (Key)
                {
                case VK_LEFT:
                case VK_UP: Act(EDesignAction::Previous); return true;
                case VK_RIGHT:
                case VK_DOWN: Act(EDesignAction::Next); return true;
                case VK_BACK: Act(EDesignAction::SelectParent); return true;
                case VK_DELETE:
                case VK_F2:
                    if (!bRepeat)
                    {
                        Act(Key == VK_F2 ? EDesignAction::Rename : EDesignAction::Delete);
                    }
                    return true;
                case VK_RETURN:
                    if (!bRepeat)
                    {
                        Act(EDesignAction::EditDetails);
                    }
                    return true;
                default: return false;
                }
            }

            // --- Órdenes ------------------------------------------------------------------------------
            [[nodiscard]] static FVector2 GetScreen(EDesignAction Action)
            {
                return Action == EDesignAction::Screen1920   ? FVector2(1920.0f, 1080.0f)
                       : Action == EDesignAction::Screen1024 ? FVector2(1024.0f, 768.0f)
                                                             : FVector2(1280.0f, 720.0f);
            }

            [[nodiscard]] bool CanAct(EDesignAction Action) const
            {
                if (Held != 0 || bTreeDrag)
                {
                    return false;
                }
                if (Action == EDesignAction::New)
                {
                    return true;
                }
                if (!IsOpen())
                {
                    return false;
                }
                switch (Action)
                {
                case EDesignAction::TestStop: return IsTesting();
                case EDesignAction::Test:
                    if (Context.bPlaying)
                    {
                        return false; // la voz y los subtítulos son de la partida
                    }
                    break;
                case EDesignAction::Save:
                case EDesignAction::ZoomIn:
                case EDesignAction::ZoomOut:
                case EDesignAction::ZoomReset:
                case EDesignAction::Screen1280:
                case EDesignAction::Screen1920:
                case EDesignAction::Screen1024: return true;
                default: break;
                }
                if (IsTesting())
                {
                    return Action >= EDesignAction::PanLeft && Action <= EDesignAction::PanDown && Designer.GetZoom() > 1.0f;
                }
                const UWidget* const Widget = Designer.GetSelected();
                const bool bMovable = Widget != nullptr && Widget->GetParent() != nullptr;
                if (Action >= EDesignAction::Anchor && Action <= EDesignAction::AnchorLast)
                {
                    return Designer.CanMoveFreely();
                }
                switch (Action)
                {
                case EDesignAction::Undo: return Designer.CanUndo();
                case EDesignAction::Redo: return Designer.CanRedo();
                case EDesignAction::Delete:
                case EDesignAction::Duplicate:
                case EDesignAction::SelectParent:
                case EDesignAction::MoveEarlier:
                case EDesignAction::MoveLater:
                case EDesignAction::NudgeLeft:
                case EDesignAction::NudgeRight:
                case EDesignAction::NudgeUp:
                case EDesignAction::NudgeDown: return bMovable;
                case EDesignAction::FineLeft:
                case EDesignAction::FineRight:
                case EDesignAction::FineUp:
                case EDesignAction::FineDown: return Designer.CanMoveFreely();
                case EDesignAction::Widen:
                case EDesignAction::Narrow:
                case EDesignAction::Lengthen:
                case EDesignAction::Shorten: return Designer.CanResize();
                case EDesignAction::MoveInto: return !Designer.GetPanelsForMove().empty();
                case EDesignAction::MoveOut: return bMovable && Widget->GetParent()->GetParent() != nullptr;
                case EDesignAction::BindEvent: return Widget != nullptr && !GetWidgetEvents(*Widget).empty();
                case EDesignAction::GoToEvent: return !GetBoundEvent().IsNone();
                case EDesignAction::PanLeft:
                case EDesignAction::PanRight:
                case EDesignAction::PanUp:
                case EDesignAction::PanDown: return Designer.GetZoom() > 1.0f;
                default: return true;
                }
            }

            // El evento del grafo que lanza lo elegido.
            [[nodiscard]] FName GetBoundEvent() const
            {
                if (const UWidget* const Widget = Designer.GetSelected())
                {
                    for (const FWidgetEventInfo& Event : GetWidgetEvents(*Widget))
                    {
                        if (const FName Bound = Designer.GetBinding(Widget->GetName(), Event.Name); !Bound.IsNone())
                        {
                            return Bound;
                        }
                    }
                }
                return {};
            }

            // Lo dicen igual los botones, los atajos, el menú y la paleta de órdenes.
            [[nodiscard]] FString DescribeCannot(EDesignAction Action) const
            {
                return (!IsOpen() ? FARO_TEXT("Editor", "DisAbreAntes", "Antes abre una interfaz o crea una con Interfaz nueva.")
                        : Action == EDesignAction::TestStop ? FARO_TEXT("Editor", "DisSinPrueba", "No se está probando ninguna interfaz.")
                        : Action >= EDesignAction::PanLeft && Action <= EDesignAction::PanDown
                            ? FARO_TEXT("Editor", "DisYaEntera", "Ya se ve la pantalla entera. Acerca la vista para poder desplazarla.")
                        : IsTesting() ? FARO_TEXT("Editor", "DisEnPrueba", "Se está probando la interfaz. Termina antes la prueba con Esc o Mayús+F5.")
                        : Action == EDesignAction::Undo ? FARO_TEXT("Editor", "NadaQueDeshacer", "No hay nada que deshacer.")
                        : Action == EDesignAction::Redo ? FARO_TEXT("Editor", "NadaQueRehacer", "No hay nada que rehacer.")
                        : Action == EDesignAction::BindEvent
                            ? FARO_TEXT("Editor", "DisSinEventos", "Este tipo de widget no lanza eventos. Elige un botón, una casilla, un deslizador o una lista desplegable.")
                        : Action == EDesignAction::GoToEvent
                            ? FARO_TEXT("Editor", "DisSinEnlace", "El widget elegido no está enlazado con ningún evento. Ctrl+Intro lo enlaza.")
                        : (Action >= EDesignAction::FineLeft && Action <= EDesignAction::FineDown) ||
                                (Action >= EDesignAction::Anchor && Action <= EDesignAction::AnchorLast)
                            ? FARO_TEXT("Editor", "DisSoloCanvas", "Solo se mueve así lo que está directamente en un Canvas.")
                            : FARO_TEXT("Editor", "GrafoNoAhora", "Eso no se puede hacer con lo que hay elegido."))
                    .ToString();
            }

            // Los botones no se desactivan: así dicen por qué no se puede, en vez de callar.
            void ReportCannot(EDesignAction Action) { Report(DescribeCannot(Action), EAnnounceCue::Warning); }

            void Act(EDesignAction Action)
            {
                if (!CanAct(Action))
                {
                    ReportCannot(Action);
                    return;
                }
                constexpr float Big = FWidgetDesigner::NudgeStep;
                constexpr float Fine = FWidgetDesigner::FineStep;
                const auto PanStep = static_cast<float>(Px(PanStepDip));
                if (Action >= EDesignAction::Anchor && Action <= EDesignAction::AnchorLast)
                {
                    Finish(Designer.AnchorTo(static_cast<int32>(Action) - static_cast<int32>(EDesignAction::Anchor)));
                    return;
                }
                switch (Action)
                {
                case EDesignAction::New: NewDocument(FString("/Game")); break;
                case EDesignAction::Save: Save(); break;
                case EDesignAction::Check: Check(); break;
                case EDesignAction::Add: ChooseType(); break;
                case EDesignAction::Delete: Finish(Designer.Delete()); break;
                case EDesignAction::Duplicate: Finish(Designer.Duplicate()); break;
                case EDesignAction::Rename: Rename(); break;
                case EDesignAction::MoveInto: MoveInto(); break;
                case EDesignAction::MoveOut: Finish(Designer.MoveOut()); break;
                case EDesignAction::MoveEarlier: Finish(Designer.Reorder(-1)); break;
                case EDesignAction::MoveLater: Finish(Designer.Reorder(1)); break;
                case EDesignAction::Describe:
                    Report(Designer.GetSelected()->GetParent() == nullptr ? FString::Printf("{} {}", ShownStatus + FString("."), Designer.DescribeDocument())
                                                                         : Designer.Describe(*Designer.GetSelected()));
                    break;
                case EDesignAction::EditDetails:
                    Context.DetailsSource = EDetailsSource::Widget;
                    Context.ShowPanel(EEditorPanelId::Details);
                    break;
                case EDesignAction::BindEvent: BindEvent(); break;
                case EDesignAction::GoToEvent: Context.ShowGraphEvent(FGuid(Designer.GetGraph()), GetBoundEvent()); break;
                case EDesignAction::ChooseGraph: ChooseGraph(); break;
                case EDesignAction::Next:
                case EDesignAction::Previous:
                case EDesignAction::SelectParent:
                {
                    const bool bMoved = Action == EDesignAction::SelectParent ? Designer.SelectParent() : Designer.Step(Action == EDesignAction::Next ? 1 : -1);
                    Designer.RevealSelection();
                    Refresh();
                    bMoved ? ReportSelection() : Report(FARO_TEXT("Editor", "DisSinMas", "No hay más widgets en esa dirección.").ToString());
                    break;
                }
                case EDesignAction::SwitchView: SetFocus(GetFocus() == Tree ? CanvasWindow : Tree); break; // el lector dice dónde se ha llegado
                case EDesignAction::Undo:
                case EDesignAction::Redo:
                {
                    const bool bUndo = Action == EDesignAction::Undo;
                    const FString Label = bUndo ? Designer.GetUndoLabel() : Designer.GetRedoLabel();
                    if (!(bUndo ? Designer.Undo() : Designer.Redo()))
                    {
                        Finish(false);
                        break;
                    }
                    Designer.RevealSelection();
                    Refresh();
                    Report(FormatText(bUndo ? FARO_TEXT("Editor", "GrafoDeshecho", "Deshecho: {}.") : FARO_TEXT("Editor", "GrafoRehecho", "Rehecho: {}."), Label));
                    break;
                }
                case EDesignAction::NudgeLeft: Nudge({-Big, 0.0f}); break;
                case EDesignAction::NudgeRight: Nudge({Big, 0.0f}); break;
                case EDesignAction::NudgeUp: Nudge({0.0f, -Big}); break;
                case EDesignAction::NudgeDown: Nudge({0.0f, Big}); break;
                case EDesignAction::FineLeft: Nudge({-Fine, 0.0f}); break;
                case EDesignAction::FineRight: Nudge({Fine, 0.0f}); break;
                case EDesignAction::FineUp: Nudge({0.0f, -Fine}); break;
                case EDesignAction::FineDown: Nudge({0.0f, Fine}); break;
                case EDesignAction::Narrow: Finish(Designer.Resize({-Big, 0.0f}, Context.bInputRepeat)); break;
                case EDesignAction::Widen: Finish(Designer.Resize({Big, 0.0f}, Context.bInputRepeat)); break;
                case EDesignAction::Shorten: Finish(Designer.Resize({0.0f, -Big}, Context.bInputRepeat)); break;
                case EDesignAction::Lengthen: Finish(Designer.Resize({0.0f, Big}, Context.bInputRepeat)); break;
                case EDesignAction::ZoomIn:
                case EDesignAction::ZoomOut:
                case EDesignAction::ZoomReset:
                {
                    const float Zoom = Action == EDesignAction::ZoomReset ? 1.0f : Designer.GetZoom() * (Action == EDesignAction::ZoomIn ? ZoomFactor : 1.0f / ZoomFactor);
                    Designer.SetZoom(Zoom, Designer.GetViewSize() * 0.5f);
                    if (Action != EDesignAction::ZoomReset && !IsTesting())
                    {
                        Designer.RevealSelection();
                    }
                    Refresh();
                    Report(FormatText(FARO_TEXT("Editor", "GrafoZoom", "Zoom: {} %."), static_cast<int32>(std::lround(Designer.GetZoom() * 100.0f))));
                    break;
                }
                case EDesignAction::PanLeft: PanView({PanStep, 0.0f}); break;
                case EDesignAction::PanRight: PanView({-PanStep, 0.0f}); break;
                case EDesignAction::PanUp: PanView({0.0f, PanStep}); break;
                case EDesignAction::PanDown: PanView({0.0f, -PanStep}); break;
                case EDesignAction::Screen1280:
                case EDesignAction::Screen1920:
                case EDesignAction::Screen1024:
                {
                    const FVector2 Size = GetScreen(Action);
                    Designer.SetScreenSize(Size);
                    LayoutTest();
                    Refresh();
                    Report(FormatText(FARO_TEXT("Editor", "DisPantalla", "Pantalla de {} por {}."), static_cast<int32>(Size.X), static_cast<int32>(Size.Y)));
                    break;
                }
                case EDesignAction::Test: StartTest(); break;
                case EDesignAction::TestStop:
                    StopTest();
                    Refresh();
                    Relayout();
                    Report(FARO_TEXT("Editor", "GrafoPruebaFin", "Prueba terminada.").ToString());
                    break;
                default: break;
                }
            }

            void Nudge(FVector2 Delta)
            {
                const bool bMoved = Designer.Nudge(Delta, Context.bInputRepeat);
                const FString Message = Designer.GetMessage();
                Designer.RevealSelection();
                Refresh();
                Report(Message, bMoved ? EAnnounceCue::None : EAnnounceCue::Warning);
            }
            void PanView(FVector2 Delta)
            {
                Designer.Pan(Delta);
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }

            void Check()
            {
                FindProblems();
                Note = FString();
                Refresh();
                Problems.empty() ? Report(FARO_TEXT("Editor", "DisCorrecta", "La interfaz está bien: todo tiene nombre y sus eventos están bien enlazados.").ToString(), EAnnounceCue::Success)
                                 : Report(FormatText(FARO_TEXT("Editor", "DisConProblemas", "Problemas: {}. {} Están en la lista Problemas de la interfaz."), Problems.size(),
                                                     Problems.front().Text),
                                          EAnnounceCue::Warning);
            }

            // --- Diálogos -----------------------------------------------------------------------------
            // A donde se estaba o, si ya no se ve, al árbol o al lienzo: el foco nunca se queda en una ventana oculta.
            void ReturnFocus(HWND Previous) const
            {
                if (Previous != nullptr && IsWindow(Previous) && IsWindowVisible(Previous))
                {
                    SetFocus(Previous);
                }
                else if (IsWindowVisible(GetView()))
                {
                    SetFocus(GetView());
                }
            }

            bool RunDialog(const FNameDialogDesc& Desc) const
            {
                const HWND Previous = GetFocus();
                const bool bAccepted = RunNameDialog(GetOwner(), Desc, Context.Font);
                ReturnFocus(Previous);
                return bAccepted;
            }

            [[nodiscard]] static FString NoneText() { return FARO_TEXT("Editor", "DisNinguno", "(ninguno)").ToString(); }

            void ChooseType()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "DisAnadirTitulo", "Añadir un widget").ToString();
                Desc.Label = FARO_TEXT("Editor", "DisAnadirCampo", "Tipo de widget").ToString();
                Desc.Accept = FARO_TEXT("Editor", "GrafoAnadir", "Añadir").ToString();
                Desc.Help = FARO_TEXT("Editor", "DisAnadirAyuda",
                                      "Se añade dentro del panel elegido o, si lo elegido no es un panel, detrás de él. Los paneles, como la caja vertical, sirven para agrupar otros.")
                                .ToString();
                for (const UClass* const Class : PaletteClasses)
                {
                    Desc.Items.push_back(MakeTypeName(*Class));
                }
                if (const UClass* const Current = GetPaletteClass())
                {
                    Desc.Value = MakeTypeName(*Current);
                }
                const UClass* Chosen = nullptr;
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    for (size_t Index = 0; Index < Desc.Items.size(); ++Index)
                    {
                        if (Desc.Items[Index].ToLower() == Value.TrimStartAndEnd().ToLower())
                        {
                            Chosen = PaletteClasses[Index];
                            SendMessageW(Palette, LB_SETCURSEL, Index, 0); // el siguiente suele ser del mismo tipo
                            return {};
                        }
                    }
                    return FARO_TEXT("Editor", "DisTipoNoExiste", "No hay ningún tipo de widget con ese nombre: elige uno de la lista.").ToString();
                };
                if (RunDialog(Desc) && Chosen != nullptr)
                {
                    const bool bAdded = Designer.Add(*Chosen);
                    const FString Message = Designer.GetMessage();
                    Designer.RevealSelection();
                    Refresh();
                    ReportLater(Message, bAdded ? EAnnounceCue::Success : EAnnounceCue::Warning);
                }
            }

            void Rename()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "DisRenombrarTitulo", "Cambiar el nombre del widget").ToString();
                Desc.Label = FormatText(FARO_TEXT("Editor", "DisRenombrarCampo", "Nombre nuevo de {}"), Designer.GetSelectedName());
                Desc.Accept = FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar").ToString();
                Desc.Help = FARO_TEXT("Editor", "DisRenombrarAyuda", "Es el nombre en el árbol y en los eventos. El texto que ve el jugador se cambia en Detalles.").ToString();
                Desc.Value = Designer.GetSelectedName().ToString();
                Desc.Apply = [&](const FString& Value) -> FString { return Designer.Rename(Value) ? FString() : Designer.GetMessage(); };
                if (RunDialog(Desc))
                {
                    const FString Message = Designer.GetMessage();
                    Refresh();
                    ReportLater(Message, EAnnounceCue::Success);
                }
            }

            void MoveInto()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "DisMeterTitulo", "Meter en otro panel").ToString();
                Desc.Label = FormatText(FARO_TEXT("Editor", "DisMeterCampo", "Panel que contendrá {}"), Designer.GetSelectedName());
                Desc.Accept = FARO_TEXT("Editor", "DisMeterAceptar", "Mover").ToString();
                Desc.Help = FARO_TEXT("Editor", "DisMeterAyuda", "Se pone el último dentro de ese panel. Después, Ctrl+Re Pág y Ctrl+Av Pág cambian su orden.").ToString();
                const TArray<FName> Panels = Designer.GetPanelsForMove();
                for (const FName Panel : Panels)
                {
                    Desc.Items.push_back(Panel.ToString());
                }
                Desc.Value = Desc.Items.front();
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    const FName Wanted(Value.TrimStartAndEnd());
                    if (std::ranges::find(Panels, Wanted) == Panels.end())
                    {
                        return FARO_TEXT("Editor", "DisPanelNoExiste", "No hay ningún panel con ese nombre: elige uno de la lista.").ToString();
                    }
                    return Designer.MoveNextTo(Wanted) ? FString() : Designer.GetMessage();
                };
                if (RunDialog(Desc))
                {
                    const FString Message = Designer.GetMessage();
                    Designer.RevealSelection();
                    Refresh();
                    ReportLater(Message, EAnnounceCue::Success);
                }
            }

            // --- Eventos ------------------------------------------------------------------------------
            [[nodiscard]] FString GetFolder() const
            {
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                return Info != nullptr ? GetParentFolder(Info->Path.View()) : NewFolder;
            }

            // Falso si se cancela o si se queda sin grafo.
            bool ChooseGraph()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "DisGrafoTitulo", "Grafo de la interfaz").ToString();
                Desc.Label = FormatText(FARO_TEXT("Editor", "DisGrafoCampo", "Grafo que atiende los eventos, o nombre de uno nuevo en {}"), GetFolder());
                Desc.Accept = FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar").ToString();
                Desc.Help = FARO_TEXT("Editor", "DisGrafoAyuda",
                                      "Elige de la lista un grafo que ya exista, o escribe un nombre que no exista para crear uno. Los eventos de los widgets lanzan eventos de ese grafo.")
                                .ToString();
                Desc.Items.push_back(NoneText());
                for (const FAssetInfo* const Info : Context.Assets->GetAssets(EAssetType::Graph))
                {
                    Desc.Items.push_back(FString(Info->Path));
                }
                const FAssetInfo* const Current = GetGraphInfo();
                const FString Base = FString::Printf("{} - {}", AssetId.IsValid() ? GetAssetName() : FARO_TEXT("Editor", "DisNombreBase", "Interfaz").ToString(),
                                                     FARO_TEXT("Editor", "GrafoNombreBase", "Grafo").ToString());
                Desc.Value = Current != nullptr ? FString(Current->Path) : Base;
                for (int32 Number = 2; Current == nullptr && Context.Assets->FindByPath(FString::Printf("{}/{}", GetFolder(), Desc.Value).View()) != nullptr; ++Number)
                {
                    Desc.Value = FString::Printf("{} {}", Base, Number);
                }
                FString Message;
                Desc.Apply = [&](const FString& Written) -> FString
                {
                    const FString Value = Written.TrimStartAndEnd();
                    if (Value.IsEmpty() || Value == NoneText())
                    {
                        Designer.SetGraph({});
                        Message = FARO_TEXT("Editor", "DisGrafoQuitado", "La interfaz ya no tiene grafo.").ToString();
                        return {};
                    }
                    const bool bPath = Value.View().starts_with('/');
                    const FString Path = bPath ? Value : FString::Printf("{}/{}", GetFolder(), Value);
                    if (const FAssetInfo* const Info = Context.Assets->FindByPath(Path.View()))
                    {
                        if (Info->Header.Type != EAssetType::Graph)
                        {
                            return FormatText(FARO_TEXT("Editor", "GrafoNombreUsado", "Ya hay un recurso llamado {} en esa carpeta."), Info->GetName());
                        }
                        Designer.SetGraph(Info->Header.Id);
                        Message = FormatText(FARO_TEXT("Editor", "DisGrafoElegido", "Los eventos los atiende el grafo {}."), Info->GetName());
                        return {};
                    }
                    FString Error;
                    if (!ValidateAssetName(GetPathName(Path.View()).View(), Error))
                    {
                        return Error;
                    }
                    FGraphDocument Document;
                    Document.Graph = FGraph("AActor"); // lo ejecuta un actor cualquiera: la interfaz no tiene el suyo
                    FAsset Asset;
                    Asset.Header.Id = FGuid::NewGuid();
                    Asset.Header.Type = EAssetType::Graph;
                    Asset.Payload = WriteGraphPayload(Document);
                    if (!Context.Assets->Save(Path, Asset, Error))
                    {
                        return Error;
                    }
                    Designer.SetGraph(Asset.Header.Id);
                    Message = FormatText(FARO_TEXT("Editor", "DisGrafoCreado", "Creado el grafo {}."), GetPathName(Path.View()));
                    return {};
                };
                if (!RunDialog(Desc))
                {
                    return false;
                }
                Context.OnAssetsChanged.Broadcast();
                Refresh();
                ReportLater(Message, EAnnounceCue::Success);
                return Designer.GetGraph().IsValid();
            }

            void BindEvent()
            {
                if (GetGraphInfo() == nullptr && !ChooseGraph())
                {
                    return;
                }
                FGraph Graph;
                FString Error;
                if (!Context.ReadGraph(Designer.GetGraph(), Graph, Error))
                {
                    ReportLater(FormatText(FARO_TEXT("Editor", "DisGrafoIlegible", "No se puede leer el grafo de la interfaz: {}"), Error), EAnnounceCue::Error);
                    return;
                }
                const FName Widget = Designer.GetSelectedName();
                const FWidgetEventInfo Event = GetWidgetEvents(*Designer.GetSelected()).front(); // hoy ningún tipo lanza más de uno
                const FName Current = Designer.GetBinding(Widget, Event.Name);
                const FName Suggested = SuggestGraphEventName(Graph, Widget, Event);
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "DisEventoTitulo", "Enlazar un evento").ToString();
                Desc.Label = FormatText(FARO_TEXT("Editor", "DisEventoCampo", "{}, {}: evento del grafo que se lanza"), Widget, Event.Label);
                Desc.Accept = FARO_TEXT("Editor", "DisEventoAceptar", "Enlazar").ToString();
                Desc.Help = FARO_TEXT("Editor", "DisEventoAyuda",
                                      "Elige un evento personalizado del grafo, o escribe un nombre nuevo para crearlo. El propuesto vale. Solo salen los que pueden recibir los datos de este widget.")
                                .ToString();
                Desc.Items.push_back(NoneText());
                Desc.Items.push_back(Suggested.ToString());
                for (const FName Name : GetCompatibleGraphEvents(Graph, Event))
                {
                    Desc.Items.push_back(Name.ToString());
                }
                Desc.Value = Current.IsNone() ? Suggested.ToString() : Current.ToString();
                FString Message;
                Desc.Apply = [&](const FString& Written) -> FString
                {
                    const FString Value = Written.TrimStartAndEnd();
                    if (Value.IsEmpty() || Value == NoneText())
                    {
                        Designer.Bind(Event.Name, {});
                        Message = FormatText(FARO_TEXT("Editor", "DisEventoQuitado", "{} ya no lanza ningún evento."), Widget);
                        return {};
                    }
                    const FName Target(Value);
                    bool bUnsaved = false;
                    FString Problem;
                    const bool bExists = Graph.FindEvent(Target) != nullptr;
                    if (bExists ? !CanHandleWidgetEvent(Graph, Target, Event, &Problem)
                                : !Context.AddGraphEvent(Designer.GetGraph(), Target, Event.Parameters, bUnsaved, Problem))
                    {
                        return Problem;
                    }
                    Designer.Bind(Event.Name, Target);
                    Message = FormatText(bExists ? FARO_TEXT("Editor", "DisEventoHecho", "{}, {}: lanza el evento {}. Ctrl+G va a su nodo.")
                                                 : FARO_TEXT("Editor", "DisEventoCreado", "{}, {}: lanza el evento nuevo {}. Ctrl+G va a su nodo para decir qué hace."),
                                         Widget, Event.Label, Target);
                    if (bUnsaved)
                    {
                        Message += FString(" ") + FARO_TEXT("Editor", "DisGrafoSinGuardar", "El grafo está abierto en su panel y le falta guardarse.").ToString();
                    }
                    return {};
                };
                if (RunDialog(Desc))
                {
                    Refresh();
                    ReportLater(Message, EAnnounceCue::Success);
                }
            }

            // --- Probar -------------------------------------------------------------------------------
            [[nodiscard]] FWidgetContext MakeTestContext()
            {
                TestTheme = Designer.GetTheme();
                // La vista suele estar reducida: el marco de foco no baja por eso de su grosor mínimo en la pantalla.
                TestTheme.FocusThickness = std::max(TestTheme.FocusThickness, static_cast<float>(Theme::GetFocusThickness(CanvasWindow)) / Designer.GetScale());
                return {TestTheme, Renderer, Designer.GetScreenSize(), 1.0f, 1.0f};
            }
            void LayoutTest()
            {
                if (IsTesting())
                {
                    Navigator->Layout(MakeTestContext());
                }
            }

            void StartTest()
            {
                FString Error;
                const FWidgetAssetData Data = Designer.GetData();
                UWidget* const Copy = ReadWidgetTree(Data.Tree, Error); // lo que se toca al probar no cambia el diseño
                if (Copy == nullptr)
                {
                    Report(Error, EAnnounceCue::Error);
                    return;
                }
                TestRoot = Copy;
                TestRoot->AddToRoot();
                LoadWidgetTextures(*TestRoot, [this](const FString& Path) { return LoadTextureAsset(*Context.Assets, Path); });

                FString GraphNote;
                if (!Data.Bindings.empty() || GetGraphInfo() != nullptr)
                {
                    // Solo hay un depurador: la prueba del panel Grafo, si la hay, termina.
                    if (Context.CanGraphAction && Context.CanGraphAction(EGraphAction::TestStop))
                    {
                        Context.GraphAction(EGraphAction::TestStop);
                    }
                    FGraph Graph;
                    LastTestError = FString();
                    if (!Data.Graph.IsValid())
                    {
                        GraphNote = FARO_TEXT("Editor", "DisPruebaSinGrafo", "No tiene grafo: sus eventos no harán nada.").ToString();
                    }
                    else if (!Context.ReadGraph(Data.Graph, Graph, Error) || !Session.Start(Graph, Error))
                    {
                        GraphNote = FormatText(FARO_TEXT("Editor", "DisPruebaGrafoMal", "Su grafo no se puede ejecutar, así que los eventos no harán nada: {}"), Error);
                    }
                    else
                    {
                        // Lo que el grafo dice al jugador se oye aquí con el lector de quien diseña.
                        SetGameAnnounceHandler(
                            [this](const FString& Text, const FGameAnnounceOptions& Options)
                            {
                                Context.Announce({.Text = Text,
                                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                                  .Priority = Options.bInterrupt ? AccessibilityKit::EAnnouncePriority::MostRecent : AccessibilityKit::EAnnouncePriority::Polite,
                                                  .ActivityId = "Faro.Jugador"});
                                Context.SetStatus(Text, false);
                            });
                        ConnectWidgetEvents(*TestRoot, Data.Bindings, [this](FName Event, std::span<const FGraphValue> Arguments) { Session.RunEvent(Event, Arguments); });
                    }
                }
                Navigator = std::make_unique<FWidgetNavigator>();
                Navigator->SetRoot(TestRoot);
                Navigator->OnFocusedValueChanged.Add([this](const FString& Text) { TestText = Text; });
                Navigator->OnCancel.Add([this] { bStopTest = true; });
                bStopTest = false;
                TestText = FString();
                TestSource = std::make_unique<FWidgetElementSource>(*Navigator);
                TestElements = std::make_unique<AccessibilityKit::FAccessibleElements>(CanvasWindow, *TestSource);
                TestElements->SetName(FARO_TEXT("Editor", "DisLienzoPrueba", "Prueba de la interfaz").ToString());
                LayoutTest();
                SetFocus(CanvasWindow);
                Relayout(); // cambia el botón Probar por el de detener
                Refresh();
                ReportTest(FString::Printf("{} {}",
                                           FARO_TEXT("Editor", "DisPruebaEmpieza", "Probando la interfaz. Úsala con el tabulador, las flechas, Intro o el ratón. Esc termina.").ToString(),
                                           GraphNote.IsEmpty() && Navigator->GetFocus() != nullptr && !IsReaderOnCanvas() ? Navigator->GetFocus()->GetAccessibleInfo().ToSentence() : GraphNote));
            }

            void StopTest()
            {
                if (!IsTesting())
                {
                    return;
                }
                TestElements.reset(); // antes que lo que enseñan
                TestSource.reset();
                Navigator.reset();
                Items.clear(); // el lienzo vuelve a ser el del diseño, y el lector tiene que enterarse
                KnownFocus = 0;
                Session.Stop();
                SetGameAnnounceHandler({});
                ForEachWidget(*TestRoot, [](UWidget& Widget) { Widget.MarkPendingKill(); });
                TestRoot->RemoveFromRoot();
                TestRoot = nullptr;
            }

            // Una acción del jugador, y contar lo que ha pasado.
            template <typename TAction>
            void Player(const TAction& Action)
            {
                const UWidget* const Before = Navigator->GetFocus();
                TestText = FString();
                Action(*Navigator);
                if (bStopTest)
                {
                    Act(EDesignAction::TestStop);
                    return;
                }
                LayoutTest();
                Refresh();
                const UWidget* const Now = Navigator->GetFocus();
                FString Text = TestText;
                if (Now != Before && Now != nullptr)
                {
                    Text = Now->GetAccessibleInfo().ToSentence();
                }
                if (IsReaderOnCanvas() && !Text.IsEmpty())
                {
                    Context.SetStatus(Text, false); // el lector ya lo dice, por el foco o por el valor
                    Text = FString();
                }
                ReportTest(Text);
            }
            void PlayerAction(EWidgetAction Action)
            {
                Player([Action](FWidgetNavigator& Nav) { Nav.DoAction(Action); });
            }

            bool OnPlayerKey(UINT Key, bool bShift, bool bRepeat)
            {
                EWidgetAction Action = EWidgetAction::None;
                switch (Key)
                {
                case VK_TAB: Action = bShift ? EWidgetAction::Previous : EWidgetAction::Next; break;
                case VK_UP: Action = EWidgetAction::Up; break;
                case VK_DOWN: Action = EWidgetAction::Down; break;
                case VK_LEFT: Action = EWidgetAction::Left; break;
                case VK_RIGHT: Action = EWidgetAction::Right; break;
                case VK_HOME: Action = EWidgetAction::Home; break;
                case VK_END: Action = EWidgetAction::End; break;
                case VK_PRIOR: Action = EWidgetAction::PageUp; break;
                case VK_NEXT: Action = EWidgetAction::PageDown; break;
                case VK_RETURN:
                case VK_SPACE: Action = EWidgetAction::Accept; break;
                default: return false;
                }
                if (Action != EWidgetAction::Accept || !bRepeat) // mantener Intro no pulsa mil veces
                {
                    PlayerAction(Action);
                }
                return true;
            }

            // Text, y detrás lo que haya hecho el grafo.
            void ReportTest(const FString& Text)
            {
                FString Full = Text;
                const auto Append = [&Full](const FString& Part) { Full = Full.IsEmpty() ? Part : FString::Printf("{} {}", Full, Part); };
                EAnnounceCue Cue = EAnnounceCue::None;
                if (Session.IsRunning())
                {
                    if (Session.IsPaused())
                    {
                        Session.Continue(); // los puntos de ruptura son cosa del panel Grafo
                    }
                    const FGraphSession::FReport Result = Session.TakeReport();
                    if (Result.bFinished && !Result.Event.IsNone())
                    {
                        Append(FormatText(FARO_TEXT("Editor", "DisPruebaEvento", "Evento {} ejecutado."), Result.Event));
                    }
                    for (const FGraphWatchRow& Change : Result.Changes)
                    {
                        Append(FString::Printf("{}: {}.", Change.Name, Change.Value));
                    }
                    for (const FGraphRuntimeError& Problem : Result.Errors)
                    {
                        // Un fallo que se repite se dice una vez; todos quedan en el Output Log.
                        if (Result.bFinished || Problem.Text != LastTestError)
                        {
                            Append(FormatText(FARO_TEXT("Editor", "DisPruebaError", "Error en el grafo: {}"), Problem.Text));
                            Cue = EAnnounceCue::Error;
                        }
                        LastTestError = Problem.Text;
                    }
                }
                if (!Full.IsEmpty())
                {
                    Report(Full, Cue);
                }
            }

            // --- Abrir y guardar ------------------------------------------------------------------------
            void ShowDocument(const FString& Message)
            {
                Problems.clear();
                UpdateProblems();
                bTreeFilled = false;
                Note = FString();
                Refresh();
                Context.ShowPanel(GetId());
                ReportLater(Message, EAnnounceCue::Success);
            }

            void NewDocument(const FString& Folder)
            {
                if (!ConfirmDiscard())
                {
                    return;
                }
                StopTest();
                AssetId = {};
                NewFolder = Folder;
                Designer.New();
                ShowDocument(FARO_TEXT("Editor", "DisCreada", "Interfaz nueva, vacía. Ctrl+E añade el primer widget, o arrástralo desde la paleta.").ToString());
            }

            void OpenAsset(const FGuid& ItemId)
            {
                if (IsOpen() && AssetId == ItemId)
                {
                    Context.ShowPanel(GetId());
                    ReportLater(FString::Printf("{}. {}", ShownStatus, Designer.DescribeDocument()));
                    return;
                }
                if (!ConfirmDiscard())
                {
                    return;
                }
                FAsset Asset;
                FWidgetAssetData Data;
                FString Error;
                if (!Context.Assets->Load(ItemId, Asset, Error) || !ReadWidgetPayload(Asset.Payload, Data, Error) || (StopTest(), !Designer.Open(Data, Error)))
                {
                    const FAssetInfo* const Info = Context.Assets->Find(ItemId);
                    Refresh();
                    Relayout(); // la prueba puede haber terminado
                    ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoAbierto", "No se puede abrir {}: {}"), Info != nullptr ? Info->GetName() : FString(), Error), EAnnounceCue::Error);
                    return;
                }
                AssetId = ItemId;
                NewFolder = FString("/Game");
                ShowDocument(FString::Printf("{}. {}", GetAssetName(), Designer.DescribeDocument()));
            }

            bool Write(const FString& Path, const FGuid& ItemId, FString& OutError) const
            {
                FAsset Asset;
                Asset.Header.Id = ItemId;
                Asset.Header.Type = EAssetType::Widget;
                Asset.Payload = WriteWidgetPayload(Designer.GetData());
                // Las dependencias avisan antes de borrar algo que la interfaz usa.
                const auto Depend = [&Asset](const FAssetInfo* Info)
                {
                    if (Info != nullptr && std::ranges::find(Asset.Header.Dependencies, Info->Header.Id, &FAssetDependency::Id) == Asset.Header.Dependencies.end())
                    {
                        Asset.Header.Dependencies.push_back({Info->Header.Id, Info->Path});
                    }
                };
                Depend(GetGraphInfo());
                for (const FString& Texture : Designer.GetTexturePaths())
                {
                    Depend(Context.Assets->FindByReference(Texture.View()));
                }
                return Context.Assets->Save(Path, Asset, OutError);
            }

            // Falso si no se ha guardado, también si se ha cancelado al pedir el nombre.
            bool Save()
            {
                if (Context.CommitPendingEdits && Context.DetailsSource == EDetailsSource::Widget)
                {
                    Context.CommitPendingEdits(); // lo escrito en Detalles sin pulsar Intro también se guarda
                }
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                FString Error;
                if (Info != nullptr)
                {
                    if (!Write(FString(Info->Path), AssetId, Error))
                    {
                        ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoGuardado", "No se ha podido guardar {}: {}"), GetAssetName(), Error), EAnnounceCue::Error);
                        return false;
                    }
                }
                else if (!SaveWithName())
                {
                    return false;
                }
                Designer.MarkSaved();
                Context.OnAssetsChanged.Broadcast(); // el Content Browser lo enseña, y aquí se actualiza el estado
                ReportLater(FormatText(FARO_TEXT("Editor", "GrafoGuardado", "Guardado {}."), GetAssetName()), EAnnounceCue::Success);
                return true;
            }

            bool SaveWithName()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "DisGuardarTitulo", "Guardar la interfaz").ToString();
                Desc.Label = FormatText(FARO_TEXT("Editor", "DisGuardarNombre", "Nombre de la interfaz, en la carpeta {}"), NewFolder);
                Desc.Accept = FARO_TEXT("Editor", "GrafoBtnGuardar", "Guardar").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoGuardarAyuda", "El nombre propuesto vale. Se puede cambiar después en el Content Browser.").ToString();
                const FString Base = FARO_TEXT("Editor", "DisNombreBase", "Interfaz").ToString();
                Desc.Value = Base;
                for (int32 Number = 2; Context.Assets->FindByPath(FString::Printf("{}/{}", NewFolder, Desc.Value).View()) != nullptr; ++Number)
                {
                    Desc.Value = FString::Printf("{} {}", Base, Number);
                }
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    const FString Name = Value.TrimStartAndEnd();
                    FString Error;
                    if (!ValidateAssetName(Name.View(), Error))
                    {
                        return Error;
                    }
                    const FString Path = FString::Printf("{}/{}", NewFolder, Name);
                    if (Context.Assets->FindByPath(Path.View()) != nullptr)
                    {
                        return FormatText(FARO_TEXT("Editor", "GrafoNombreUsado", "Ya hay un recurso llamado {} en esa carpeta."), Name);
                    }
                    const FGuid ItemId = FGuid::NewGuid();
                    if (!Write(Path, ItemId, Error))
                    {
                        return Error;
                    }
                    AssetId = ItemId;
                    return {};
                };
                return RunDialog(Desc);
            }

            // Verdadero si se puede cambiar de interfaz o cerrar el editor sin perder nada que se quiera.
            bool ConfirmDiscard()
            {
                if (Context.CommitPendingEdits && Context.DetailsSource == EDetailsSource::Widget)
                {
                    Context.CommitPendingEdits(); // lo escrito en Detalles también cuenta
                }
                const bool bLost = !IsOpen() && Designer.IsSuspended(); // no se ha podido rehacer: tampoco guardar
                if (!Designer.IsModified() || (!IsOpen() && !bLost))
                {
                    return true;
                }
                const HWND Previous = GetFocus();
                const FString Question = bLost ? FString::Printf("{} {}", GetEmptyText(),
                                                                 FARO_TEXT("Editor", "DisPerder", "Aceptar sigue adelante y pierde sus cambios sin guardar; Cancelar los conserva.").ToString())
                                               : FormatText(FARO_TEXT("Editor", "GrafoPreguntaGuardar", "{} tiene cambios sin guardar. ¿Quieres guardarlos?"), GetAssetName());
                const std::wstring Title = FARO_TEXT("Editor", "DisGuardarTitulo", "Guardar la interfaz").ToString().ToWide();
                const int Answer = MessageBoxW(GetOwner(), Question.ToWide().c_str(), Title.c_str(),
                                               bLost ? MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2 : MB_YESNOCANCEL | MB_ICONWARNING);
                ReturnFocus(Previous);
                return Answer == IDNO || Answer == IDOK || (Answer == IDYES && Save());
            }

            HWND Status = nullptr;
            TArray<std::pair<HWND, EDesignAction>> Buttons;
            HWND PaletteLabel = nullptr;
            HWND Palette = nullptr;
            HWND AddWidgetButton = nullptr;
            HWND TreeLabel = nullptr;
            HWND Tree = nullptr;
            HWND CanvasWindow = nullptr;
            HWND ProblemsLabel = nullptr;
            HWND ProblemList = nullptr;

            Renderer::FUIRenderer Renderer; // antes que el diseñador, que lo usa para medir
            FWidgetDesigner Designer;
            FGuid AssetId;     // sin valor: aún no se ha guardado nunca
            FString NewFolder; // dónde guardar una nueva
            bool bResumeFailed = false;
            FString ShownStatus;
            FString Note;

            TArray<const UClass*> PaletteClasses;
            std::optional<POINT> PalettePress;

            TArray<FDesignRow> TreeRows;
            TArray<HTREEITEM> TreeItems; // uno por fila
            uint64 TreeState = 0;
            bool bTreeFilled = false;
            bool bSyncingTree = false;
            bool bTreeDrag = false;
            bool bTreeView = true; // de los dos, el último usado: ahí vuelve el foco

            std::unique_ptr<AccessibilityKit::FAccessibleScene> Scene;
            TArray<FItem> Items;
            std::map<FName, uint64> KnownIds; // un nombre conserva su identificador
            uint64 LastId = 0;
            uint64 KnownFocus = 0;
            FString KnownName;
            bool bFocusSpoken = false; // el último Refresh ha llevado el foco del lector a otro elemento
            FString ShownEmpty;

            TArray<FWidgetBindingProblem> Problems;
            uint64 CheckedState = 0;
            TArray<FName> Faulty; // para el signo del lienzo
            uint64 FaultyState = 0;

            std::unique_ptr<FWidgetNavigator> Navigator; // mientras se prueba
            UWidget* TestRoot = nullptr;                 // en la raíz del recolector
            FGraphSession Session;
            FString LastTestError;
            FWidgetTheme TestTheme;
            FString TestText;
            bool bStopTest = false;
            double TestWait = 0.0;
            std::unique_ptr<FWidgetElementSource> TestSource; // los widgets de la prueba, en UIA
            std::unique_ptr<AccessibilityKit::FAccessibleElements> TestElements;

            int Held = 0; // botón del ratón pulsado (VK_*)
            FVector2 PanFrom;
            bool bPanned = false;

            FDelegateHandle AssetsHandle;
            FDelegateHandle UnloadHandle;
            FDelegateHandle ReloadHandle;
        };

        LRESULT CALLBACK CanvasWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(LParam)->lpCreateParams));
            }
            auto* const Panel = reinterpret_cast<FWidgetPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            LRESULT Result = 0;
            if (Panel != nullptr && Panel->HandleCanvasMessage(Message, WParam, LParam, Result))
            {
                return Result;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }

    std::unique_ptr<FEditorPanel> CreateWidgetPanel(FEditorContext& Context) { return std::make_unique<FWidgetPanel>(EEditorPanelId::Widget, Context); }
}
