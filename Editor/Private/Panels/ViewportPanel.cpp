// ViewportPanel.cpp — panel Viewport: la escena dibujada con Direct3D 11.
//
// Estructura de ventanas (y por qué):
//   Superficie (FaroViewportSurface)  — la que recibe el foco, con nombre y descripción UIA y
//   │                                   el marco de foco pintado con GDI en su borde.
//   └─ Imagen (FaroViewportRender)    — ventana hija, metida hacia dentro el grosor del marco,
//                                       donde vive la swap chain. Es transparente al ratón
//                                       (HTTRANSPARENT): los clics llegan a la superficie.
// Con el modelo flip, lo que GDI pinte encima de una swap chain no se ve; por eso el marco de
// foco va en la superficie, alrededor de la imagen, y nunca encima de ella.
//
// El panel tiene su propio FRenderDevice: por ahora es el único que dibuja en el editor. Si
// Direct3D no arranca, el panel sigue siendo un elemento enfocable que explica el problema.
//
// Cámara (04B): muestra Content/Meshes/Muestra.gltf con una cámara en órbita. Teclado y ratón
// hacen lo mismo: flechas = arrastrar con el botón izquierdo, Re Pág/Av Pág = rueda. Las teclas
// son órdenes del registro (contexto "Viewport", menú Ver > Cámara del viewport, paleta) y
// llegan aquí por FEditorContext::ViewportCamera; el ratón se trata en la propia superficie.
//
// Modos visuales (04C): se guardan en las preferencias del editor y se traducen aquí a
// FSceneStyle en cada fotograma (RenderNow). Con anti-parpadeo, tras cada cambio se siguen
// dibujando fotogramas un rato para que el fundido gradual llegue a la imagen final.
//
// Edición con ratón (06A), al estilo de Unreal:
//   - Botón izquierdo: clic selecciona (Ctrl+clic añade o quita), arrastrar en el vacío traza un
//     recuadro de selección y arrastrar un asa del gizmo mueve, rota o escala la selección.
//   - Botón derecho mantenido: mirar alrededor y volar con W, A, S, D (Q y E bajan y suben; la
//     rueda cambia la velocidad). Un clic derecho sin mover abre el menú contextual.
//   - Alt + izquierdo orbita, botón central (o Alt + central) desplaza, Alt + derecho acerca y
//     aleja, la rueda acerca. Esc cancela cualquier arrastre (un gizmo devuelve el actor a su sitio).
// Lo que se hace con ratón también es una orden del registro (Editar, Actores, menú contextual,
// paleta). La selección se hace con el búfer de identificadores (FPickingPass) y los gizmos y la
// caja de selección se dibujan como superposición (Viewport/Gizmo.h); al soltar se anuncia el
// resultado.
//
// Edición solo con teclado (06B): Tab/Mayús+Tab recorren los actores (por distancia o nombre)
// y dejan salir el foco tras el último; Ctrl+F busca por nombre; flechas y Re Pág/Av Pág dan un
// paso en X, Y, Z con el gizmo activo (Ctrl, paso fino); Ctrl+T abre la transformación exacta;
// Alt+flechas orbitan alrededor de la selección; Ctrl+D duplica, Ctrl+G agrupa, Fin apoya en el
// suelo y Mayús+Fin en la superficie de debajo. La lógica pura está en Viewport/KeyboardEdit.h.
//
// La escena para quien no la ve (06C): la superficie es un fragmento raíz UIA
// (AccessibilityKit::FAccessibleScene) con un hijo por actor, en el orden de Tab, con nombre,
// tipo, dirección respecto a la cámara, rectángulo en pantalla y patrón de selección; el panel
// es su ISceneItemSource. Ctrl+Mayús+D describe la escena y Ctrl+Mayús+I la selección (textos en
// Viewport/SceneDescription.h). Sonidos opcionales con Audio::FAudioEngine: tono al saltar de
// rejilla, aviso de solape y un tono situado que dice dónde está lo seleccionado.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <string>
#include <unordered_map>
#include <windowsx.h>

