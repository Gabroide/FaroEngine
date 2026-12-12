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
#include <chrono>
#include <cmath>
#include <string>
#include <windowsx.h>

#include "AccessibleControls.h"
#include "Paths.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorPreferences.h"
#include "Preferences/EditorTheme.h"
#include "SceneViewport.h"
#include "SystemSettings.h"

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

        // Ratón sobre la superficie (arrastrar = orbitar, rueda = acercar). Definida tras el panel.
        bool HandleSurfaceMouse(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);

        // Superficie enfocable. Guarda su FAccessibleWindowRoot en GWLP_USERDATA.
        LRESULT CALLBACK SurfaceWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            auto* Root = reinterpret_cast<AccessibilityKit::FAccessibleWindowRoot*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            intptr_t UiaResult = 0;
            if (Root != nullptr && Root->HandleMessage(Message, WParam, LParam, UiaResult))
            {
                return UiaResult;
            }
            if (HandleSurfaceMouse(Window, Message, WParam, LParam))
            {
                return 0;
            }
            switch (Message)
            {
            case WM_GETDLGCODE:
                // Las flechas son de la cámara; Tab sigue saliendo (sin trampa de foco).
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

        [[nodiscard]] FLinearColor ToLinearColor(COLORREF Color) noexcept
        {
            // Swap chain sin sRGB: los valores de 8 bits pasan tal cual (mismo color que GDI).
            return {GetRValue(Color) / 255.0f, GetGValue(Color) / 255.0f, GetBValue(Color) / 255.0f, 1.0f};
        }

        class FViewportPanel final : public FEditorPanel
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
                const bool bAnimate = !Theme::ShouldReduceMotion() && !Context.bViewportAnimationPaused;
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
                return (bAnimate || bSettling) ? 0u : IdleWait;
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
                return Viewport.RenderFrame(MakeStyle(), true);
            }

            // Colores del tema + modos visuales de las preferencias. El alto contraste de Windows
            // activa al menos los contornos aunque el modo propio esté desactivado.
            [[nodiscard]] Renderer::FSceneStyle MakeStyle() const
            {
                Renderer::FSceneStyle Style;
                Style.Background = ToLinearColor(Theme::GetColor(EThemeColor::Window));
                Style.Foreground = ToLinearColor(Theme::GetColor(EThemeColor::WindowText));
                const bool bSystemContrast = FSystemSettings::Get().IsHighContrast();
                if (const FEditorPreferences* Prefs = Context.Preferences)
                {
                    Style.bHighContrast = bSystemContrast || Prefs->ViewportContrast != EViewportContrastMode::Off;
                    Style.bSilhouettes = Prefs->ViewportContrast == EViewportContrastMode::Silhouettes;
                    // Píxeles físicos: el grosor elegido se multiplica por la escala del monitor.
                    Style.LinePixels = static_cast<float>(Prefs->ViewportLinePixels) * Context.DpiScale;
                    Style.bShadows = Prefs->bViewportShadows;
                    Style.bSkyAndFog = Prefs->bViewportSkyAndFog;
                    Style.ColorVision = static_cast<Renderer::EColorVisionDeficiency>(Prefs->ViewportColorVision);
                    Style.ColorVisionFilter = static_cast<Renderer::EColorVisionFilter>(Prefs->ViewportColorFilter);
                    Style.bAntiFlicker = Prefs->bViewportAntiFlicker;
                }
                else
                {
                    Style.bHighContrast = bSystemContrast;
                    Style.LinePixels = DefaultViewportLinePixels * Context.DpiScale;
                }
                return Style;
            }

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
                                       "Vista 3D del nivel. Por ahora muestra una malla de muestra: un faro con franjas rojas y "
                                       "blancas que gira despacio (quieto si las animaciones están reducidas o en pausa). Con el "
                                       "foco aquí: flechas para orbitar la cámara, Re Pág y Av Pág para acercar y alejar, P para "
                                       "alternar perspectiva y proyección ortográfica, Inicio para restablecer la cámara e I para "
                                       "oír qué se ve. Con el ratón: arrastrar con el botón izquierdo orbita y la rueda acerca. "
                                       "Alt+1 a Alt+4: vistas perspectiva, superior, frontal y lateral. Las mismas órdenes están en Ver, "
                                       "Cámara del viewport. Alto contraste, daltonismo, grosor de líneas, anti-parpadeo, sombras y "
                                       "cielo están en Ver, Modos visuales del viewport. Esc vuelve aquí desde cualquier panel.")
                                 .ToString());
                SurfaceRoot = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(Surface);
                SurfaceRoot->SetName(Name);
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
                Context.HasViewportCamera = [this] { return bRendererStarted && !bViewFailed && Viewport.IsShowingMesh(); };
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
                    Text = FARO_TEXT("Editor", "CamaraRestablecida", "Cámara restablecida.").ToString();
                    break;
                case EViewportCameraAction::Describe:
                    break;
                case EViewportCameraAction::ViewPerspective:
                case EViewportCameraAction::ViewTop:
                case EViewportCameraAction::ViewFront:
                case EViewportCameraAction::ViewSide:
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
                    Text = FString::Printf("{} {}", DescribeMesh(), Text);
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

            // Arrastre con el ratón, como si se agarrara el objeto: a la derecha lo gira hacia la
            // derecha (la cámara lo rodea por la izquierda) y hacia arriba lo inclina mostrando su
            // parte de abajo. Al soltar se anuncia la posición final (una vez, no en cada movimiento).
            void OnMouseDrag(int DeltaX, int DeltaUp)
            {
                if (Context.HasViewportCamera && Context.HasViewportCamera())
                {
                    Viewport.GetMeshScene().GetOrbit().Orbit(static_cast<float>(DeltaX) * DragDegreesPerPixel,
                                                             -static_cast<float>(DeltaUp) * DragDegreesPerPixel);
                    bNeedsFrame = true;
                    bDragged = true;
                }
            }

            void OnMouseDragEnd()
            {
                if (bDragged)
                {
                    bDragged = false;
                    UpdateDescription();
                    AnnounceCameraText(DescribeCamera());
                }
            }

            void OnMouseWheel(int Delta)
            {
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

            POINT DragOrigin{};
            bool bDragged = false;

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
                const FVector3 Front = Scene.GetWorldMatrix().TransformVector({1, 0, 0});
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
                if (!bRendererStarted || bViewFailed)
                {
                    Text = FString::FromWide(MessageText);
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
            std::wstring MessageText; // vive mientras la superficie (la usa WM_PAINT)
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> SurfaceRoot;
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
        bool HandleSurfaceMouse(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            auto* Owner = static_cast<FViewportPanel*>(GetPropW(Window, RenderOwnerProp));
            if (Owner == nullptr)
            {
                return false;
            }
            switch (Message)
            {
            case WM_LBUTTONDOWN:
                SetFocus(Window);
                SetCapture(Window); // el arrastre sigue aunque el puntero salga del panel
                Owner->DragOrigin = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                Owner->bDragged = false;
                return true;
            case WM_MOUSEMOVE:
                if (GetCapture() == Window && (WParam & MK_LBUTTON) != 0)
                {
                    const POINT Now{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                    Owner->OnMouseDrag(Now.x - Owner->DragOrigin.x, Owner->DragOrigin.y - Now.y);
                    Owner->DragOrigin = Now;
                    return true;
                }
                return false;
            case WM_LBUTTONUP:
                if (GetCapture() == Window)
                {
                    ReleaseCapture();
                }
                Owner->OnMouseDragEnd();
                return true;
            case WM_CAPTURECHANGED:
                Owner->OnMouseDragEnd();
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
