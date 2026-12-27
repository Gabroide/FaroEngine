// RuntimeGame.cpp — ver RuntimeGame.h.
#include "RuntimeGame.h"

#include <algorithm>
#include <cmath>

#include "Assets/SkeletalMeshLibrary.h"
#include "Assets/SoundLibrary.h"
#include "Components/AnimationComponent.h"
#include "Components/CameraComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/HUD.h"
#include "GameFramework/World.h"
#include "GameFramework/WorldRenderScene.h"
#include "InputDemo.h"
#include "Log.h"
#include "MeshScene.h"
#include "String/Text.h"
#include "SystemSettings.h"
#include "Window.h"

FARO_DEFINE_LOG_CATEGORY(LogRuntimeGame, Log);

namespace Faro
{
    namespace
    {
        constexpr float ShadowFocusRadius = 1200.0f;

        // El personaje y sus clips (tools/generar_personaje_gltf.py). Las velocidades, en cm/s, son aquellas a
        // las que los pies de cada clip no patinan.
        constexpr const char* CharacterMeshPath = "Meshes/Personaje.gltf";

        // Un golpe sordo y corto: el talón (grave) y el roce de la suela (ruido).
        Audio::FSoundData MakeStep()
        {
            constexpr uint32 SampleRate = 22050;
            Audio::FSoundData Data;
            Data.SampleRate = SampleRate;
            Data.ChannelCount = 1;
            uint32 Noise = 12345;
            double Filtered = 0.0;
            for (uint32 Frame = 0; Frame < SampleRate / 8; ++Frame)
            {
                const double Time = static_cast<double>(Frame) / SampleRate;
                Noise = Noise * 1664525u + 1013904223u;
                Filtered += (static_cast<double>(Noise >> 16) / 32768.0 - 1.0 - Filtered) * 0.25;
                const double Attack = std::min(Time / 0.003, 1.0);
                const double Value = std::sin(6.28318530717959 * 95.0 * Time) * std::exp(-Time * 45.0) * 0.7 + Filtered * std::exp(-Time * 60.0) * 0.5;
                Data.Samples.push_back(static_cast<int16>(std::clamp(Value * Attack, -1.0, 1.0) * 24000.0));
            }
            return Data;
        }
    }

    void FRuntimeGame::AddMenuCommands(FWindow& Window)
    {
        // Las mismas órdenes en el menú de la ventana: así se hacen también solo con el ratón.
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuLeerEstado", "&Leer estado del personaje\tF7").ToString(),
                                    [this] { AnnounceStatus(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuSonar", "S&onar: qué hay alrededor\tF8").ToString(), [this] { AnnounceSonar(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuCentrarCamara", "C&entrar la cámara\tR").ToString(), [this] { CenterView(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuMirarRaton", "Mirar con el ratón (act&ivar o desactivar)").ToString(),
                                    [this] { ToggleMouseLook(); });
    }

    bool FRuntimeGame::BeginTick(bool bPaused)
    {
        // Se lee cada fotograma: el usuario puede cambiar la preferencia del sistema en vivo.
        UParticleSystemComponent::SetReduceMotion(FSystemSettings::Get().ShouldReduceMotion());
        USkeletalMeshComponent::SetReduceMotion(FSystemSettings::Get().ShouldReduceMotion());
        USpringArmComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(FSystemSettings::Get().ShouldReduceMotion()));
        USequenceComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(FSystemSettings::Get().ShouldReduceMotion()));
        if (APlayerController* Player = GetPlayer())
        {
            Player->SetInputEnabled(!bPaused && !Input->IsCapturing());
        }
        return !bPaused;
    }