#include "AccessibleControls.h"
#include "AccessibleScene.h"
#include "Assets/AssetMesh.h"
#include "Assets/AssetRegistry.h"
#include "Assets/SoundLibrary.h"
#include "AudioEngine.h"
#include "Components/ActorComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CameraComponent.h"
#include "Components/SonarComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Content/ContentModel.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CameraActor.h"
#include "Dialogs/AssetPickerDialog.h"
#include "Dialogs/FindActorDialog.h"
#include "Dialogs/TransformDialog.h"
#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/World.h"
#include "Paths.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorPreferences.h"
#include "Preferences/EditorTheme.h"
#include "SceneViewport.h"
#include "SystemSettings.h"
#include "Outliner/OutlinerModel.h"
#include "Sound/SoundEdit.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/ViewportStyle.h"
#include "Viewport/CollisionView.h"
#include "Viewport/EditorWorld.h"
#include "Viewport/Gizmo.h"
#include "Viewport/KeyboardEdit.h"
#include "Viewport/SceneDescription.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t SurfaceClassName[] = L"FaroViewportSurface";
        constexpr wchar_t RenderClassName[] = L"FaroViewportRender";
        constexpr wchar_t RenderOwnerProp[] = L"FaroViewportPanel";

        // Pasos de cámara: los mismos para teclado, menú y paleta.
        constexpr float OrbitYawStep = 15.0f;   // grados por pulsación
        constexpr float OrbitPitchStep = 10.0f;
        constexpr float ZoomStep = 0.85f;       // factor por pulsación o por muesca de la rueda
        constexpr float DragDegreesPerPixel = 0.4f;
        // La rueda gira a saltos rápidos: se anuncia la distancia cuando deja de moverse.
        constexpr UINT_PTR WheelAnnounceTimer = 1;
        constexpr UINT WheelAnnounceDelayMs = 300;
        // Edición con ratón (06A).
        constexpr float DefaultFlySpeed = 600.0f;    // cm/s volando con el botón derecho
        constexpr float FlyDegreesPerPixel = 0.25f;
        constexpr float DollyPerPixel = 0.01f;       // Alt + derecho: factor de acercamiento por píxel
        constexpr int PickSearchRadius = 4;          // píxeles alrededor del clic si justo debajo no hay nada
        constexpr size_t MaxNamesSpoken = 5;         // nombres que se leen de una selección grande

        // Ratón (y Esc o Alt durante un gesto) sobre la superficie. Definida tras el panel.
        bool HandleSurfaceMouse(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult);

        // Superficie enfocable. Guarda su FAccessibleScene en GWLP_USERDATA.
        LRESULT CALLBACK SurfaceWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            auto* Root = reinterpret_cast<AccessibilityKit::FAccessibleScene*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            intptr_t UiaResult = 0;
            if (Root != nullptr && Root->HandleMessage(Message, WParam, LParam, UiaResult))
            {
                return UiaResult;
            }
            LRESULT MouseResult = 0;
            if (HandleSurfaceMouse(Window, Message, WParam, LParam, MouseResult))
            {
                return MouseResult;
            }
            switch (Message)
            {
            case WM_GETDLGCODE:
                // Las flechas son de la vista. Tab es una orden del registro (recorre los actores)
                // que deja salir el foco tras el último: nunca hay trampa de foco.
                return DLGC_WANTARROWS | DLGC_WANTCHARS;
            case WM_SETFOCUS:
            case WM_KILLFOCUS:
                InvalidateRect(Window, nullptr, TRUE);
                break;
            case WM_PAINT:
            {
                PAINTSTRUCT Paint;
                HDC Dc = BeginPaint(Window, &Paint);
                RECT Client;
                GetClientRect(Window, &Client);
                FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
                if (GetFocus() == Window)
                {
                    // Foco visible del grosor elegido en preferencias (≥ 3 px a 100 %).
                    Theme::DrawFocusFrame(Dc, Client, Theme::GetFocusThickness(Window));
                }

                // Solo hay texto pintado si Direct3D no arrancó (si arrancó, la imagen lo tapa).
                const auto* Text = static_cast<const wchar_t*>(GetPropW(Window, L"FaroMessage"));
                Text = Text != nullptr ? Text : L"";
                SetBkMode(Dc, TRANSPARENT);
                SetTextColor(Dc, Theme::GetColor(EThemeColor::WindowText));
                HGDIOBJ OldFont = SelectObject(Dc, reinterpret_cast<HFONT>(GetPropW(Window, L"FaroFont")));
                // Varias líneas centradas: con texto grande o panel estrecho no se recorta nada.
                const int Margin = Theme::GetFocusThickness(Window) * 3;
                RECT TextRect{Client.left + Margin, Client.top + Margin, Client.right - Margin, Client.bottom - Margin};
                RECT Measure = TextRect;
                DrawTextW(Dc, Text, -1, &Measure, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
                const int Offset = std::max(0, static_cast<int>((TextRect.bottom - TextRect.top) - (Measure.bottom - Measure.top)) / 2);
                TextRect.top += Offset;
                DrawTextW(Dc, Text, -1, &TextRect, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
                SelectObject(Dc, OldFont);
                EndPaint(Window, &Paint);
                return 0;
            }
            case WM_SETFONT:
                SetPropW(Window, L"FaroFont", reinterpret_cast<HANDLE>(WParam));
                if (LOWORD(LParam) != 0)
                {
                    InvalidateRect(Window, nullptr, TRUE);
                }
                return 0;
            case WM_NCDESTROY:
                RemovePropW(Window, L"FaroFont");
                RemovePropW(Window, L"FaroMessage");
                break;
            default:
                break;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }

        bool RegisterWindowClass(const wchar_t* Name, WNDPROC Procedure)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.style = CS_HREDRAW | CS_VREDRAW;
            Class.lpfnWndProc = Procedure;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.lpszClassName = Name;
            return RegisterClassExW(&Class) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
        }

        class FViewportPanel final : public FEditorPanel, public AccessibilityKit::ISceneItemSource
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FViewportPanel() override
            {
                // Orden: primero lo que usa el dispositivo, luego el dispositivo (que informa en el
                // registro de cualquier objeto COM que siga vivo).
                Context.ViewportCamera = nullptr;
                Context.HasViewportCamera = nullptr;
                Context.IsViewportOrthographic = nullptr;
                Context.IsViewportViewActive = nullptr;
                Context.RedrawViewport = nullptr;
                Context.DescribeViewportPerformance = nullptr;
                Context.ViewportEdit = nullptr;
                Context.CanViewportEdit = nullptr;
                Context.IsViewportEditChecked = nullptr;
                Context.IsViewportCapturingInput = nullptr;
                Context.GetSelectedActors = nullptr;
                Context.OnActorEdited = nullptr;
                Context.SelectActors = nullptr;
                Context.World = nullptr;
                Context.History = nullptr;
                Context.SaveLevel = nullptr;
                Context.ConfirmCloseLevel = nullptr;
                Context.GoToHistory = nullptr;
                Context.PlaceActorOfClass = nullptr;
                Context.RefreshSequencePreview = nullptr;
                Context.AddCameraAtView = nullptr;
                Context.HoldLevel = nullptr;
                Context.HostPlayView = nullptr;
                Context.ReleaseLevel = nullptr;
                Context.OnGameCodeReloaded.Remove(GameReloadedHandle);
                // La raíz UIA deja de preguntar a este panel antes de que desaparezcan los actores.
                if (Surface != nullptr && IsWindow(Surface))
                {
                    SetWindowLongPtrW(Surface, GWLP_USERDATA, 0);
                }
                SurfaceRoot.reset();
                EditorWorld.Shutdown();
                Viewport.Shutdown();
                Shaders.Shutdown();
                Device.Shutdown();
                if (RenderWindow != nullptr && IsWindow(RenderWindow))
                {
                    RemovePropW(RenderWindow, RenderOwnerProp);
                }
                if (Surface != nullptr && IsWindow(Surface))
                {
                    RemovePropW(Surface, RenderOwnerProp);
                    SetWindowLongPtrW(Surface, GWLP_USERDATA, 0);
                    RemovePropW(Surface, L"FaroMessage");
                }
            }

            DWORD Tick(double DeltaSeconds) override
            {
                if (!Viewport.IsReady() && !bRendererStarted)
                {
                    return INFINITE;
                }
                // La recarga de shaders necesita despertar el bucle aunque no haya animación.
                const DWORD IdleWait = Renderer::FShaderLibrary::IsHotReloadAvailable() ? 500u : INFINITE;
                if (Shaders.PollHotReload() > 0)
                {
                    bNeedsFrame = true;
                }
                // Con el mundo del editor nada gira solo: los actores están quietos hasta que se editan.
                const bool bAnimate = !Theme::ShouldReduceMotion() && !Context.bViewportAnimationPaused && !EditorWorld.IsActive();
                if (bAnimate != bLastAnimate || Context.bViewportAnimationPaused != bLastPaused)
                {
                    bLastAnimate = bAnimate;
                    bLastPaused = Context.bViewportAnimationPaused;
                    bNeedsFrame = true;
                    UpdateDescription();
                }
                // Panel oculto (otra pestaña) o fuera de pantalla: no se gasta GPU.
                if (!IsWindowVisible(bViewFailed ? Surface : RenderWindow))
                {
                    return IdleWait;
                }
                const bool bFlying = TickFly(DeltaSeconds);
                Viewport.Tick(DeltaSeconds, bAnimate);
                // Anti-parpadeo: tras un cambio, la imagen tarda en llegar a su valor final (el
                // brillo sube o baja de forma gradual); se dibuja sin parar hasta que el
                // post-proceso diga que llegó (con un tope por si algo fallara).
                const bool bSettling = Viewport.IsAntiFlickerSettling() && std::chrono::steady_clock::now() < SettleUntil;
                if (bAnimate || bNeedsFrame || bViewFailed || bSettling)
                {
                    const Renderer::EPresentResult Result = RenderNow(bNeedsFrame || bAnimate);
                    if (Result == Renderer::EPresentResult::Occluded)
                    {
                        return 100; // tapada: se comprueba de vez en cuando sin quemar CPU
                    }
                    SetViewFailed(Result == Renderer::EPresentResult::Failed);
                    if (bViewFailed)
                    {
                        return 500; // sin dispositivo: el viewport reintenta cada pocos segundos
                    }
                }
                // Volando se sigue leyendo el teclado en cada vuelta del bucle.
                return (bAnimate || bSettling) ? 0u : (bFlying ? 10u : IdleWait);
            }

            // La llama la ventana de imagen en WM_PAINT y WM_SIZE (también dentro de bucles modales,
            // como al arrastrar un separador, cuando el Tick no corre).
            // bContentChanged: la imagen cambia (no es solo un paso más del fundido). WM_PAINT y
            // WM_SIZE llegan aquí con true; así ningún camino deja el fundido a medias.
            Renderer::EPresentResult RenderNow(bool bContentChanged = true)
            {
                if (bContentChanged)
                {
                    Viewport.RestartAntiFlickerSettle();
                    SettleUntil = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                }
                bNeedsFrame = false;
                // Durante la vista previa de una cinemática, desde la cámara de su corte (13D). El foco, a la distancia de la órbita.
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                if (Context.SequenceCamera)
                {
                    Scene.SetExternalView(*Context.SequenceCamera, Context.SequenceCamera->Position + Context.SequenceCamera->GetForward() * Scene.GetOrbit().Distance, 0.0f);
                }
                else
                {
                    Scene.ClearExternalView();
                }
                BuildOverlay();
                return Viewport.RenderFrame(MakeStyle(), true);
            }

            [[nodiscard]] Renderer::FSceneStyle MakeStyle() const { return MakeViewportStyle(Context); }

            void OnRenderResized(uint32 Width, uint32 Height)
            {
                Viewport.Resize(Width, Height);
                bNeedsFrame = true;
            }

        protected:
            void OnCreate() override
            {
                RegisterWindowClass(SurfaceClassName, SurfaceWindowProc);
                RegisterWindowClass(RenderClassName, RenderWindowProc);
                const FString Name = FARO_TEXT("Editor", "ViewportNombre", "Vista de la escena").ToString();
                Surface = CreateChild(SurfaceClassName, WS_TABSTOP | WS_CLIPCHILDREN, 0, 100, FString(), Name);
                AccessibilityKit::SetContextHelp(
                    Surface, FARO_TEXT("Editor", "AyudaViewport",
                                       "Vista 3D del nivel del editor: faros de muestra que se pueden seleccionar, mover, rotar y "
                                       "escalar. Con el ratón: clic para seleccionar, Ctrl+clic para añadir o quitar, arrastrar en "
                                       "el vacío para seleccionar con un recuadro y arrastrar las asas del gizmo para transformar. "
                                       "W, E y R eligen mover, rotar o escalar; L alterna ejes del mundo o del actor; G el ajuste a "
                                       "rejilla. Botón derecho mantenido para mirar y volar con W, A, S, D, Q y E; Alt con el botón "
                                       "izquierdo orbita, el botón central desplaza y la rueda acerca. F encuadra la selección, "
                                       "Insertar crea un actor, Supr elimina la selección, Ctrl+A selecciona todo, N y Mayús+N recorren los "
                                       "actores uno a uno y Esc quita la selección. Solo con teclado: Tab y Mayús+Tab recorren los actores "
                                       "(tras el último, el foco sale de la vista), Ctrl+F busca un actor por nombre, las flechas mueven la "
                                       "selección en X e Y y Re Pág y Av Pág en Z (con Ctrl, un paso fino; con el gizmo de rotar o escalar, "
                                       "giran o escalan en ese eje), Ctrl+T abre la transformación exacta, Ctrl+D duplica, Ctrl+G agrupa, "
                                       "Ctrl+Mayús+G desagrupa, Fin apoya en el suelo y Mayús+Fin en la superficie de debajo. Cámara: "
                                       "Alt+flechas orbitan alrededor de la selección, Alt+Re Pág y Alt+Av Pág acercan y alejan, "
                                       "Ctrl+Mayús+flechas desplazan, Mayús+flechas miran alrededor, Alt+1 a Alt+7 eligen la vista, P cambia "
                                       "la proyección, Inicio restablece la cámara e I dice qué se ve. Sin nada seleccionado, las flechas "
                                       "mueven la cámara. Ctrl+Mayús+D describe la escena (cuántos actores hay y dónde está cada uno "
                                       "respecto a la cámara) y Ctrl+Mayús+I la selección (tipo, transformación, tamaño, componentes y "
                                       "solapes). El navegador de objetos del lector de pantalla lista los actores y permite "
                                       "seleccionarlos. Las mismas órdenes están en los menús Editar, Actores y Ver, en el menú "
                                       "contextual (clic derecho sin mover o Mayús+F10) y en la paleta. Esc vuelve aquí desde cualquier panel.")
                                 .ToString());
                SurfaceRoot = std::make_unique<AccessibilityKit::FAccessibleScene>(Surface, *this);
                SurfaceRoot->SetName(Name);
                SurfaceRoot->SetLocalizedType(FARO_TEXT("Editor", "ViewportTipoUia", "escena 3D").ToString());
                SetWindowLongPtrW(Surface, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(SurfaceRoot.get()));

                RenderWindow = CreateWindowExW(0, RenderClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, Surface, nullptr,
                                               GetModuleHandleW(nullptr), nullptr);
                // Ningún elemento sin nombre: aunque no reciba el foco, aparece en el árbol UIA.
                AccessibilityKit::SetAccessibleName(RenderWindow,
                                                    FARO_TEXT("Editor", "ViewportImagen", "Imagen de la escena").ToString());
                SetPropW(RenderWindow, RenderOwnerProp, this);
                SetPropW(Surface, RenderOwnerProp, this);

                const std::filesystem::path MeshPath = FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf";
                bRendererStarted = Device.Initialize() && Shaders.Initialize(Device) &&
                                   Viewport.Initialize(Device, Shaders, RenderWindow, 1, 1, MeshPath);
                if (!bRendererStarted)
                {
                    ShowWindow(RenderWindow, SW_HIDE);
                    MessageText = FARO_TEXT("Editor", "ViewportSinD3D",
                                            "No se pudo iniciar Direct3D 11: la vista 3D no está disponible. El motivo está en el "
                                            "registro de salida.")
                                      .ToString()
                                      .ToWide();
                    SetPropW(Surface, L"FaroMessage", const_cast<wchar_t*>(MessageText.c_str()));
                }
                Shaders.OnShaderReloaded.Add([this](const FString&, bool bSuccess, const FString& Message) {
                    Context.Announce({.Text = Message,
                                      .Importance = bSuccess ? AccessibilityKit::EAnnounceImportance::Normal
                                                             : AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .Cue = bSuccess ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Error,
                                      .ActivityId = "Faro.Shaders"});
                });
                Device.OnDeviceRestored.Add([this] {
                    bNeedsFrame = true;
                    Context.Announce({.Text = FARO_TEXT("Editor", "DispositivoRecuperado",
                                                        "La tarjeta gráfica se reinició; la vista 3D se ha recuperado.")
                                                  .ToString(),
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .Cue = AccessibilityKit::EAnnounceCue::Warning,
                                      .ActivityId = "Faro.Dispositivo"});
                });
                Context.ViewportCamera = [this](EViewportCameraAction Action) { OnCameraAction(Action); };
                Context.HasViewportCamera = [this] { return !bHeld && bRendererStarted && !bViewFailed && Viewport.IsShowingMesh(); };
                Context.IsViewportOrthographic = [this] {
                    return Viewport.GetMeshScene().GetProjection() == Renderer::ECameraProjection::Orthographic;
                };
                Context.IsViewportViewActive = [this](EViewportCameraAction Action) {
                    return Context.HasViewportCamera && Context.HasViewportCamera() &&
                           Viewport.GetMeshScene().GetViewPreset() == ToViewPreset(Action);
                };
                Context.RedrawViewport = [this] {
                    bNeedsFrame = true;
                    UpdateDescription();
                };
                Context.DescribeViewportPerformance = [this] { return MeasurePerformance(); };
                Context.ViewportEdit = [this](EViewportEditAction Action) { OnEditAction(Action); };
                Context.CanViewportEdit = [this](EViewportEditAction Action) { return CanEdit(Action); };
                Context.IsViewportEditChecked = [this](EViewportEditAction Action) { return IsEditChecked(Action); };
                Context.IsViewportCapturingInput = [this] { return MouseOp != EMouseOp::None; };
                Context.GetSelectedActors = [this] {
                    return HasWorld() ? EditorWorld.GetSelection().Get() : TArray<AActor*>{};
                };
                Context.SelectActors = [this](const TArray<AActor*>& Actors) {
                    if (HasWorld() && MouseOp == EMouseOp::None)
                    {
                        EditorWorld.GetSelection().Set(Actors);
                        TraversalActor = EditorWorld.GetSelection().GetPrimary();
                        HoverAxis = EGizmoAxis::None;
                        bNeedsFrame = true;
                        UpdateDescription();
                        Context.SetStatus(DescribeSelection(), false);
                    }
                };
                Context.OnActorEdited = [this] {
                    if (HasWorld())
                    {
                        SyncScene();
                        UpdateDescription();
                    }
                };
                Context.GoToHistory = [this](int32 Position) { GoToHistory(Position); };
                Context.PlaceAsset = [this](const FGuid& Asset, std::optional<POINT> Screen) { PlaceAsset(Asset, Screen); };
                Context.PlaceActorOfClass = [this](const UClass& Class) { PlaceActorOfClass(Class); };
                // Cinemáticas (13D): sus actores prestados se dibujan donde estén, y se devuelven antes de cualquier cambio.
                Context.RefreshSequencePreview = [this]
                {
                    if (HasWorld())
                    {
                        SyncScene();
                    }
                };
                Context.AddCameraAtView = [this] { return AddCameraAtView(); };
                History.SetBeforeAccess(
                    [this]
                    {
                        if (Context.EndSequencePreview)
                        {
                            Context.EndSequencePreview();
                        }
                    });
                // Los actores del juego son otros objetos con los mismos nombres (11A).
                GameReloadedHandle = Context.OnGameCodeReloaded.Add([this] {
                    if (HasWorld())
                    {
                        // Los que esperaban a que hubiera código (14A). No es un cambio: ya estaban en el archivo.
                        const bool bModified = IsLevelModified();
                        EditorWorld.LoadUnresolved();
                        SavedRevision = bModified ? SavedRevision : History.GetRevision();
                        TraversalActor = EditorWorld.GetSelection().GetPrimary();
                        HoverAxis = EGizmoAxis::None;
                        SyncScene();
                        bNeedsFrame = true;
                        UpdateDescription();
                    }
                });
                Context.IsOverViewport = [this](POINT Screen) {
                    const HWND Window = WindowFromPoint(Screen);
                    return HasWorld() && (Window == Surface || Window == RenderWindow);
                };
                Context.HoldLevel = [this](FEditorContext::FHeldLevel& Out) { return HoldLevel(Out); };
                Context.HostPlayView = [this](HWND View) { HostPlayView(View); };
                Context.ReleaseLevel = [this] { ReleaseLevel(); };
                Context.OnAssetsChanged.Add([this] {
                    if (bHeld)
                    {
                        bAssetsStale = true; // al terminar la partida
                        return;
                    }
                    ReloadMeshes();
                });
                if (bRendererStarted && Viewport.IsShowingMesh())
                {
                    StartEditorWorld();
                }
                bLastAnimate = !Theme::ShouldReduceMotion();
                UpdateDescription();
            }

        public:
            // Órdenes de cámara (teclado, menú, paleta) y ratón: todo pasa por aquí.
            void OnCameraAction(EViewportCameraAction Action)
            {
                if (!Context.HasViewportCamera || !Context.HasViewportCamera())
                {
                    return;
                }
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                Renderer::FOrbitCamera& Orbit = Scene.GetOrbit();
                // Atajo con Alt (orbitar, acercar, vistas): al soltar Alt no debe abrirse la barra de menús.
                if (GetKeyState(VK_MENU) < 0)
                {
                    bAltGesture = true;
                }
                // Orbitar y acercar giran alrededor de la selección (06B), no del último punto mirado.
                if (Action <= EViewportCameraAction::ZoomOut)
                {
                    CenterOrbitOnSelection();
                }
                FString Text;
                switch (Action)
                {
                // Subir el yaw de la órbita lleva la cámara hacia su izquierda (rodea el objeto en
                // sentido antihorario visto desde arriba); por eso "a la izquierda" suma.
                case EViewportCameraAction::OrbitLeft:
                    Orbit.Orbit(OrbitYawStep, 0.0f);
                    break;
                case EViewportCameraAction::OrbitRight:
                    Orbit.Orbit(-OrbitYawStep, 0.0f);
                    break;
                case EViewportCameraAction::OrbitUp:
                    Orbit.Orbit(0.0f, OrbitPitchStep);
                    break;
                case EViewportCameraAction::OrbitDown:
                    Orbit.Orbit(0.0f, -OrbitPitchStep);
                    break;
                case EViewportCameraAction::ZoomIn:
                    Orbit.Zoom(ZoomStep);
                    break;
                case EViewportCameraAction::ZoomOut:
                    Orbit.Zoom(1.0f / ZoomStep);
                    break;
                case EViewportCameraAction::ToggleProjection:
                {
                    const bool bOrtho = Scene.GetProjection() != Renderer::ECameraProjection::Orthographic;
                    Scene.SetProjection(bOrtho ? Renderer::ECameraProjection::Orthographic : Renderer::ECameraProjection::Perspective);
                    Text = bOrtho ? FARO_TEXT("Editor", "CamaraOrtografica", "Proyección ortográfica.").ToString()
                                  : FARO_TEXT("Editor", "CamaraPerspectiva", "Proyección en perspectiva.").ToString();
                    break;
                }
                case EViewportCameraAction::Reset:
                    Scene.ResetCamera();
                    if (HasWorld())
                    {
                        FrameActors(EditorWorld.GetAllActors()); // conserva el ángulo de tres cuartos
                    }
                    Text = FARO_TEXT("Editor", "CamaraRestablecida", "Cámara restablecida.").ToString();
                    break;
                case EViewportCameraAction::Describe:
                    break;
                // Pasos de teclado equivalentes al ratón: una décima de la vista al desplazar y los
                // mismos grados que al orbitar al mirar (FlyLook y Pan reciben píxeles de ratón).
                case EViewportCameraAction::PanLeft:
                case EViewportCameraAction::PanRight:
                case EViewportCameraAction::PanUp:
                case EViewportCameraAction::PanDown:
                {
                    const float Step = static_cast<float>(std::max<uint32>(Viewport.GetHeight(), 1)) * 0.1f;
                    Pan({Action == EViewportCameraAction::PanLeft ? Step : (Action == EViewportCameraAction::PanRight ? -Step : 0.0f),
                         Action == EViewportCameraAction::PanUp ? Step : (Action == EViewportCameraAction::PanDown ? -Step : 0.0f)});
                    break;
                }
                case EViewportCameraAction::LookLeft:
                    FlyLook({-OrbitYawStep / FlyDegreesPerPixel, 0.0f});
                    break;
                case EViewportCameraAction::LookRight:
                    FlyLook({OrbitYawStep / FlyDegreesPerPixel, 0.0f});
                    break;
                case EViewportCameraAction::LookUp:
                    FlyLook({0.0f, -OrbitPitchStep / FlyDegreesPerPixel});
                    break;
                case EViewportCameraAction::LookDown:
                    FlyLook({0.0f, OrbitPitchStep / FlyDegreesPerPixel});
                    break;
                case EViewportCameraAction::ViewPerspective:
                case EViewportCameraAction::ViewTop:
                case EViewportCameraAction::ViewFront:
                case EViewportCameraAction::ViewSide:
                case EViewportCameraAction::ViewBottom:
                case EViewportCameraAction::ViewBack:
                case EViewportCameraAction::ViewLeft:
                    Scene.SetViewPreset(ToViewPreset(Action));
                    Text = ViewPresetName(ToViewPreset(Action));
                    break;
                }
                bNeedsFrame = true;
                UpdateDescription();
                if (!Text.IsEmpty())
                {
                    Text = FString::Printf("{} {}", Text, DescribeCamera());
                }
                else
                {
                    Text = DescribeCamera();
                }
                if (Action == EViewportCameraAction::Describe)
                {
                    Text = HasWorld() ? FString::Printf("{} {} {}", DescribeLevel(), DescribeSelection(), Text)
                                      : FString::Printf("{} {}", DescribeMesh(), Text);
                }
                AnnounceCameraText(Text);
            }

            // Importancia normal: es la respuesta directa a una tecla, y con la verbosidad por
            // defecto debe oírse. Orbitar y acercar repiten al mantener la tecla; MostRecent con la
            // misma actividad hace que el lector interrumpa y diga solo la posición más reciente.
            void AnnounceCameraText(const FString& Text)
            {
                Context.Announce({.Text = Text,
                                  .Importance = AccessibilityKit::EAnnounceImportance::Normal,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .ActivityId = "Faro.CamaraViewport"});
            }

            void OnMouseWheel(int Delta)
            {
                if (MouseOp == EMouseOp::Fly && Delta != 0)
                {
                    // Volando, la rueda cambia la velocidad (como en Unreal), no la distancia.
                    FlySpeed = FMath::Clamp(FlySpeed * std::pow(1.25f, static_cast<float>(Delta) / WHEEL_DELTA), 50.0f, 20000.0f);
                    AnnounceCameraText(FormatText(FARO_TEXT("Editor", "VelocidadVuelo", "Velocidad de vuelo: {} metros por segundo."),
                                                  FormatNumber(FlySpeed / 100.0f)));
                    return;
                }
                if (Context.HasViewportCamera && Context.HasViewportCamera() && Delta != 0)
                {
                    // Rueda hacia delante (positiva) acerca, como en la mayoría de visores 3D.
                    Viewport.GetMeshScene().GetOrbit().Zoom(std::pow(ZoomStep, static_cast<float>(Delta) / WHEEL_DELTA));
                    bNeedsFrame = true;
                    UpdateDescription();
                    // Se reinicia en cada muesca: el anuncio llega una vez, al parar la rueda.
                    SetTimer(Surface, WheelAnnounceTimer, WheelAnnounceDelayMs, nullptr);
                }
            }

            void OnWheelSettled()
            {
                KillTimer(Surface, WheelAnnounceTimer);
                if (Context.HasViewportCamera && Context.HasViewportCamera())
                {
                    AnnounceCameraText(DescribeCamera());
                }
            }

            // =====================================================================================
            // Edición con ratón (06A)
            // =====================================================================================
            enum class EMouseOp : uint8
            {
                None,
                Pending, // botón izquierdo pulsado en el vacío: clic o, si se mueve, recuadro
                Box,
                Gizmo,
                Orbit,
                Pan,
                Dolly,
                Fly,
            };

            [[nodiscard]] bool HasWorld() const noexcept
            {
                return !bHeld && bRendererStarted && !bViewFailed && EditorWorld.IsActive() && Viewport.IsShowingMesh();
            }

            void ReloadMeshes()
            {
                // Un material o una textura también cambian la malla que los usa: se releen todas las usadas.
                for (const std::string& Key : LoadedMeshes)
                {
                    Viewport.GetMeshScene().RemoveMesh(Key);
                }
                LoadedMeshes.clear();
                FailedMeshes.clear();
                if (HasWorld())
                {
                    SyncScene();
                    bNeedsFrame = true;
                    UpdateDescription();
                }
            }

            // --- Jugar en el editor (14B) --------------------------------------------------------------

            bool HoldLevel(FEditorContext::FHeldLevel& Out)
            {
                if (bHeld || !EditorWorld.IsActive() || MouseOp != EMouseOp::None)
                {
                    return false;
                }
                if (Context.CommitPendingEdits)
                {
                    Context.CommitPendingEdits();
                }
                if (Context.EndSequencePreview)
                {
                    Context.EndSequencePreview(); // mueve los actores, y esas posiciones no son del nivel
                }
                Out.Level = UWorld::SaveLevelToJson(*EditorWorld.GetWorld()->GetPersistentLevel());
                Out.Missing = static_cast<int32>(EditorWorld.GetUnresolvedCount());
                Out.Camera = Viewport.GetMeshScene().GetOrbit();
                bHeld = true;
                Context.bPlaying = true;
                Context.World = nullptr;
                Context.History = nullptr;
                MessageText = FARO_TEXT("Juego", "NivelEnEspera", "El nivel está en espera mientras se prueba el juego. Al terminar vuelve como estaba.").ToString().ToWide();
                SetPropW(Surface, L"FaroMessage", const_cast<wchar_t*>(MessageText.c_str()));
                ShowWindow(RenderWindow, SW_HIDE);
                InvalidateRect(Surface, nullptr, TRUE);
                UpdateDescription();
                return true;
            }

            // La vista de juego ocupa el sitio de la de edición. Si el foco estaba en esta, pasa a la otra.
            void HostPlayView(HWND View)
            {
                PlayWindow = View;
                Relayout();
                SetFocus(View);
                ShowWindow(Surface, SW_HIDE);
            }

            void ReleaseLevel()
            {
                if (!bHeld)
                {
                    return;
                }
                bHeld = false;
                Context.bPlaying = false;
                Context.World = &EditorWorld;
                Context.History = &History;
                PlayWindow = nullptr;
                if (!bViewFailed)
                {
                    MessageText.clear();
                    SetPropW(Surface, L"FaroMessage", const_cast<wchar_t*>(MessageText.c_str()));
                    ShowWindow(RenderWindow, bRendererStarted ? SW_SHOW : SW_HIDE);
                }
                ShowWindow(Surface, SW_SHOW);
                if (bAssetsStale)
                {
                    bAssetsStale = false;
                    ReloadMeshes();
                }
                bNeedsFrame = true;
                InvalidateRect(Surface, nullptr, TRUE);
                UpdateDescription();
            }

            void StartEditorWorld()
            {
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                FString Text;
                FJsonValue Json;
                bLevelReadable = FVirtualFileSystem::Get().ReadTextFile(Context.LevelPath.View(), Text) && FJsonValue::Parse(Text.View(), Json, &LevelProblem) &&
                                 EditorWorld.LoadLevel(Json, LevelProblem);
                if (!bLevelReadable)
                {
                    FARO_LOG(LogEditor, Error, "No se pudo abrir el nivel {}. {}", Context.LevelPath, LevelProblem);
                    Context.NotifyWhenReady(
                        {.Text = FARO_TEXT("Proyecto", "NivelNoAbre", "No se ha podido abrir el nivel del proyecto. El archivo no se tocará, y lo que cambies en la vista no se podrá guardar. El motivo está en el Output Log.").ToString(),
                         .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = AccessibilityKit::EAnnounceCue::Error,
                         .ActivityId = "Faro.Nivel"});
                    if (!EditorWorld.IsActive() && !EditorWorld.Initialize(0.0f, 0))
                    {
                        return;
                    }
                }
                Context.SaveLevel = [this] { return SaveLevel(); };
                Context.ConfirmCloseLevel = [this] { return ConfirmCloseLevel(); };
                History.Clear();
                SavedRevision = History.GetRevision();
                Context.History = &History;
                Context.World = &EditorWorld;
                Scene.SetInstancesOnly(true);
                SyncScene();
                Scene.ResetCamera();
                FrameActors(EditorWorld.GetAllActors());
            }

            [[nodiscard]] bool IsLevelModified() const { return bLevelReadable && History.GetRevision() != SavedRevision; }

            // Falso, con el motivo ya dicho, si no se ha guardado.
            bool SaveLevel()
            {
                const auto Report = [this](const FString& Text, bool bSuccess)
                {
                    Context.Announce({.Text = Text,
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .Cue = bSuccess ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Error,
                                      .ActivityId = "Faro.Nivel"});
                    return bSuccess;
                };
                if (!bLevelReadable)
                {
                    // Lo que hay en la vista no es el nivel: guardarlo lo borraría.
                    return Report(FARO_TEXT("Proyecto", "NivelNoGuarda", "No se guarda: el nivel no se pudo abrir, y se perdería lo que tiene el archivo.").ToString(), false);
                }
                if (Context.CommitPendingEdits)
                {
                    Context.CommitPendingEdits();
                }
                if (Context.EndSequencePreview)
                {
                    Context.EndSequencePreview(); // mueve los actores, y esas posiciones no son del nivel
                }
                // Primero aparte: si se corta a la mitad, el nivel anterior sigue entero.
                const FVirtualFileSystem& Files = FVirtualFileSystem::Get();
                const FString Temporary = FString::Printf("{}.tmp", Context.LevelPath);
                const auto From = Files.Resolve(Temporary.View());
                const auto To = Files.Resolve(Context.LevelPath.View());
                std::error_code Problem;
                bool bWritten = From.has_value() && To.has_value() && Files.WriteTextFile(Temporary.View(), EditorWorld.SaveLevel().ToString(true).View());
                if (bWritten)
                {
                    std::filesystem::rename(*From, *To, Problem);
                    bWritten = !Problem;
                }
                if (!bWritten)
                {
                    return Report(FARO_TEXT("Proyecto", "NivelNoEscribe", "No se ha podido guardar el nivel. Comprueba que hay sitio y que el archivo no es de solo lectura.").ToString(), false);
                }
                SavedRevision = History.GetRevision();
                return Report(FormatText(FARO_TEXT("Proyecto", "NivelGuardado", "Nivel guardado, con {} actores."), EditorWorld.GetActorCount() + EditorWorld.GetUnresolvedCount()), true);
            }

            bool ConfirmCloseLevel()
            {
                if (Context.CommitPendingEdits)
                {
                    Context.CommitPendingEdits();
                }
                const HWND Previous = GetFocus();
                if (!bLevelReadable && History.GetRevision() != SavedRevision)
                {
                    const std::wstring Lost = FARO_TEXT("Proyecto", "NivelSePierde", "El nivel no se pudo abrir, así que lo que has cambiado en la vista no se guarda. ¿Quieres continuar?").ToString().ToWide();
                    const std::wstring LostTitle = FARO_TEXT("Proyecto", "NivelSePierdeTitulo", "Cambios que no se guardan").ToString().ToWide();
                    const int Choice = MessageBoxW(GetAncestor(Surface, GA_ROOT), Lost.c_str(), LostTitle.c_str(), MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
                    if (Previous != nullptr && IsWindow(Previous))
                    {
                        SetFocus(Previous);
                    }
                    return Choice == IDOK;
                }
                if (!IsLevelModified())
                {
                    return true;
                }
                const std::wstring Question = FARO_TEXT("Proyecto", "NivelPregunta", "El nivel tiene cambios sin guardar. ¿Quieres guardarlos?").ToString().ToWide();
                const std::wstring Title = FARO_TEXT("Proyecto", "NivelPreguntaTitulo", "Guardar el nivel").ToString().ToWide();
                const int Answer = MessageBoxW(GetAncestor(Surface, GA_ROOT), Question.c_str(), Title.c_str(), MB_YESNOCANCEL | MB_ICONWARNING);
                if (Previous != nullptr && IsWindow(Previous))
                {
                    SetFocus(Previous);
                }
                return Answer == IDNO || (Answer == IDYES && SaveLevel());
            }

            // Cámara y tamaño actuales (lo mismo que se dibuja: la órbita aplicada a la cámara).
            [[nodiscard]] FViewportView MakeView()
            {
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                FViewportView View;
                View.Camera = Scene.GetCamera();
                Scene.GetOrbit().Apply(View.Camera);
                if (Context.SequenceCamera)
                {
                    View.Camera = *Context.SequenceCamera; // un corte de la cinemática
                }
                View.Width = static_cast<float>(std::max<uint32>(Viewport.GetWidth(), 1));
                View.Height = static_cast<float>(std::max<uint32>(Viewport.GetHeight(), 1));
                return View;
            }

            // Medidas del gizmo en píxeles físicos: escala del monitor y grosor de líneas elegido
            // en Ver > Modos visuales (nunca por debajo de 3 px a 100 %).
            [[nodiscard]] FGizmoSettings ScaledGizmo() const
            {
                FGizmoSettings Scaled = Gizmo;
                const float Dpi = Context.DpiScale;
                const float LinePixels = Context.Preferences != nullptr ? static_cast<float>(Context.Preferences->ViewportLinePixels)
                                                                        : DefaultViewportLinePixels;
                Scaled.SizePixels *= Dpi;
                Scaled.HitPixels = FMath::Max(Scaled.HitPixels, LinePixels * 2.0f) * Dpi;
                Scaled.LinePixels = FMath::Max(3.0f, LinePixels) * Dpi;
                Scaled.OutlinePixels *= Dpi;
                return Scaled;
            }

            // El ratón llega en píxeles de la superficie; la imagen está metida hacia dentro el
            // grosor del marco de foco.
            [[nodiscard]] FVector2 ToViewPixel(LPARAM LParam) const
            {
                const int Inset = Theme::GetFocusThickness(Surface);
                return {static_cast<float>(GET_X_LPARAM(LParam) - Inset), static_cast<float>(GET_Y_LPARAM(LParam) - Inset)};
            }

            [[nodiscard]] static FMatrix44 MeshMatrixOf(const AActor& Actor)
            {
                if (const auto* Mesh = Actor.FindComponentByClass<UStaticMeshComponent>())
                {
                    return Mesh->GetComponentTransform().ToMatrixWithScale();
                }
                return Actor.GetActorTransform().ToMatrixWithScale();
            }

            // --- Mallas de los actores (08B) ------------------------------------------------------
            // La malla con que se dibuja un actor, cargándola la primera vez. Nulo = la de muestra, que
            // también sustituye a la que falta o no se puede leer (y se dice, una vez por actor y ruta).
            const Renderer::FStaticMesh* ResolveMesh(const AActor& Actor)
            {
                const FString Path = FEditorWorld::GetMeshPath(Actor);
                if (Path.IsEmpty() || Path == FEditorWorld::SampleMeshPath)
                {
                    return nullptr;
                }
                const bool bAsset = Path.EndsWith(AssetExtension);
                const FAssetInfo* const Info = bAsset && Context.Assets != nullptr ? Context.Assets->FindByReference(Path.View()) : nullptr;
                const std::string Key = Info != nullptr ? Info->Header.Id.ToString().ToStdString() : Path.ToLower().ToStdString();
                if (const Renderer::FStaticMesh* const Loaded = Viewport.GetMeshScene().FindMesh(Key))
                {
                    return Loaded;
                }
                if (FailedMeshes.contains(Key))
                {
                    return nullptr;
                }
                Renderer::FMeshData Data;
                std::vector<FString> Warnings;
                FString Error;
                bool bRead = false;
                if (Info != nullptr)
                {
                    bRead = BuildRenderMesh(
                        Info->Header.Id, [this](const FGuid& Asset, FAsset& Out, FString& OutError) { return Context.Assets->Load(Asset, Out, OutError); },
                        Data, Warnings, Error);
                }
                else if (!bAsset)
                {
                    const std::filesystem::path Real = Path.StartsWith("/")
                                                           ? FVirtualFileSystem::Get().Resolve(Path.View()).value_or(std::filesystem::path())
                                                           : FPaths::FindEngineContentDir() / Path.ToWide();
                    bRead = Renderer::ImportMesh(Real, Data, Error);
                }
                for (const FString& Warning : Warnings)
                {
                    FARO_LOG(LogEditor, Warning, "{}: {}", Path, Warning);
                }
                const Renderer::FStaticMesh* const Added = bRead ? Viewport.GetMeshScene().AddMesh(Key, std::move(Data), Error) : nullptr;
                if (Added != nullptr)
                {
                    LoadedMeshes.insert(Key);
                    return Added;
                }
                FailedMeshes.insert(Key);
                if (ReportedMeshes.insert(FString::Printf("{}|{}", Actor.GetName(), Path).ToStdString()).second)
                {
                    const FString Name = GetPathName(StripAssetExtension(Path.View()));
                    const FString Text =
                        bAsset && Info == nullptr
                            ? FormatText(FARO_TEXT("Editor", "ActorMallaRota", "{} usa la malla {}, que ya no existe. Se dibuja con la malla de muestra."),
                                         Actor.GetActorLabel(), Name)
                            : FormatText(FARO_TEXT("Editor", "ActorMallaFallo", "La malla {} de {} no se puede leer: {} Se dibuja con la malla de muestra."),
                                         Name, Actor.GetActorLabel(), Error);
                    Context.NotifyWhenReady({.Text = Text,
                                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                             .Cue = AccessibilityKit::EAnnounceCue::Warning,
                                             .ActivityId = "Faro.Assets"});
                }
                return nullptr;
            }

            // Una cámara de cinemática que ve lo mismo que ahora la vista (13D). Devuelve cómo se llama; vacío si no se ha podido.
            FString AddCameraAtView()
            {
                if (!HasWorld() || MouseOp != EMouseOp::None)
                {
                    return {};
                }
                ACameraActor* Actor = nullptr;
                {
                    const FScopedTransaction Transaction(&History, FString(), {});
                    const Renderer::FCamera View = MakeView().Camera;
                    Actor = Cast<ACameraActor>(EditorWorld.SpawnClassActor(ACameraActor::StaticClass(), View.Position));
                    if (Actor != nullptr)
                    {
                        Actor->SetActorTransform(FTransform(FRotator(View.Pitch, View.Yaw, 0.0f), View.Position));
                        Actor->GetCamera()->FieldOfView = View.FieldOfViewY;
                        // «Cámara 2» y no «CameraActor_2»: es lo que se lee al elegirla en un corte.
                        const std::string Name = Actor->GetName().ToString().ToStdString();
                        Actor->ActorLabel = FormatText(FARO_TEXT("Cinematica", "CamaraNombre", "Cámara {}"), Name.substr(Name.rfind('_') + 1));
                        EditorWorld.GetSelection().Set({Actor});
                        TraversalActor = Actor;
                        History.SetLabel(MakeChangeLabel(FARO_TEXT("Editor", "HistCrear", "Crear {}"), {Actor}));
                    }
                }
                if (Actor == nullptr)
                {
                    return {};
                }
                SyncScene();
                HoverAxis = EGizmoAxis::None;
                UpdateDescription();
                return Actor->GetActorLabel();
            }

            // Un actor de una clase del juego (11A), en el centro de la vista.
            void PlaceActorOfClass(const UClass& Class)
            {
                AActor* Actor = nullptr;
                if (HasWorld() && MouseOp == EMouseOp::None)
                {
                    const FScopedTransaction Transaction(&History, FString(), {});
                    Actor = EditorWorld.SpawnClassActor(Class, GetSpawnLocation());
                    if (Actor != nullptr)
                    {
                        EditorWorld.GetSelection().Set({Actor});
                        TraversalActor = Actor;
                        History.SetLabel(MakeChangeLabel(FARO_TEXT("Editor", "HistCrear", "Crear {}"), {Actor}));
                    }
                }
                if (Actor == nullptr)
                {
                    Context.NotifyWhenReady(
                        {.Text = FARO_TEXT("Editor", "ActorNoCreado", "No se pudo crear el actor; el motivo está en el registro.").ToString(),
                         .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = AccessibilityKit::EAnnounceCue::Error,
                         .ActivityId = "Faro.Edicion"});
                    return;
                }
                SyncScene();
                HoverAxis = EGizmoAxis::None;
                UpdateDescription();
                FString Text = FormatText(FARO_TEXT("Editor", "ActorCreado", "Creado {}, seleccionado. {}"), Actor->GetActorLabel(), DescribeLocation(*Actor));
                if (FEditorWorld::GetMeshPath(*Actor).IsEmpty())
                {
                    Text = FString::Printf("{} {}", Text,
                                           FARO_TEXT("Editor", "ActorSinMalla", "No tiene malla: no se ve en la vista 3D, pero está en el World Outliner.").ToString());
                }
                // Viene de un diálogo: se dice cuando el foco haya vuelto.
                Context.NotifyWhenReady({.Text = Text,
                                         .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                         .Cue = AccessibilityKit::EAnnounceCue::Success,
                                         .ActivityId = "Faro.Edicion"});
            }

            // Screen: donde se ha soltado el asset; sin él, delante de la cámara.
            void PlaceAsset(const FGuid& Asset, std::optional<POINT> Screen)
            {
                const FAssetInfo* const Info = Context.Assets != nullptr ? Context.Assets->Find(Asset) : nullptr;
                FString Problem;
                if (!HasWorld())
                {
                    Problem = FARO_TEXT("Editor", "ColocarSinNivel", "No se puede colocar: la vista 3D no está disponible.").ToString();
                }
                else if (MouseOp != EMouseOp::None)
                {
                    Problem = FARO_TEXT("Editor", "ColocarOcupado", "Termina primero el gesto del ratón en la vista 3D.").ToString();
                }
                else if (Info != nullptr && (Info->Header.Type == EAssetType::Sound || Info->Header.Type == EAssetType::SoundCue))
                {
                    Problem = FARO_TEXT("Editor", "ColocarSonido", "Un sonido va en un actor: selecciona el actor y usa Actores, Sonido, Añadir sonido.").ToString();
                }
                else if (Info == nullptr || Info->Header.Type != EAssetType::StaticMesh)
                {
                    Problem = FARO_TEXT("Editor", "ColocarSoloMallas", "Solo las mallas se pueden colocar en el nivel.").ToString();
                }
                if (!Problem.IsEmpty())
                {
                    Context.Announce({.Text = Problem,
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Cue = AccessibilityKit::EAnnounceCue::Error,
                                      .ActivityId = "Faro.Edicion"});
                    return;
                }
                std::optional<FVector2> Pixel;
                if (Screen.has_value())
                {
                    POINT Client = *Screen;
                    ScreenToClient(Surface, &Client);
                    Pixel = ToViewPixel(MAKELPARAM(Client.x, Client.y));
                }
                const FScopedTransaction Transaction(&History, FString(), {});
                AActor* const Actor = EditorWorld.SpawnMeshActor(GetSpawnLocation(Pixel), FString::Printf("{}{}", Info->Path, AssetExtension),
                                                                 Info->GetName());
                if (Actor == nullptr)
                {
                    Context.Announce({.Text = FARO_TEXT("Editor", "ActorNoCreado", "No se pudo crear el actor; el motivo está en el registro.").ToString(),
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Cue = AccessibilityKit::EAnnounceCue::Error,
                                      .ActivityId = "Faro.Edicion"});
                    return;
                }
                // Apoyado en el suelo, tenga donde tenga su origen.
                if (const Renderer::FStaticMesh* const Mesh = ResolveMesh(*Actor))
                {
                    FVector3 Location = Actor->GetActorLocation();
                    Location.Z = -Mesh->GetData().BoundsMin.Z;
                    Actor->SetActorLocation(Location);
                }
                EditorWorld.GetSelection().Set({Actor});
                TraversalActor = Actor;
                History.SetLabel(MakeChangeLabel(FARO_TEXT("Editor", "HistColocar", "Colocar {}"), {Actor}));
                SyncScene();
                HoverAxis = EGizmoAxis::None;
                UpdateDescription();
                Context.Announce({.Text = AppendOverlapNote(FormatText(FARO_TEXT("Editor", "ActorColocado", "Colocado {} en el nivel, seleccionado. {}"),
                                                                       Actor->GetActorLabel(), DescribeLocation(*Actor)),
                                                            {}),
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .Cue = AccessibilityKit::EAnnounceCue::Success,
                                  .ActivityId = "Faro.Edicion"});
            }

            // Esquinas de la caja de la malla de un actor, ya en el mundo.
            void GetActorCorners(const AActor& Actor, FVector3 OutCorners[8])
            {
                const Renderer::FStaticMesh* const Own = ResolveMesh(Actor);
                const Renderer::FMeshData& Data = (Own != nullptr ? *Own : Viewport.GetMeshScene().GetMesh()).GetData();
                const FMatrix44 World = MeshMatrixOf(Actor);
                for (int Index = 0; Index < 8; ++Index)
                {
                    const FVector3 Local{(Index & 1) ? Data.BoundsMax.X : Data.BoundsMin.X, (Index & 2) ? Data.BoundsMax.Y : Data.BoundsMin.Y,
                                         (Index & 4) ? Data.BoundsMax.Z : Data.BoundsMin.Z};
                    OutCorners[Index] = World.TransformPosition(Local);
                }
            }

            // Esfera que contiene las cajas de los actores. false si no hay ninguno.
            bool ComputeBounds(const TArray<AActor*>& Actors, FVector3& OutCenter, float& OutRadius)
            {
                if (Actors.empty())
                {
                    return false;
                }
                FVector3 Min(1.e30f);
                FVector3 Max(-1.e30f);
                for (const AActor* Actor : Actors)
                {
                    FVector3 Corners[8];
                    GetActorCorners(*Actor, Corners);
                    for (const FVector3& Corner : Corners)
                    {
                        Min = {FMath::Min(Min.X, Corner.X), FMath::Min(Min.Y, Corner.Y), FMath::Min(Min.Z, Corner.Z)};
                        Max = {FMath::Max(Max.X, Corner.X), FMath::Max(Max.Y, Corner.Y), FMath::Max(Max.Z, Corner.Z)};
                    }
                }
                OutCenter = (Min + Max) * 0.5f;
                OutRadius = FMath::Max((Max - Min).Length() * 0.5f, 1.0f);
                return true;
            }

            bool FrameActors(const TArray<AActor*>& Actors)
            {
                FVector3 Center;
                float Radius = 0.0f;
                if (!ComputeBounds(Actors, Center, Radius))
                {
                    return false;
                }
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                Scene.GetOrbit().Frame(Center, Radius, Scene.GetCamera().FieldOfViewY);
                bNeedsFrame = true;
                return true;
            }

            // Mundo → escena: matrices de las mallas, sombra y suelo que cubren todo el nivel.
            void SyncScene()
            {
                TArray<FMatrix44> Worlds;
                EditorWorld.GatherMeshes(DrawnActors, Worlds);
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                FVector3 Center;
                float Radius = 0.0f;
                if (ComputeBounds(DrawnActors, Center, Radius))
                {
                    Scene.SetShadowFocus(Center, Radius);
                    // El suelo mide doce radios de la malla y está centrado en ella (en el origen).
                    const float GroundHalf = FMath::Max(Scene.GetMesh().GetData().GetBoundsRadius(), 1.0f) * 6.0f;
                    const float Needed = FVector3(Center.X, Center.Y, 0.0f).Length() + Radius * 1.5f;
                    Scene.SetGroundScale(FMath::Max(1.0f, Needed / GroundHalf));
                }
                TArray<const Renderer::FStaticMesh*> Meshes;
                for (const AActor* Actor : DrawnActors)
                {
                    Meshes.push_back(ResolveMesh(*Actor));
                }
                Scene.SetInstances(std::move(Worlds), std::move(Meshes));
                bNeedsFrame = true;
                InvalidateUiaCache();
            }

            // Superposición de cada fotograma: cajas de la selección, gizmo y recuadro.
            void BuildOverlay()
            {
                TArray<Renderer::FOverlayBatch> Batches;
                // Desde la cámara de una cinemática no se edita: se ve lo que verá quien juegue, sin contornos ni asas.
                if (HasWorld() && !Context.SequenceCamera)
                {
                    const FViewportView View = MakeView();
                    const FGizmoSettings Settings = ScaledGizmo();
                    const bool bContrast = FSystemSettings::Get().IsHighContrast() ||
                                           (Context.Preferences != nullptr && Context.Preferences->ViewportContrast != EViewportContrastMode::Off);
                    const FLinearColor Selected = ToLinearColor(Theme::GetColor(EThemeColor::Highlight));
                    // Contorno: negro sobre la escena normal; el color de fondo del tema con alto contraste.
                    const FLinearColor Outline = bContrast ? ToLinearColor(Theme::GetColor(EThemeColor::Window)) : FLinearColor(0, 0, 0, 0.9f);
                    FGizmoColors Colors;
                    Colors.Outline = Outline;
                    if (bContrast)
                    {
                        // Alto contraste: asas en el color de texto del sistema y resalte en el de
                        // selección; cada eje se distingue por su letra (X, Y, Z) y su dirección.
                        const FLinearColor Text = ToLinearColor(Theme::GetColor(EThemeColor::WindowText));
                        Colors.Axis[0] = Colors.Axis[1] = Colors.Axis[2] = Colors.Center = Text;
                        Colors.Highlight = Selected;
                    }

                    Renderer::FOverlayBatch WorldBatch;
                    WorldBatch.Transform = View.GetViewProjection();
                    const FEditorSelection& Selection = EditorWorld.GetSelection();
                    if (Context.Preferences == nullptr || Context.Preferences->bViewportCollision)
                    {
                        // Debajo de la selección y del gizmo: con lo que se trabaja queda siempre encima.
                        const FLinearColor Collision = bContrast ? Colors.Center : FLinearColor(0.35f, 0.95f, 1.0f);
                        for (const AActor* Actor : EditorWorld.GetVisibleActors())
                        {
                            for (const UActorComponent* Component : Actor->GetComponents())
                            {
                                if (const auto* Primitive = Component != nullptr ? Cast<const UPrimitiveComponent>(Component) : nullptr)
                                {
                                    AddCollisionOutline(View, *Primitive, Settings.LinePixels * 0.67f, Settings.OutlinePixels, Collision,
                                                        Outline, WorldBatch.Triangles);
                                }
                            }
                        }
                    }
                    // Una cámara recién creada está justo donde mira la vista: desde dentro, su contorno solo taparía la imagen.
                    const auto IsInside = [&View](const AActor& Actor)
                    { return Actor.IsA(ACameraActor::StaticClass()) && FVector3::Distance(Actor.GetActorLocation(), View.Camera.Position) < 100.0f; };
                    for (const AActor* Actor : Selection.Get())
                    {
                        if (IsInside(*Actor))
                        {
                            continue;
                        }
                        // El principal, con el doble de grosor: se distingue por la forma, no por el color.
                        const bool bPrimary = Actor == Selection.GetPrimary();
                        FVector3 Corners[8];
                        GetActorCorners(*Actor, Corners);
                        AddBoxOutline(View, Corners, Settings.LinePixels * (bPrimary ? 1.0f : 0.5f), Settings.OutlinePixels, Selected, Outline,
                                      WorldBatch.Triangles);
                    }
                    // Sin gizmo si hay algo bloqueado: no se ofrece un asa que no va a mover nada.
                    if (const AActor* Primary = Selection.GetPrimary(); Primary != nullptr && !IsInside(*Primary) && !IsAnyLocked(Selection.Get()))
                    {
                        const EGizmoAxis Highlight = Drag.IsActive() ? Drag.GetAxis() : HoverAxis;
                        BuildGizmoGeometry(Settings, View, Primary->GetActorTransform(), Highlight, Colors, WorldBatch.Triangles);
                    }
                    Batches.push_back(std::move(WorldBatch));

                    if (MouseOp == EMouseOp::Box)
                    {
                        Renderer::FOverlayBatch ScreenBatch;
                        ScreenBatch.Transform = FMatrix44::Identity;
                        const FLinearColor Fill(Selected.R, Selected.G, Selected.B, 0.18f);
                        AddScreenRectangle(View, MouseStart, MouseLast, FMath::Max(2.0f, Settings.LinePixels * 0.67f), Fill, Selected,
                                           ScreenBatch.Triangles);
                        Batches.push_back(std::move(ScreenBatch));
                    }
                }
                Viewport.SetOverlay(std::move(Batches));
            }

            // --- Botones, movimiento y gestos -----------------------------------------------------
            void OnButtonDown(UINT Message, const FVector2& Pixel, WPARAM Keys)
            {
                if (MouseOp != EMouseOp::None || !Context.HasViewportCamera || !Context.HasViewportCamera())
                {
                    return; // otro botón ya lleva un gesto: este no lo interrumpe
                }
                const bool bAlt = GetKeyState(VK_MENU) < 0;
                bAltGesture = bAlt; // se recalcula en cada gesto: un Alt soltado en otra ventana no queda colgado
                MouseStart = Pixel;
                MouseLast = Pixel;
                bMouseMoved = false;
                bFlyMoved = false;
                bMouseControl = (Keys & MK_CONTROL) != 0;
                MouseButton = Message;
                switch (Message)
                {
                case WM_LBUTTONDOWN:
                    if (bAlt || !HasWorld())
                    {
                        MouseOp = EMouseOp::Orbit;
                    }
                    else
                    {
                        const EGizmoAxis Axis = HitGizmo(Pixel);
                        MouseOp = (Axis != EGizmoAxis::None && BeginGizmoDrag(Axis, Pixel)) ? EMouseOp::Gizmo : EMouseOp::Pending;
                    }
                    break;
                case WM_MBUTTONDOWN:
                    MouseOp = EMouseOp::Pan;
                    break;
                case WM_RBUTTONDOWN:
                    MouseOp = bAlt ? EMouseOp::Dolly : EMouseOp::Fly;
                    break;
                default:
                    break;
                }
                bNeedsFrame = true;
            }

            void OnMouseMove(const FVector2& Pixel)
            {
                if (MouseOp == EMouseOp::None)
                {
                    UpdateHover(Pixel);
                    return;
                }
                const FVector2 Delta = Pixel - MouseLast;
                // Umbral generoso (8 px a 100 % como mínimo): un clic con temblor sigue siendo un clic.
                const float Threshold = static_cast<float>(
                    std::max({GetSystemMetrics(SM_CXDRAG), GetSystemMetrics(SM_CYDRAG), Context.Px(8.0f)}));
                bMouseMoved = bMouseMoved || (Pixel - MouseStart).Length() >= Threshold;
                MouseLast = Pixel;
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                Renderer::FOrbitCamera& Orbit = Scene.GetOrbit();
                switch (MouseOp)
                {
                case EMouseOp::Pending:
                    if (bMouseMoved)
                    {
                        MouseOp = EMouseOp::Box;
                    }
                    break;
                case EMouseOp::Box:
                    break;
                case EMouseOp::Gizmo:
                    UpdateGizmoDrag(Pixel);
                    break;
                case EMouseOp::Orbit:
                    // Como si se agarrara la escena: a la derecha la gira hacia la derecha.
                    Orbit.Orbit(Delta.X * DragDegreesPerPixel, Delta.Y * DragDegreesPerPixel);
                    break;
                case EMouseOp::Pan:
                    Pan(Delta);
                    break;
                case EMouseOp::Dolly:
                    // Hacia arriba o a la derecha acerca.
                    Orbit.Zoom(std::exp((Delta.Y - Delta.X) * DollyPerPixel));
                    break;
                case EMouseOp::Fly:
                    FlyLook(Delta);
                    break;
                default:
                    break;
                }
                bNeedsFrame = true;
            }

            void OnButtonUp(UINT Message, const FVector2& Pixel)
            {
                const UINT DownMessage = Message - 1; // WM_xBUTTONUP = WM_xBUTTONDOWN + 1
                if (MouseOp == EMouseOp::None || DownMessage != MouseButton)
                {
                    return;
                }
                MouseLast = Pixel;
                const EMouseOp Op = MouseOp;
                MouseOp = EMouseOp::None; // antes de soltar la captura: WM_CAPTURECHANGED no cancela nada
                if (GetCapture() == Surface)
                {
                    ReleaseCapture();
                }
                switch (Op)
                {
                case EMouseOp::Pending:
                    ClickSelect(Pixel);
                    break;
                case EMouseOp::Box:
                    BoxSelect();
                    break;
                case EMouseOp::Gizmo:
                    EndGizmoDrag();
                    break;
                case EMouseOp::Fly:
                    if (!bMouseMoved && !bFlyMoved)
                    {
                        // Clic derecho sin mover: menú contextual en el punto del clic.
                        const int Inset = Theme::GetFocusThickness(Surface);
                        POINT Screen{static_cast<LONG>(Pixel.X) + Inset, static_cast<LONG>(Pixel.Y) + Inset};
                        ClientToScreen(Surface, &Screen);
                        PostMessageW(Surface, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(Surface),
                                     MAKELPARAM(static_cast<WORD>(static_cast<short>(Screen.x)), static_cast<WORD>(static_cast<short>(Screen.y))));
                        break;
                    }
                    [[fallthrough]];
                case EMouseOp::Orbit:
                case EMouseOp::Pan:
                case EMouseOp::Dolly:
                    // La posición final se dice una vez, al soltar (no en cada movimiento).
                    UpdateDescription();
                    AnnounceCameraText(DescribeCamera());
                    break;
                default:
                    break;
                }
                bNeedsFrame = true;
            }

            // Esc o captura perdida (otra ventana se la llevó): se abandona el gesto. Un gizmo
            // devuelve los actores a donde estaban; la cámara se queda donde llegó.
            void CancelMouseOp()
            {
                const EMouseOp Op = MouseOp;
                if (Op == EMouseOp::None)
                {
                    return;
                }
                MouseOp = EMouseOp::None;
                if (GetCapture() == Surface)
                {
                    ReleaseCapture();
                }
                if (Op == EMouseOp::Gizmo)
                {
                    History.Cancel(); // repone los valores exactos y no apunta nada
                    Drag.End();
                    SyncScene();
                    UpdateDescription();
                    Context.Announce({.Text = FARO_TEXT("Editor", "GizmoCancelado", "Cambio cancelado: la selección vuelve a donde estaba.").ToString(),
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .Cue = AccessibilityKit::EAnnounceCue::Warning,
                                      .ActivityId = "Faro.Gizmo"});
                }
                else if (Op == EMouseOp::Box)
                {
                    Context.SetStatus(FARO_TEXT("Editor", "RecuadroCancelado", "Recuadro cancelado.").ToString(), true);
                }
                bNeedsFrame = true;
            }

            void Pan(const FVector2& Delta)
            {
                // La escena sigue al ratón: la cámara va al lado contrario, a la escala del objetivo.
                FViewportView View = MakeView();
                Renderer::FOrbitCamera& Orbit = Viewport.GetMeshScene().GetOrbit();
                const float WorldPerPixel = View.WorldPerPixel(Orbit.Target);
                Orbit.Target += View.Camera.GetRight() * (-Delta.X * WorldPerPixel) + View.Camera.GetUp() * (Delta.Y * WorldPerPixel);
            }

            // Mirar alrededor sin moverse: gira la órbita y desplaza el objetivo para que el ojo
            // se quede donde estaba. En ortográfica no hay "ojo": se desplaza.
            void FlyLook(const FVector2& Delta)
            {
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                if (Scene.GetProjection() == Renderer::ECameraProjection::Orthographic)
                {
                    Pan(Delta);
                    return;
                }
                Renderer::FOrbitCamera& Orbit = Scene.GetOrbit();
                Renderer::FCamera Before = Scene.GetCamera();
                Orbit.Apply(Before);
                Orbit.Orbit(Delta.X * FlyDegreesPerPixel, Delta.Y * FlyDegreesPerPixel);
                Renderer::FCamera After = Before;
                Orbit.Apply(After);
                Orbit.Target += Before.Position - After.Position;
            }

            // Vuelo con el botón derecho: W, A, S, D, Q y E se leen en cada vuelta del bucle.
            bool TickFly(double DeltaSeconds)
            {
                if (MouseOp != EMouseOp::Fly)
                {
                    return false;
                }
                const auto Down = [](int Key) { return GetKeyState(Key) < 0; };
                const FViewportView View = MakeView();
                FVector3 Move = FVector3::Zero;
                Move += View.Camera.GetForward() * static_cast<float>((Down('W') ? 1 : 0) - (Down('S') ? 1 : 0));
                Move += View.Camera.GetRight() * static_cast<float>((Down('D') ? 1 : 0) - (Down('A') ? 1 : 0));
                Move += FVector3::Up * static_cast<float>((Down('E') ? 1 : 0) - (Down('Q') ? 1 : 0));
                if (!Move.IsNearlyZero())
                {
                    // Tope del paso: tras un parón del bucle no hay un salto de varios metros.
                    const float Seconds = static_cast<float>(std::min(DeltaSeconds, 0.1));
                    Viewport.GetMeshScene().GetOrbit().Target += Move.GetSafeNormal() * (FlySpeed * Seconds);
                    bFlyMoved = true;
                    bNeedsFrame = true;
                }
                return true;
            }

            // --- Selección ------------------------------------------------------------------------
            [[nodiscard]] AActor* PickAt(const FVector2& Pixel)
            {
                const auto Search = [&](int Radius) -> AActor* {
                    const int X = static_cast<int>(Pixel.X);
                    const int Y = static_cast<int>(Pixel.Y);
                    Renderer::FPickRect Rect{static_cast<uint32>(std::max(X - Radius, 0)), static_cast<uint32>(std::max(Y - Radius, 0)),
                                             static_cast<uint32>(std::max(X + Radius + 1, 0)), static_cast<uint32>(std::max(Y + Radius + 1, 0))};
                    TArray<uint32> Indices;
                    if (!Viewport.PickInstances(MakeView().GetViewProjection(), Rect, Indices) || Indices.empty())
                    {
                        return nullptr;
                    }
                    return Indices.front() < DrawnActors.size() ? DrawnActors[Indices.front()] : nullptr;
                };
                // Justo debajo del puntero; si no hay nada, unos píxeles alrededor (un faro visto de
                // lejos es muy fino y acertar en él no debería exigir precisión de píxel).
                AActor* Hit = Search(0);
                return Hit != nullptr ? Hit : Search(PickSearchRadius);
            }

            bool CheckPickingAvailable()
            {
                if (Viewport.HasPicking())
                {
                    return true;
                }
                Context.Announce({.Text = FARO_TEXT("Editor", "SeleccionNoDisponible",
                                                    "La selección con el ratón no está disponible: falta el shader Picking. El motivo está en el registro.")
                                              .ToString(),
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Cue = AccessibilityKit::EAnnounceCue::Error,
                                  .ActivityId = "Faro.Seleccion"});
                return false;
            }

            void ClickSelect(const FVector2& Pixel)
            {
                if (!HasWorld() || !CheckPickingAvailable())
                {
                    return;
                }
                const TArray<AActor*> Before = EditorWorld.GetSelection().Get();
                EditorWorld.ApplyClickWithGroups(PickAt(Pixel), bMouseControl || Context.bMultiSelectClicks);
                OnSelectionChanged(Before);
            }

            void BoxSelect()
            {
                if (!HasWorld() || !CheckPickingAvailable())
                {
                    return;
                }
                const auto Clamp = [](float Value) { return static_cast<uint32>(std::max(Value, 0.0f)); };
                Renderer::FPickRect Rect{Clamp(FMath::Min(MouseStart.X, MouseLast.X)), Clamp(FMath::Min(MouseStart.Y, MouseLast.Y)),
                                         Clamp(FMath::Max(MouseStart.X, MouseLast.X) + 1.0f), Clamp(FMath::Max(MouseStart.Y, MouseLast.Y) + 1.0f)};
                TArray<uint32> Indices;
                Viewport.PickInstances(MakeView().GetViewProjection(), Rect, Indices);
                TArray<AActor*> Hits;
                for (const uint32 Index : Indices)
                {
                    if (Index < DrawnActors.size())
                    {
                        Hits.push_back(DrawnActors[Index]);
                    }
                }
                if (Hits.empty())
                {
                    // Un recuadro vacío (o un clic tembloroso que pasó por recuadro) no borra nada.
                    Context.SetStatus(FARO_TEXT("Editor", "RecuadroVacio", "El recuadro no contiene actores; la selección no cambia.").ToString(), true);
                    return;
                }
                const TArray<AActor*> Before = EditorWorld.GetSelection().Get();
                EditorWorld.ApplyBoxWithGroups(Hits, bMouseControl || Context.bMultiSelectClicks);
                OnSelectionChanged(Before);
            }

            // Solo se anuncia si de verdad cambió (otro clic sobre lo mismo no hace hablar al lector).
            void OnSelectionChanged(const TArray<AActor*>& Before)
            {
                HoverAxis = EGizmoAxis::None;
                bNeedsFrame = true;
                if (Before == EditorWorld.GetSelection().Get())
                {
                    return;
                }
                TraversalActor = EditorWorld.GetSelection().GetPrimary(); // Tab sigue desde lo elegido con el ratón
                UpdateDescription();
                if (bFocusSpoken && EditorWorld.GetSelection().Num() == 1)
                {
                    return; // ya lo ha dicho el foco UIA
                }
                Context.Announce({.Text = DescribeSelection(),
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .ActivityId = "Faro.Seleccion"});
            }

            // --- Actores bloqueados (07C) -----------------------------------------------------------
            [[nodiscard]] static bool IsAnyLocked(const TArray<AActor*>& Actors)
            {
                return std::any_of(Actors.begin(), Actors.end(), [](const AActor* Actor) { return Actor->bLockedInEditor; });
            }

            // Si alguno está bloqueado no cambia ninguno, y se dice cuál: mover unos sí y otros no
            // descolocaría la selección sin que se note de oído.
            bool RefuseIfLocked(const TArray<AActor*>& Actors)
            {
                const FString Reason = FOutlinerModel::WhyLocked(Actors);
                if (Reason.IsEmpty())
                {
                    return false;
                }
                Context.SetStatus(Reason, false);
                Context.Announce({.Text = Reason,
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .Cue = AccessibilityKit::EAnnounceCue::Error,
                                  .ActivityId = "Faro.Edicion"});
                return true;
            }

            // "Faro_1", "Faro_1 (oculto, bloqueado)".
            [[nodiscard]] static FString NameWithState(const AActor& Actor)
            {
                TArray<FString> States;
                if (Actor.IsHiddenInEditor())
                {
                    States.push_back(FARO_TEXT("Editor", "OutOculto", "oculto").ToString());
                }
                if (Actor.bLockedInEditor)
                {
                    States.push_back(FARO_TEXT("Editor", "OutBloqueado", "bloqueado").ToString());
                }
                return States.empty() ? Actor.GetActorLabel() : FString::Printf("{} ({})", Actor.GetActorLabel(), FString::Join(States, ", "));
            }

            // --- Gizmo ----------------------------------------------------------------------------
            [[nodiscard]] EGizmoAxis HitGizmo(const FVector2& Pixel)
            {
                const AActor* Primary = EditorWorld.GetSelection().GetPrimary();
                return Primary != nullptr && !IsAnyLocked(EditorWorld.GetSelection().Get())
                           ? HitTestGizmo(ScaledGizmo(), MakeView(), Primary->GetActorTransform(), Pixel) : EGizmoAxis::None;
            }

            // Asa bajo el puntero: engorda, cambia el cursor y su nombre sale en la barra de estado
            // (sin anunciarlo: pasar el ratón por encima no debe hacer hablar al lector).
            void UpdateHover(const FVector2& Pixel)
            {
                const EGizmoAxis Axis = HasWorld() ? HitGizmo(Pixel) : EGizmoAxis::None;
                if (Axis == HoverAxis)
                {
                    return;
                }
                HoverAxis = Axis;
                bNeedsFrame = true;
                if (Axis != EGizmoAxis::None)
                {
                    Context.SetStatus(DescribeHandle(Gizmo.Mode, Axis), false);
                }
            }

            bool BeginGizmoDrag(EGizmoAxis Axis, const FVector2& Pixel)
            {
                AActor* Primary = EditorWorld.GetSelection().GetPrimary();
                if (Primary == nullptr || !Drag.Begin(ScaledGizmo(), MakeView(), Axis, Primary->GetActorTransform(), Pixel))
                {
                    return false;
                }
                DragActors = FEditorWorld::GetTopmost(EditorWorld.GetSelection().Get());
                DragStarts.clear();
                for (const AActor* Actor : DragActors)
                {
                    DragStarts.push_back(Actor->GetActorTransform());
                }
                LastDelta = {};
                History.Begin(MakeChangeLabel(ModeLabel(Gizmo.Mode), DragActors), DragActors); // hasta soltar o cancelar
                DragOverlapsBefore = PrimaryOverlaps();
                Context.SetStatus(DescribeHandle(Gizmo.Mode, Axis), false);
                return true;
            }

            void UpdateGizmoDrag(const FVector2& Pixel)
            {
                const FGizmoDelta Previous = LastDelta;
                LastDelta = Drag.Update(MakeView(), Pixel);
                // Con rejilla, el valor salta de paso en paso: cada salto puede sonar (06C).
                if (Gizmo.bSnap && (!(LastDelta.Translation - Previous.Translation).IsNearlyZero() ||
                                    FMath::Abs(LastDelta.AngleDegrees - Previous.AngleDegrees) > 1.e-3f ||
                                    !(LastDelta.ScaleFactor - Previous.ScaleFactor).IsNearlyZero()))
                {
                    PlaySnapTick();
                }
                const FVector3 PivotLocation = Drag.GetStartPivot().Translation;
                for (size_t Index = 0; Index < DragActors.size(); ++Index)
                {
                    DragActors[Index]->SetActorTransform(ApplyGizmoDelta(DragStarts[Index], PivotLocation, LastDelta, Drag.GetMode()));
                }
                SyncScene();
                // El valor en vivo va a la barra de estado; el anuncio, al soltar.
                Context.SetStatus(DescribeDragResult(), false);
            }

            void EndGizmoDrag()
            {
                const bool bChanged = !LastDelta.Translation.IsNearlyZero() || FMath::Abs(LastDelta.AngleDegrees) > 1.e-3f ||
                                      !(LastDelta.ScaleFactor - FVector3::One).IsNearlyZero();
                Drag.End();
                if (bChanged)
                {
                    History.End();
                }
                else
                {
                    // Ir y volver al mismo sitio no es un cambio, aunque la rotación haya perdido un decimal.
                    History.Cancel();
                    SyncScene();
                }
                UpdateDescription();
                if (bChanged)
                {
                    Context.Announce({.Text = AppendOverlapNote(DescribeDragResult(), DragOverlapsBefore),
                                      .Importance = AccessibilityKit::EAnnounceImportance::Normal,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .Cue = AccessibilityKit::EAnnounceCue::Success,
                                      .ActivityId = "Faro.Gizmo"});
                }
            }

            // --- Órdenes del registro (menú, atajos, paleta, menú contextual) ----------------------
            [[nodiscard]] bool CanEdit(EViewportEditAction Action) const
            {
                // Tab siempre responde: sin mundo, deja salir el foco (nunca queda atrapado).
                if (Action == EViewportEditAction::TraverseNext || Action == EViewportEditAction::TraversePrevious)
                {
                    return true;
                }
                // Describir siempre responde: sin nivel, lo dice (una orden muda confunde más).
                if (Action == EViewportEditAction::DescribeScene || Action == EViewportEditAction::DescribeSelection)
                {
                    return true;
                }
                // Flechas: sin mundo (solo la malla de muestra) siguen moviendo la cámara.
                if (IsNudge(Action) && !HasWorld())
                {
                    return Context.HasViewportCamera && Context.HasViewportCamera();
                }
                if (!HasWorld())
                {
                    return false;
                }
                const FEditorSelection& Selection = EditorWorld.GetSelection();
                switch (Action)
                {
                case EViewportEditAction::DeleteSelection:
                case EViewportEditAction::ExactTransform:
                case EViewportEditAction::Duplicate:
                case EViewportEditAction::AlignToFloor:
                case EViewportEditAction::SnapToSurface:
                case EViewportEditAction::AddBoxCollision:
                case EViewportEditAction::AddSphereCollision:
                case EViewportEditAction::AddCapsuleCollision:
                case EViewportEditAction::AddSound:
                case EViewportEditAction::AddBeacon:
                    return !Selection.IsEmpty();
                case EViewportEditAction::RemoveSound:
                    return std::any_of(Selection.Get().begin(), Selection.Get().end(), [](const AActor* Actor) { return HasRemovableAudio(*Actor); });
                case EViewportEditAction::ListenSound:
                    return Selection.GetPrimary() != nullptr && Selection.GetPrimary()->FindComponentByClass<UAudioComponent>() != nullptr;
                case EViewportEditAction::RemoveCollision:
                    return std::any_of(Selection.Get().begin(), Selection.Get().end(),
                                       [](const AActor* Actor) { return HasRemovableCollision(*Actor); });
                case EViewportEditAction::Group:
                    return Selection.Num() >= 2;
                case EViewportEditAction::Ungroup:
                    return std::any_of(Selection.Get().begin(), Selection.Get().end(),
                                       [this](const AActor* Actor) { return EditorWorld.FindGroup(Actor) != INDEX_NONE; });
                case EViewportEditAction::FindActor:
                case EViewportEditAction::FrameSelection:
                    return EditorWorld.GetActorCount() > 0;
                case EViewportEditAction::SelectAll:
                case EViewportEditAction::SelectNext:
                case EViewportEditAction::SelectPrevious:
                    return !EditorWorld.GetVisibleActors().empty();
                default:
                    return true;
                }
            }

            [[nodiscard]] bool IsEditChecked(EViewportEditAction Action) const
            {
                switch (Action)
                {
                case EViewportEditAction::ModeTranslate:
                    return Gizmo.Mode == EGizmoMode::Translate;
                case EViewportEditAction::ModeRotate:
                    return Gizmo.Mode == EGizmoMode::Rotate;
                case EViewportEditAction::ModeScale:
                    return Gizmo.Mode == EGizmoMode::Scale;
                case EViewportEditAction::ToggleLocalSpace:
                    return Gizmo.Space == EGizmoSpace::Local;
                case EViewportEditAction::ToggleSnap:
                    return Gizmo.bSnap;
                case EViewportEditAction::ToggleMultiSelect:
                    return Context.bMultiSelectClicks;
                default:
                    return false;
                }
            }

            void OnEditAction(EViewportEditAction Action)
            {
                if (!CanEdit(Action))
                {
                    return;
                }
                if (Action == EViewportEditAction::TraverseNext || Action == EViewportEditAction::TraversePrevious)
                {
                    Traverse(Action == EViewportEditAction::TraverseNext);
                    return;
                }
                if (IsNudge(Action))
                {
                    OnNudge(Action);
                    return;
                }
                if (Action == EViewportEditAction::DescribeScene || Action == EViewportEditAction::DescribeSelection)
                {
                    AnnounceDescription(Action == EViewportEditAction::DescribeScene);
                    return;
                }
                FEditorSelection& Selection = EditorWorld.GetSelection();
                const bool bChangesAll = Action == EViewportEditAction::DeleteSelection || Action == EViewportEditAction::AlignToFloor ||
                                         Action == EViewportEditAction::SnapToSurface || Action == EViewportEditAction::AddBoxCollision ||
                                         Action == EViewportEditAction::AddSphereCollision ||
                                         Action == EViewportEditAction::AddCapsuleCollision || Action == EViewportEditAction::RemoveCollision ||
                                         Action == EViewportEditAction::AddSound || Action == EViewportEditAction::AddBeacon ||
                                         Action == EViewportEditAction::RemoveSound;
                if ((bChangesAll && RefuseIfLocked(Selection.Get())) ||
                    (Action == EViewportEditAction::ExactTransform && RefuseIfLocked({Selection.GetPrimary()})))
                {
                    return;
                }
                if (Action == EViewportEditAction::ListenSound)
                {
                    ListenToActor(*Selection.GetPrimary());
                    return;
                }
                if (Action == EViewportEditAction::AddSound)
                {
                    AskSound();
                    return;
                }
                const TArray<FString> OverlapsBefore = PrimaryOverlaps();
                bEditFailed = false;
                FString Text;
                switch (Action)
                {
                case EViewportEditAction::DescribeScene:
                case EViewportEditAction::DescribeSelection:
                case EViewportEditAction::TraverseNext:
                case EViewportEditAction::TraversePrevious:
                case EViewportEditAction::NudgeXPositive:
                case EViewportEditAction::NudgeXNegative:
                case EViewportEditAction::NudgeYPositive:
                case EViewportEditAction::NudgeYNegative:
                case EViewportEditAction::NudgeZPositive:
                case EViewportEditAction::NudgeZNegative:
                case EViewportEditAction::NudgeXPositiveFine:
                case EViewportEditAction::NudgeXNegativeFine:
                case EViewportEditAction::NudgeYPositiveFine:
                case EViewportEditAction::NudgeYNegativeFine:
                case EViewportEditAction::NudgeZPositiveFine:
                case EViewportEditAction::NudgeZNegativeFine:
                    return; // tratadas arriba
                case EViewportEditAction::FindActor:
                {
                    const auto Describe = [](const AActor* Actor) {
                        return FString::Printf("{}. {}", NameWithState(*Actor), DescribeLocation(*Actor));
                    };
                    AActor* Found = RunFindActorDialog(GetAncestor(Surface, GA_ROOT), EditorWorld.GetAllActors(), Describe, Context.Font);
                    SetFocus(Surface); // el diálogo devuelve el foco a la vista, donde se seguirá editando
                    if (Found == nullptr)
                    {
                        Text = FARO_TEXT("Editor", "BuscarActorCancelado", "Búsqueda cancelada; la selección no cambia.").ToString();
                        break;
                    }
                    EditorWorld.SelectWithGroup(Found);
                    TraversalActor = Found;
                    Text = DescribeSelection();
                    break;
                }
                case EViewportEditAction::ExactTransform:
                    Text = RunExactTransform();
                    break;
                case EViewportEditAction::Duplicate:
                {
                    // Desplazadas un paso de mover en X e Y: no quedan escondidas dentro del original.
                    const float Step = static_cast<float>(MakeNudgeSteps().Move);
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(FARO_TEXT("Editor", "HistDuplicar", "Duplicar {}"), Selection.Get()), {});
                    const TArray<AActor*> Copies = EditorWorld.DuplicateActors(Selection.Get(), {Step, Step, 0.0f});
                    if (Copies.empty())
                    {
                        bEditFailed = true;
                        Text = FARO_TEXT("Editor", "DuplicarFallo", "No se pudo duplicar; el motivo está en el registro.").ToString();
                        break;
                    }
                    Selection.Set(Copies);
                    TraversalActor = Selection.GetPrimary();
                    SyncScene();
                    Text = FormatText(FARO_TEXT("Editor", "Duplicados", "Duplicados {} actores: {}, seleccionados. {}"), Copies.size(),
                                      JoinNames(NamesOf(Copies)), DescribeLocation(*Selection.GetPrimary()));
                    break;
                }
                case EViewportEditAction::Group:
                {
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(FARO_TEXT("Editor", "HistAgrupar", "Agrupar {}"), Selection.Get()), {});
                    const int32 Count = EditorWorld.GroupActors(Selection.Get());
                    Text = FormatText(FARO_TEXT("Editor", "Agrupados",
                                                "Agrupados {} actores: {}. Elegir cualquiera de ellos selecciona el grupo entero."),
                                      Count, JoinNames(NamesOf(Selection.Get())));
                    break;
                }
                case EViewportEditAction::Ungroup:
                {
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(FARO_TEXT("Editor", "HistDesagrupar", "Desagrupar {}"), Selection.Get()), {});
                    const int32 Count = EditorWorld.UngroupActors(Selection.Get());
                    Text = FormatText(FARO_TEXT("Editor", "Desagrupados", "Deshechos {} grupos. Los actores siguen seleccionados."), Count);
                    break;
                }
                case EViewportEditAction::AlignToFloor:
                case EViewportEditAction::SnapToSurface:
                    Text = DropSelection(Action == EViewportEditAction::SnapToSurface);
                    break;
                case EViewportEditAction::AddBoxCollision:
                    Text = AddCollisionToSelection(ECollisionShapeKind::Box);
                    break;
                case EViewportEditAction::AddSphereCollision:
                    Text = AddCollisionToSelection(ECollisionShapeKind::Sphere);
                    break;
                case EViewportEditAction::AddCapsuleCollision:
                    Text = AddCollisionToSelection(ECollisionShapeKind::Capsule);
                    break;
                case EViewportEditAction::AddSound: // atendidas arriba
                case EViewportEditAction::ListenSound:
                    break;
                case EViewportEditAction::AddBeacon:
                    Text = AddAudioToSelection(true, FString());
                    break;
                case EViewportEditAction::RemoveSound:
                {
                    int32 Count = 0;
                    {
                        const FScopedTransaction Transaction(
                            &History, MakeChangeLabel(FARO_TEXT("Editor", "HistQuitarSonidos", "Quitar los sonidos de {}"), Selection.Get()),
                            Selection.Get());
                        for (AActor* Actor : Selection.Get())
                        {
                            Count += RemoveAudio(*Actor);
                        }
                    }
                    SyncScene();
                    Text = Count == 1 ? FARO_TEXT("Editor", "SonidoQuitado", "Quitado 1 sonido.").ToString()
                                      : FormatText(FARO_TEXT("Editor", "SonidosQuitados", "Quitados {} sonidos."), Count);
                    break;
                }
                case EViewportEditAction::RemoveCollision:
                {
                    int32 Count = 0;
                    {
                        const FScopedTransaction Transaction(
                            &History, MakeChangeLabel(FARO_TEXT("Editor", "HistQuitarColision", "Quitar la colisión de {}"), Selection.Get()),
                            Selection.Get());
                        for (AActor* Actor : Selection.Get())
                        {
                            Count += RemoveCollision(*Actor);
                        }
                    }
                    SyncScene();
                    Text = Count == 1 ? FARO_TEXT("Editor", "ColisionQuitada", "Quitada 1 forma de colisión.").ToString()
                                      : FormatText(FARO_TEXT("Editor", "ColisionesQuitadas", "Quitadas {} formas de colisión."), Count);
                    if (std::any_of(Selection.Get().begin(), Selection.Get().end(), [](const AActor* Actor) {
                            return Cast<const UPrimitiveComponent>(Actor->GetRootComponent()) != nullptr;
                        }))
                    {
                        Text = FString::Printf("{} {}", Text,
                                               FARO_TEXT("Editor", "ColisionPrincipal", "Se conserva la que es la pieza principal del actor.").ToString());
                    }
                    break;
                }
                case EViewportEditAction::ModeTranslate:
                case EViewportEditAction::ModeRotate:
                case EViewportEditAction::ModeScale:
                    Gizmo.Mode = Action == EViewportEditAction::ModeTranslate ? EGizmoMode::Translate
                                 : Action == EViewportEditAction::ModeRotate  ? EGizmoMode::Rotate
                                                                              : EGizmoMode::Scale;
                    HoverAxis = EGizmoAxis::None;
                    Text = DescribeGizmoState();
                    break;
                case EViewportEditAction::ToggleLocalSpace:
                    Gizmo.Space = Gizmo.Space == EGizmoSpace::World ? EGizmoSpace::Local : EGizmoSpace::World;
                    Text = DescribeGizmoState();
                    break;
                case EViewportEditAction::ToggleSnap:
                    Gizmo.bSnap = !Gizmo.bSnap;
                    Text = DescribeGizmoState();
                    break;
                case EViewportEditAction::ToggleMultiSelect:
                    Context.bMultiSelectClicks = !Context.bMultiSelectClicks;
                    Text = Context.bMultiSelectClicks
                               ? FARO_TEXT("Editor", "MultipleSi", "Selección múltiple activada: cada clic añade o quita un actor.").ToString()
                               : FARO_TEXT("Editor", "MultipleNo", "Selección múltiple desactivada.").ToString();
                    Context.SetStatus(Text, false);
                    break;
                case EViewportEditAction::CreateActor:
                {
                    const FScopedTransaction Transaction(&History, FString(), {});
                    AActor* Actor = EditorWorld.SpawnMeshActor(GetSpawnLocation());
                    if (Actor == nullptr)
                    {
                        bEditFailed = true;
                        Text = FARO_TEXT("Editor", "ActorNoCreado", "No se pudo crear el actor; el motivo está en el registro.").ToString();
                        break;
                    }
                    Selection.Set({Actor});
                    History.SetLabel(MakeChangeLabel(FARO_TEXT("Editor", "HistCrear", "Crear {}"), {Actor})); // el nombre se sabe ahora
                    SyncScene();
                    Text = FormatText(FARO_TEXT("Editor", "ActorCreado", "Creado {}, seleccionado. {}"), Actor->GetActorLabel(),
                                      DescribeLocation(*Actor));
                    break;
                }
                case EViewportEditAction::SelectNext:
                case EViewportEditAction::SelectPrevious:
                {
                    // Orden estable del nivel; se parte del principal y se da la vuelta al llegar al final.
                    const TArray<AActor*> All = EditorWorld.GetVisibleActors();
                    const auto Found = std::find(All.begin(), All.end(), Selection.GetPrimary());
                    const ptrdiff_t Count = static_cast<ptrdiff_t>(All.size());
                    ptrdiff_t Index = Found == All.end() ? (Action == EViewportEditAction::SelectNext ? -1 : 0) : Found - All.begin();
                    Index = (Index + (Action == EViewportEditAction::SelectNext ? 1 : Count - 1)) % Count;
                    EditorWorld.SelectWithGroup(All[static_cast<size_t>(Index)]);
                    TraversalActor = Selection.GetPrimary();
                    Text = DescribeSelection();
                    break;
                }
                case EViewportEditAction::DeleteSelection:
                {
                    const TArray<AActor*> Doomed = Selection.Get();
                    std::vector<FString> Names;
                    for (const AActor* Actor : Doomed)
                    {
                        Names.push_back(Actor->GetActorLabel());
                    }
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(FARO_TEXT("Editor", "HistEliminar", "Eliminar {}"), Doomed), Doomed);
                    const int32 Count = EditorWorld.DestroyActors(Doomed);
                    TraversalActor = nullptr;
                    SyncScene();
                    // Sin pedir confirmación, pero diciendo que tiene vuelta atrás.
                    Text = FormatText(FARO_TEXT("Editor", "ActoresEliminados", "Eliminados {} actores: {}. Deshacer los recupera."), Count,
                                      JoinNames(Names));
                    break;
                }
                case EViewportEditAction::SelectAll:
                    Selection.Set(EditorWorld.GetVisibleActors());
                    Text = DescribeSelection();
                    break;
                case EViewportEditAction::SelectNone:
                    Selection.Clear();
                    Text = DescribeSelection();
                    break;
                case EViewportEditAction::FrameSelection:
                    FrameActors(Selection.IsEmpty() ? EditorWorld.GetVisibleActors() : Selection.Get());
                    Text = FString::Printf("{} {}",
                                           Selection.IsEmpty() ? FARO_TEXT("Editor", "EncuadradoNivel", "Encuadrado todo el nivel.").ToString()
                                                               : FARO_TEXT("Editor", "EncuadradaSeleccion", "Encuadrada la selección.").ToString(),
                                           DescribeCamera());
                    break;
                }
                // Lo que mueve o crea actores dice si ahora se solapan (06C). Un actor nuevo parte
                // sin solapes conocidos: si nace dentro de otro, se dice.
                if (Action == EViewportEditAction::ExactTransform || Action == EViewportEditAction::AlignToFloor ||
                    Action == EViewportEditAction::SnapToSurface || Action == EViewportEditAction::Duplicate ||
                    Action == EViewportEditAction::CreateActor)
                {
                    const bool bNewActors = Action == EViewportEditAction::Duplicate || Action == EViewportEditAction::CreateActor;
                    Text = AppendOverlapNote(Text, bNewActors ? TArray<FString>{} : OverlapsBefore);
                }
                HoverAxis = EGizmoAxis::None;
                bNeedsFrame = true;
                UpdateDescription();
                // Un fallo, y la respuesta a una tecla que elige actor, se dicen con cualquier verbosidad.
                const bool bStep = Action == EViewportEditAction::SelectNext || Action == EViewportEditAction::SelectPrevious;
                if (bStep && bFocusSpoken && EditorWorld.GetSelection().Num() == 1)
                {
                    return; // ya lo ha dicho el foco UIA
                }
                Context.Announce({.Text = Text,
                                  .Importance = bEditFailed || bStep ? AccessibilityKit::EAnnounceImportance::Essential : AccessibilityKit::EAnnounceImportance::Normal,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .Cue = bEditFailed ? AccessibilityKit::EAnnounceCue::Error : AccessibilityKit::EAnnounceCue::None,
                                  .ActivityId = "Faro.Edicion"});
            }

            // --- Deshacer y rehacer (07B) -----------------------------------------------------------
            [[nodiscard]] static FText ModeLabel(EGizmoMode Mode)
            {
                switch (Mode)
                {
                case EGizmoMode::Rotate:
                    return FARO_TEXT("Editor", "HistRotar", "Rotar {}");
                case EGizmoMode::Scale:
                    return FARO_TEXT("Editor", "HistEscalar", "Escalar {}");
                case EGizmoMode::Translate:
                default:
                    return FARO_TEXT("Editor", "HistMover", "Mover {}");
                }
            }

            // Un paso (Ctrl+Z, Ctrl+Y) o varios de golpe (panel Historial).
            void GoToHistory(int32 Position)
            {
                const int32 Before = History.GetPosition();
                if (!HasWorld() || MouseOp != EMouseOp::None || !History.GoTo(Position))
                {
                    if (MouseOp != EMouseOp::None)
                    {
                        Context.SetStatus(
                            FARO_TEXT("Editor", "HistCambioEnCurso", "Hay un cambio a medias: termínalo antes de deshacer o rehacer.").ToString(), true);
                    }
                    return;
                }
                const bool bUndo = Position < Before;
                const int32 Steps = std::abs(Position - Before);
                FString Text;
                if (Steps == 1)
                {
                    Text = FormatText(bUndo ? FARO_TEXT("Editor", "HistDeshecho", "Deshacer: {}") : FARO_TEXT("Editor", "HistRehecho", "Rehacer: {}"),
                                      History.GetLabel(std::min(Position, Before)));
                }
                else
                {
                    Text = FormatText(bUndo ? FARO_TEXT("Editor", "HistDeshechos", "Deshechos {} cambios.")
                                            : FARO_TEXT("Editor", "HistRehechos", "Rehechos {} cambios."),
                                      Steps);
                    if (Position > 0)
                    {
                        Text = FString::Printf("{} {}", Text,
                                               FormatText(FARO_TEXT("Editor", "HistUltimo", "Último aplicado: {}."), History.GetLabel(Position - 1)));
                    }
                }
                TraversalActor = EditorWorld.GetSelection().GetPrimary();
                HoverAxis = EGizmoAxis::None;
                SyncScene();
                bNeedsFrame = true;
                UpdateDescription();
                Context.Announce({.Text = Text,
                                  .Detail = DescribeSelection(),
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .Cue = AccessibilityKit::EAnnounceCue::Success,
                                  .ActivityId = "Faro.Edicion"});
            }

            // --- Edición con teclado (06B) ---------------------------------------------------------
            [[nodiscard]] static bool IsNudge(EViewportEditAction Action) noexcept
            {
                return Action >= EViewportEditAction::NudgeXPositive && Action <= EViewportEditAction::NudgeZNegativeFine;
            }

            [[nodiscard]] FNudgeSteps MakeNudgeSteps() const
            {
                FNudgeSteps Steps;
                if (const FEditorPreferences* Prefs = Context.Preferences)
                {
                    Steps.Move = static_cast<float>(Prefs->ViewportMoveStep);
                    Steps.RotateDegrees = static_cast<float>(Prefs->ViewportRotateStep);
                    Steps.Scale = static_cast<float>(Prefs->ViewportScaleStep) / 100.0f;
                }
                return Steps;
            }

            [[nodiscard]] static std::vector<FString> NamesOf(const TArray<AActor*>& Actors)
            {
                std::vector<FString> Names;
                for (const AActor* Actor : Actors)
                {
                    Names.push_back(Actor->GetActorLabel());
                }
                return Names;
            }

            // Orbitar y acercar con teclado giran alrededor del centro de la selección.
            void CenterOrbitOnSelection()
            {
                FVector3 Center;
                float Radius = 0.0f;
                if (HasWorld() && ComputeBounds(EditorWorld.GetSelection().Get(), Center, Radius))
                {
                    Viewport.GetMeshScene().GetOrbit().Target = Center;
                }
            }

            // Tab / Mayús+Tab. Al pasar del último (o del primero) el foco sale de la vista hacia
            // el control siguiente o anterior de la ventana, como en cualquier lista de Windows.
            void Traverse(bool bForward)
            {
                TArray<AActor*> Order;
                if (HasWorld())
                {
                    const ETraversalOrder SortBy = Context.Preferences != nullptr && Context.Preferences->ViewportTraversal == EViewportTraversalOrder::Name
                                                       ? ETraversalOrder::Name
                                                       : ETraversalOrder::Distance;
                    Order = SortForTraversal(EditorWorld.GetVisibleActors(), SortBy, MakeView().Camera.Position);
                }
                const auto Found = std::find(Order.begin(), Order.end(), TraversalActor);
                const int32 Current = Found == Order.end() ? INDEX_NONE : static_cast<int32>(Found - Order.begin());
                const int32 Next = StepTraversal(static_cast<int32>(Order.size()), Current, bForward);
                if (Next == INDEX_NONE)
                {
                    TraversalActor = nullptr;
                    HWND Root = GetAncestor(Surface, GA_ROOT);
                    HWND Target = GetNextDlgTabItem(Root, Surface, bForward ? FALSE : TRUE);
                    if (Target != nullptr && Target != Surface)
                    {
                        SetFocus(Target); // el lector anuncia el control que recibe el foco
                    }
                    return;
                }
                AActor* Chosen = Order[static_cast<size_t>(Next)];
                TraversalActor = Chosen;
                EditorWorld.SelectWithGroup(Chosen);
                HoverAxis = EGizmoAxis::None;
                bNeedsFrame = true;
                UpdateDescription();
                if (bFocusSpoken && EditorWorld.GetSelection().Num() == 1)
                {
                    return; // ya lo ha dicho el foco UIA
                }
                Context.Announce({.Text = FormatText(FARO_TEXT("Editor", "RecorridoPosicion", "{} ({} de {})"), DescribeSelection(), Next + 1,
                                                     Order.size()),
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .ActivityId = "Faro.Seleccion"});
            }

            // Flechas y Re Pág/Av Pág. Sin selección, la cámara (lo que hacían antes de 06B).
            void OnNudge(EViewportEditAction Action)
            {
                const int32 Offset = static_cast<int32>(Action) - static_cast<int32>(EViewportEditAction::NudgeXPositive);
                const bool bFine = Offset >= 6;
                const int32 Direction = Offset % 6; // X+, X-, Y+, Y-, Z+, Z-
                const ENudgeAxis Axis = static_cast<ENudgeAxis>(Direction / 2);
                const float Sign = (Direction % 2) == 0 ? 1.0f : -1.0f;
                if (!HasWorld() || EditorWorld.GetSelection().IsEmpty())
                {
                    static constexpr EViewportCameraAction Normal[6] = {EViewportCameraAction::OrbitUp,    EViewportCameraAction::OrbitDown,
                                                                        EViewportCameraAction::OrbitRight, EViewportCameraAction::OrbitLeft,
                                                                        EViewportCameraAction::ZoomIn,     EViewportCameraAction::ZoomOut};
                    static constexpr EViewportCameraAction Fine[6] = {EViewportCameraAction::PanUp,    EViewportCameraAction::PanDown,
                                                                      EViewportCameraAction::PanRight, EViewportCameraAction::PanLeft,
                                                                      EViewportCameraAction::ZoomIn,   EViewportCameraAction::ZoomOut};
                    OnCameraAction((bFine ? Fine : Normal)[Direction]);
                    return;
                }
                FEditorSelection& Selection = EditorWorld.GetSelection();
                if (RefuseIfLocked(Selection.Get()))
                {
                    return;
                }
                AActor* Primary = Selection.GetPrimary();
                const FTransform Pivot = Primary->GetActorTransform();
                const TArray<FString> OverlapsBefore = PrimaryOverlaps();
                const float Amount = GetNudgeAmount(MakeNudgeSteps(), Gizmo.Mode, bFine) * Sign;
                {
                    // Mantener la flecha es un solo paso del historial; cada pulsación, uno distinto.
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(ModeLabel(Gizmo.Mode), Selection.Get()), Selection.Get(),
                        FString::Printf("Paso.{}.{}", static_cast<int32>(Action), static_cast<int32>(Gizmo.Mode)), Context.bInputRepeat);
                    for (AActor* Actor : FEditorWorld::GetTopmost(Selection.Get()))
                    {
                        Actor->SetActorTransform(ApplyNudge(Actor->GetActorTransform(), Pivot.Translation, Pivot.Rotation, Gizmo, Axis, Amount));
                    }
                }
                SyncScene();
                HoverAxis = EGizmoAxis::None;
                UpdateDescription();
                FString Text = DescribeKeyboardResult(*Primary, Gizmo.Mode);
                if (Selection.Num() > 1)
                {
                    Text = FString::Printf("{} {}", Text,
                                           FormatText(FARO_TEXT("Editor", "ResultadoVarios", "Con él cambiaron otros {} actores."), Selection.Num() - 1));
                }
                Text = AppendOverlapNote(Text, OverlapsBefore);
                Context.Announce({.Text = Text,
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential, // responde a la tecla, como el eco de Detalles
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .ActivityId = "Faro.Edicion"});
            }

            [[nodiscard]] static FString DescribeKeyboardResult(const AActor& Actor, EGizmoMode Mode)
            {
                const FString Name = Actor.GetActorLabel();
                switch (Mode)
                {
                case EGizmoMode::Translate:
                    return DescribeMovedTo(Name, Actor.GetActorLocation());
                case EGizmoMode::Rotate:
                    return DescribeRotatedTo(Name, Actor.GetActorRotation());
                case EGizmoMode::Scale:
                default:
                    return DescribeScaledTo(Name, Actor.GetActorScale3D());
                }
            }

            // Ctrl+T: valores exactos del actor principal (los demás seleccionados no cambian).
            FString RunExactTransform()
            {
                FEditorSelection& Selection = EditorWorld.GetSelection();
                AActor* Primary = Selection.GetPrimary();
                const FString Name = Primary->GetActorLabel();
                FTransformDialogValues Values;
                Values.Location = Primary->GetActorLocation();
                Values.Rotation = Primary->GetActorRotation();
                Values.Scale = Primary->GetActorScale3D();
                const FString Subject = Selection.Num() > 1
                                            ? FormatText(FARO_TEXT("Editor", "TransformacionPrincipal", "{} (el principal; los otros {} no cambian)"), Name,
                                                         Selection.Num() - 1)
                                            : Name;
                const bool bAccepted = RunTransformDialog(GetAncestor(Surface, GA_ROOT), Subject, Values, Context.Font);
                SetFocus(Surface);
                if (!bAccepted)
                {
                    return FARO_TEXT("Editor", "TransformacionCancelada", "Transformación cancelada; nada cambió.").ToString();
                }
                {
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(FARO_TEXT("Editor", "HistTransformar", "Transformar {}"), {Primary}), {Primary});
                    Primary->SetActorLocation(Values.Location);
                    Primary->SetActorRotation(Values.Rotation);
                    Primary->SetActorScale3D(Values.Scale);
                }
                SyncScene();
                const FRotator Rotation = Primary->GetActorRotation();
                const FVector3 Scale = Primary->GetActorScale3D();
                return FString::Printf("{} {}", DescribeMovedTo(Name, Primary->GetActorLocation()),
                                       FormatText(FARO_TEXT("Editor", "TransformacionResto",
                                                            "Cabeceo {}, guiñada {}, alabeo {} grados. Escala X {}, Y {}, Z {}."),
                                                  FormatNumber(Rotation.Pitch), FormatNumber(Rotation.Yaw), FormatNumber(Rotation.Roll),
                                                  FormatNumber(Scale.X), FormatNumber(Scale.Y), FormatNumber(Scale.Z)));
            }

            [[nodiscard]] FWorldBox GetActorBox(const AActor& Actor)
            {
                FVector3 Corners[8];
                GetActorCorners(Actor, Corners);
                FWorldBox Box{Corners[0], Corners[0]};
                for (const FVector3& Corner : Corners)
                {
                    Box.Min = {FMath::Min(Box.Min.X, Corner.X), FMath::Min(Box.Min.Y, Corner.Y), FMath::Min(Box.Min.Z, Corner.Z)};
                    Box.Max = {FMath::Max(Box.Max.X, Corner.X), FMath::Max(Box.Max.Y, Corner.Y), FMath::Max(Box.Max.Z, Corner.Z)};
                }
                return Box;
            }

            // Fin (suelo) y Mayús+Fin (superficie de debajo). Cada actor seleccionado cae por su
            // cuenta; los seleccionados no sirven de apoyo entre sí (se mueven a la vez).
            // Una forma por actor, del tamaño de su malla. Se anuncia la del principal.
            FString AddCollisionToSelection(ECollisionShapeKind Kind)
            {
                const FEditorSelection& Selection = EditorWorld.GetSelection();
                const UPrimitiveComponent* Added = nullptr;
                {
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(FARO_TEXT("Editor", "HistAnadirColision", "Añadir colisión a {}"), Selection.Get()),
                        Selection.Get());
                    for (AActor* Actor : Selection.Get())
                    {
                        FVector3 Corners[8];
                        GetActorCorners(*Actor, Corners);
                        const UPrimitiveComponent* Component = AddCollision(*Actor, Kind, Corners);
                        Added = Actor == Selection.GetPrimary() ? Component : Added;
                    }
                }
                SyncScene();
                if (Added == nullptr)
                {
                    bEditFailed = true;
                    return FARO_TEXT("Editor", "ColisionFallo", "No se pudo añadir la colisión.").ToString();
                }
                FString Text = FormatText(FARO_TEXT("Editor", "ColisionAnadida", "Añadida a {}: {}."), Selection.GetPrimary()->GetActorLabel(),
                                          DescribeCollision(*Added));
                if (Selection.Num() > 1)
                {
                    Text = FString::Printf("{} {}", Text,
                                           FormatText(FARO_TEXT("Editor", "ResultadoVarios", "Con él cambiaron otros {} actores."), Selection.Num() - 1));
                }
                if (Context.Preferences != nullptr && !Context.Preferences->bViewportCollision)
                {
                    Text = FString::Printf("{} {}", Text,
                                           FARO_TEXT("Editor", "ColisionOculta", "Los contornos de colisión están ocultos.").ToString());
                }
                return Text;
            }

            // Uno por actor. Se anuncia el del principal.
            FString AddAudioToSelection(bool bBeacon, const FString& SoundPath)
            {
                const FEditorSelection& Selection = EditorWorld.GetSelection();
                const UAudioComponent* Added = nullptr;
                {
                    const FScopedTransaction Transaction(&History,
                                                         MakeChangeLabel(bBeacon ? FARO_TEXT("Editor", "HistAnadirBaliza", "Añadir baliza a {}")
                                                                                 : FARO_TEXT("Editor", "HistAnadirSonido", "Añadir sonido a {}"),
                                                                         Selection.Get()),
                                                         Selection.Get());
                    for (AActor* Actor : Selection.Get())
                    {
                        const UAudioComponent* const Component = AddAudio(*Actor, bBeacon, SoundPath);
                        Added = Actor == Selection.GetPrimary() ? Component : Added;
                    }
                }
                SyncScene();
                if (Added == nullptr)
                {
                    bEditFailed = true;
                    return FARO_TEXT("Editor", "SonidoNoAnadido", "No se pudo añadir el sonido.").ToString();
                }
                const FString Text = FormatText(FARO_TEXT("Editor", "SonidoAnadido", "Añadido a {}: {}. Se ajusta en Detalles."),
                                                Selection.GetPrimary()->GetActorLabel(), DescribeAudio(*Added));
                return Selection.Num() == 1
                           ? Text
                           : FString::Printf("{} {}", Text,
                                             FormatText(FARO_TEXT("Editor", "ResultadoVarios", "Con él cambiaron otros {} actores."), Selection.Num() - 1));
            }

            void AskSound()
            {
                const HWND Focus = GetFocus();
                FString Path;
                const bool bChosen =
                    RunAssetPickerDialog(GetAncestor(Hwnd, GA_ROOT), FARO_TEXT("Editor", "SonidoElegir", "Sonido o Sound Cue que se añade").ToString(),
                                         "fasset", Path, Context.Font, Context.DpiScale, false, MakeAssetTypeFilter(Context.Assets, "Sound;SoundCue"));
                if (Focus != nullptr && IsWindow(Focus))
                {
                    SetFocus(Focus);
                }
                if (!bChosen || Path.IsEmpty())
                {
                    return;
                }
                const FString Text = AddAudioToSelection(false, Path);
                bNeedsFrame = true;
                UpdateDescription();
                Context.NotifyWhenReady({.Text = Text, .Cue = AccessibilityKit::EAnnounceCue::Success, .ActivityId = "Faro.Edicion"});
            }

            // Como se oye desde la cámara del viewport. El texto dice además qué es.
            void ListenToActor(const AActor& Actor)
            {
                const auto* const Component = Actor.FindComponentByClass<UAudioComponent>();
                const auto* const Beacon = Cast<const UAudioBeaconComponent>(Component);
                FSoundPlayback Playback;
                FString Text;
                if (Beacon != nullptr && Beacon->SoundPath.IsEmpty())
                {
                    Playback.Segments.push_back({.Sound = std::make_shared<Audio::FSoundData>(Beacon->MakeBeaconTone())});
                }
                else if (!FSoundLibrary::Get().MakePlayback(Component->SoundPath.View(), ListenState, Playback, Text))
                {
                    Text = Component->SoundPath.IsEmpty() ? FARO_TEXT("Editor", "SonidoPorElegir", "Falta elegir el sonido: propiedad Sonido, en Detalles.").ToString()
                                                          : Text;
                }
                if (!Playback.Segments.empty())
                {
                    const FSceneCamera Camera = MakeSceneCamera();
                    Audio::FAudioEngine::Get().SetListener({.Location = Camera.Position, .Forward = Camera.Forward, .Up = Camera.Up});
                    Audio::FPlayParams Params = Component->MakePlayParams();
                    Params.bLoop = false; // un aviso basta para reconocerlo
                    Text = Context.TogglePreview(FString::Printf("actor:{}", Actor.GetName()), DescribeAudio(*Component), std::move(Playback), Params);
                    // Demasiado lejos de la cámara no suena, y sin decirlo parecería que la orden falla.
                    const float Reach = Component->InnerRadius + Component->FalloffDistance;
                    const float Distance = (Component->GetComponentLocation() - Camera.Position).Length();
                    if (Text.IsEmpty() && Component->bSpatial && Distance >= Reach)
                    {
                        Text = FormatText(FARO_TEXT("Editor", "SonidoLejos", "No se oye desde aquí: está a {} de la cámara y llega hasta {}."),
                                          DescribeMeters(Distance), DescribeMeters(Reach));
                    }
                }
                if (!Text.IsEmpty())
                {
                    Context.Announce({.Text = Text,
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .ActivityId = "Faro.Edicion"});
                }
            }

            FString DropSelection(bool bOntoSurface)
            {
                FEditorSelection& Selection = EditorWorld.GetSelection();
                TArray<FWorldBox> Others;
                if (bOntoSurface)
                {
                    for (const AActor* Actor : EditorWorld.GetVisibleActors())
                    {
                        // Tampoco lo que cuelga de un seleccionado: cae con él.
                        if (!Selection.Contains(Actor) && std::none_of(Selection.Get().begin(), Selection.Get().end(), [Actor](const AActor* Parent) {
                                return Actor->IsAttachedToActor(Parent);
                            }))
                        {
                            Others.push_back(GetActorBox(*Actor));
                        }
                    }
                }
                {
                    const FScopedTransaction Transaction(
                        &History, MakeChangeLabel(FARO_TEXT("Editor", "HistApoyar", "Apoyar {}"), Selection.Get()), Selection.Get());
                    for (AActor* Actor : FEditorWorld::GetTopmost(Selection.Get()))
                    {
                        const FWorldBox Box = GetActorBox(*Actor);
                        const float Offset = bOntoSurface ? ComputeSurfaceOffset(Box, Others) : ComputeFloorOffset(Box);
                        Actor->SetActorLocation(Actor->GetActorLocation() + FVector3(0.0f, 0.0f, Offset));
                    }
                }
                SyncScene();
                const AActor* Primary = Selection.GetPrimary();
                FString Text = FString::Printf("{} {}",
                                               bOntoSurface ? FARO_TEXT("Editor", "AjustadoSuperficie", "Apoyado en la superficie de debajo.").ToString()
                                                            : FARO_TEXT("Editor", "AlineadoSuelo", "Apoyado en el suelo.").ToString(),
                                               DescribeMovedTo(Primary->GetActorLabel(), Primary->GetActorLocation()));
                if (Selection.Num() > 1)
                {
                    Text = FString::Printf("{} {}", Text,
                                           FormatText(FARO_TEXT("Editor", "ResultadoVarios", "Con él cambiaron otros {} actores."), Selection.Num() - 1));
                }
                return Text;
            }

            // Donde la mirada toca el suelo (Z = 0), si está a una distancia razonable; si no, bajo
            // el punto que mira la cámara. Con ajuste a rejilla, en la rejilla.
            // Pixel: por dónde pasa la mirada (de serie, el centro de la vista).
            [[nodiscard]] FVector3 GetSpawnLocation(std::optional<FVector2> Pixel = std::nullopt)
            {
                const FViewportView View = MakeView();
                FVector3 Origin;
                FVector3 Direction;
                View.ScreenRay(Pixel.value_or(FVector2(View.Width * 0.5f, View.Height * 0.5f)), Origin, Direction);
                const Renderer::FOrbitCamera& Orbit = Viewport.GetMeshScene().GetOrbit();
                FVector3 Location(Orbit.Target.X, Orbit.Target.Y, 0.0f);
                if (Direction.Z < -1.e-3f)
                {
                    const float Distance = -Origin.Z / Direction.Z;
                    if (Distance > 0.0f && Distance < Orbit.Distance * 4.0f)
                    {
                        Location = Origin + Direction * Distance;
                        Location.Z = 0.0f;
                    }
                }
                if (Gizmo.bSnap)
                {
                    Location.X = SnapValue(Location.X, Gizmo.TranslateSnap);
                    Location.Y = SnapValue(Location.Y, Gizmo.TranslateSnap);
                }
                return Location;
            }

            // --- Textos ---------------------------------------------------------------------------
            // Número legible: entero si lo es (a una décima), si no con un decimal y la coma del idioma.
            [[nodiscard]] static FString FormatNumber(float Value) { return FormatEditorNumber(Value); }

            // "Faro_1, Faro_2 y 3 más": los primeros nombres; el resto, contado.
            [[nodiscard]] static FString JoinNames(const std::vector<FString>& Names)
            {
                if (Names.size() <= MaxNamesSpoken)
                {
                    return FString::Join(Names, ", ");
                }
                const std::vector<FString> First(Names.begin(), Names.begin() + MaxNamesSpoken);
                return FormatText(FARO_TEXT("Editor", "NombresYMas", "{} y {} más"), FString::Join(First, ", "), Names.size() - MaxNamesSpoken);
            }

            [[nodiscard]] static FString DescribeLocation(const AActor& Actor)
            {
                const FVector3 Location = Actor.GetActorLocation();
                return FormatText(FARO_TEXT("Editor", "PosicionActor", "En X {}, Y {}, Z {} centímetros."), FormatNumber(Location.X),
                                  FormatNumber(Location.Y), FormatNumber(Location.Z));
            }

            [[nodiscard]] FString DescribeLevel() const
            {
                return FormatText(FARO_TEXT("Editor", "NivelEditor", "Nivel del editor con {} actores."), EditorWorld.GetActorCount());
            }

            [[nodiscard]] FString DescribeSelection() const
            {
                const FEditorSelection& Selection = EditorWorld.GetSelection();
                if (Selection.IsEmpty())
                {
                    return FARO_TEXT("Editor", "SinSeleccion", "Nada seleccionado.").ToString();
                }
                const AActor* Primary = Selection.GetPrimary();
                if (Selection.Num() == 1)
                {
                    return FormatText(FARO_TEXT("Editor", "SeleccionUno", "Seleccionado {}. {}"), NameWithState(*Primary),
                                      DescribeLocation(*Primary));
                }
                // Con muchos, solo los primeros: una lista de cincuenta nombres no se puede escuchar. Los
                // bloqueados y ocultos se nombran siempre, porque cambian lo que se puede hacer.
                constexpr size_t MaxNames = 5;
                std::vector<FString> Names;
                size_t Omitted = 0;
                for (const AActor* Actor : Selection.Get())
                {
                    if (Names.size() < MaxNames || Actor->bLockedInEditor || Actor->IsHiddenInEditor())
                    {
                        Names.push_back(NameWithState(*Actor));
                    }
                    else
                    {
                        ++Omitted;
                    }
                }
                if (Omitted > 0)
                {
                    Names.push_back(FormatText(FARO_TEXT("Editor", "SeleccionOtros", "{} más"), Omitted));
                }
                return FormatText(FARO_TEXT("Editor", "SeleccionVarios", "{} actores seleccionados: {}. El gizmo está en {}."), Selection.Num(),
                                  JoinNames(Names), Primary->GetActorLabel());
            }

            [[nodiscard]] FString DescribeGizmoState() const
            {
                const FText Mode = Gizmo.Mode == EGizmoMode::Translate ? FARO_TEXT("Editor", "GizmoModoMover", "Gizmo de mover")
                                   : Gizmo.Mode == EGizmoMode::Rotate  ? FARO_TEXT("Editor", "GizmoModoRotar", "Gizmo de rotar")
                                                                       : FARO_TEXT("Editor", "GizmoModoEscalar", "Gizmo de escalar");
                const FText Space = (Gizmo.Mode == EGizmoMode::Scale || Gizmo.Space == EGizmoSpace::Local)
                                        ? FARO_TEXT("Editor", "GizmoEjesActor", "con los ejes del actor")
                                        : FARO_TEXT("Editor", "GizmoEjesMundo", "con los ejes del mundo");
                const FText Snap = Gizmo.bSnap ? FARO_TEXT("Editor", "GizmoConRejilla", "con ajuste a rejilla")
                                               : FARO_TEXT("Editor", "GizmoSinRejilla", "sin ajuste a rejilla");
                return FormatText(FARO_TEXT("Editor", "GizmoEstado", "{}, {}, {}."), Mode.ToString(), Space.ToString(), Snap.ToString());
            }

            [[nodiscard]] static FString DescribeHandle(EGizmoMode Mode, EGizmoAxis Axis)
            {
                if (Axis == EGizmoAxis::Center)
                {
                    return Mode == EGizmoMode::Scale
                               ? FARO_TEXT("Editor", "AsaEscalarTodo", "Asa central: escalar en los tres ejes (cubo blanco).").ToString()
                               : FARO_TEXT("Editor", "AsaMoverPantalla", "Asa central: mover en el plano de la pantalla (cuadrado blanco).").ToString();
                }
                // En alto contraste los ejes no llevan esos colores: decirlos confundiría a quien los busca.
                const bool bContrast = FSystemSettings::Get().IsHighContrast();
                static const FText AxisNames[3] = {FARO_TEXT("Editor", "EjeXRojo", "X (rojo)"), FARO_TEXT("Editor", "EjeYVerde", "Y (verde)"),
                                                   FARO_TEXT("Editor", "EjeZAzul", "Z (azul)")};
                const int AxisIndex = static_cast<int>(Axis) - static_cast<int>(EGizmoAxis::X);
                const FString Name = bContrast ? FString(std::string_view("XYZ").substr(static_cast<size_t>(AxisIndex), 1)) : AxisNames[AxisIndex].ToString();
                switch (Mode)
                {
                case EGizmoMode::Translate:
                    return FormatText(FARO_TEXT("Editor", "AsaMover", "Flecha: mover en el eje {}."), Name);
                case EGizmoMode::Rotate:
                    return FormatText(FARO_TEXT("Editor", "AsaRotar", "Anillo: rotar alrededor del eje {}."), Name);
                case EGizmoMode::Scale:
                default:
                    return FormatText(FARO_TEXT("Editor", "AsaEscalar", "Cubo: escalar en el eje {}."), Name);
                }
            }

            // "Faro_2 movido. En X 120, Y 0, Z 0 centímetros." (y cuántos más, si hay varios).
            [[nodiscard]] FString DescribeDragResult() const
            {
                const AActor* Primary = EditorWorld.GetSelection().GetPrimary();
                if (Primary == nullptr)
                {
                    return FString();
                }
                const FString Name = Primary->GetActorLabel();
                FString Text;
                switch (Drag.IsActive() ? Drag.GetMode() : Gizmo.Mode)
                {
                case EGizmoMode::Translate:
                    Text = FormatText(FARO_TEXT("Editor", "ResultadoMover", "{} movido. {}"), Name, DescribeLocation(*Primary));
                    break;
                case EGizmoMode::Rotate:
                {
                    const FRotator Rotation = Primary->GetActorRotation();
                    Text = FormatText(FARO_TEXT("Editor", "ResultadoRotar",
                                                "{} girado {} grados. Orientación: cabeceo {}, guiñada {}, alabeo {} grados."),
                                      Name, FormatNumber(LastDelta.AngleDegrees), FormatNumber(Rotation.Pitch), FormatNumber(Rotation.Yaw),
                                      FormatNumber(Rotation.Roll));
                    break;
                }
                case EGizmoMode::Scale:
                {
                    const FVector3 Scale = Primary->GetActorScale3D();
                    Text = FormatText(FARO_TEXT("Editor", "ResultadoEscalar", "Escala de {}: X {}, Y {}, Z {}."), Name, FormatNumber(Scale.X),
                                      FormatNumber(Scale.Y), FormatNumber(Scale.Z));
                    break;
                }
                }
                if (DragActors.size() > 1)
                {
                    Text = FString::Printf("{} {}", Text,
                                           FormatText(FARO_TEXT("Editor", "ResultadoVarios", "Con él cambiaron otros {} actores."),
                                                      DragActors.size() - 1));
                }
                return Text;
            }

            FEditorWorld EditorWorld;
            Audio::FSoundCueState ListenState; // para que un cue no repita al volver a escucharlo
            FTransactionHistory History{EditorWorld};
            uint64 SavedRevision = 0; // la del historial al abrir o guardar el nivel
            bool bLevelReadable = false;
            FString LevelProblem;
            TArray<AActor*> DrawnActors; // índice del búfer de selección → actor
            std::set<std::string> LoadedMeshes;   // claves añadidas a la escena
            std::set<std::string> FailedMeshes;   // no volver a intentarlas en cada fotograma
            std::set<std::string> ReportedMeshes; // "actor|ruta" ya anunciados
            FGizmoSettings Gizmo;
            FGizmoDrag Drag;
            FGizmoDelta LastDelta;
            EGizmoAxis HoverAxis = EGizmoAxis::None;
            TArray<AActor*> DragActors;
            TArray<FTransform> DragStarts;
            EMouseOp MouseOp = EMouseOp::None;
            UINT MouseButton = 0;
            FVector2 MouseStart;
            FVector2 MouseLast;
            bool bMouseMoved = false;
            bool bFlyMoved = false;
            bool bMouseControl = false;
            // Hubo un gesto con Alt: al soltar Alt no debe activarse la barra de menús.
            bool bAltGesture = false;
            float FlySpeed = DefaultFlySpeed;
            // Último actor elegido con Tab (o con el ratón, la búsqueda o N). Solo se compara, nunca
            // se usa sin buscarlo antes entre los actores vivos. Se olvida al recibir el foco: entrar
            // en la vista con Tab empieza por el primero.
            const AActor* TraversalActor = nullptr;
            bool bFocusSpoken = false; // la última sincronización movió el foco UIA y hay un lector que lo dice
            bool bEditFailed = false;  // la orden en curso no ha podido hacer nada
            FDelegateHandle GameReloadedHandle;
            // Solapes del principal al empezar un arrastre del gizmo (para decir solo los nuevos).
            TArray<FString> DragOverlapsBefore;

            // =====================================================================================
            // La escena para quien no la ve (06C)
            // =====================================================================================
            // Identificadores UIA estables: un número por actor que no se reutiliza (un actor
            // nuevo en la misma dirección de memoria que uno borrado recibe otro número).
            std::unordered_map<const AActor*, uint64> ActorIds;
            uint64 NextActorId = 1;
            // Lo último que se comunicó a UIA, para avisar solo de cambios reales.
            TArray<AActor*> UiaActors;
            TArray<AActor*> UiaSelection;
            // Lo último comunicado de cada actor: si cambia, se avisa a quien lo tenga en caché.
            struct FUiaActorState
            {
                FTransform Transform;
                bool bSelected = false;
            };
            std::unordered_map<const AActor*, FUiaActorState> UiaActorStates;
            // Caché para UIA: un lector pide decenas de propiedades por actor seguidas; se calculan
            // una vez. La lista se rehace al cambiar los actores (SyncScene, SyncAccessibility) y
            // los datos de cada actor caducan enseguida (la cámara puede haberse movido).
            static constexpr ULONGLONG UiaInfoLifetimeMs = 250;
            bool bUiaCacheValid = false;
            TArray<AActor*> UiaCacheActors;
            std::unordered_map<uint64, int32> UiaCacheIndex;
            struct FUiaCachedInfo
            {
                AccessibilityKit::FSceneItemInfo Info;
                ULONGLONG Time = 0;
            };
            std::unordered_map<uint64, FUiaCachedInfo> UiaInfoCache;

            void InvalidateUiaCache()
            {
                bUiaCacheValid = false;
                UiaInfoCache.clear();
            }

            const TArray<AActor*>& GetUiaActors()
            {
                if (!bUiaCacheValid)
                {
                    UiaCacheActors = HasWorld() ? EditorWorld.GetVisibleActors() : TArray<AActor*>{};
                    UiaCacheIndex.clear();
                    for (size_t Index = 0; Index < UiaCacheActors.size(); ++Index)
                    {
                        UiaCacheIndex[IdOf(UiaCacheActors[Index])] = static_cast<int32>(Index);
                    }
                    bUiaCacheValid = true;
                }
                return UiaCacheActors;
            }

            [[nodiscard]] FSceneCamera MakeSceneCamera()
            {
                const FViewportView View = MakeView();
                FSceneCamera Camera;
                Camera.Position = View.Camera.Position;
                Camera.Forward = View.Camera.GetForward();
                Camera.Right = View.Camera.GetRight();
                Camera.Up = View.Camera.GetUp();
                return Camera;
            }

            [[nodiscard]] FSceneActorInfo MakeActorInfo(const AActor& Actor, bool bWithDetails)
            {
                FSceneActorInfo Info;
                Info.Name = Actor.GetActorLabel();
                Info.Box = GetActorBox(Actor);
                Info.Transform = Actor.GetActorTransform();
                Info.bSelected = EditorWorld.GetSelection().Contains(&Actor);
                if (bWithDetails)
                {
                    Info.TypeName = Actor.GetClass().GetDisplayName().ToString();
                    for (const UActorComponent* Component : Actor.GetComponents())
                    {
                        if (Component != nullptr)
                        {
                            Info.Components.push_back(FString::Printf("{} ({})", Component->GetName().ToString(),
                                                                      Component->GetClass().GetDisplayName().ToString()));
                            if (const auto* Primitive = Cast<const UPrimitiveComponent>(Component))
                            {
                                Info.Collisions.push_back(DescribeCollision(*Primitive));
                            }
                        }
                    }
                }
                return Info;
            }

            [[nodiscard]] TArray<FSceneActorInfo> GatherSceneInfo(const TArray<AActor*>& Actors, bool bWithDetails)
            {
                TArray<FSceneActorInfo> Infos;
                Infos.reserve(Actors.size());
                for (const AActor* Actor : Actors)
                {
                    Infos.push_back(MakeActorInfo(*Actor, bWithDetails));
                }
                return Infos;
            }

            // Con quién se solapa ahora el actor principal (vacío sin selección).
            [[nodiscard]] TArray<FString> PrimaryOverlaps()
            {
                const AActor* Primary = HasWorld() ? EditorWorld.GetSelection().GetPrimary() : nullptr;
                if (Primary == nullptr)
                {
                    return {};
                }
                const TArray<AActor*> Actors = EditorWorld.GetVisibleActors();
                const auto Found = std::find(Actors.begin(), Actors.end(), Primary);
                if (Found == Actors.end())
                {
                    return {};
                }
                return FindOverlappingNames(GatherSceneInfo(Actors, false), static_cast<size_t>(Found - Actors.begin()));
            }

            // Añade "Se solapa con…" o "Ya no se solapa…" si cambió respecto a Before, con su aviso
            // sonoro opcional. El texto se dice siempre: el sonido solo lo acompaña.
            [[nodiscard]] FString AppendOverlapNote(const FString& Text, const TArray<FString>& Before)
            {
                const TArray<FString> After = PrimaryOverlaps();
                const FString Note = DescribeOverlapChange(Before, After);
                if (Note.IsEmpty())
                {
                    return Text;
                }
                if (!After.empty() && IsSoundEnabled(&FEditorPreferences::bViewportOverlapSound))
                {
                    Audio::FAudioEngine::Get().PlayTone({.FrequencyHz = 196.0f, .DurationSeconds = 0.2f, .Pan = PrimaryPan(), .Gain = 0.55f});
                }
                return Text.IsEmpty() ? Note : FString::Printf("{} {}", Text, Note);
            }

            // Los sonidos del viewport necesitan su casilla Y los sonidos de interfaz (interruptor general).
            [[nodiscard]] bool IsSoundEnabled(bool FEditorPreferences::*Flag) const
            {
                const FEditorPreferences* Prefs = Context.Preferences;
                return Prefs != nullptr && Prefs->bUiSounds && Prefs->*Flag;
            }

            [[nodiscard]] float PrimaryPan()
            {
                const AActor* Primary = HasWorld() ? EditorWorld.GetSelection().GetPrimary() : nullptr;
                if (Primary == nullptr)
                {
                    return 0.0f;
                }
                const FSceneCamera Camera = MakeSceneCamera();
                return ComputeSpatialCue(GetBoxCenter(GetActorBox(*Primary)) - Camera.Position, Camera).Pan;
            }

            void PlaySnapTick()
            {
                if (IsSoundEnabled(&FEditorPreferences::bViewportSnapSound))
                {
                    Audio::FAudioEngine::Get().PlayTone({.FrequencyHz = 1320.0f, .DurationSeconds = 0.03f, .Pan = PrimaryPan(), .Gain = 0.3f});
                }
            }

            // Tono situado donde está el actor: izquierda o derecha, agudo arriba, grave y suave detrás.
            void PlaySpatialCue(const AActor& Actor)
            {
                if (!IsSoundEnabled(&FEditorPreferences::bViewportSpatialSound))
                {
                    return;
                }
                const FSceneCamera Camera = MakeSceneCamera();
                const FSpatialCue Cue = ComputeSpatialCue(GetBoxCenter(GetActorBox(Actor)) - Camera.Position, Camera);
                Audio::FAudioEngine::Get().PlayTone(
                    {.FrequencyHz = 660.0f * Cue.Pitch, .DurationSeconds = 0.14f, .Pan = Cue.Pan, .Gain = 0.5f * Cue.Gain});
            }

            // Ctrl+Mayús+D y Ctrl+Mayús+I. Las pidió la persona: se dicen con cualquier verbosidad.
            void AnnounceDescription(bool bScene)
            {
                if (!HasWorld())
                {
                    Context.Announce({.Text = FARO_TEXT("Editor", "DescribirSinNivel",
                                                        "La vista 3D no tiene ningún nivel cargado; no hay actores que describir. "
                                                        "La descripción de la vista (NVDA+Tab) explica qué muestra.")
                                                  .ToString(),
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .ActivityId = "Faro.Descripcion"});
                    return;
                }
                // La escena es lo que se ve; la selección puede incluir actores ocultos (Outliner).
                const TArray<AActor*> Actors = bScene ? EditorWorld.GetVisibleActors() : EditorWorld.GetAllActors();
                const TArray<FSceneActorInfo> Infos = GatherSceneInfo(Actors, true);
                const FSceneCamera Camera = MakeSceneCamera();
                FString Text;
                if (bScene)
                {
                    Text = DescribeScene(Infos, Camera);
                }
                else
                {
                    TArray<size_t> Selected;
                    for (const AActor* Actor : EditorWorld.GetSelection().Get())
                    {
                        const auto Found = std::find(Actors.begin(), Actors.end(), Actor);
                        if (Found != Actors.end())
                        {
                            Selected.push_back(static_cast<size_t>(Found - Actors.begin()));
                        }
                    }
                    Text = DescribeSelectionDetails(Infos, Selected, Camera);
                    if (const AActor* Primary = EditorWorld.GetSelection().GetPrimary())
                    {
                        PlaySpatialCue(*Primary);
                    }
                }
                Context.Announce({.Text = Text,
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .ActivityId = "Faro.Descripcion"});
            }

            // Lleva a UIA los cambios de actores y de selección. Se llama desde UpdateDescription,
            // por donde pasa todo cambio de la escena; si nada cambió, no hace nada.
            void SyncAccessibility()
            {
                bFocusSpoken = false;
                if (!SurfaceRoot)
                {
                    return;
                }
                InvalidateUiaCache(); // se llama tras cualquier cambio: nada viejo para UIA
                const TArray<AActor*> Actors = HasWorld() ? EditorWorld.GetVisibleActors() : TArray<AActor*>{};
                for (auto It = ActorIds.begin(); It != ActorIds.end();)
                {
                    It = std::find(Actors.begin(), Actors.end(), It->first) == Actors.end() ? ActorIds.erase(It) : std::next(It);
                }
                if (Actors != UiaActors)
                {
                    UiaActors = Actors;
                    SurfaceRoot->NotifyStructureChanged();
                }
                const TArray<AActor*> Selection = HasWorld() ? EditorWorld.GetSelection().Get() : TArray<AActor*>{};
                bool bFocusChanged = false;
                if (Selection != UiaSelection)
                {
                    const AActor* OldPrimary = UiaSelection.empty() ? nullptr : UiaSelection.back();
                    bFocusChanged = (Selection.empty() ? nullptr : Selection.back()) != OldPrimary;
                    UiaSelection = Selection;
                    SurfaceRoot->NotifySelectionChanged();
                    if (!Selection.empty() && Selection.back() != OldPrimary)
                    {
                        PlaySpatialCue(*Selection.back());
                    }
                }
                // Cambios de cada actor (selección, posición): eventos de propiedad para quien
                // guarde el elemento. Solo aquí, tras cada orden, nunca en cada fotograma de un arrastre.
                for (auto It = UiaActorStates.begin(); It != UiaActorStates.end();)
                {
                    It = std::find(Actors.begin(), Actors.end(), It->first) == Actors.end() ? UiaActorStates.erase(It) : std::next(It);
                }
                const FEditorSelection& Current = EditorWorld.GetSelection();
                for (const AActor* Actor : Actors)
                {
                    const FUiaActorState Now{Actor->GetActorTransform(), Current.Contains(Actor)};
                    const auto [It, bInserted] = UiaActorStates.try_emplace(Actor, Now);
                    if (bInserted)
                    {
                        continue; // actor nuevo: ya lo cubre el cambio de estructura
                    }
                    const bool bSelectionChanged = It->second.bSelected != Now.bSelected;
                    const bool bMoved = !(It->second.Transform.Translation - Now.Transform.Translation).IsNearlyZero() ||
                                        !(It->second.Transform.Scale3D - Now.Transform.Scale3D).IsNearlyZero() ||
                                        !It->second.Transform.Rotation.Equals(Now.Transform.Rotation);
                    if (bSelectionChanged || bMoved)
                    {
                        It->second = Now;
                        SurfaceRoot->NotifyItemChanged(IdOf(Actor), bSelectionChanged, bMoved);
                    }
                }
                // Lo último: el lector ya sabe si está elegido. Falso si no escucha nadie o si ya no hay
                // ninguno (entonces el lector vuelve a la vista): habla el anuncio.
                bFocusSpoken = bFocusChanged && SurfaceRoot->NotifyFocusChanged();
            }

            [[nodiscard]] uint64 IdOf(const AActor* Actor)
            {
                const auto [It, bInserted] = ActorIds.try_emplace(Actor, NextActorId);
                if (bInserted)
                {
                    ++NextActorId;
                }
                return It->second;
            }

            [[nodiscard]] AActor* FindActorById(uint64 ItemId)
            {
                if (!HasWorld())
                {
                    return nullptr;
                }
                const TArray<AActor*>& Actors = GetUiaActors();
                const auto Found = UiaCacheIndex.find(ItemId);
                return Found != UiaCacheIndex.end() ? Actors[static_cast<size_t>(Found->second)] : nullptr;
            }

            // Rectángulo en pantalla de la caja del actor, recortado a la imagen. false si no se ve.
            bool GetScreenRect(const AActor& Actor, AccessibilityKit::FSceneItemInfo& OutInfo)
            {
                if (!IsWindowVisible(RenderWindow))
                {
                    return false;
                }
                const FViewportView View = MakeView();
                FVector3 Corners[8];
                GetActorCorners(Actor, Corners);
                float MinX = View.Width;
                float MinY = View.Height;
                float MaxX = 0.0f;
                float MaxY = 0.0f;
                bool bAny = false;
                for (const FVector3& Corner : Corners)
                {
                    FVector2 Pixel;
                    if (View.Project(Corner, Pixel)) // las esquinas detrás de la cámara no cuentan
                    {
                        MinX = FMath::Min(MinX, Pixel.X);
                        MinY = FMath::Min(MinY, Pixel.Y);
                        MaxX = FMath::Max(MaxX, Pixel.X);
                        MaxY = FMath::Max(MaxY, Pixel.Y);
                        bAny = true;
                    }
                }
                MinX = FMath::Max(MinX, 0.0f);
                MinY = FMath::Max(MinY, 0.0f);
                MaxX = FMath::Min(MaxX, View.Width);
                MaxY = FMath::Min(MaxY, View.Height);
                if (!bAny || MaxX - MinX < 1.0f || MaxY - MinY < 1.0f)
                {
                    return false;
                }
                POINT Origin{0, 0};
                ClientToScreen(RenderWindow, &Origin);
                OutInfo.Left = Origin.x + static_cast<int32>(MinX);
                OutInfo.Top = Origin.y + static_cast<int32>(MinY);
                OutInfo.Width = static_cast<int32>(MaxX - MinX);
                OutInfo.Height = static_cast<int32>(MaxY - MinY);
                return true;
            }

        public:
            // --- AccessibilityKit::ISceneItemSource ------------------------------------------------
            // Los hijos UIA van en el orden estable del nivel (no en el de Tab, que depende de la
            // cámara): el navegador de objetos no debe barajarse mientras se recorre.
            int32 GetSceneItemCount() override
            {
                return static_cast<int32>(GetUiaActors().size());
            }

            uint64 GetSceneItemId(int32 Index) override
            {
                const TArray<AActor*>& Actors = GetUiaActors();
                return Index >= 0 && static_cast<size_t>(Index) < Actors.size() ? IdOf(Actors[static_cast<size_t>(Index)]) : 0;
            }

            // La vista acaba de recibir el foco: el lector va al actor elegido, si lo hay.
            void NotifySurfaceFocused()
            {
                if (SurfaceRoot && GetFocusedSceneItem() != 0)
                {
                    SurfaceRoot->NotifyFocusChanged();
                }
            }

            // El lector y su línea braille siguen al actor principal en vez de quedarse en la vista.
            bool CanSceneItemsHaveFocus() override { return true; }
            uint64 GetFocusedSceneItem() override
            {
                const AActor* const Primary = HasWorld() ? EditorWorld.GetSelection().GetPrimary() : nullptr;
                const TArray<AActor*>& Actors = GetUiaActors();
                return Primary != nullptr && std::find(Actors.begin(), Actors.end(), Primary) != Actors.end() ? IdOf(Primary) : 0;
            }

            int32 FindSceneItemIndex(uint64 ItemId) override
            {
                GetUiaActors();
                const auto Found = UiaCacheIndex.find(ItemId);
                return Found != UiaCacheIndex.end() ? Found->second : -1;
            }

            bool GetSceneItemInfo(uint64 ItemId, AccessibilityKit::FSceneItemInfo& OutInfo) override
            {
                const AActor* Actor = FindActorById(ItemId);
                if (Actor == nullptr)
                {
                    return false;
                }
                const ULONGLONG Now = GetTickCount64();
                const auto Cached = UiaInfoCache.find(ItemId);
                if (Cached != UiaInfoCache.end() && Now - Cached->second.Time < UiaInfoLifetimeMs)
                {
                    OutInfo = Cached->second.Info;
                    return true;
                }
                const FSceneActorInfo Info = MakeActorInfo(*Actor, true);
                OutInfo.Name = NameWithState(*Actor); // "Faro_1 (bloqueado)": el estado se oye al recorrer
                OutInfo.TypeName = Info.TypeName;
                OutInfo.HelpText = DescribeActorForAccessibility(Info, MakeSceneCamera());
                if (Actor->bLockedInEditor)
                {
                    OutInfo.HelpText = FString::Printf("{} {}", FARO_TEXT("Editor", "OutAyudaBloqueado", "Bloqueado.").ToString(), OutInfo.HelpText);
                }
                OutInfo.bSelected = Info.bSelected;
                OutInfo.bOnScreen = GetScreenRect(*Actor, OutInfo);
                UiaInfoCache[ItemId] = {OutInfo, Now};
                return true;
            }

            void SelectSceneItem(uint64 ItemId, AccessibilityKit::ESceneSelectOp Op) override
            {
                AActor* Actor = FindActorById(ItemId);
                if (Actor == nullptr)
                {
                    return;
                }
                FEditorSelection& Selection = EditorWorld.GetSelection();
                const TArray<AActor*> Before = Selection.Get();
                switch (Op)
                {
                case AccessibilityKit::ESceneSelectOp::Replace:
                    EditorWorld.SelectWithGroup(Actor);
                    break;
                case AccessibilityKit::ESceneSelectOp::Add:
                    if (!Selection.Contains(Actor))
                    {
                        TArray<AActor*> Wanted = Selection.Get();
                        Wanted.push_back(Actor);
                        Selection.Set(EditorWorld.ExpandToGroups(Wanted));
                    }
                    break;
                case AccessibilityKit::ESceneSelectOp::Remove:
                    Selection.Remove(Actor);
                    break;
                }
                OnSelectionChanged(Before);
            }

            [[nodiscard]] static Renderer::EViewPreset ToViewPreset(EViewportCameraAction Action) noexcept
            {
                switch (Action)
                {
                case EViewportCameraAction::ViewPerspective:
                    return Renderer::EViewPreset::Perspective;
                case EViewportCameraAction::ViewTop:
                    return Renderer::EViewPreset::Top;
                case EViewportCameraAction::ViewFront:
                    return Renderer::EViewPreset::Front;
                case EViewportCameraAction::ViewSide:
                    return Renderer::EViewPreset::Side;
                case EViewportCameraAction::ViewBottom:
                    return Renderer::EViewPreset::Bottom;
                case EViewportCameraAction::ViewBack:
                    return Renderer::EViewPreset::Back;
                case EViewportCameraAction::ViewLeft:
                    return Renderer::EViewPreset::LeftSide;
                default:
                    return Renderer::EViewPreset::Free;
                }
            }

            [[nodiscard]] static FString ViewPresetName(Renderer::EViewPreset Preset)
            {
                switch (Preset)
                {
                case Renderer::EViewPreset::Perspective:
                    return FARO_TEXT("Editor", "VistaPerspectiva", "Vista en perspectiva.").ToString();
                case Renderer::EViewPreset::Top:
                    return FARO_TEXT("Editor", "VistaSuperior", "Vista superior, desde arriba.").ToString();
                case Renderer::EViewPreset::Front:
                    return FARO_TEXT("Editor", "VistaFrontal", "Vista frontal, desde delante.").ToString();
                case Renderer::EViewPreset::Side:
                    return FARO_TEXT("Editor", "VistaLateral", "Vista lateral, desde la derecha.").ToString();
                case Renderer::EViewPreset::Bottom:
                    return FARO_TEXT("Editor", "VistaInferior", "Vista inferior, desde abajo.").ToString();
                case Renderer::EViewPreset::Back:
                    return FARO_TEXT("Editor", "VistaTrasera", "Vista trasera, desde detrás.").ToString();
                case Renderer::EViewPreset::LeftSide:
                    return FARO_TEXT("Editor", "VistaIzquierda", "Vista lateral, desde la izquierda.").ToString();
                case Renderer::EViewPreset::Free:
                default:
                    return FString();
                }
            }

            // Orden Ver > Modos visuales > Anunciar rendimiento: mide de verdad (120 fotogramas sin
            // sincronía vertical) en vez de fiarse del ritmo del editor, que solo dibuja si algo cambia.
            [[nodiscard]] FString MeasurePerformance()
            {
                if (!bRendererStarted || bViewFailed || !IsWindowVisible(RenderWindow))
                {
                    return FARO_TEXT("Editor", "RendimientoNoDisponible",
                                     "No se puede medir el rendimiento: la vista 3D no está visible o no está disponible.")
                        .ToString();
                }
                const Renderer::FSceneStyle Style = MakeStyle();
                const double Milliseconds = Viewport.MeasureFrameMilliseconds(Style); // sin anti-parpadeo
                bNeedsFrame = true;
                if (Milliseconds <= 0.0)
                {
                    return FARO_TEXT("Editor", "RendimientoFallo", "La medida de rendimiento falló; el motivo está en el registro.").ToString();
                }
                const int Fps = static_cast<int>(std::lround(1000.0 / Milliseconds));
                const FString Ms = FString::Printf("{:.1f}", Milliseconds)
                                       .Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
                const bool bShadows = !Style.bHighContrast && Style.bShadows && Viewport.IsShowingMesh() &&
                                      Viewport.GetMeshScene().HasShadows();
                FString Text = FormatText(FARO_TEXT("Editor", "RendimientoMedido",
                                                    "El viewport puede dibujar {} fotogramas por segundo: {} milisegundos por fotograma"),
                                          Fps, Ms);
                Text = FString::Printf("{}{}", Text,
                                       bShadows ? FARO_TEXT("Editor", "RendimientoConSombras", ", con luces y sombras.").ToString()
                                                : FARO_TEXT("Editor", "RendimientoSinSombras", ", sin sombras.").ToString());
                Text = FString::Printf("{} {}", Text,
                                       Fps >= 60 ? FARO_TEXT("Editor", "RendimientoBueno", "Supera los 60 por segundo.").ToString()
                                                 : FARO_TEXT("Editor", "RendimientoBajo", "No llega a 60 por segundo.").ToString());
                FARO_LOG(LogEditor, Log, "{}", Text);
                return Text;
            }

            void OnLayout(const RECT& Inner) override
            {
                MoveWindow(Surface, Inner.left, Inner.top, Inner.right - Inner.left, Inner.bottom - Inner.top, TRUE);
                // La imagen deja libre el borde del grosor del marco de foco, que pinta la superficie.
                const int Inset = Theme::GetFocusThickness(Surface);
                const int Width = std::max(0, static_cast<int>(Inner.right - Inner.left) - 2 * Inset);
                const int Height = std::max(0, static_cast<int>(Inner.bottom - Inner.top) - 2 * Inset);
                MoveWindow(RenderWindow, Inset, Inset, Width, Height, TRUE);
                if (PlayWindow != nullptr)
                {
                    MoveWindow(PlayWindow, Inner.left, Inner.top, Inner.right - Inner.left, Inner.bottom - Inner.top, TRUE);
                }
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "ViewportDescripcion", "Vista 3D del nivel.");
            }

        private:
            // La vista 3D se perdió y no se recupera: se dice una vez (esencial, con señal de
            // error) y la descripción UIA deja de afirmar que hay una escena.
            void SetViewFailed(bool bFailed)
            {
                if (bFailed == bViewFailed)
                {
                    return;
                }
                bViewFailed = bFailed;
                MessageText = bFailed ? FARO_TEXT("Editor", "ViewportNoDisponible",
                                                  "La vista 3D dejó de estar disponible: la tarjeta gráfica no responde. Se reintenta "
                                                  "cada pocos segundos; el motivo está en el registro de salida.")
                                            .ToString()
                                            .ToWide()
                                      : std::wstring();
                SetPropW(Surface, L"FaroMessage", const_cast<wchar_t*>(MessageText.c_str()));
                ShowWindow(RenderWindow, bFailed ? SW_HIDE : SW_SHOW);
                InvalidateRect(Surface, nullptr, TRUE);
                UpdateDescription();
                if (bFailed)
                {
                    Context.Announce({.Text = FString::FromWide(MessageText),
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .Cue = AccessibilityKit::EAnnounceCue::Error,
                                      .ActivityId = "Faro.Dispositivo"});
                }
            }

            // "Malla «Muestra»: 320 triángulos y 3 materiales (Torre, Linterna, Cubierta)."
            [[nodiscard]] FString DescribeMesh()
            {
                const Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                const Renderer::FMeshData& Data = Scene.GetMesh().GetData();
                std::vector<FString> Names;
                for (uint32 Index = 0; Index < Scene.GetMesh().GetMaterialCount(); ++Index)
                {
                    Names.push_back(Scene.GetMesh().GetMaterial(Index)->GetName());
                }
                return FormatText(FARO_TEXT("Editor", "ViewportMalla", "Malla «{}»: {} triángulos y {} materiales ({})."), Data.Name,
                                  Data.GetTriangleCount(), Names.size(), FString::Join(Names, ", "));
            }

            // "Cámara en perspectiva, desde delante y a la derecha, elevación 15 grados, a 3,4 metros."
            // bIncludeSide = false: para la descripción UIA mientras la malla gira (el lado visible
            // cambia sin parar y la descripción quedaría desfasada al instante).
            [[nodiscard]] FString DescribeCamera(bool bIncludeSide = true)
            {
                Renderer::FMeshScene& Scene = Viewport.GetMeshScene();
                const Renderer::FOrbitCamera& Orbit = Scene.GetOrbit();
                // Rumbo de la cámara respecto a la parte delantera del modelo, que en reposo mira a
                // +X y gira con la plataforma: se toma su dirección real de la matriz de mundo.
                // 0 = delante, 90 = a su derecha, 180 = detrás.
                // Con el mundo del editor no hay plataforma: el rumbo es respecto al +X del mundo.
                const FVector3 Front = EditorWorld.IsActive() ? FVector3::Forward : Scene.GetWorldMatrix().TransformVector({1, 0, 0});
                // La cámara está en Objetivo - Delante(yaw) · distancia (FOrbitCamera::Apply); se
                // calcula de la órbita y no de la cámara, que se actualiza en el siguiente Tick.
                const float YawRadians = FMath::DegreesToRadians(Orbit.Yaw);
                const FVector3 ToCamera{-FMath::Cos(YawRadians), -FMath::Sin(YawRadians), 0.0f};
                const float Bearing = FMath::UnwindDegrees(FMath::RadiansToDegrees(FMath::Atan2(ToCamera.Y, ToCamera.X)) -
                                                           FMath::RadiansToDegrees(FMath::Atan2(Front.Y, Front.X)));
                static const FText Sides[8] = {
                    FARO_TEXT("Editor", "CamaraDelante", "desde delante"),
                    FARO_TEXT("Editor", "CamaraDelanteDerecha", "desde delante y a la derecha"),
                    FARO_TEXT("Editor", "CamaraDerecha", "desde la derecha"),
                    FARO_TEXT("Editor", "CamaraDetrasDerecha", "desde detrás y a la derecha"),
                    FARO_TEXT("Editor", "CamaraDetras", "desde detrás"),
                    FARO_TEXT("Editor", "CamaraDetrasIzquierda", "desde detrás y a la izquierda"),
                    FARO_TEXT("Editor", "CamaraIzquierda", "desde la izquierda"),
                    FARO_TEXT("Editor", "CamaraDelanteIzquierda", "desde delante y a la izquierda"),
                };
                const int Sector = static_cast<int>(std::floor((Bearing + 360.0f + 22.5f) / 45.0f)) % 8;
                const FString Projection = Scene.GetProjection() == Renderer::ECameraProjection::Orthographic
                                               ? FARO_TEXT("Editor", "CamaraEnOrtografica", "ortográfica").ToString()
                                               : FARO_TEXT("Editor", "CamaraEnPerspectiva", "en perspectiva").ToString();
                // Distancia en metros con un decimal y el separador decimal del idioma.
                const FString Metres = FString::Printf("{:.1f}", Orbit.Distance / 100.0f)
                                           .Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
                const FString Side = bIncludeSide ? Sides[Sector].ToString()
                                                  : FARO_TEXT("Editor", "CamaraLadoGirando", "con la malla girando delante").ToString();
                return FormatText(FARO_TEXT("Editor", "ViewportCamara", "Cámara {}, {}, elevación {} grados, a {} metros."), Projection,
                                  Side, static_cast<int>(std::lround(Orbit.Pitch)), Metres);
            }

            void UpdateDescription()
            {
                FString Text;
                if (!bRendererStarted || bViewFailed || bHeld)
                {
                    Text = FString::FromWide(MessageText);
                }
                else if (HasWorld())
                {
                    Text = FString::Printf("{} {} {} {} {}", DescribeLevel(), DescribeSelection(), DescribeGizmoState(),
                                           ViewPresetName(Viewport.GetMeshScene().GetViewPreset()), DescribeCamera());
                }
                else if (Viewport.IsShowingMesh())
                {
                    const FText State = bLastPaused     ? FARO_TEXT("Editor", "ViewportMallaEnPausa", "Giro en pausa.")
                                        : bLastAnimate ? FARO_TEXT("Editor", "ViewportMallaGirando", "Girando despacio.")
                                                       : FARO_TEXT("Editor", "ViewportMallaQuieta",
                                                                   "Quieta porque las animaciones están reducidas.");
                    Text = FString::Printf("{} {} {} {}", DescribeMesh(), ViewPresetName(Viewport.GetMeshScene().GetViewPreset()),
                                           DescribeCamera(!bLastAnimate), State.ToString());
                }
                else if (bLastPaused)
                {
                    Text = FARO_TEXT("Editor", "ViewportDemoEnPausa",
                                     "Escena de demostración: un triángulo a la izquierda y un cubo con cuadros a la derecha, "
                                     "en pausa (la orden Ver, Pausar animación del viewport, la reanuda).")
                               .ToString();
                }
                else if (bLastAnimate)
                {
                    Text = FARO_TEXT("Editor", "ViewportDemoGirando",
                                     "Escena de demostración: un triángulo a la izquierda y un cubo con cuadros a la derecha, "
                                     "girando.")
                               .ToString();
                }
                else
                {
                    Text = FARO_TEXT("Editor", "ViewportDemoQuieta",
                                     "Escena de demostración: un triángulo a la izquierda y un cubo con cuadros a la derecha, "
                                     "quietos porque las animaciones están reducidas.")
                               .ToString();
                }
                if (bRendererStarted && !bViewFailed && !Viewport.IsShowingMesh() && !Viewport.GetMeshError().IsEmpty())
                {
                    Text = FString::Printf("{} {}", Text,
                                           FormatText(FARO_TEXT("Editor", "ViewportSinMalla", "No se pudo cargar la malla de muestra: {}"),
                                                      Viewport.GetMeshError()));
                }
                const FString Visual = DescribeVisualModes();
                if (!Visual.IsEmpty())
                {
                    Text = FString::Printf("{} {}", Text, Visual);
                }
                SurfaceRoot->SetDescription(Text);
                SyncAccessibility();
            }

            // Solo los modos distintos de los de serie (la descripción no crece si no se tocan).
            [[nodiscard]] FString DescribeVisualModes() const
            {
                const FEditorPreferences* Prefs = Context.Preferences;
                if (Prefs == nullptr)
                {
                    return FString();
                }
                std::vector<FString> Parts;
                if (Prefs->ViewportContrast == EViewportContrastMode::Contours)
                {
                    Parts.push_back(FARO_TEXT("Editor", "ModoContornos", "Alto contraste con contornos.").ToString());
                }
                else if (Prefs->ViewportContrast == EViewportContrastMode::Silhouettes)
                {
                    Parts.push_back(FARO_TEXT("Editor", "ModoSiluetas", "Alto contraste con siluetas.").ToString());
                }
                const bool bContrast = FSystemSettings::Get().IsHighContrast() || Prefs->ViewportContrast != EViewportContrastMode::Off;
                if (Prefs->ViewportColorVision != EViewportColorVision::None)
                {
                    // Con alto contraste la corrección no se aplica: decirlo, no afirmar un efecto que no hay.
                    Parts.push_back(Prefs->ViewportColorFilter != EViewportColorFilter::Correct
                                        ? FARO_TEXT("Editor", "ModoDaltonismoSimulado", "Con simulación de daltonismo.").ToString()
                                    : bContrast ? FARO_TEXT("Editor", "ModoDaltonismoEnPausa",
                                                            "Corrección de daltonismo elegida, sin efecto con alto contraste.")
                                                      .ToString()
                                                : FARO_TEXT("Editor", "ModoDaltonismoCorregido", "Con corrección de daltonismo.").ToString());
                }
                if (Prefs->bViewportAntiFlicker)
                {
                    Parts.push_back(FARO_TEXT("Editor", "ModoAntiParpadeo", "Anti-parpadeo activado.").ToString());
                }
                if (!Prefs->bViewportShadows)
                {
                    Parts.push_back(FARO_TEXT("Editor", "ModoSinSombras", "Sin sombras.").ToString());
                }
                if (!Prefs->bViewportSkyAndFog)
                {
                    Parts.push_back(FARO_TEXT("Editor", "ModoSinCielo", "Sin cielo ni niebla.").ToString());
                }
                if (!Prefs->bViewportCollision)
                {
                    Parts.push_back(FARO_TEXT("Editor", "ColisionOculta", "Los contornos de colisión están ocultos.").ToString());
                }
                return FString::Join(Parts, " ");
            }

            static LRESULT CALLBACK RenderWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
            {
                auto* Owner = static_cast<FViewportPanel*>(GetPropW(Window, RenderOwnerProp));
                switch (Message)
                {
                case WM_NCHITTEST:
                    return HTTRANSPARENT; // el ratón pasa a la superficie, que es la enfocable
                case WM_ERASEBKGND:
                    return 1; // lo cubre la swap chain entera: borrar con GDI solo daría parpadeo
                case WM_SIZE:
                    if (Owner != nullptr)
                    {
                        Owner->OnRenderResized(LOWORD(LParam), HIWORD(LParam));
                    }
                    return 0;
                case WM_PAINT:
                    ValidateRect(Window, nullptr);
                    if (Owner != nullptr)
                    {
                        Owner->RenderNow();
                    }
                    return 0;
                default:
                    break;
                }
                return DefWindowProcW(Window, Message, WParam, LParam);
            }

            HWND Surface = nullptr;
            HWND RenderWindow = nullptr;
            HWND PlayWindow = nullptr; // la vista de juego, si está dentro del panel (14B)
            bool bHeld = false;        // el nivel espera a que termine la partida
            bool bAssetsStale = false;
            std::wstring MessageText; // vive mientras la superficie (la usa WM_PAINT)
            std::unique_ptr<AccessibilityKit::FAccessibleScene> SurfaceRoot;
            Renderer::FRenderDevice Device;
            Renderer::FShaderLibrary Shaders;
            Renderer::FSceneViewport Viewport;
            bool bRendererStarted = false;
            bool bLastAnimate = true;
            bool bLastPaused = false;
            bool bViewFailed = false;
            bool bNeedsFrame = true;
            std::chrono::steady_clock::time_point SettleUntil{};
        };
    }

    namespace
    {
        bool HandleSurfaceMouse(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult)
        {
            auto* Owner = static_cast<FViewportPanel*>(GetPropW(Window, RenderOwnerProp));
            if (Owner == nullptr)
            {
                return false;
            }
            OutResult = 0;
            switch (Message)
            {
            case WM_LBUTTONDOWN:
            case WM_MBUTTONDOWN:
            case WM_RBUTTONDOWN:
                SetFocus(Window);
                SetCapture(Window); // el gesto sigue aunque el puntero salga del panel
                Owner->OnButtonDown(Message, Owner->ToViewPixel(LParam), WParam);
                return true;
            case WM_MOUSEMOVE:
                Owner->OnMouseMove(Owner->ToViewPixel(LParam));
                return true;
            case WM_LBUTTONUP:
            case WM_MBUTTONUP:
            case WM_RBUTTONUP:
                Owner->OnButtonUp(Message, Owner->ToViewPixel(LParam));
                return true;
            case WM_CAPTURECHANGED:
                Owner->CancelMouseOp();
                return false;
            case WM_SETFOCUS:
                Owner->TraversalActor = nullptr; // Tab al entrar empieza por el primero
                Owner->NotifySurfaceFocused();
                return false;
            case WM_KEYDOWN:
                if (WParam == VK_ESCAPE && Owner->MouseOp != FViewportPanel::EMouseOp::None)
                {
                    Owner->CancelMouseOp();
                    return true;
                }
                return false;
            case WM_SYSKEYUP:
                // Soltar Alt tras orbitar o acercar con Alt + ratón activaría la barra de menús.
                if (WParam == VK_MENU && Owner->bAltGesture)
                {
                    Owner->bAltGesture = false;
                    return true;
                }
                return false;
            case WM_SETCURSOR:
                // Sobre un asa del gizmo, o arrastrándola, el cursor cambia de forma: otra pista
                // además del resaltado.
                if (LOWORD(LParam) == HTCLIENT && (Owner->HoverAxis != EGizmoAxis::None || Owner->Drag.IsActive()))
                {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                    OutResult = TRUE;
                    return true;
                }
                return false;
            case WM_MOUSEWHEEL:
                Owner->OnMouseWheel(GET_WHEEL_DELTA_WPARAM(WParam));
                return true;
            case WM_TIMER:
                if (WParam == WheelAnnounceTimer)
                {
                    Owner->OnWheelSettled();
                    return true;
                }
                return false;
            default:
                return false;
            }
        }
    }

    std::unique_ptr<FEditorPanel> CreateViewportPanel(FEditorContext& Context)
    {
        return std::make_unique<FViewportPanel>(EEditorPanelId::Viewport, Context);
    }
}
