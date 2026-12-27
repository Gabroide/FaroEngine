// ProjectRuntime.cpp — ver ProjectRuntime.h.
#include "ProjectRuntime.h"

#include "Assets/AssetPayloads.h"
#include "Assets/SoundLibrary.h"
#include "Components/AnimationComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "InputDemo.h"
#include "Log.h"
#include "Project/ProjectPackager.h"
#include "SaveGame/SaveGame.h"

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
            if (bPackaged)
            {
                // Quien juega no sabe qué es un proyecto: solo puede volver a copiar la carpeta.
                FARO_LOG(LogProyecto, Error, "{}", Problem);
                Problem = DescribeDamagedPackage();
            }
            return false;
        }
        Project.Mount(FVirtualFileSystem::Get());
        if (!OpenAssets())
        {
            return false;
        }
        SetLoaders();
        MountSaves();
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

    FString FProjectRuntime::DescribeDamagedPackage()
    {
        return FARO_TEXT("Proyecto", "PaqueteDanado", "Al juego le faltan archivos, o están dañados. Vuelve a copiar su carpeta entera.").ToString();
    }

    // Un juego empaquetado guarda en el perfil de quien juega (/Saved ya está ahí); desde el editor, en la carpeta del proyecto.
    void FProjectRuntime::MountSaves() const
    {
        FVirtualFileSystem& Files = FVirtualFileSystem::Get();
        const std::optional<std::filesystem::path> Player = bPackaged ? Files.Resolve("/Saved/Partidas") : std::nullopt;
        Files.Mount(SaveGameFolder, Player.value_or(File.parent_path() / L"Saved" / L"Partidas"));
    }

    bool FProjectRuntime::OpenAssets()
    {
        if (bPackaged)
        {
            FString Detail;
            if (!Cooked.Open(GetCookedDir(Project), Detail))
            {
                FARO_LOG(LogProyecto, Error, "{}", Detail);
                Problem = DescribeDamagedPackage();
                return false;
            }
            FindAsset = [this](std::string_view Path)
            {
                const FCookedAssets::FEntry* const Entry = Cooked.FindByPath(Path);
                return Entry != nullptr ? Entry->Id : FGuid();
            };
            LoadAsset = [this](const FGuid& Id, FAsset& Out, FString& OutError) { return Cooked.Load(Id, Out, OutError); };
            return true;
        }
        // Desde el editor se juega con los assets sin cocinar.
        for (const FString& Message : Assets.Scan())
        {
            FARO_LOG(LogProyecto, Warning, "{}", Message);
        }
        FindAsset = [this](std::string_view Path)
        {
            const FAssetInfo* const Info = Assets.FindByReference(Path);
            return Info != nullptr ? Info->Header.Id : FGuid();
        };
        LoadAsset = [this](const FGuid& Id, FAsset& Out, FString& OutError) { return Assets.Load(Id, Out, OutError); };
        return true;
    }

    void FProjectRuntime::SetLoaders()
    {
        const auto& Find = FindAsset;
        const auto& Load = LoadAsset;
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

    void FProjectRuntime::LoadMeshes(Renderer::FMeshScene& Scene) { LoadProjectMeshes(Scene, FindAsset, LoadAsset); }

    float FProjectRuntime::GetGroundHalfExtent() const { return MakeGroundHalfExtent(Game.HasGroundPlane(), Game.GetWalkableHalfExtent()); }

    // Las teclas, las de ahora: el texto del nivel no sabe si se han cambiado.
    FString FProjectRuntime::GetInstructions() const
    {
        std::vector<FString> Lines;
        for (const FString& Line : {Project.Description, Game.GetIntroText(), Input->DescribeGameControls(),
                                    FormatText(FARO_TEXT("Proyecto", "VersionJuego", "{}, versión {}."), Project.Name, Project.GameVersion)})
        {
            if (!Line.IsEmpty())
            {
                Lines.push_back(Line);
            }
        }
        return FString::Join(Lines, "\n");
    }

    FString FProjectRuntime::DescribeScene() const
    {
        const FText View = Game.GetView() == EGameView::FirstPerson    ? FARO_TEXT("Proyecto", "EscenaPrimera", "Escena 3D: {}, en primera persona.")
                           : Game.GetView() == EGameView::SideScroller ? FARO_TEXT("Proyecto", "EscenaLado", "Escena 3D: {}, visto de lado.")
                                                                       : FARO_TEXT("Proyecto", "EscenaTercera", "Escena 3D: {}, en tercera persona.");
        return FormatText(View, Project.Name);
    }
}