    bool FRuntimeGame::BuildCharacterMesh(Renderer::FMeshScene& Scene, FString& OutError)
    {
        // Primero se comprueba todo, y solo al final se quita el faro: si algo falla, se sigue viendo un personaje.
        ACharacter* const Character = GetCharacter();
        const auto Data = Character != nullptr ? FSkeletalMeshLibrary::Get().Load(CharacterMeshPath, OutError) : nullptr;
        if (Data == nullptr || Data->Mesh.BoundsMax.Z <= 0.0f)
        {
            return false;
        }
        TArray<FString> ClipNames;
        for (const Renderer::FAnimationClip& Clip : Data->Clips)
        {
            ClipNames.push_back(Clip.Name);
        }
        const auto Machine = std::make_shared<const FAnimStateMachine>(FAnimStateMachine::MakeCharacterSample(StepPath));
        for (const FAnimProblem& Problem : CheckAnimStateMachine(*Machine, ClipNames))
        {
            if (Problem.bError)
            {
                OutError = Problem.Message;
                return false;
            }
        }
        // Una copia: la escena se queda con la geometría y la biblioteca, con el esqueleto y los clips.
        const Renderer::FStaticMesh* const Drawn = Scene.AddMesh(CharacterMeshPath, Renderer::FMeshData(Data->Mesh), OutError);
        if (!Scene.CanDrawSkinned(Drawn))
        {
            Scene.RemoveMesh(CharacterMeshPath);
            return false;
        }
        auto* const Body = Cast<USkeletalMeshComponent>(Character->AddComponent(USkeletalMeshComponent::StaticClass(), "Cuerpo"));
        if (Body == nullptr)
        {
            return false;
        }
        // Cuelga de la malla estática, ya sin nada que dibujar, para heredar la escala que ACharacter calcula
        // según la altura y el agachado.
        Body->AttachToComponent(Character->GetMesh());
        Character->GetMesh()->SetMeshPath(FString());
        Character->MeshNativeHeight = Data->Mesh.BoundsMax.Z;
        Character->UpdateBodyHeight();
        Body->MeshPath = CharacterMeshPath;
        Body->SetMesh(Data);
        FSoundLibrary::Get().AddGenerated(StepPath, MakeStep());
        // De qué animación toca se ocupa la máquina de estados, a partir del movimiento del personaje.
        auto* const Animation = Cast<UAnimationComponent>(Character->AddComponent(UAnimationComponent::StaticClass(), "Animacion"));
        if (Animation == nullptr)
        {
            return false;
        }
        Animation->SetStateMachine(Machine);
        return true;
    }

    USkeletalMeshComponent* FRuntimeGame::GetBody() const
    {
        const ACharacter* const Character = GetCharacter();
        return Character != nullptr ? Character->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
    }

    void FRuntimeGame::UpdateStatusFromAnimation()
    {
        const USkeletalMeshComponent* const Body = GetBody();
        AHUD* const Hud = Body != nullptr ? GetPlayer()->GetHUD() : nullptr;
        if (Hud != nullptr)
        {
            // Lo que se ve y lo que dice F7 tienen que coincidir, y en el idioma del jugador.
            Hud->SetMovingText(Body->GetClipName().View() == "Correr" ? FARO_TEXT("GameDemo", "Corriendo", "corriendo").ToString() : FString());
        }
    }

    ACharacter* FRuntimeGame::GetCharacter() const
    {
        const APlayerController* Player = GetPlayer();
        return Player != nullptr ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
    }

    APlayerController* FRuntimeGame::GetPlayer() const
    {
        const UWorld* const World = GetWorld();
        return World != nullptr ? World->GetFirstPlayerController() : nullptr;
    }

