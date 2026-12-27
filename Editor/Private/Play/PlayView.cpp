// PlayView.cpp — ver PlayView.h.
#include "Play/PlayView.h"

#include "Assets/AssetRegistry.h"

#include <windowsx.h>

#include <algorithm>

#include "Accessibility/GameAnnouncer.h"
#include "AccessibleControls.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SonarComponent.h" // DescribeMeters
#include "Components/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "GameScene.h"
#include "Input/InputRemapping.h"
#include "Paths.h"
#include "PlatformTime.h"
#include "Preferences/EditorTheme.h"
#include "Viewport/ViewportStyle.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t ViewClassName[] = L"FaroPlayView";
        constexpr wchar_t ImageClassName[] = L"FaroPlayImage";
        // Múltiplo de 16: los cuatro bits bajos de WM_SYSCOMMAND son de Windows.
        constexpr UINT FirstMenuId = 0x1000;
        constexpr double TextInterval = 0.25; // la franja, como mucho cuatro veces por segundo
        constexpr std::string_view InputSettingsPath = "/Saved/Config/Input.json"; // las del Runtime

        void RegisterViewClass(const wchar_t* Name, WNDPROC Procedure)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.style = CS_HREDRAW | CS_VREDRAW;
            Class.lpfnWndProc = Procedure;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.lpszClassName = Name;
            RegisterClassExW(&Class); // si ya está, no hace nada
        }

        AccessibilityKit::EAnnounceCue ToCue(EGameCue Cue)
        {
            switch (Cue)
            {
            case EGameCue::Warning: return AccessibilityKit::EAnnounceCue::Warning;
            case EGameCue::Success: return AccessibilityKit::EAnnounceCue::Success;
            case EGameCue::Info: return AccessibilityKit::EAnnounceCue::Info;
            default: return AccessibilityKit::EAnnounceCue::None;
            }
        }
    }

    // La sesión vista por el código que comparte con el Runtime.
    class FPlayView::FScene final : public FGameScene
    {
    public:
        explicit FScene(const FPlaySession& InSession) : Session(InSession) {}
        void LoadMeshes(Renderer::FMeshScene& Target, const FAssetRegistry& Assets)
        {
            LoadProjectMeshes(
                Target,
                [&Assets](std::string_view Path)
                {
                    const FAssetInfo* const Info = Assets.FindByReference(Path);
                    return Info != nullptr ? Info->Header.Id : FGuid();
                },
                [&Assets](const FGuid& Id, FAsset& Out, FString& OutError) { return Assets.Load(Id, Out, OutError); });
        }
        void UpdateStatus()
        {
            if (GetPlayer() != nullptr)
            {
                UpdateStatusFromAnimation();
            }
        }

    protected:
        [[nodiscard]] UWorld* GetWorld() const override { return Session.GetWorld(); }
        [[nodiscard]] float GetGroundHalfExtent() const override
        {
            return MakeGroundHalfExtent(Session.HasGroundPlane(), Session.GetMode() == EPlayMode::Play ? Session.GetGame().GetWalkableHalfExtent() : 0.0f);
        }
        [[nodiscard]] bool IsFirstPerson() const override { return UsesWorldCamera() && Session.GetGame().GetView() == EGameView::FirstPerson; }
        [[nodiscard]] bool UsesWorldCamera() const override { return Session.GetMode() == EPlayMode::Play; }

    private:
        const FPlaySession& Session;
    };

    FPlayView::FPlayView(FEditorContext& InContext) : Context(InContext) {}

    FPlayView::~FPlayView()
    {
        SetGameAnnounceHandler({});
        SetSubtitleHandler({});
        Device.Detach();
        Session.Stop();
        Viewport.Shutdown();
        Shaders.Shutdown();
        Graphics.Shutdown();
        if (Hwnd != nullptr)
        {
            if (AccessibilityKit::GetAnnounceTarget() == Root.get())
            {
                AccessibilityKit::SetAnnounceTarget(PreviousTarget);
            }
            Root.reset();
            AccessibilityKit::ClearAccessibleProperties(Image);
            AccessibilityKit::ClearAccessibleProperties(Hwnd);
            SetWindowLongPtrW(Image, GWLP_USERDATA, 0);
            SetWindowLongPtrW(Hwnd, GWLP_USERDATA, 0);
            DestroyWindow(Hwnd);
        }
    }

    bool FPlayView::LoadControls(FString& OutError)
    {
        if (!LoadInputConfig(GetInputConfigFile(), Config, OutError))
        {
            return false;
        }
        Config.Apply(Mapper, InputContexts);
        Mapper.LoadSettings(InputSettingsPath); // sin archivo, las de serie
        FString Problem;
        if (!LoadGameAccessibility(Accessibility, Problem))
        {
            FARO_LOG(LogEditor, Warning, "{}", Problem);
        }
        // En el teclado son F7 y F8, que son órdenes del editor; aquí llegan las del mando. Start, que en el juego abre el
        // menú, hace la pausa.
        const auto On = [this](FName Action, std::function<void()> Function)
        {
            if (FInputAction* const Found = Mapper.FindAction(Action))
            {
                Found->OnStarted.Add([Function = std::move(Function)](const FInputActionValue&) { Function(); });
            }
        };
        On("LeerEstado", [this] { Say(Session.DescribeStatus(), AccessibilityKit::EAnnounceCue::None, "Faro.Consulta"); });
        On("Sonar", [this] { Say(Session.DescribeSurroundings(), AccessibilityKit::EAnnounceCue::None, "Faro.Consulta"); });
        On("GuardarPartida", [this] { Session.SaveGame(); });
        On("CargarPartida", [this] { Session.LoadGame(); });
        On("AbrirMenu", [this] { SetPaused(!Session.IsPaused()); });
        return true;
    }

    bool FPlayView::Start(FPlayViewDesc InDesc, FString& OutError)
    {
        Desc = std::move(InDesc);
        if (!LoadControls(OutError))
        {
            return false;
        }
        // Antes que nada se ve si se puede jugar: si no, no llega a aparecer ninguna ventana.
        const auto Announce = [this](const FString& Message, EGameCue Cue, const char* Group) { Say(Message, ToCue(Cue), Group); };
        if (!Session.Start(Desc.Mode, Desc.Level, Mapper, Announce, OutError))
        {
            return false;
        }
        Session.SetAccessibility(Accessibility);
        SetGameAnnounceHandler(
            [this](const FString& Text, const FGameAnnounceOptions& Options)
            {
                LastMessage = Text;
                Context.Announce({.Text = Text,
                                  .Importance = Options.Importance == EGameAnnounceImportance::Essential ? AccessibilityKit::EAnnounceImportance::Essential
                                                : Options.Importance == EGameAnnounceImportance::Normal  ? AccessibilityKit::EAnnounceImportance::Normal
                                                                                                         : AccessibilityKit::EAnnounceImportance::Detail,
                                  .Priority = Options.bInterrupt ? AccessibilityKit::EAnnouncePriority::Urgent : AccessibilityKit::EAnnouncePriority::Polite,
                                  .ActivityId = "Faro.Jugador"});
            });
        SetSubtitleHandler([this](const FSubtitle& Subtitle) { Subtitles.Add(Subtitle, Accessibility); });

        RegisterViewClass(ViewClassName, WindowProc);
        RegisterViewClass(ImageClassName, ImageProc);
        const FString Title = FormatText(Desc.Mode == EPlayMode::Play ? FARO_TEXT("Juego", "VistaJuego", "Juego: {}") : FARO_TEXT("Juego", "VistaSimulacion", "Simulación: {}"),
                                         Desc.ProjectName);
        const bool bOwn = IsOwnWindow();
        CreateWindowExW(0, ViewClassName, Title.ToWide().c_str(),
                        bOwn ? WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN : WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN, bOwn ? CW_USEDEFAULT : 0, 0, 0, 0, Desc.Parent,
                        nullptr, GetModuleHandleW(nullptr), this);
        if (Hwnd == nullptr)
        {
            OutError = FARO_TEXT("Juego", "SinVentana", "No se ha podido crear la ventana del juego.").ToString();
            return false;
        }
        Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(Hwnd);
        AccessibilityKit::SetContextHelp(
            Hwnd, (Desc.Mode == EPlayMode::Play
                       ? FARO_TEXT("Juego", "AyudaJugar",
                                   "El juego, con una copia del nivel. Mientras el teclado es del juego, sus teclas son las del juego; las de función, Esc y las que llevan Alt "
                                   "siguen siendo del editor. Mayús+F1 devuelve el teclado al editor sin parar la partida, y otra vez Mayús+F1, Intro o un clic se lo dan al juego. "
                                   "F5 hace la pausa, F7 lee el estado, F8 dice qué hay alrededor y Esc termina.")
                       : FARO_TEXT("Juego", "AyudaSimular",
                                   "El nivel en marcha, sin jugador, con una copia de los actores. Las flechas giran la cámara, Mayús con las flechas la desplaza, Re Pág y Av Pág la acercan "
                                   "y la alejan e Inicio la devuelve a su sitio. Con el ratón: arrastrar gira, arrastrar con el botón derecho o el central desplaza y la rueda acerca. "
                                   "F5 hace la pausa, F7 dice qué se ha movido, F8 dónde está cada actor y Esc termina."))
                      .ToString());
        Image = CreateWindowExW(0, ImageClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, Hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
        AccessibilityKit::SetAccessibleName(Image, FARO_TEXT("Juego", "Imagen", "Imagen del juego").ToString());
        for (HWND* const Label : {&MessageLabel, &HintLabel})
        {
            // Sin SS_NOTIFY, los clics pasan a la vista.
            *Label = CreateWindowExW(0, L"Static", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 0, 0, 0, 0, Hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
        }
        SetWindowLongPtrW(Image, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        if (bOwn)
        {
            const HMENU Menu = GetSystemMenu(Hwnd, FALSE);
            AppendMenuW(Menu, MF_SEPARATOR, 0, nullptr);
            for (size_t Index = 0; Index < Desc.MenuCommands.size(); ++Index)
            {
                AppendMenuW(Menu, MF_STRING, FirstMenuId + Index * 16, Desc.MenuCommands[Index].second.ToWide().c_str());
            }
            const UINT Dpi = GetDpiForWindow(Hwnd);
            RECT Frame = {0, 0, MulDiv(Desc.WindowSize.cx, static_cast<int>(Dpi), 96), MulDiv(Desc.WindowSize.cy, static_cast<int>(Dpi), 96)};
            AdjustWindowRectExForDpi(&Frame, WS_OVERLAPPEDWINDOW, FALSE, 0, Dpi);
            MONITORINFO Monitor = {};
            Monitor.cbSize = sizeof(Monitor);
            GetMonitorInfoW(MonitorFromWindow(Hwnd, MONITOR_DEFAULTTONEAREST), &Monitor);
            const RECT& Work = Monitor.rcWork;
            const int Width = std::min<int>(Frame.right - Frame.left, Work.right - Work.left);
            const int Height = std::min<int>(Frame.bottom - Frame.top, Work.bottom - Work.top);
            SetWindowPos(Hwnd, nullptr, Work.left + ((Work.right - Work.left) - Width) / 2, Work.top + ((Work.bottom - Work.top) - Height) / 2, Width, Height, SWP_NOZORDER);
        }
        StartRenderer();
        if (!Device.AttachNative(Hwnd))
        {
            FARO_LOG(LogEditor, Warning, "La partida no podrá leer el teclado ni el ratón.");
        }
        bStarted = true;
        UpdateAccessibleName();
        UpdateText();
        if (bOwn)
        {
            ShowWindow(Hwnd, SW_SHOW);
        }
        return true;
    }

    void FPlayView::StartRenderer()
    {
        Scene = std::make_unique<FScene>(Session);
        const std::filesystem::path Sample = FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf";
        bCanRender = Graphics.Initialize() && Shaders.Initialize(Graphics) && Viewport.Initialize(Graphics, Shaders, Image, 1, 1, Sample) && Viewport.IsShowingMesh();
        if (!bCanRender)
        {
            ShowWindow(Image, SW_HIDE);
            Say(FARO_TEXT("Juego", "SinImagen", "No hay imagen: Direct3D no ha arrancado. La partida sigue, con sonido y avisos.").ToString(),
                AccessibilityKit::EAnnounceCue::Warning, "Faro.Imagen");
            return;
        }
        Renderer::FMeshScene& Target = Viewport.GetMeshScene();
        Target.SetInstancesOnly(true);
        Target.GetOrbit() = Desc.Camera;
        if (Context.Assets != nullptr)
        {
            Scene->LoadMeshes(Target, *Context.Assets);
        }
    }

    // --- Cada fotograma -------------------------------------------------------------------------------

    void FPlayView::ReadInput()
    {
        const double Now = FPlatformTime::Seconds();
        Device.Poll();
        const FInputState& State = Device.GetState();
        const bool bMine = Session.HasControl() && Device.HasFocus();
        bWaitForRelease = !bMine || (bWaitForRelease && IsAnyButtonDown(State));
        // Con Alt se están pidiendo órdenes o menús: la letra que lo acompaña no es del juego.
        const bool bNeutral = !bMine || bWaitForRelease || State.IsDown(FKey(static_cast<uint16>(VK_MENU)));
        Mapper.Update(bNeutral ? NeutralState : State, Now);
        Device.EndFrame();
    }

    DWORD FPlayView::Tick(double DeltaSeconds)
    {
        const bool bReduce = Theme::ShouldReduceMotion();
        UParticleSystemComponent::SetReduceMotion(bReduce);
        USkeletalMeshComponent::SetReduceMotion(bReduce);
        USpringArmComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(bReduce));
        USequenceComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(bReduce));

        ReadInput();
        Session.Tick(static_cast<float>(DeltaSeconds));
        Scene->UpdateStatus();
        if (!Session.IsPaused())
        {
            Subtitles.Tick(static_cast<float>(DeltaSeconds) * Accessibility.GameSpeed);
        }
        if (const double Now = FPlatformTime::Seconds(); Now >= NextTextUpdate)
        {
            NextTextUpdate = Now + TextInterval;
            UpdateText();
        }
        // Tapada u oculta no se dibuja, pero el juego sigue: se puede estar escuchando.
        if (!bCanRender || !IsWindowVisible(Image) || IsIconic(GetAncestor(Hwnd, GA_ROOT)))
        {
            return 10;
        }
        Render();
        return bOccluded ? 10u : Session.IsPaused() ? 15u : 0u;
    }

    void FPlayView::Render()
    {
        Renderer::FMeshScene& Target = Viewport.GetMeshScene();
        Viewport.SetParticles(Scene->UpdateScene(Target));
        const Renderer::EPresentResult Result = Viewport.RenderFrame(MakeViewportStyle(Context), true);
        bOccluded = Result == Renderer::EPresentResult::Occluded;
        if (Result == Renderer::EPresentResult::Failed)
        {
            bCanRender = false;
            ShowWindow(Image, SW_HIDE);
            Say(FARO_TEXT("Juego", "ImagenPerdida", "Se ha perdido la imagen: la tarjeta gráfica no responde. La partida sigue, con sonido y avisos.").ToString(),
                AccessibilityKit::EAnnounceCue::Error, "Faro.Imagen");
        }
    }

    // --- Órdenes --------------------------------------------------------------------------------------

    bool FPlayView::WantsKey(UINT Key, bool bAlt) const
    {
        const bool bFunction = Key >= VK_F1 && Key <= VK_F24;
        return Session.HasControl() && !bAlt && !bFunction && Key != VK_ESCAPE;
    }

    void FPlayView::SetControl(bool bInControl)
    {
        const bool bBefore = Session.HasControl();
        Session.SetControl(bInControl);
        if (bBefore == Session.HasControl())
        {
            return;
        }
        bWaitForRelease = true;
        UpdateAccessibleName();
        UpdateText();
        InvalidateRect(Hwnd, nullptr, FALSE);
        if (Desc.OnStateChanged)
        {
            Desc.OnStateChanged();
        }
    }

    void FPlayView::SetPaused(bool bPaused)
    {
        Session.SetPaused(bPaused);
        UpdateAccessibleName();
        UpdateText();
        Say((Session.IsPaused() ? FARO_TEXT("Juego", "Pausado", "Partida en pausa.") : FARO_TEXT("Juego", "Reanudado", "La partida sigue.")).ToString(),
            AccessibilityKit::EAnnounceCue::None, "Faro.Partida");
        if (Desc.OnStateChanged)
        {
            Desc.OnStateChanged();
        }
    }

    void FPlayView::CenterView()
    {
        if (APlayerController* const Player = Session.GetPlayer())
        {
            Player->CenterView(); // lo dice la partida
        }
    }

    bool FPlayView::IsMouseLookEnabled() const
    {
        const APlayerController* const Player = Session.GetPlayer();
        return Player != nullptr && Player->bMouseLookEnabled;
    }

    void FPlayView::ToggleMouseLook()
    {
        if (APlayerController* const Player = Session.GetPlayer())
        {
            Player->bMouseLookEnabled = !Player->bMouseLookEnabled;
            Say((Player->bMouseLookEnabled ? FARO_TEXT("GameDemo", "MirarRatonSi", "Mirar con el ratón activado.")
                                           : FARO_TEXT("GameDemo", "MirarRatonNo", "Mirar con el ratón desactivado: gira con las flechas o la palanca derecha."))
                    .ToString(),
                AccessibilityKit::EAnnounceCue::None, "Faro.Partida");
        }
    }

    bool FPlayView::MoveCamera(EViewportCameraAction Action)
    {
        if (Session.GetMode() != EPlayMode::Simulate || !bCanRender)
        {
            return false;
        }
        Renderer::FOrbitCamera& Orbit = Viewport.GetMeshScene().GetOrbit();
        const Renderer::FCamera& Camera = Viewport.GetMeshScene().GetCamera();
        const float PanStep = Orbit.Distance * 0.1f;
        FText Moved;
        switch (Action)
        {
        case EViewportCameraAction::OrbitLeft: Orbit.Orbit(-15.0f, 0.0f); break;
        case EViewportCameraAction::OrbitRight: Orbit.Orbit(15.0f, 0.0f); break;
        case EViewportCameraAction::OrbitUp: Orbit.Orbit(0.0f, 10.0f); break;
        case EViewportCameraAction::OrbitDown: Orbit.Orbit(0.0f, -10.0f); break;
        case EViewportCameraAction::ZoomIn: Orbit.Zoom(0.85f); break;
        case EViewportCameraAction::ZoomOut: Orbit.Zoom(1.0f / 0.85f); break;
        case EViewportCameraAction::PanLeft: Orbit.Target -= Camera.GetRight() * PanStep; Moved = FARO_TEXT("Juego", "VistaIzquierda", "Vista a la izquierda."); break;
        case EViewportCameraAction::PanRight: Orbit.Target += Camera.GetRight() * PanStep; Moved = FARO_TEXT("Juego", "VistaDerecha", "Vista a la derecha."); break;
        case EViewportCameraAction::PanUp: Orbit.Target += Camera.GetUp() * PanStep; Moved = FARO_TEXT("Juego", "VistaArriba", "Vista hacia arriba."); break;
        case EViewportCameraAction::PanDown: Orbit.Target -= Camera.GetUp() * PanStep; Moved = FARO_TEXT("Juego", "VistaAbajo", "Vista hacia abajo."); break;
        case EViewportCameraAction::Reset: Orbit = Desc.Camera; break;
        case EViewportCameraAction::Describe: break;
        default: return false;
        }
        if (!Moved.IsEmpty())
        {
            // Desplazar no cambia la distancia ni el rumbo: lo que cambia es qué queda en el centro.
            Say(FString::Printf("{} {}", Moved, Session.DescribeNearest(Orbit.Target)), AccessibilityKit::EAnnounceCue::None, "Faro.Camara", AccessibilityKit::EAnnounceImportance::Normal);
            return true;
        }
        const int32 Yaw = static_cast<int32>(FMath::UnwindDegrees(Orbit.Yaw) + 360.5f) % 360;
        Say(FormatText(FARO_TEXT("Juego", "Camara", "Cámara a {} del centro, rumbo {} grados, altura {} grados."), DescribeMeters(Orbit.Distance), Yaw,
                       static_cast<int32>(std::lround(Orbit.Pitch))),
            AccessibilityKit::EAnnounceCue::None, "Faro.Camara",
            Action == EViewportCameraAction::Describe ? AccessibilityKit::EAnnounceImportance::Essential : AccessibilityKit::EAnnounceImportance::Normal);
        return true;
    }

    FString FPlayView::DescribeControls() const
    {
        std::vector<FString> Parts;
        for (const FInputActionDesc& Action : Config.Actions)
        {
            const FInputContextDesc* const Interface = Config.FindContext("Interfaz");
            if (Interface != nullptr && Config.FindBinding(Interface->Name, Action.Name, 0) != nullptr)
            {
                continue; // de los menús, que aquí no hay
            }
            std::vector<FString> Keys;
            for (const std::unique_ptr<FInputMappingContext>& Mapping : InputContexts)
            {
                for (int32 Slot = 0; const FKeyMapping* const Found = Mapping->FindMapping(Action.Name, Slot); ++Slot)
                {
                    Keys.push_back(Found->Key.GetDisplayName());
                }
            }
            if (!Keys.empty())
            {
                Parts.push_back(FString::Printf("{}: {}.", Action.DisplayName, FString::Join(Keys, ", ")));
            }
        }
        return FString::Join(Parts, "\n");
    }

    // --- Texto ----------------------------------------------------------------------------------------

    void FPlayView::Say(const FString& Text, AccessibilityKit::EAnnounceCue Cue, const char* Group, AccessibilityKit::EAnnounceImportance Importance)
    {
        LastMessage = Text;
        NextTextUpdate = 0.0;
        Context.Announce({.Text = Text, .Importance = Importance, .Priority = AccessibilityKit::EAnnouncePriority::MostRecent, .Cue = Cue, .ActivityId = Group});
    }

    // Lo primero que dice el lector al llegar a la vista. Solo cambia con las órdenes, nunca por moverse.
    void FPlayView::UpdateAccessibleName()
    {
        if (Root == nullptr)
        {
            return;
        }
        Root->SetName(FormatText(Desc.Mode == EPlayMode::Play ? FARO_TEXT("Juego", "VistaJuego", "Juego: {}") : FARO_TEXT("Juego", "VistaSimulacion", "Simulación: {}"),
                                 Desc.ProjectName));
        Root->SetDescription(FString::Printf("{} {}", Session.DescribeState(), GetHint()));
    }

    void FPlayView::UpdateText()
    {
        std::vector<FString> Lines;
        for (const FSubtitle& Subtitle : Subtitles.GetActive())
        {
            Lines.push_back(MakeSubtitleLine(Subtitle, Accessibility, FVector3::Zero, 0.0f).Text);
        }
        if (!LastMessage.IsEmpty())
        {
            Lines.push_back(LastMessage);
        }
        // Las teclas, siempre a la vista: quien no conoce la salida no debe tener que buscarla.
        const FText Hint = GetFocus() == Hwnd ? GetHint() : FARO_TEXT("Juego", "PistaFuera", "Mayús+F1 vuelve al juego. Juego, Detener lo termina.");
        std::wstring Message = FString::Join(Lines, "\n").ToWide();
        std::wstring Keys = FString::Printf("{} {}", Session.DescribeState(), Hint).ToWide();
        if (Message != MessageText || Keys != HintText)
        {
            MessageText = std::move(Message);
            HintText = std::move(Keys);
            SetWindowTextW(MessageLabel, MessageText.c_str());
            SetWindowTextW(HintLabel, HintText.c_str());
            Layout();
            InvalidateRect(Hwnd, nullptr, FALSE);
        }
    }

    // Las teclas que sirven con el foco en la vista.
    FText FPlayView::GetHint() const
    {
        return Desc.Mode == EPlayMode::Simulate ? FARO_TEXT("Juego", "PistaSimular", "Las flechas giran la cámara. F7 dice qué se ha movido. Esc termina.")
               : Session.HasControl()           ? FARO_TEXT("Juego", "PistaJuego", "Mayús+F1 devuelve el teclado al editor. Esc termina.")
                                                : FARO_TEXT("Juego", "PistaEditor", "Intro o Mayús+F1 dan el teclado al juego. Esc termina.");
    }

    int FPlayView::MeasureStrip(HWND Label, int Width) const
    {
        const std::wstring& Text = Label == HintLabel ? HintText : MessageText;
        if (Text.empty())
        {
            return 0;
        }
        RECT Measure = {0, 0, Width, 0};
        const HDC Dc = GetDC(Hwnd);
        const HGDIOBJ Old = SelectObject(Dc, Context.Font);
        DrawTextW(Dc, Text.c_str(), -1, &Measure, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
        SelectObject(Dc, Old);
        ReleaseDC(Hwnd, Dc);
        return Measure.bottom;
    }

    void FPlayView::Layout()
    {
        if (Image == nullptr || HintLabel == nullptr)
        {
            return;
        }
        RECT Client = {};
        GetClientRect(Hwnd, &Client);
        const int Border = Theme::GetFocusThickness(Hwnd);
        const int Width = std::max<int>(1, Client.right - Border * 4);
        const int Hint = MeasureStrip(HintLabel, Width);
        // La imagen nunca baja de un tercio, por grande que sea la letra. Si algo no cabe es del mensaje, no de las teclas.
        const int Room = std::max<int>(0, (bCanRender ? Client.bottom * 2 / 3 : Client.bottom) - Hint - Border * 3);
        const int Message = std::min(MeasureStrip(MessageLabel, Width), Room);
        const int Bottom = static_cast<int>(Client.bottom) - Border * 2;
        const int Top = bCanRender ? Bottom - Hint - Message : Border * 2;
        for (const HWND Label : {MessageLabel, HintLabel})
        {
            SendMessageW(Label, WM_SETFONT, reinterpret_cast<WPARAM>(Context.Font), FALSE);
        }
        MoveWindow(MessageLabel, Border * 2, Top, Width, Message, TRUE);
        MoveWindow(HintLabel, Border * 2, Top + Message, Width, Hint, TRUE);
        MoveWindow(Image, Border, Border, std::max<int>(0, Client.right - Border * 2), std::max<int>(0, Bottom - Hint - Message - Border * 2), FALSE);
        InvalidateRect(MessageLabel, nullptr, TRUE);
        InvalidateRect(HintLabel, nullptr, TRUE);
    }

    void FPlayView::Refresh()
    {
        Layout();
        InvalidateRect(Hwnd, nullptr, FALSE);
    }

    void FPlayView::Paint()
    {
        PAINTSTRUCT Paint = {};
        const HDC Dc = BeginPaint(Hwnd, &Paint);
        RECT Client = {};
        GetClientRect(Hwnd, &Client);
        FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
        const int Border = Theme::GetFocusThickness(Hwnd);
        if (GetFocus() == Hwnd)
        {
            Theme::DrawFocusFrame(Dc, Client, Border);
        }
        EndPaint(Hwnd, &Paint);
    }

    // --- Mensajes -------------------------------------------------------------------------------------

    // Raw Input llega con cualquier ventana del editor delante, y también con un menú abierto.
    void FPlayView::HandleRawInput(LPARAM LParam)
    {
        GUITHREADINFO Info = {};
        Info.cbSize = sizeof(Info);
        const bool bInMenu = GetGUIThreadInfo(GetCurrentThreadId(), &Info) && (Info.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE)) != 0;
        if (!Session.HasControl() || GetFocus() != Hwnd || bInMenu)
        {
            Device.GetState().ReleaseAll(FPlatformTime::Seconds());
            return;
        }
        RAWINPUTHEADER Header = {};
        UINT Size = sizeof(Header);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(LParam), RID_HEADER, &Header, &Size, sizeof(Header)) == static_cast<UINT>(-1))
        {
            return;
        }
        if (Header.dwType == RIM_TYPEMOUSE)
        {
            // Fuera de la vista el ratón es del editor: ir a un botón de la barra no debe girar al personaje. Salvo que
            // se esté arrastrando desde dentro, porque hay que enterarse de cuándo se suelta.
            POINT Cursor = {};
            GetCursorPos(&Cursor);
            const HWND Under = WindowFromPoint(Cursor);
            const FInputState& State = Device.GetState();
            const bool bHeld = State.IsDown(EKeys::MouseLeft) || State.IsDown(EKeys::MouseRight) || State.IsDown(EKeys::MouseMiddle);
            if (Under != Hwnd && !IsChild(Hwnd, Under) && !bHeld)
            {
                return;
            }
        }
        Device.HandleMessage(WM_INPUT, 0, LParam);
    }

    bool FPlayView::HandleCameraKey(UINT Key)
    {
        const bool bShift = GetKeyState(VK_SHIFT) < 0;
        switch (Key)
        {
        case VK_LEFT: return MoveCamera(bShift ? EViewportCameraAction::PanLeft : EViewportCameraAction::OrbitLeft);
        case VK_RIGHT: return MoveCamera(bShift ? EViewportCameraAction::PanRight : EViewportCameraAction::OrbitRight);
        case VK_UP: return MoveCamera(bShift ? EViewportCameraAction::PanUp : EViewportCameraAction::OrbitUp);
        case VK_DOWN: return MoveCamera(bShift ? EViewportCameraAction::PanDown : EViewportCameraAction::OrbitDown);
        case VK_PRIOR: return MoveCamera(EViewportCameraAction::ZoomIn);
        case VK_NEXT: return MoveCamera(EViewportCameraAction::ZoomOut);
        case VK_HOME: return MoveCamera(EViewportCameraAction::Reset);
        default: return false;
        }
    }

    bool FPlayView::HandleCameraMouse(UINT Message, WPARAM WParam, LPARAM LParam)
    {
        if (Session.GetMode() != EPlayMode::Simulate || !bCanRender)
        {
            return false;
        }
        const POINT Point = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
        switch (Message)
        {
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            SetFocus(Hwnd);
            SetCapture(Hwnd);
            DragPoint = Point;
            bDragging = true;
            bDragMoved = false;
            return true;
        case WM_MOUSEMOVE:
            if (bDragging && (Point.x != DragPoint.x || Point.y != DragPoint.y))
            {
                bDragMoved = true;
                Renderer::FOrbitCamera& Orbit = Viewport.GetMeshScene().GetOrbit();
                const auto X = static_cast<float>(Point.x - DragPoint.x);
                const auto Y = static_cast<float>(Point.y - DragPoint.y);
                if ((WParam & MK_LBUTTON) != 0)
                {
                    Orbit.Orbit(X * 0.4f, Y * 0.4f);
                }
                else
                {
                    const Renderer::FCamera& Camera = Viewport.GetMeshScene().GetCamera();
                    const float Scale = Orbit.Distance * 0.002f;
                    Orbit.Target += Camera.GetUp() * (Y * Scale) - Camera.GetRight() * (X * Scale);
                }
                DragPoint = Point;
            }
            return true;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
        {
            const bool bMenu = Message == WM_RBUTTONUP && bDragging && !bDragMoved;
            ReleaseCapture();
            if (bMenu && !IsOwnWindow() && Desc.ShowMenu)
            {
                POINT Screen = Point;
                ClientToScreen(Hwnd, &Screen);
                Desc.ShowMenu(Screen);
            }
            return true;
        }
        case WM_CAPTURECHANGED:
            bDragging = false;
            return true;
        case WM_MOUSEWHEEL:
            MoveCamera(GET_WHEEL_DELTA_WPARAM(WParam) > 0 ? EViewportCameraAction::ZoomIn : EViewportCameraAction::ZoomOut);
            return true;
        default:
            return false;
        }
    }

    LRESULT CALLBACK FPlayView::WindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        if (Message == WM_NCCREATE)
        {
            auto* const View = static_cast<FPlayView*>(reinterpret_cast<const CREATESTRUCTW*>(LParam)->lpCreateParams);
            SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(View));
            View->Hwnd = Window;
        }
        auto* const View = reinterpret_cast<FPlayView*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
        return View != nullptr ? View->HandleMessage(Message, WParam, LParam) : DefWindowProcW(Window, Message, WParam, LParam);
    }

    LRESULT CALLBACK FPlayView::ImageProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        auto* const View = reinterpret_cast<FPlayView*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
        switch (Message)
        {
        case WM_NCHITTEST:
            return HTTRANSPARENT; // el ratón es de la vista, que es la enfocable
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            if (View != nullptr && LOWORD(LParam) > 0 && HIWORD(LParam) > 0)
            {
                View->Viewport.Resize(LOWORD(LParam), HIWORD(LParam));
            }
            return 0;
        default:
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }

    LRESULT FPlayView::HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam)
    {
        intptr_t UiaResult = 0;
        if (Root && Root->HandleMessage(Message, WParam, LParam, UiaResult))
        {
            return UiaResult;
        }
        if (bStarted && HandleCameraMouse(Message, WParam, LParam))
        {
            return 0;
        }
        switch (Message)
        {
        case WM_GETDLGCODE:
            if (Session.HasControl())
            {
                return DLGC_WANTALLKEYS;
            }
            if (Session.GetMode() == EPlayMode::Simulate)
            {
                return DLGC_WANTARROWS;
            }
            // Sin el control, Tab sale de la vista como en cualquier otro sitio; Intro lo toma.
            return LParam != 0 && reinterpret_cast<const MSG*>(LParam)->wParam == VK_RETURN ? DLGC_WANTMESSAGE : 0;
        case WM_INPUT:
            HandleRawInput(LParam);
            break; // Windows tiene que liberar los datos
        case WM_KEYDOWN:
            if (Session.GetMode() == EPlayMode::Simulate ? HandleCameraKey(static_cast<UINT>(WParam)) : false)
            {
                return 0;
            }
            if (WParam == VK_RETURN && !Session.HasControl() && Session.GetMode() == EPlayMode::Play && (LParam & (1 << 30)) == 0 && Desc.RunCommand)
            {
                Desc.RunCommand("Juego.Control");
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
            SetFocus(Hwnd);
            if (bStarted && !Session.HasControl() && Desc.RunCommand)
            {
                Desc.RunCommand("Juego.Control");
            }
            return 0;
        case WM_SETFOCUS:
            Device.HandleMessage(Message, WParam, LParam);
            NextTextUpdate = 0.0; // las teclas que sirven no son las mismas con el foco fuera
            InvalidateRect(Hwnd, nullptr, FALSE);
            return 0;
        case WM_KILLFOCUS:
            Device.HandleMessage(Message, WParam, LParam);
            NextTextUpdate = 0.0;
            InvalidateRect(Hwnd, nullptr, FALSE);
            // A otro sitio de la misma ventana: el teclado ya es suyo. A un diálogo o a otro programa, no: al volver se
            // sigue jugando. Desde la ventana aparte, ir a la del editor también es quitarle el teclado.
            if (const HWND Next = WParam != 0 ? GetAncestor(reinterpret_cast<HWND>(WParam), GA_ROOT) : nullptr;
                Next != nullptr && bStarted && (Next == GetAncestor(Hwnd, GA_ROOT) || Next == Desc.Editor))
            {
                SetControl(false);
            }
            return 0;
        case WM_SIZE:
            Layout();
            return 0;
        case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(WParam), Theme::GetColor(EThemeColor::WindowText));
            SetBkColor(reinterpret_cast<HDC>(WParam), Theme::GetColor(EThemeColor::Window));
            return reinterpret_cast<LRESULT>(Theme::GetBrush(EThemeColor::Window));
        case WM_PAINT:
            Paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_DPICHANGED:
        {
            const RECT* const Suggested = reinterpret_cast<const RECT*>(LParam);
            SetWindowPos(Hwnd, nullptr, Suggested->left, Suggested->top, Suggested->right - Suggested->left, Suggested->bottom - Suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SYSCOMMAND:
            if (const size_t Index = (WParam - FirstMenuId) / 16; WParam >= FirstMenuId && Index < Desc.MenuCommands.size() && Desc.RunCommand)
            {
                Desc.RunCommand(FName(Desc.MenuCommands[Index].first));
                return 0;
            }
            break;
        case WM_CONTEXTMENU:
        {
            // Dentro del panel, el menú del juego. En la ventana aparte está en el de sistema (Alt+Espacio).
            const bool bMouse = LParam != -1;
            if (IsOwnWindow() || !Desc.ShowMenu || (bMouse && Session.HasControl()))
            {
                return 0; // jugando, el botón derecho es del juego
            }
            POINT Screen = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
            if (!bMouse)
            {
                const int Margin = Context.Px(8.0f);
                Screen = {Margin, Margin};
                ClientToScreen(Hwnd, &Screen);
            }
            Desc.ShowMenu(Screen);
            return 0;
        }
        case WM_ACTIVATE:
            // Solo se oyen los avisos de la ventana que está delante: con esta, los del editor salen de aquí.
            if (IsOwnWindow() && Root)
            {
                if (LOWORD(WParam) != WA_INACTIVE && AccessibilityKit::GetAnnounceTarget() != Root.get())
                {
                    PreviousTarget = AccessibilityKit::GetAnnounceTarget();
                    AccessibilityKit::SetAnnounceTarget(Root.get());
                }
                else if (LOWORD(WParam) == WA_INACTIVE && AccessibilityKit::GetAnnounceTarget() == Root.get())
                {
                    AccessibilityKit::SetAnnounceTarget(PreviousTarget);
                }
            }
            break;
        case WM_CLOSE:
            bCloseRequested = true; // no aquí: la vista está atendiendo un mensaje
            return 0;
        default:
            break;
        }
        return DefWindowProcW(Hwnd, Message, WParam, LParam);
    }
}
