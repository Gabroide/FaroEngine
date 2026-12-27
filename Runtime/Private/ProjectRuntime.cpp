// ProjectRuntime.cpp — ver ProjectRuntime.h.
#include "ProjectRuntime.h"

#include <set>

#include "Assets/AssetMesh.h"
#include "Assets/AssetPayloads.h"
#include "Assets/SoundLibrary.h"
#include "Components/AnimationComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "InputDemo.h"
#include "Log.h"
#include "MeshScene.h"
#include "Paths.h"

FARO_DEFINE_LOG_CATEGORY(LogProyecto, Log);

namespace Faro
{
    FProjectRuntime::~FProjectRuntime() { Shutdown(); }

    bool FProjectRuntime::Initialize(FWindow& Window, const FInputDemo& InInput, FAnnounceFunction InAnnounce)
    {
        Input = &InInput;
        AnnounceFunction = std::move(InAnnounce);
        if (!LoadProject(File, Project, Problem))
        {
            return false;
        }
        Project.Mount(FVirtualFileSystem::Get());
        for (const FString& Message : Assets.Scan())
        {
            FARO_LOG(LogProyecto, Warning, "{}", Message);
        }
        SetLoaders();
        FString Detail;
        if (!Game.Start(Project.StartLevel.View(), Input->GetMapper(), [this](const FString& Message, ECue Cue, const char* Group) { Announce(Message, Cue, Group); },
                        Detail))
        {
            FARO_LOG(LogProyecto, Error, "{}", Detail);
            Problem = FormatText(FARO_TEXT("Proyecto", "NoSeJuega", "No se ha podido abrir el nivel de {}. {}"), Project.Name, Detail);
            return false;
        }
        Game.OnStatusChanged.Add([this] { OnStatusChanged.Broadcast(); });
        AddMenuCommands(Window);
        FARO_LOG(LogProyecto, Log, "Proyecto {}: {} actores, {} balizas.", Project.Name, GetWorld()->GetAllActors().size(), Game.GetGoalCount());
        return true;
    }

    // Lo mismo que hace el editor, del mismo registro: se juega con los assets sin cocinar.
    void FProjectRuntime::SetLoaders()
    {
        const auto Find = [this](std::string_view Path)
        {
            const FAssetInfo* const Info = Assets.FindByReference(Path);
            return Info != nullptr ? Info->Header.Id : FGuid();
        };
        const FAssetLoader Load = [this](const FGuid& Id, FAsset& Out, FString& OutError) { return Assets.Load(Id, Out, OutError); };
        FSoundLibrary::Get().SetSource(Find, Load);
        UAnimationComponent::SetLoader([Find, Load](const FString& Path, FString& OutError) { return LoadAnimStateMachine(Find(Path.View()), Load, OutError); });
        UParticleSystemComponent::SetLoader([Find, Load](const FString& Path, FString& OutError) { return LoadParticleSystem(Find(Path.View()), Load, OutError); });
        USequenceComponent::SetLoader([Find, Load](const FString& Path, FString& OutError) { return LoadLevelSequence(Find(Path.View()), Load, OutError); });
    }

    void FProjectRuntime::Shutdown()
    {
        if (Game.GetWorld() == nullptr)
        {
            return;
        }
        Game.Shutdown();
        // Apuntan a este objeto.
        FSoundLibrary::Get().SetSource(nullptr, nullptr);
        UAnimationComponent::SetLoader(nullptr);
        UParticleSystemComponent::SetLoader(nullptr);
        USequenceComponent::SetLoader(nullptr);
    }

    void FProjectRuntime::Tick(double DeltaSeconds, bool bPaused)
    {
        if (GetWorld() != nullptr && BeginTick(bPaused))
        {
            Game.Tick(static_cast<float>(DeltaSeconds));
            UpdateStatusFromAnimation();
        }
    }

    void FProjectRuntime::SetAccessibility(const FGameAccessibilitySettings& Settings)
    {
        FRuntimeGame::SetAccessibility(Settings);
        Game.SetAccessibility(Settings);
    }

    void FProjectRuntime::LoadMeshes(Renderer::FMeshScene& Scene)
    {
        FString Error;
        if (!BuildCharacterMesh(Scene, Error))
        {
            FARO_LOG(LogProyecto, Error, "El personaje se verá como un faro, sin animar. {}", Error);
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
                if (const FAssetInfo* const Info = Assets.FindByReference(Path.View()))
                {
                    bRead = BuildRenderMesh(Info->Header.Id, [this](const FGuid& Id, FAsset& Out, FString& OutError) { return Assets.Load(Id, Out, OutError); }, Data,
                                            Warnings, Error);
                }
                else
                {
                    const std::filesystem::path Real = Path.StartsWith("/") ? FVirtualFileSystem::Get().Resolve(Path.View()).value_or(std::filesystem::path())
                                                                            : FPaths::FindEngineContentDir() / Path.ToWide();
                    bRead = Renderer::ImportMesh(Real, Data, Error);
                }
                for (const FString& Warning : Warnings)
                {
                    FARO_LOG(LogProyecto, Warning, "{}: {}", Path, Warning);
                }
                if (!bRead || Scene.AddMesh(Path.ToStdString(), std::move(Data), Error) == nullptr)
                {
                    FARO_LOG(LogProyecto, Error, "La malla {} se verá como la de muestra. {}", Path, Error);
                }
            }
        }
        if (IsFirstPerson() && !HasAnimatedBody())
        {
            GetCharacter()->GetMesh()->SetMeshPath(FString()); // el faro taparía la vista
        }
    }

    float FProjectRuntime::GetGroundHalfExtent() const
    {
        constexpr float Endless = 5000.0f; // más allá lo tapa la niebla
        return !Game.HasGroundPlane() ? 0.0f : Game.GetWalkableHalfExtent() > 0.0f ? Game.GetWalkableHalfExtent() : Endless;
    }

    // Las teclas, las de ahora: el texto del nivel no sabe si se han cambiado.
    FString FProjectRuntime::GetInstructions() const
    {
        return Game.GetIntroText().IsEmpty() ? Input->DescribeGameControls() : FString::Printf("{}\n{}", Game.GetIntroText(), Input->DescribeGameControls());
    }

    FString FProjectRuntime::DescribeScene() const
    {
        const FText View = Game.GetView() == EGameView::FirstPerson    ? FARO_TEXT("Proyecto", "EscenaPrimera", "Escena 3D: {}, en primera persona.")
                           : Game.GetView() == EGameView::SideScroller ? FARO_TEXT("Proyecto", "EscenaLado", "Escena 3D: {}, visto de lado.")
                                                                       : FARO_TEXT("Proyecto", "EscenaTercera", "Escena 3D: {}, en tercera persona.");
        return FormatText(View, Project.Name);
    }
}
