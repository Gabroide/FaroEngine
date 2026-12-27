// EffectsPanel.cpp — panel Efectos (etapa 13C): editar y ver efectos de partículas.
//
// Tres vistas de lo mismo: el árbol de emisores y módulos, la previsualización 3D y un texto que cuenta el efecto. Las
// propiedades se cambian en el panel Detalles, que enseña el emisor o el módulo elegido en el árbol. El documento y el
// historial están en FEffectModel, que no sabe de ventanas.
//
// PREVISUALIZACIÓN: se para, se avanza paso a paso, se ralentiza y se gira con el teclado o con el ratón. Con «reducir
// animaciones» empieza parada en un instante representativo, y se ve la versión tranquila, la misma que verá quien
// juegue con esa preferencia. Ctrl+Mayús+I dice cuántas partículas hay y cuánto ocupan.
#include <windows.h>
#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "Assets/AssetRegistry.h"
#include "Dialogs/NameDialog.h"
#include "Effects/EffectModel.h"
#include "Panels/EditorPanel.h"
#include "Paths.h"
#include "Preferences/EditorTheme.h"
#include "SceneViewport.h"
#include "Viewport/ViewportStyle.h"

namespace Faro::Editor
{
    using AccessibilityKit::EAnnounceCue;

    namespace
    {
        constexpr wchar_t PreviewClassName[] = L"FaroEditorEffectPreview";
        constexpr int IdPreview = 800;
        constexpr int IdTree = 801;
        constexpr int IdText = 802;
        constexpr int FirstButtonId = 810;
        constexpr float OrbitStep = 15.0f;
        constexpr float ZoomFactor = 1.2f;
        constexpr float StepSeconds = 0.1f;
        constexpr int32 Speeds[] = {10, 25, 50, 100}; // nunca más rápido: el límite de destellos cuenta con el ritmo real

        LRESULT CALLBACK PreviewWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);

