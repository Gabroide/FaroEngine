// GameScene.cpp — ver GameScene.h.
#include "GameScene.h"

#include "Profiler.h"
#include <algorithm>
#include <cmath>
#include <set>

#include "Assets/AssetMesh.h"
#include "Assets/AssetRegistry.h"
#include "Assets/SkeletalMeshLibrary.h"
#include "Assets/SoundLibrary.h"
#include "Components/AnimationComponent.h"
#include "Components/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/HUD.h"
#include "GameFramework/World.h"
#include "GameFramework/WorldRenderScene.h"
#include "Log.h"
#include "MeshScene.h"
#include "Paths.h"
#include "String/Text.h"

FARO_DEFINE_LOG_CATEGORY(LogGameScene, Log);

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

    bool FGameScene::BuildCharacterMesh(Renderer::FMeshScene& Scene, FString& OutError)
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

    USkeletalMeshComponent* FGameScene::GetBody() const
    {
        const ACharacter* const Character = GetCharacter();
        return Character != nullptr ? Character->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
    }

    void FGameScene::UpdateStatusFromAnimation()
    {
        const USkeletalMeshComponent* const Body = GetBody();
        AHUD* const Hud = Body != nullptr ? GetPlayer()->GetHUD() : nullptr;
        if (Hud != nullptr)
        {
            // Lo que se ve y lo que dice F7 tienen que coincidir, y en el idioma del jugador.
            Hud->SetMovingText(Body->GetClipName().View() == "Correr" ? FARO_TEXT("GameDemo", "Corriendo", "corriendo").ToString() : FString());
        }
    }

    ACharacter* FGameScene::GetCharacter() const
    {
        const APlayerController* Player = GetPlayer();
        return Player != nullptr ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
    }

    APlayerController* FGameScene::GetPlayer() const
    {
        const UWorld* const World = GetWorld();
        return World != nullptr ? World->GetFirstPlayerController() : nullptr;
    }

    TArray<Renderer::FParticleSprite> FGameScene::UpdateScene(Renderer::FMeshScene& Scene) const
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Render);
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
        if (RenderScene.bHasCamera && UsesWorldCamera())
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

    void FGameScene::LoadProjectMeshes(Renderer::FMeshScene& Scene, const FSoundLibrary::FPathResolver& Find, const FAssetLoader& Load)
    {
        FString Error;
        if (GetCharacter() != nullptr && !BuildCharacterMesh(Scene, Error))
        {
            FARO_LOG(LogGameScene, Error, "El personaje se verá como un faro, sin animar. {}", Error);
        }
        std::set<std::string> Seen;
        for (const AActor* const Actor : GetWorld()->GetAllActors())
        {
            for (const UActorComponent* const Component : Actor->GetComponents())
            {
                const auto* const Mesh = Cast<const UStaticMeshComponent>(Component);
                // La clave es la ruta tal cual: con ella la busca UpdateScene.
                const FString Path = Mesh != nullptr ? Mesh->MeshPath : FString();
                if (Path.IsEmpty() || !Seen.insert(Path.ToStdString()).second)
                {
                    continue;
                }
                Renderer::FMeshData Data;
                std::vector<FString> Warnings;
                bool bRead = false;
                Error = FString();
                if (const FGuid Id = Find(Path.View()); Id.IsValid())
                {
                    bRead = BuildRenderMesh(Id, Load, Data, Warnings, Error);
                }
                else
                {
                    const std::filesystem::path Real = Path.StartsWith("/") ? FVirtualFileSystem::Get().Resolve(Path.View()).value_or(std::filesystem::path())
                                                                            : FPaths::FindEngineContentDir() / Path.ToWide();
                    bRead = Renderer::ImportMesh(Real, Data, Error);
                }
                for (const FString& Warning : Warnings)
                {
                    FARO_LOG(LogGameScene, Warning, "{}: {}", Path, Warning);
                }
                if (!bRead || Scene.AddMesh(Path.ToStdString(), std::move(Data), Error) == nullptr)
                {
                    FARO_LOG(LogGameScene, Error, "La malla {} se verá como la de muestra. {}", Path, Error);
                }
            }
        }
        if (IsFirstPerson() && GetCharacter() != nullptr && GetBody() == nullptr)
        {
            GetCharacter()->GetMesh()->SetMeshPath(FString()); // el faro taparía la vista
        }
    }

    float FGameScene::MakeGroundHalfExtent(bool bGroundPlane, float WalkableHalfExtent)
    {
        constexpr float Endless = 5000.0f; // más allá lo tapa la niebla
        return !bGroundPlane ? 0.0f : WalkableHalfExtent > 0.0f ? WalkableHalfExtent : Endless;
    }
}