    TArray<Renderer::FParticleSprite> FRuntimeGame::UpdateScene(Renderer::FMeshScene& Scene) const
    {
        UWorld* const World = GetWorld();
        if (World == nullptr)
        {
            return {};
        }
        const APlayerController* Player = GetPlayer();
        FWorldRenderScene RenderScene = GatherWorldRenderScene(*World, Player != nullptr ? Player->GetViewCamera() : nullptr);
        // La malla que no esté en la escena se dibuja con la de muestra.
        TArray<FMatrix44> Instances;
        TArray<const Renderer::FStaticMesh*> Meshes;
        Instances.reserve(RenderScene.Meshes.size());
        Meshes.reserve(RenderScene.Meshes.size());
        for (const FStaticMeshRenderItem& Item : RenderScene.Meshes)
        {
            Instances.push_back(Item.WorldMatrix);
            Meshes.push_back(Scene.FindMesh(Item.MeshPath.ToStdString()));
        }
        Scene.SetInstances(std::move(Instances), std::move(Meshes));
        TArray<Renderer::FSkinnedInstance> Skinned;
        for (const FSkeletalMeshRenderItem& Item : RenderScene.SkeletalMeshes)
        {
            if (IsFirstPerson() && Item.MeshPath == CharacterMeshPath)
            {
                continue; // se vería por dentro; sus pasos se siguen oyendo
            }
            Skinned.push_back({Scene.FindMesh(Item.MeshPath.ToStdString()), Item.WorldMatrix, Item.SkinMatrices, Item.bCastShadow});
        }
        Scene.SetSkinnedInstances(std::move(Skinned));
        if (RenderScene.bHasCamera)
        {
            const ACharacter* Character = GetCharacter();
            const bool bCinematic = Player != nullptr && Player->GetCinematicCamera() != nullptr;
            // En una cinemática, la sombra acompaña a lo que enseña la cámara y no al personaje.
            const FVector3 Focus = bCinematic ? RenderScene.Camera.Position + RenderScene.Camera.GetForward() * 400.0f
                                   : Character != nullptr ? Character->GetActorLocation() : FVector3::Zero;
            Scene.SetExternalView(RenderScene.Camera, Focus, ShadowFocusRadius);
        }
        // El suelo de la escena mide doce radios de la malla: se agranda hasta cubrir el área caminable.
        const float GroundHalf = FMath::Max(Scene.GetMesh().GetData().GetBoundsRadius(), 1.0f) * 6.0f;
        Scene.SetGroundVisible(GetGroundHalfExtent() > 0.0f);
        Scene.SetGroundScale((GetGroundHalfExtent() + 500.0f) / GroundHalf);
        return std::move(RenderScene.Particles);
    }

    void FRuntimeGame::AnnounceStatus()
    {
        Announce(BuildStatusText(true), ECue::None, "Faro.Consulta");
    }

    void FRuntimeGame::CenterView()
    {
        // El controlador lo anuncia (OnViewCentered).
        if (APlayerController* Player = GetPlayer())
        {
            Player->CenterView();
        }
    }

    void FRuntimeGame::SetMouseLookEnabled(bool bEnabled)
    {
        if (APlayerController* const Player = GetPlayer())
        {
            Player->bMouseLookEnabled = bEnabled;
        }
    }

    bool FRuntimeGame::IsMouseLookEnabled() const
    {
        const APlayerController* const Player = GetPlayer();
        return Player != nullptr && Player->bMouseLookEnabled;
    }

    void FRuntimeGame::ToggleMouseLook()
    {
        APlayerController* Player = GetPlayer();
        if (Player == nullptr)
        {
            return;
        }
        Player->bMouseLookEnabled = !Player->bMouseLookEnabled;
        Announce(Player->bMouseLookEnabled
                     ? FARO_TEXT("GameDemo", "MirarRatonSi", "Mirar con el ratón activado.").ToString()
                     : FARO_TEXT("GameDemo", "MirarRatonNo", "Mirar con el ratón desactivado: gira con las flechas o la palanca derecha.").ToString());
    }

    void FRuntimeGame::Announce(const FString& Message, ECue Cue, const char* Group)
    {
        LastMessage = Message;
        FARO_LOG(LogRuntimeGame, Log, "{}", Message);
        if (AnnounceFunction)
        {
            AnnounceFunction(Message, Cue, Group);
        }
    }
}
