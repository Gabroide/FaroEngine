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
#include <string>

#include "AccessibleControls.h"
#include "Panels/EditorPanel.h"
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

        // Superficie enfocable. Guarda su FAccessibleWindowRoot en GWLP_USERDATA.
        LRESULT CALLBACK SurfaceWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            auto* Root = reinterpret_cast<AccessibilityKit::FAccessibleWindowRoot*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            intptr_t UiaResult = 0;
            if (Root != nullptr && Root->HandleMessage(Message, WParam, LParam, UiaResult))
            {
                return UiaResult;
            }
            switch (Message)
            {
            case WM_GETDLGCODE:
                // Las flechas serán de la cámara; Tab sigue saliendo (sin trampa de foco).
                return DLGC_WANTARROWS | DLGC_WANTCHARS;
            case WM_SETFOCUS:
            case WM_KILLFOCUS:
                InvalidateRect(Window, nullptr, TRUE);
                break;
            case WM_LBUTTONDOWN:
                SetFocus(Window);
                return 0;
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
                Viewport.Shutdown();
                Shaders.Shutdown();
                Device.Shutdown();
                if (RenderWindow != nullptr && IsWindow(RenderWindow))
                {
                    RemovePropW(RenderWindow, RenderOwnerProp);
                }
                if (Surface != nullptr && IsWindow(Surface))
                {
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
                if (bAnimate || bNeedsFrame || bViewFailed)
                {
                    const Renderer::EPresentResult Result = RenderNow();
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
                return bAnimate ? 0u : IdleWait;
            }

            // La llama la ventana de imagen en WM_PAINT y WM_SIZE (también dentro de bucles modales,
            // como al arrastrar un separador, cuando el Tick no corre).
            Renderer::EPresentResult RenderNow()
            {
                bNeedsFrame = false;
                Renderer::FSceneStyle Style;
                Style.Background = ToLinearColor(Theme::GetColor(EThemeColor::Window));
                Style.Foreground = ToLinearColor(Theme::GetColor(EThemeColor::WindowText));
                Style.bHighContrast = FSystemSettings::Get().IsHighContrast();
                return Viewport.RenderFrame(Style, true);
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
                AccessibilityKit::SetContextHelp(Surface, FARO_TEXT("Editor", "AyudaViewport",
                                                              "Vista 3D del nivel. Por ahora muestra una escena de demostración: un "
                                                              "triángulo y un cubo con cuadros que giran (quietos si las animaciones "
                                                              "están reducidas). Esc vuelve aquí desde cualquier panel.")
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

                bRendererStarted = Device.Initialize() && Shaders.Initialize(Device) &&
                                   Viewport.Initialize(Device, Shaders, RenderWindow, 1, 1);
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
                bLastAnimate = !Theme::ShouldReduceMotion();
                UpdateDescription();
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

            void UpdateDescription()
            {
                FString Text;
                if (!bRendererStarted || bViewFailed)
                {
                    Text = FString::FromWide(MessageText);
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
                SurfaceRoot->SetDescription(Text);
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
        };
    }

    std::unique_ptr<FEditorPanel> CreateViewportPanel(FEditorContext& Context)
    {
        return std::make_unique<FViewportPanel>(EEditorPanelId::Viewport, Context);
    }
}