        bool RegisterPreviewClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_DBLCLKS;
                Class.lpfnWndProc = PreviewWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                Class.lpszClassName = PreviewClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }

        // El marco de foco de los controles lo dibuja el panel, alrededor.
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

        class FEffectsPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FEffectsPanel() override
            {
                Context.EffectAction = nullptr;
                Context.CanEffectAction = nullptr;
                Context.IsEffectChecked = nullptr;
                Context.DescribeEffectProblem = nullptr;
                Context.GetEffectStepLabel = nullptr;
                Context.EditEffect = nullptr;
                Context.NewEffect = nullptr;
                Context.ConfirmCloseEffect = nullptr;
                Context.GetDetailsEffect = nullptr;
                Context.GetDetailsEffectFilter = nullptr;
                Context.GetDetailsEffectName = nullptr;
                Context.BeginEffectEdit = nullptr;
                Context.EndEffectEdit = nullptr;
                Context.OnAssetsChanged.Remove(AssetsHandle);
                Viewport.Shutdown();
                Shaders.Shutdown();
                Device.Shutdown();
                // La ventana sobrevive a esta parte del objeto (la destruye la clase base).
                if (Preview != nullptr && IsWindow(Preview))
                {
                    DestroyWindow(Preview);
                }
            }

            // El texto es de solo lectura: ahí Ctrl+Z deshace el efecto.
            bool OwnsTextUndo(HWND) override { return false; }

            void ApplyFont() override
            {
                FEditorPanel::ApplyFont();
                Theme::ApplyToWindowTree(Hwnd);
                bNeedsFrame = true;
            }

            void RememberFocus(HWND Focused) override
            {
                if (Focused == Tree || Focused == Preview)
                {
                    bTreeView = Focused == Tree;
                }
                FEditorPanel::RememberFocus(Focused);
            }

            DWORD Tick(double DeltaSeconds) override
            {
                const bool bReduce = IsReduced();
                if (bReduce != bLastReduced)
                {
                    bLastReduced = bReduce;
                    if (bPlaying && Theme::ShouldReduceMotion())
                    {
                        bPlaying = false; // quien acaba de pedir menos movimiento no quiere que esto siga
                        Report(FARO_TEXT("Particulas", "PausaReducidas", "Vista en pausa: se han reducido las animaciones."));
                    }
                    UpdateState();
                }
                if (!bOpen || !IsWindowVisible(Preview))
                {
                    return INFINITE;
                }
                if (!StartRenderer())
                {
                    return INFINITE;
                }
                if (Shaders.PollHotReload() > 0)
                {
                    bNeedsFrame = true;
                }
                if (bPlaying)
                {
                    Advance(static_cast<float>(std::min(DeltaSeconds, 0.1)) * static_cast<float>(Speeds[Speed]) / 100.0f); // tras un diálogo no se salta el tiempo de golpe
                }
                const bool bSettling = Viewport.IsAntiFlickerSettling() && std::chrono::steady_clock::now() < SettleUntil;
                if (bPlaying || bNeedsFrame || bSettling || bViewFailed)
                {
                    const Renderer::EPresentResult Result = RenderNow(bPlaying || bNeedsFrame);
                    if (Result == Renderer::EPresentResult::Occluded)
                    {
                        return 100;
                    }
                    SetViewFailed(Result == Renderer::EPresentResult::Failed);
                    if (bViewFailed)
                    {
                        return 500; // reintenta cada pocos segundos
                    }
                }
                return bPlaying || bSettling ? 0u : Renderer::FShaderLibrary::IsHotReloadAvailable() ? 500u : INFINITE;
            }

            bool HandleDragKey(UINT Key) override
            {
                if (Key != VK_ESCAPE || !bDragging)
                {
                    return false;
                }
                Renderer::FOrbitCamera& Camera = Viewport.GetMeshScene().GetOrbit();
                Camera.Yaw = DragYaw;
                Camera.Pitch = DragPitch;
                bNeedsFrame = true;
                ReleaseCapture();
                Report(FARO_TEXT("Particulas", "GiroCancelado", "Giro cancelado."));
                return true;
            }

            // Mensajes de la vista. Falso si los debe tratar Windows.
            bool HandlePreviewMessage(UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult)
            {
                intptr_t UiaResult = 0;
                if (Root && Root->HandleMessage(Message, WParam, LParam, UiaResult))
                {
                    OutResult = UiaResult;
                    return true;
                }
                OutResult = 0;
                switch (Message)
                {
                case WM_GETDLGCODE: OutResult = DLGC_WANTARROWS | DLGC_WANTCHARS; return true;
                case WM_ERASEBKGND: OutResult = 1; return true;
                case WM_PAINT: PaintPreview(); return true;
                case WM_SIZE:
                    Viewport.Resize(LOWORD(LParam), HIWORD(LParam));
                    bNeedsFrame = true;
                    return true;
                case WM_KEYDOWN: return OnPreviewKey(static_cast<UINT>(WParam), (LParam & (1 << 30)) != 0);
                case WM_CHAR: return true; // si no, Windows pitaría con cada tecla ya atendida
                case WM_LBUTTONDOWN:
                    SetFocus(Preview);
                    if (bOpen)
                    {
                        bDragging = true;
                        DragYaw = Viewport.GetMeshScene().GetOrbit().Yaw; // Esc vuelve aquí
                        DragPitch = Viewport.GetMeshScene().GetOrbit().Pitch;
                        DragFrom = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                        SetCapture(Preview);
                    }
                    return true;
                case WM_MOUSEMOVE:
                    if (bDragging)
                    {
                        const POINT Now{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                        Viewport.GetMeshScene().GetOrbit().Orbit(static_cast<float>(DragFrom.x - Now.x) * 0.4f, static_cast<float>(Now.y - DragFrom.y) * 0.4f);
                        DragFrom = Now;
                        bNeedsFrame = true;
                    }
                    return true;
                case WM_LBUTTONUP:
                    if (bDragging)
                    {
                        ReleaseCapture();
                    }
                    return true;
                case WM_CAPTURECHANGED: bDragging = false; return true;
                case WM_LBUTTONDBLCLK: Try(EEffectAction::Play); return true;
                case WM_RBUTTONDOWN: SetFocus(Preview); return true;
                case WM_MOUSEWHEEL:
                    if (bOpen)
                    {
                        Zoom(GET_WHEEL_DELTA_WPARAM(WParam) > 0);
                    }
                    return true;
                default: return false;
                }
            }

        protected:
            FText GetDescription() const override
            {
                return FARO_TEXT("Particulas", "PanelAyuda",
                                 "Crea efectos de partículas, como fuego, chispas o humo. El árbol tiene los emisores y, dentro de cada uno, sus módulos: aparición, velocidad, color y "
                                 "tamaño. Lo elegido se cambia en el panel Detalles; Intro o un doble clic llevan a él. A la derecha se ve el efecto y debajo del árbol se cuenta con "
                                 "palabras. F5 lo pone en marcha o en pausa, Mayús+F5 lo reinicia, Ctrl+Mayús+I dice cuántas partículas hay ahora, F7 lo comprueba y Ctrl+S lo guarda. "
                                 "Ctrl+T cambia entre el árbol y la vista. Todas las órdenes están en el menú Efectos.");
            }

            void OnCreate() override
            {
                Status = CreateLabel(FString());
                struct FButton
                {
                    EEffectAction Action;
                    FText Label;
                    FText Help;
                };
                const FButton Defined[] = {
                    {EEffectAction::New, FARO_TEXT("Particulas", "BtnNuevo", "Nuevo"), FARO_TEXT("Particulas", "BtnNuevoAyuda", "Empieza un efecto con un emisor sencillo.")},
                    {EEffectAction::NewFire, FARO_TEXT("Particulas", "BtnFuego", "Fuego"), FARO_TEXT("Particulas", "BtnFuegoAyuda", "Empieza con un fuego ya hecho: llamas y humo.")},
                    {EEffectAction::NewSparks, FARO_TEXT("Particulas", "BtnChispas", "Chispas"), FARO_TEXT("Particulas", "BtnChispasAyuda", "Empieza con unas chispas ya hechas.")},
                    {EEffectAction::AddEmitter, FARO_TEXT("Particulas", "BtnEmisor", "Añadir emisor"),
                     FARO_TEXT("Particulas", "BtnEmisorAyuda", "Añade otra fuente de partículas al efecto.")},
                    {EEffectAction::EditDetails, FARO_TEXT("Particulas", "BtnEditar", "Editar"),
                     FARO_TEXT("Particulas", "BtnEditarAyuda", "Lleva al panel Detalles, con las propiedades de lo elegido.")},
                    {EEffectAction::Delete, FARO_TEXT("Particulas", "BtnEliminar", "Eliminar"), FARO_TEXT("Particulas", "BtnEliminarAyuda", "Elimina el emisor elegido. Se puede deshacer.")},
                    {EEffectAction::Play, FARO_TEXT("Particulas", "BtnReproducir", "Reproducir"), FARO_TEXT("Particulas", "BtnReproducirAyuda", "Pone en marcha la vista, o la para.")},
                    {EEffectAction::Restart, FARO_TEXT("Particulas", "BtnReiniciar", "Reiniciar"), FARO_TEXT("Particulas", "BtnReiniciarAyuda", "Vuelve al principio del efecto.")},
                    {EEffectAction::StepForward, FARO_TEXT("Particulas", "BtnPaso", "Avanzar un paso"),
                     FARO_TEXT("Particulas", "BtnPasoAyuda", "Para la vista y la adelanta una décima de segundo.")},
                    {EEffectAction::SpeedDown, FARO_TEXT("Particulas", "BtnLento", "Más lento"), FARO_TEXT("Particulas", "BtnLentoAyuda", "Baja la velocidad de la vista. El efecto no cambia.")},
                    {EEffectAction::SpeedUp, FARO_TEXT("Particulas", "BtnRapido", "Más rápido"),
                     FARO_TEXT("Particulas", "BtnRapidoAyuda", "Sube la velocidad de la vista, hasta la normal. El efecto no cambia.")},
                    {EEffectAction::DescribePreview, FARO_TEXT("Particulas", "BtnQueSeVe", "Qué se ve"),
                     FARO_TEXT("Particulas", "BtnQueSeVeAyuda", "Dice cuántas partículas hay ahora y cuánto ocupan.")},
                    {EEffectAction::Frame, FARO_TEXT("Particulas", "BtnEncuadrar", "Ver entero"), FARO_TEXT("Particulas", "BtnEncuadrarAyuda", "Coloca la cámara para que se vea todo el efecto.")},
                    {EEffectAction::Save, FARO_TEXT("Particulas", "BtnGuardar", "Guardar"), FARO_TEXT("Particulas", "BtnGuardarAyuda", "Guarda el efecto como recurso del juego.")},
                };
                for (const FButton& Item : Defined)
                {
                    const FString Label = Item.Label.ToString();
                    HWND Button = CreateChild(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON, 0, FirstButtonId + static_cast<int>(Buttons.size()), Label, Label);
                    AccessibilityKit::SetContextHelp(Button, Item.Help.ToString());
                    SetWindowSubclass(Button, FocusFrameProc, 1, 0);
                    Buttons.push_back({Button, Item.Action});
                }

                Tree = CreateChild(WC_TREEVIEWW, WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS, 0, IdTree,
                                   FARO_TEXT("Particulas", "Arbol", "Emisores y módulos").ToString());
                AccessibilityKit::SetContextHelp(Tree, FARO_TEXT("Particulas", "ArbolAyuda",
                                                                 "El efecto, sus emisores y los módulos de cada uno. Flechas arriba y abajo recorren; derecha e izquierda despliegan y pliegan. "
                                                                 "Intro lleva al panel Detalles con las propiedades de la fila, Supr elimina el emisor, Ctrl+D lo duplica y Ctrl+I lo describe. "
                                                                 "Con el ratón, doble clic edita y el botón derecho abre el menú.")
                                                           .ToString());
                SetWindowSubclass(Tree, TreeProc, 1, reinterpret_cast<DWORD_PTR>(this));

                const FString TextName = FARO_TEXT("Particulas", "Texto", "Descripción del efecto").ToString();
                TextLabel = CreateLabel(TextName);
                Text = CreateChild(L"EDIT", WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, IdText, TextName);
                AccessibilityKit::SetContextHelp(Text, FARO_TEXT("Particulas", "TextoAyuda",
                                                                 "Cuenta con palabras cómo es el efecto y qué no encaja. Se actualiza con cada cambio. Es de solo lectura: se recorre con las flechas.")
                                                           .ToString());
                SetWindowSubclass(Text, FocusFrameProc, 1, 0);
                SetWindowSubclass(Text, TextProc, 2, 0);

                const FString Name = FARO_TEXT("Particulas", "Vista", "Vista del efecto").ToString();
                if (RegisterPreviewClass())
                {
                    Preview = CreateWindowExW(0, PreviewClassName, Name.ToWide().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, Hwnd,
                                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdPreview)), GetModuleHandleW(nullptr), this);
                }
                AccessibilityKit::SetContextHelp(Preview, FARO_TEXT("Particulas", "VistaAyuda",
                                                                    "El efecto en marcha. Teclado: Espacio lo para o lo sigue, las flechas giran la cámara, más y menos acercan y alejan, e Inicio lo "
                                                                    "encuadra. Ratón: arrastrar gira, la rueda acerca y aleja, y un doble clic lo para o lo sigue. Ctrl+Mayús+I dice qué se ve.")
                                                              .ToString());
                // Un panel con nombre y no una lista: dentro no hay elementos que recorrer.
                Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(Preview);
                Root->SetName(Name);
                SetWindowSubclass(Preview, FocusFrameProc, 1, 0);
                RememberFocus(Tree); // al entrar en el panel, al árbol y no al primer botón

                Context.EffectAction = [this](EEffectAction Action) { Act(Action); };
                Context.CanEffectAction = [this](EEffectAction Action) { return DescribeProblem(Action).IsEmpty(); };
                Context.IsEffectChecked = [this](EEffectAction Action) { return Action == EEffectAction::Play ? bPlaying : Action == EEffectAction::ShowReduced && IsReduced(); };
                Context.DescribeEffectProblem = [this](EEffectAction Action) { return DescribeProblem(Action); };
                Context.GetEffectStepLabel = [this](bool bRedo) { return bRedo ? Model.GetRedoLabel() : Model.GetUndoLabel(); };
                Context.EditEffect = [this](const FGuid& ItemId) { OpenAsset(ItemId); };
                Context.NewEffect = [this](const FString& Folder) { NewDocument(Folder, MakeSimple()); };
                Context.ConfirmCloseEffect = [this] { return ConfirmDiscard(); };
                Context.GetDetailsEffect = [this]() -> UObject* { return Model.GetSelected(); };
                Context.GetDetailsEffectFilter = [this]
                {
                    // Los nombres de las propiedades de UParticleEmitterObject.
                    constexpr const char* Names[EffectModuleCount] = {"", "Spawn", "Velocity", "Color", "Size"};
                    const EEffectModule Module = Model.GetSelection().Module;
                    return Module == EEffectModule::General ? FName() : FName(Names[static_cast<size_t>(Module)]);
                };
                Context.GetDetailsEffectName = [](const UObject& Object)
                {
                    const auto* const Emitter = Cast<const UParticleEmitterObject>(&Object);
                    return Emitter != nullptr ? Emitter->Get().Name : FString();
                };
                Context.BeginEffectEdit = [this](const FString& Label, bool bMerge) { Model.BeginChange(Label, bMerge); };
                Context.EndEffectEdit = [this]
                {
                    if (Model.EndChange())
                    {
                        Refresh();
                    }
                };
                AssetsHandle = Context.OnAssetsChanged.Add([this] { UpdateStatus(); });
                Refresh();
                UpdateState();
            }

            void OnPaint(HDC Dc) override
            {
                const HWND Focus = GetFocus();
                if (Focus == nullptr || Focus == Tree || GetParent(Focus) != Hwnd)
                {
                    return; // el árbol dibuja el suyo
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
                const int Left = static_cast<int>(Inner.left);
                const int Width = static_cast<int>(Inner.right - Inner.left);
                MoveWindow(Status, Left, Inner.top, Width, Line, TRUE);
                const int Top = static_cast<int>(Inner.top) + Line + Frame;
                const int ButtonHeight = std::max(Line + Px(4.0f), Px(24.0f));
                int Y = PlaceButtons(Left, Top, Width, ButtonHeight, false);
                if (static_cast<int>(Inner.bottom) - Y < 10 * Line)
                {
                    // Con letra grande o poco sitio, los botones dejarían sin altura a lo demás. Los que se quitan siguen
                    // en el menú Efectos y en el contextual.
                    Y = PlaceButtons(Left, Top, Width, ButtonHeight, true);
                }
                // A un lado, el árbol y el texto; al otro, la vista. En un panel estrecho, la vista va debajo.
                const int Height = std::max(6 * Line, static_cast<int>(Inner.bottom) - Y); // nunca sin altura: seguirían recibiendo el foco
                NeededHeight = Y - static_cast<int>(Inner.top) + 6 * Line;
                const bool bWide = Width >= Px(480.0f) || Height < 14 * Line;
                const int SideWidth = bWide ? Width / 2 : Width;
                const int SideHeight = bWide ? Height : Height * 3 / 5;
                const int TextHeight = std::max(2 * Line, SideHeight * 2 / 5 - Line);
                const int TreeHeight = std::max(2 * Line, SideHeight - TextHeight - Line - 2 * Frame);
                MoveWindow(Tree, Left, Y, SideWidth, TreeHeight, TRUE);
                MoveWindow(TextLabel, Left, Y + TreeHeight, SideWidth, Line, TRUE);
                MoveWindow(Text, Left + Frame, Y + TreeHeight + Line + Frame, std::max(0, SideWidth - 2 * Frame), TextHeight, TRUE);
                const int ViewX = bWide ? Left + SideWidth + Frame : Left + Frame;
                const int ViewY = bWide ? Y + Frame : Y + SideHeight + 2 * Frame;
                MoveWindow(Preview, ViewX, ViewY, std::max(1, Left + Width - Frame - ViewX), std::max(Line, Y + Height - Frame - ViewY), TRUE);
                // Filas más altas que el texto: el marco de foco cabe sin tapar letras.
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(-1), 0);
                const auto RowHeight = static_cast<int>(SendMessageW(Tree, TVM_GETITEMHEIGHT, 0, 0));
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(RowHeight + 2 * Frame), 0);
                if (const HWND Focus = GetFocus(); Focus != nullptr && GetParent(Focus) == Hwnd && IsWindowVisible(Hwnd) && !IsWindowVisible(Focus))
                {
                    SetFocus(GetView()); // se ha quitado el botón que lo tenía
                }
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled) override
            {
                bHandled = false;
                if (Message == WM_NOTIFY && reinterpret_cast<const NMHDR*>(LParam)->hwndFrom == Tree)
                {
                    return OnTreeNotify(LParam, bHandled);
                }
                const int ItemId = LOWORD(WParam);
                if (Message == WM_COMMAND && HIWORD(WParam) == BN_CLICKED && ItemId >= FirstButtonId && ItemId < FirstButtonId + static_cast<int>(Buttons.size()))
                {
                    bHandled = true;
                    Try(Buttons[static_cast<size_t>(ItemId - FirstButtonId)].second); // un botón no se desactiva: dice por qué no puede
                }
                return 0;
            }

        private:
            [[nodiscard]] HWND GetOwner() const { return GetAncestor(Hwnd, GA_ROOT); }
            [[nodiscard]] HWND GetView() const { return bTreeView ? Tree : Preview; }
            [[nodiscard]] bool IsReduced() const { return bShowReduced || Theme::ShouldReduceMotion(); }

            [[nodiscard]] static FParticleSystem MakeSimple()
            {
                FParticleEmitter Emitter;
                Emitter.Name = FARO_TEXT("Particulas", "NombreEmisor", "Emisor").ToString();
                return {{Emitter}};
            }

            // Coloca los botones en las filas que hagan falta y devuelve dónde sigue lo demás.
            int PlaceButtons(int Left, int Y, int Width, int ButtonHeight, bool bCompact) const
            {
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Gap = Frame + Px(2.0f);
                int X = Frame;
                for (const auto& [Button, Action] : Buttons)
                {
                    // Lo imprescindible: sin efecto, empezar uno; con él, editarlo y verlo.
                    const bool bStart = Action == EEffectAction::New || Action == EEffectAction::NewFire || Action == EEffectAction::NewSparks;
                    const bool bMain = bOpen ? Action == EEffectAction::AddEmitter || Action == EEffectAction::EditDetails || Action == EEffectAction::Play : bStart;
                    ShowWindow(Button, bCompact && !bMain ? SW_HIDE : SW_SHOW);
                    if (bCompact && !bMain)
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
                return Y + ButtonHeight + Gap;
            }

            [[nodiscard]] int TextWidth(HWND Control) const
            {
                wchar_t Label[128] = {};
                const int Length = GetWindowTextW(Control, Label, 128);
                HDC Dc = GetDC(Hwnd);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                SIZE Size = {};
                GetTextExtentPoint32W(Dc, Label, Length, &Size);
                SelectObject(Dc, Old);
                ReleaseDC(Hwnd, Dc);
                return Size.cx;
            }

            // --- Voz ----------------------------------------------------------------------------------------
            [[nodiscard]] AccessibilityKit::FAnnounceRequest MakeRequest(const FString& Message, EAnnounceCue Cue) const
            {
                Context.SetStatus(Message, false);
                return {.Text = Message,
                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                        .Cue = Cue,
                        .ActivityId = "Faro.Efectos"};
            }
            void Report(const FString& Message, EAnnounceCue Cue = EAnnounceCue::None) const { Context.Announce(MakeRequest(Message, Cue)); }
            void Report(const FText& Message) const { Report(Message.ToString()); }
            // Tras un diálogo o un cambio de panel: el lector va a decir antes adónde llega el foco.
            void ReportLater(const FString& Message, EAnnounceCue Cue = EAnnounceCue::None) const { Context.NotifyWhenReady(MakeRequest(Message, Cue)); }

            // --- Estado -------------------------------------------------------------------------------------
            [[nodiscard]] FString GetAssetName() const
            {
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                return Info != nullptr ? FString(Info->GetName()) : FARO_TEXT("Particulas", "SinNombre", "Efecto sin guardar").ToString();
            }
            [[nodiscard]] static FString GetEmptyText()
            {
                return FARO_TEXT("Particulas", "Vacio",
                                 "No hay ningún efecto abierto. Pulsa Fuego o Chispas para partir de uno que ya funciona, Nuevo para empezar de cero, o abre uno con doble clic en el Content "
                                 "Browser.")
                    .ToString();
            }

            void UpdateStatus()
            {
                const FString Line = !bOpen               ? FARO_TEXT("Particulas", "Ninguno", "Ningún efecto abierto").ToString()
                                     : Model.IsModified() ? FormatText(FARO_TEXT("Particulas", "ConCambios", "{}, con cambios sin guardar"), GetAssetName())
                                                          : GetAssetName();
                if (Line != ShownStatus)
                {
                    ShownStatus = Line;
                    SetWindowTextW(Status, Line.ToWide().c_str());
                }
            }

            // En marcha o en pausa: el botón dice lo que hará, y la vista, cómo está.
            void UpdateState()
            {
                for (const auto& [Button, Action] : Buttons)
                {
                    if (Action == EEffectAction::Play && bPlaying != bShownPlaying)
                    {
                        bShownPlaying = bPlaying;
                        const FString Label = (bPlaying ? FARO_TEXT("Particulas", "BtnPausar", "Pausar") : FARO_TEXT("Particulas", "BtnReproducir", "Reproducir")).ToString();
                        SetWindowTextW(Button, Label.ToWide().c_str());
                        AccessibilityKit::SetAccessibleName(Button, Label);
                        Relayout(); // las dos palabras no miden lo mismo
                    }
                }
                Root->SetDescription(bOpen ? DescribeState() : GetEmptyText());
                bNeedsFrame = true;
            }
            [[nodiscard]] FString DescribeState() const
            {
                FString State = (bPlaying ? FARO_TEXT("Particulas", "EnMarcha", "En marcha.") : FARO_TEXT("Particulas", "EnPausa", "En pausa.")).ToString();
                if (Speeds[Speed] != 100)
                {
                    State = FString::Printf("{} {}", State, FormatText(FARO_TEXT("Particulas", "Velocidad", "Velocidad al {} %."), Speeds[Speed]));
                }
                return IsReduced() ? FString::Printf("{} {}", State, FARO_TEXT("Particulas", "ConReducidas", "Como se ve con animaciones reducidas.").ToString()) : State;
            }

            // Tras cualquier cambio: vista, textos y árbol.
            void Refresh()
            {
                if (Model.GetRevision() != ShownRevision)
                {
                    ShownRevision = Model.GetRevision();
                    const bool bRestart = Model.GetStructure() != ShownStructure;
                    ShownStructure = Model.GetStructure();
                    auto System = std::make_shared<const FParticleSystem>(Model.GetSystem());
                    if (bRestart)
                    {
                        Instance.SetSystem(std::move(System));
                        Warm();
                    }
                    else
                    {
                        Instance.ReplaceSystem(std::move(System)); // se ve el cambio sin que el efecto vuelva a empezar
                    }
                    bNeedsFrame = true;
                    FString Told = GetEmptyText();
                    if (bOpen)
                    {
                        Told = Model.DescribeSystem();
                        for (const FString& Problem : Model.Check())
                        {
                            Told = FString::Printf("{}\r\n{}", Told, FormatText(FARO_TEXT("Particulas", "Atencion", "Atención. {}"), Problem));
                        }
                    }
                    SetWindowTextW(Text, Told.ToWide().c_str());
                }
                UpdateStatus();
                SyncTree();
            }

            // --- Vista --------------------------------------------------------------------------------------
            bool StartRenderer()
            {
                if (!bRendererTried)
                {
                    bRendererTried = true;
                    RECT Client = {};
                    GetClientRect(Preview, &Client);
                    // La malla de muestra solo aporta el suelo y la cámara: no se dibuja ninguna copia.
                    const std::filesystem::path Mesh = FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf";
                    bRenderer = Device.Initialize() && Shaders.Initialize(Device) &&
                                Viewport.Initialize(Device, Shaders, Preview, static_cast<uint32>(std::max(1L, Client.right)), static_cast<uint32>(std::max(1L, Client.bottom)), Mesh) &&
                                Viewport.IsShowingMesh();
                    if (bRenderer)
                    {
                        Viewport.GetMeshScene().SetInstancesOnly(true);
                        FrameEffect();
                    }
                    SetViewFailed(!bRenderer);
                }
                return bRenderer;
            }
            void SetViewFailed(bool bFailed)
            {
                if (bFailed != bViewFailed)
                {
                    bViewFailed = bFailed;
                    InvalidateRect(Preview, nullptr, FALSE);
                    if (bFailed)
                    {
                        Report(GetFailedText(), EAnnounceCue::Error);
                    }
                }
            }
            [[nodiscard]] static FString GetFailedText()
            {
                return FARO_TEXT("Particulas", "SinVista", "No se puede dibujar el efecto: falta Direct3D 11. El árbol, Detalles y la descripción siguen funcionando.").ToString();
            }

            Renderer::EPresentResult RenderNow(bool bContentChanged)
            {
                if (bContentChanged)
                {
                    Viewport.RestartAntiFlickerSettle();
                    SettleUntil = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                }
                bNeedsFrame = false;
                TArray<Renderer::FParticleSprite> Sprites;
                Instance.AppendSprites(Sprites);
                Viewport.SetParticles(std::move(Sprites));
                Renderer::FSceneStyle Style = MakeViewportStyle(Context);
                if (!Style.bHighContrast)
                {
                    // Sobre un cielo claro, lo que suma luz casi no se ve. En alto contraste mandan sus colores.
                    Style.bSkyAndFog = false;
                    Style.Background = {0.10f, 0.11f, 0.13f, 1.0f};
                }
                return Viewport.RenderFrame(Style, true);
            }

            // Sin efecto o sin Direct3D, un texto en lugar de un hueco.
            void PaintPreview()
            {
                PAINTSTRUCT Paint = {};
                HDC Dc = BeginPaint(Preview, &Paint);
                if (!bOpen || bViewFailed)
                {
                    RECT Client = {};
                    GetClientRect(Preview, &Client);
                    FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
                    SetBkMode(Dc, TRANSPARENT);
                    SetTextColor(Dc, Theme::GetColor(EThemeColor::WindowText));
                    HGDIOBJ Old = SelectObject(Dc, Context.Font);
                    InflateRect(&Client, -Px(8.0f), -Px(8.0f));
                    DrawTextW(Dc, (bOpen ? GetFailedText() : GetEmptyText()).ToWide().c_str(), -1, &Client, DT_WORDBREAK | DT_NOPREFIX);
                    SelectObject(Dc, Old);
                }
                EndPaint(Preview, &Paint);
                bNeedsFrame = true;
            }

            void Advance(float Seconds) { Instance.Update(Seconds, FTransform(), IsReduced()); }
            // Parada, la vista enseña un instante con el efecto ya formado, no el vacío del principio.
            void Warm()
            {
                for (int32 Index = 0; Index < 30 && !bPlaying; ++Index)
                {
                    Advance(1.0f / 30.0f);
                }
            }

            // Encuadra lo que ocupa el efecto en sus primeros segundos.
            void FrameEffect()
            {
                FParticleSystemInstance Probe;
                Probe.SetSystem(std::make_shared<const FParticleSystem>(Model.GetSystem()));
                FVector3 Low(-20.0f, -20.0f, 0.0f);
                FVector3 High(20.0f, 20.0f, 40.0f);
                TArray<Renderer::FParticleSprite> Sprites;
                for (int32 Index = 0; Index < 90; ++Index)
                {
                    Probe.Update(1.0f / 30.0f, FTransform(), false);
                    Sprites.clear();
                    Probe.AppendSprites(Sprites);
                    for (const Renderer::FParticleSprite& Sprite : Sprites)
                    {
                        const FVector3& At = Sprite.Position;
                        Low = {std::min(Low.X, At.X), std::min(Low.Y, At.Y), std::min(Low.Z, At.Z)};
                        High = {std::max(High.X, At.X), std::max(High.Y, At.Y), std::max(High.Z, At.Z)};
                    }
                }
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                Scene.GetOrbit().Yaw = 180.0f;
                Scene.GetOrbit().Pitch = 10.0f;
                Scene.GetOrbit().Frame((Low + High) * 0.5f, FVector3::Distance(Low, High) * 0.5f, Scene.GetCamera().FieldOfViewY);
                bNeedsFrame = true;
            }

            void Zoom(bool bIn)
            {
                Viewport.GetMeshScene().GetOrbit().Zoom(bIn ? 1.0f / ZoomFactor : ZoomFactor);
                bNeedsFrame = true;
            }
            void Orbit(float Yaw, float Pitch)
            {
                Renderer::FOrbitCamera& Camera = Viewport.GetMeshScene().GetOrbit();
                Camera.Orbit(Yaw, Pitch);
                bNeedsFrame = true;
                // De 0 a 359 desde el frente, que es como empieza.
                const int32 Turn = (static_cast<int32>(std::lround(Camera.Yaw)) - 180 + 720) % 360;
                Report(FormatText(FARO_TEXT("Particulas", "Camara", "Cámara a {} grados del frente, elevación {}."), Turn, static_cast<int32>(std::lround(Camera.Pitch))));
            }

            bool OnPreviewKey(UINT Key, bool bRepeat)
            {
                if (GetKeyState(VK_MENU) < 0 || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0)
                {
                    return false;
                }
                switch (Key)
                {
                case VK_LEFT: Try(EEffectAction::OrbitLeft); return true;
                case VK_RIGHT: Try(EEffectAction::OrbitRight); return true;
                case VK_UP: Try(EEffectAction::OrbitUp); return true;
                case VK_DOWN: Try(EEffectAction::OrbitDown); return true;
                case VK_ADD:
                case VK_OEM_PLUS: Try(EEffectAction::ZoomIn); return true;
                case VK_SUBTRACT:
                case VK_OEM_MINUS: Try(EEffectAction::ZoomOut); return true;
                case VK_HOME: Try(EEffectAction::Frame); return true;
                case VK_SPACE:
                    if (!bRepeat)
                    {
                        Try(EEffectAction::Play);
                    }
                    return true;
                default: return false;
                }
            }

            // --- Árbol --------------------------------------------------------------------------------------
            [[nodiscard]] HTREEITEM GetTreeNext(UINT Relation, HTREEITEM From = nullptr) const
            {
                return reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_GETNEXTITEM, Relation, reinterpret_cast<LPARAM>(From)));
            }
            [[nodiscard]] const FEffectRow* GetCurrentRow() const
            {
                const HTREEITEM Item = GetTreeNext(TVGN_CARET);
                const auto Found = std::ranges::find(TreeItems, Item);
                return Item != nullptr && Found != TreeItems.end() ? &TreeRows[static_cast<size_t>(Found - TreeItems.begin())] : nullptr;
            }
            void MoveTreeCaret(const FEffectRef& Ref)
            {
                const auto Found = std::ranges::find(TreeRows, Ref, &FEffectRow::Ref);
                if (Found != TreeRows.end())
                {
                    const auto Item = reinterpret_cast<LPARAM>(TreeItems[static_cast<size_t>(Found - TreeRows.begin())]);
                    SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, Item);
                    SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, Item);
                }
            }

            // Lleva al árbol el contenido y la selección.
            void SyncTree()
            {
                const bool bOld = std::exchange(bSyncingTree, true);
                // Un árbol vacío no diría nada.
                TArray<FEffectRow> Rows = bOpen ? Model.BuildRows() : TArray<FEffectRow>{{{}, 0, GetEmptyText()}};
                if (TreeOpened == Opened && std::ranges::equal(TreeRows, Rows, [](const FEffectRow& A, const FEffectRow& B) { return A.IsSameAs(B); }))
                {
                    // Solo los textos que cambian: rehacer el árbol haría que el lector perdiera el sitio.
                    for (size_t Row = 0; Row < Rows.size(); ++Row)
                    {
                        if (TreeRows[Row].Text != Rows[Row].Text)
                        {
                            std::wstring Label = Rows[Row].Text.ToWide();
                            TVITEMW Item = {};
                            Item.mask = TVIF_TEXT;
                            Item.hItem = TreeItems[Row];
                            Item.pszText = Label.data();
                            SendMessageW(Tree, TVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                        }
                    }
                    TreeRows = std::move(Rows);
                }
                else
                {
                    TArray<FEffectRef> Folded; // lo plegado sigue plegado
                    for (size_t Row = 0; TreeOpened == Opened && Row < TreeItems.size(); ++Row)
                    {
                        if (GetTreeNext(TVGN_CHILD, TreeItems[Row]) != nullptr &&
                            (SendMessageW(Tree, TVM_GETITEMSTATE, reinterpret_cast<WPARAM>(TreeItems[Row]), TVIS_EXPANDED) & TVIS_EXPANDED) == 0)
                        {
                            Folded.push_back(TreeRows[Row].Ref);
                        }
                    }
                    SendMessageW(Tree, WM_SETREDRAW, FALSE, 0);
                    SendMessageW(Tree, TVM_DELETEITEM, 0, reinterpret_cast<LPARAM>(TVI_ROOT));
                    TreeRows = std::move(Rows);
                    TreeOpened = Opened;
                    TreeItems.clear();
                    TArray<HTREEITEM> Parents; // el último de cada nivel
                    for (const FEffectRow& Row : TreeRows)
                    {
                        const auto Depth = static_cast<size_t>(Row.Depth);
                        std::wstring Label = Row.Text.ToWide();
                        TVINSERTSTRUCTW Insert = {};
                        Insert.hParent = Depth == 0 ? TVI_ROOT : Parents[Depth - 1];
                        Insert.hInsertAfter = TVI_LAST;
                        Insert.item.mask = TVIF_TEXT;
                        Insert.item.pszText = Label.data();
                        TreeItems.push_back(reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert))));
                        Parents.resize(Depth);
                        Parents.push_back(TreeItems.back());
                    }
                    for (size_t Row = 0; Row < TreeRows.size(); ++Row)
                    {
                        if (std::ranges::find(Folded, TreeRows[Row].Ref) == Folded.end())
                        {
                            SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(TreeItems[Row]));
                        }
                    }
                    MoveTreeCaret(Model.GetSelection());
                    SendMessageW(Tree, WM_SETREDRAW, TRUE, 0);
                    InvalidateRect(Tree, nullptr, TRUE);
                }
                if (const FEffectRow* const Current = GetCurrentRow(); Current == nullptr || Current->Ref != Model.GetSelection())
                {
                    MoveTreeCaret(Model.GetSelection());
                    InvalidateRect(Tree, nullptr, FALSE);
                }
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
                    if (const FEffectRow* const Row = GetCurrentRow(); !bSyncingTree && bOpen && Row != nullptr)
                    {
                        const FEffectRow Chosen = *Row;
                        CommitDetails(); // lo que se estuviera escribiendo es del emisor anterior
                        Model.Select(Chosen.Ref);
                        Context.SetStatus(Chosen.Text, false); // la fila ya la lee el lector
                    }
                    return 0;
                case NM_DBLCLK:
                    if (const FEffectRow* const Row = GetCurrentRow(); bOpen && Row != nullptr && Row->Ref.Emitter != 0)
                    {
                        Try(EEffectAction::EditDetails);
                        return 1; // que no se pliegue además
                    }
                    return 0;
                default: bHandled = false; return 0;
                }
            }

            // La fila elegida, con los colores de selección también sin foco, y un marco del grosor de las preferencias.
            LRESULT OnTreeDraw(NMTVCUSTOMDRAW& Draw) const
            {
                const auto Item = reinterpret_cast<HTREEITEM>(Draw.nmcd.dwItemSpec);
                switch (Draw.nmcd.dwDrawStage)
                {
                case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
                case CDDS_ITEMPREPAINT:
                    if (Item == GetTreeNext(TVGN_CARET))
                    {
                        Draw.clrText = Theme::GetColor(EThemeColor::HighlightText);
                        Draw.clrTextBk = Theme::GetColor(EThemeColor::Highlight);
                    }
                    return CDRF_NOTIFYPOSTPAINT;
                case CDDS_ITEMPOSTPAINT:
                    if (GetFocus() == Tree && Item == GetTreeNext(TVGN_CARET))
                    {
                        RECT Label = {};
                        *reinterpret_cast<HTREEITEM*>(&Label) = Item;
                        SendMessageW(Tree, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Label));
                        RECT Row = Draw.nmcd.rc;
                        const int Frame = Theme::GetFocusThickness(Tree);
                        Row.left = std::max(Row.left, Label.left - Frame - 2);
                        Theme::DrawFocusFrame(Draw.nmcd.hdc, Row, Frame, EThemeColor::WindowText);
                    }
                    return CDRF_DODEFAULT;
                default: return CDRF_DODEFAULT;
                }
            }

            // Un cuadro de varias líneas se queda con Tab: sin esto sería una trampa de foco.
            static LRESULT CALLBACK TextProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR)
            {
                if (Message == WM_GETDLGCODE)
                {
                    return DLGC_WANTARROWS | DLGC_WANTCHARS;
                }
                if (Message == WM_NCDESTROY)
                {
                    RemoveWindowSubclass(Window, TextProc, SubclassId);
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            static LRESULT CALLBACK TreeProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FEffectsPanel*>(Data);
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                    const bool bReturn = Pressed != nullptr && Pressed->message == WM_KEYDOWN && Pressed->wParam == VK_RETURN;
                    return DefSubclassProc(Window, Message, WParam, LParam) | (bReturn ? DLGC_WANTMESSAGE : 0);
                }
                case WM_KEYDOWN:
                    if (WParam == VK_RETURN || WParam == VK_DELETE)
                    {
                        if ((LParam & (1 << 30)) == 0) // mantenida no repite: borraría un emisor detrás de otro
                        {
                            Panel->Try(WParam == VK_RETURN ? EEffectAction::EditDetails : EEffectAction::Delete);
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
                case WM_RBUTTONDOWN:
                {
                    SetFocus(Window); // el menú contextual actúa sobre lo pulsado
                    TVHITTESTINFO Hit = {};
                    Hit.pt = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                    SendMessageW(Window, TVM_HITTEST, 0, reinterpret_cast<LPARAM>(&Hit));
                    if ((Hit.flags & TVHT_ONITEM) != 0)
                    {
                        SendMessageW(Window, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Hit.hItem));
                    }
                    return 0;
                }
                case WM_CONTEXTMENU:
                    if (LParam == -1)
                    {
                        // Con el teclado, junto a la fila y no en la esquina del árbol.
                        RECT Rect = {};
                        *reinterpret_cast<HTREEITEM*>(&Rect) = Panel->GetTreeNext(TVGN_CARET);
                        if (Panel->GetCurrentRow() != nullptr && SendMessageW(Window, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Rect)) != 0)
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

            // --- Órdenes ------------------------------------------------------------------------------------
            // Vacío si se puede.
            [[nodiscard]] FString DescribeProblem(EEffectAction Action) const
            {
                if (Action == EEffectAction::New || Action == EEffectAction::NewFire || Action == EEffectAction::NewSparks || Action == EEffectAction::SwitchView ||
                    Action == EEffectAction::ShowReduced)
                {
                    return Action == EEffectAction::ShowReduced && Theme::ShouldReduceMotion()
                               ? FARO_TEXT("Particulas", "NoYaReducidas", "Ya se ve así: las animaciones están reducidas en tus preferencias o en Windows.").ToString()
                               : FString();
                }
                if (!bOpen)
                {
                    return FARO_TEXT("Particulas", "OrdenNo", "Ahora no se puede: hace falta un efecto abierto.").ToString();
                }
                const int32 Index = Model.GetSelectedIndex();
                const FString NeedEmitter = Index == INDEX_NONE ? FARO_TEXT("Particulas", "NoSinEmisor", "Elige antes un emisor en el árbol.").ToString() : FString();
                const FString Full = Model.GetEmitterCount() >= MaxParticleEmitters
                                         ? FormatText(FARO_TEXT("Particulas", "NoMasEmisores", "Un efecto tiene {} emisores como mucho."), MaxParticleEmitters)
                                         : FString();
                switch (Action)
                {
                case EEffectAction::AddEmitter: return Full;
                case EEffectAction::Duplicate: return NeedEmitter.IsEmpty() ? Full : NeedEmitter;
                case EEffectAction::Delete:
                case EEffectAction::ToggleEnabled:
                case EEffectAction::EditDetails: return NeedEmitter;
                case EEffectAction::MoveEarlier:
                    return !NeedEmitter.IsEmpty() ? NeedEmitter : Index == 0 ? FARO_TEXT("Particulas", "YaPrimero", "Ya es el primer emisor.").ToString() : FString();
                case EEffectAction::MoveLater:
                    return !NeedEmitter.IsEmpty()                      ? NeedEmitter
                           : Index == Model.GetEmitterCount() - 1 ? FARO_TEXT("Particulas", "YaUltimo", "Ya es el último emisor.").ToString()
                                                                       : FString();
                case EEffectAction::SpeedUp:
                    return Speeds[Speed] == 100 ? FARO_TEXT("Particulas", "YaNormal", "Ya va a la velocidad normal, que es la máxima.").ToString() : FString();
                case EEffectAction::SpeedDown: return Speed == 0 ? FARO_TEXT("Particulas", "YaLento", "Ya va lo más lento posible.").ToString() : FString();
                case EEffectAction::Undo: return Model.GetUndoLabel().IsEmpty() ? FARO_TEXT("Editor", "NadaQueDeshacer", "No hay nada que deshacer.").ToString() : FString();
                case EEffectAction::Redo: return Model.GetRedoLabel().IsEmpty() ? FARO_TEXT("Editor", "NadaQueRehacer", "No hay nada que rehacer.").ToString() : FString();
                default: return {};
                }
            }

            // Desde una tecla o un botón del panel: si no se puede, se dice por qué.
            void Try(EEffectAction Action)
            {
                const FString Problem = DescribeProblem(Action);
                Problem.IsEmpty() ? Act(Action) : Report(Problem, EAnnounceCue::Error);
            }

            void CommitDetails() const
            {
                if (Context.CommitPendingEdits && Context.DetailsSource == EDetailsSource::Effect)
                {
                    Context.CommitPendingEdits();
                }
            }

            void Act(EEffectAction Action)
            {
                if (!DescribeProblem(Action).IsEmpty())
                {
                    return;
                }
                switch (Action)
                {
                case EEffectAction::New: NewDocument(FString("/Game"), MakeSimple()); break;
                case EEffectAction::NewFire: NewDocument(FString("/Game"), FParticleSystem::MakeFire()); break;
                case EEffectAction::NewSparks: NewDocument(FString("/Game"), FParticleSystem::MakeSparks()); break;
                case EEffectAction::Save: Save(); break;
                case EEffectAction::Check: Check(); break;
                case EEffectAction::AddEmitter: Finish(Model.Add(MakeSimple().Emitters.front())); break;
                case EEffectAction::Duplicate: Finish(Model.Duplicate()); break;
                case EEffectAction::Delete: Finish(Model.Delete()); break;
                case EEffectAction::MoveEarlier: Finish(Model.Move(-1)); break;
                case EEffectAction::MoveLater: Finish(Model.Move(1)); break;
                case EEffectAction::ToggleEnabled: Finish(Model.ToggleEnabled()); break;
                case EEffectAction::EditDetails:
                    Context.DetailsSource = EDetailsSource::Effect;
                    Context.ShowPanel(EEditorPanelId::Details);
                    // El título de Detalles no recibe el foco: sin esto no se sabría qué se está editando.
                    {
                        const EEffectModule Module = Model.GetSelection().Module;
                        const FString Name = Model.GetSelected()->Get().Name;
                        ReportLater(FormatText(FARO_TEXT("Particulas", "EnDetalles", "Detalles de {}."),
                                               Module == EEffectModule::General ? Name : FString::Printf("{}, {}", Name, GetEffectModuleName(Module))));
                    }
                    break;
                case EEffectAction::Describe: Report(Model.DescribeSelection()); break;
                case EEffectAction::DescribePreview: Report(FString::Printf("{} {}", DescribeState(), DescribeEffectPreview(Instance))); break;
                case EEffectAction::Undo:
                case EEffectAction::Redo:
                {
                    CommitDetails();
                    const bool bUndo = Action == EEffectAction::Undo;
                    const FString Label = bUndo ? Model.GetUndoLabel() : Model.GetRedoLabel();
                    if (bUndo ? Model.Undo() : Model.Redo())
                    {
                        Refresh();
                        Report(FormatText(bUndo ? FARO_TEXT("Particulas", "Deshecho", "Deshecho: {}.") : FARO_TEXT("Particulas", "Rehecho", "Rehecho: {}."), Label));
                    }
                    break;
                }
                case EEffectAction::SwitchView: SetFocus(GetFocus() == Tree ? Preview : Tree); break;
                case EEffectAction::Play:
                    bPlaying = !bPlaying;
                    UpdateState();
                    Report(DescribeState());
                    break;
                case EEffectAction::Restart:
                    Instance.Restart();
                    Warm();
                    bNeedsFrame = true;
                    Report(FString::Printf("{} {}", FARO_TEXT("Particulas", "Reiniciado", "Efecto reiniciado.").ToString(), DescribeState()));
                    break;
                case EEffectAction::StepForward:
                    // Nunca más deprisa que el tiempo real: el límite de destellos cuenta segundos del efecto.
                    if (const auto Now = std::chrono::steady_clock::now(); Now - LastStep < std::chrono::duration<float>(StepSeconds))
                    {
                        break;
                    }
                    else
                    {
                        LastStep = Now;
                    }
                    if (bPlaying)
                    {
                        bPlaying = false;
                        UpdateState();
                    }
                    Advance(StepSeconds);
                    bNeedsFrame = true;
                    Report(FString::Printf("{} {}", FARO_TEXT("Particulas", "Paso", "Una décima más.").ToString(), DescribeEffectPreview(Instance)));
                    break;
                case EEffectAction::SpeedUp:
                case EEffectAction::SpeedDown:
                    Speed += Action == EEffectAction::SpeedUp ? 1 : -1;
                    UpdateState();
                    Report(FormatText(FARO_TEXT("Particulas", "Velocidad", "Velocidad al {} %."), Speeds[Speed]));
                    break;
                case EEffectAction::ShowReduced:
                    bShowReduced = !bShowReduced;
                    bLastReduced = IsReduced();
                    Instance.Restart();
                    Warm();
                    UpdateState();
                    Report(bShowReduced ? FARO_TEXT("Particulas", "VerReducidas", "Ahora se ve como con animaciones reducidas: menos partículas, más lentas y sin ráfagas.")
                                        : FARO_TEXT("Particulas", "VerNormales", "Ahora se ve con las animaciones completas."));
                    break;
                case EEffectAction::OrbitLeft: Orbit(-OrbitStep, 0.0f); break;
                case EEffectAction::OrbitRight: Orbit(OrbitStep, 0.0f); break;
                case EEffectAction::OrbitUp: Orbit(0.0f, OrbitStep); break;
                case EEffectAction::OrbitDown: Orbit(0.0f, -OrbitStep); break;
                case EEffectAction::ZoomIn:
                case EEffectAction::ZoomOut:
                    Zoom(Action == EEffectAction::ZoomIn);
                    Report(FormatText(FARO_TEXT("Particulas", "Distancia", "Cámara a {} centímetros."), static_cast<int32>(std::lround(Viewport.GetMeshScene().GetOrbit().Distance))));
                    break;
                case EEffectAction::Frame:
                    FrameEffect();
                    Report(FARO_TEXT("Particulas", "Encuadrado", "Se ve el efecto entero, de frente."));
                    break;
                }
            }

            // Tras una orden que cambia la lista: lo que ha hecho, que es lo que se podrá deshacer, y dónde se está ahora.
            void Finish(bool bDone)
            {
                if (bDone)
                {
                    Refresh();
                    const UParticleEmitterObject* const Now = Model.GetSelected();
                    Report(FormatText(FARO_TEXT("Particulas", "Hecho", "{}. Elegido: {}."), Model.GetUndoLabel(),
                                      Now != nullptr ? Now->Get().Name : FARO_TEXT("Particulas", "ElEfecto", "el efecto, ya sin emisores").ToString()));
                }
            }

            void Check() const
            {
                CommitDetails();
                const TArray<FString> Problems = Model.Check();
                if (Problems.empty())
                {
                    Report(FARO_TEXT("Particulas", "SinProblemas", "Sin problemas.").ToString(), EAnnounceCue::Success);
                    return;
                }
                FString All = FormatText(FARO_TEXT("Particulas", "ConProblemas", "Problemas: {}."), Problems.size());
                for (const FString& Problem : Problems)
                {
                    All = FString::Printf("{} {}", All, Problem);
                }
                Report(All, EAnnounceCue::Error); // también están escritos en la descripción
            }

            // --- Documento ----------------------------------------------------------------------------------
            void SetDocument(const FParticleSystem& System, const FGuid& ItemId, const FString& Folder)
            {
                AssetId = ItemId;
                NewFolder = Folder;
                bOpen = true;
                ++Opened;
                // Quien reduce las animaciones la pone en marcha cuando quiera.
                bPlaying = !Theme::ShouldReduceMotion();
                bLastReduced = IsReduced();
                Model.SetSystem(System);
                Context.DetailsSource = EDetailsSource::Effect;
                Refresh(); // antes de recolocar: si el foco pasa al árbol, que lea ya lo nuevo
                UpdateState();
                Relayout(); // con poco sitio, los botones de editar ocupan el de los de empezar
                InvalidateRect(Preview, nullptr, FALSE);
                Context.ShowPanel(GetId());
                if (bRenderer)
                {
                    FrameEffect();
                }
            }

            void NewDocument(const FString& Folder, const FParticleSystem& System)
            {
                if (ConfirmDiscard())
                {
                    SetDocument(System, {}, Folder);
                    ReportLater(FString::Printf("{} {}", FARO_TEXT("Particulas", "Creado", "Efecto nuevo.").ToString(), Model.DescribeSystem()));
                }
            }

            void OpenAsset(const FGuid& ItemId)
            {
                if (bOpen && AssetId == ItemId)
                {
                    Context.ShowPanel(GetId());
                }
                else
                {
                    if (!ConfirmDiscard())
                    {
                        return;
                    }
                    FAsset Asset;
                    FParticleSystem System;
                    FString Error;
                    if (!Context.Assets->Load(ItemId, Asset, Error) || !ReadParticlePayload(Asset.Payload, System, Error))
                    {
                        const FAssetInfo* const Info = Context.Assets->Find(ItemId);
                        ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoAbierto", "No se puede abrir {}: {}"), Info != nullptr ? FString(Info->GetName()) : FString(), Error),
                                    EAnnounceCue::Error);
                        return;
                    }
                    SetDocument(System, ItemId, FString("/Game"));
                }
                ReportLater(FString::Printf("{}. {}", ShownStatus, Model.DescribeSystem()));
            }

            bool Write(const FString& Path, const FGuid& ItemId, FString& OutError) const
            {
                FAsset Asset;
                Asset.Header.Id = ItemId;
                Asset.Header.Type = EAssetType::ParticleSystem;
                Asset.Payload = WriteParticlePayload(Model.GetSystem());
                return Context.Assets->Save(Path, Asset, OutError);
            }

            // Falso si no se ha guardado, también si se ha cancelado al pedir el nombre.
            bool Save()
            {
                CommitDetails(); // lo escrito en Detalles sin pulsar Intro también se guarda
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                if (Info != nullptr)
                {
                    FString Error;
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
                Model.MarkSaved();
                Context.OnAssetsChanged.Broadcast(); // el Content Browser lo enseña, y aquí se actualiza el estado
                ReportLater(FormatText(FARO_TEXT("Editor", "GrafoGuardado", "Guardado {}."), GetAssetName()), EAnnounceCue::Success);
                return true;
            }

            bool SaveWithName()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Particulas", "GuardarTitulo", "Guardar el efecto").ToString();
                Desc.Label = FormatText(FARO_TEXT("Particulas", "GuardarNombre", "Nombre del efecto, en la carpeta {}"), NewFolder);
                Desc.Accept = FARO_TEXT("Editor", "GrafoBtnGuardar", "Guardar").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoGuardarAyuda", "El nombre propuesto vale. Se puede cambiar después en el Content Browser.").ToString();
                const FString Base = FARO_TEXT("Particulas", "NombreBase", "Efecto").ToString();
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
                const HWND Previous = GetFocus();
                const bool bAccepted = RunNameDialog(GetOwner(), Desc, Context.Font);
                ReturnFocus(Previous);
                return bAccepted;
            }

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

            // Verdadero si se puede cambiar de efecto o cerrar el editor sin perder nada que se quiera.
            bool ConfirmDiscard()
            {
                CommitDetails();
                if (!bOpen || !Model.IsModified())
                {
                    return true;
                }
                const HWND Previous = GetFocus();
                const std::wstring Question = FormatText(FARO_TEXT("Editor", "GrafoPreguntaGuardar", "{} tiene cambios sin guardar. ¿Quieres guardarlos?"), GetAssetName()).ToWide();
                const std::wstring Title = FARO_TEXT("Particulas", "GuardarTitulo", "Guardar el efecto").ToString().ToWide();
                const int Answer = MessageBoxW(GetOwner(), Question.c_str(), Title.c_str(), MB_YESNOCANCEL | MB_ICONWARNING);
                ReturnFocus(Previous);
                return Answer == IDNO || (Answer == IDYES && Save());
            }

            HWND Status = nullptr;
            TArray<std::pair<HWND, EEffectAction>> Buttons;
            HWND Tree = nullptr;
            HWND TextLabel = nullptr;
            HWND Text = nullptr;
            HWND Preview = nullptr;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;
            FDelegateHandle AssetsHandle;

            FEffectModel Model;
            uint64 ShownRevision = ~0ull;
            uint64 ShownStructure = ~0ull;
            bool bOpen = false;
            FGuid AssetId;     // sin valor: aún no se ha guardado nunca
            FString NewFolder; // dónde guardar uno nuevo
            uint64 Opened = 0; // cuántos se han abierto
            FString ShownStatus;

            TArray<FEffectRow> TreeRows;
            TArray<HTREEITEM> TreeItems; // uno por fila
            uint64 TreeOpened = 0;
            bool bSyncingTree = false;
            bool bTreeView = true; // de los dos, el último usado: ahí vuelve el foco

            Renderer::FRenderDevice Device;
            Renderer::FShaderLibrary Shaders;
            Renderer::FSceneViewport Viewport;
            bool bRendererTried = false;
            bool bRenderer = false;
            bool bViewFailed = false;
            bool bNeedsFrame = true;
            std::chrono::steady_clock::time_point SettleUntil{};
            FParticleSystemInstance Instance;
            bool bPlaying = false;
            bool bShownPlaying = false; // lo que dice el botón
            bool bShowReduced = false; // ver la versión tranquila aunque aquí no estén reducidas
            bool bLastReduced = false;
            int32 Speed = static_cast<int32>(std::size(Speeds)) - 1;
            bool bDragging = false;
            POINT DragFrom{};
            float DragYaw = 0.0f;
            float DragPitch = 0.0f;
            std::chrono::steady_clock::time_point LastStep{};
        };

        LRESULT CALLBACK PreviewWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(LParam)->lpCreateParams));
            }
            auto* const Panel = reinterpret_cast<FEffectsPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            LRESULT Result = 0;
            if (Panel != nullptr && Panel->HandlePreviewMessage(Message, WParam, LParam, Result))
            {
                return Result;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }

    std::unique_ptr<FEditorPanel> CreateEffectsPanel(FEditorContext& Context) { return std::make_unique<FEffectsPanel>(EEditorPanelId::Effects, Context); }
}
