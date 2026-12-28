// SampleGameTests.cpp — etapa 15C: el juego de ejemplo de Samples/ se abre, pasa el validador y se termina.
//
// El ejemplo es un proyecto corriente que se cambia con el editor, así que nada lo ata al código: si una etapa cambia las
// medidas del personaje, el formato del nivel o lo que exige el validador, estas pruebas dicen que se ha quedado atrás.
// También se hace aquí el juego de docs/TUTORIAL.md, con los mismos nombres y las mismas medidas.
#include "Accessibility/ProjectValidator.h"
#include "Assets/AssetRegistry.h"
#include "Components/AudioComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "Paths.h"
#include "Project/ProjectActors.h"
#include "Project/ProjectFile.h"
#include "Project/ProjectTemplates.h"
#include "ProjectPlay.h"
#include "TestFramework.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using namespace Faro::Tests;

namespace
{
    // El proyecto de Samples/, montado en /Game mientras dura la prueba.
    struct FSampleProject
    {
        FProjectFile Project;
        FString Error;
        bool bLoaded = false;

        FSampleProject()
        {
            bLoaded = LoadProject(FPaths::FindEngineContentDir().parent_path() / L"Samples" / L"LaLuzDelFaro" / L"LaLuzDelFaro.faroproject", Project, Error);
            if (bLoaded)
            {
                Project.Mount(FVirtualFileSystem::Get());
            }
        }
        ~FSampleProject() { FVirtualFileSystem::Get().Unmount("/Game"); }
    };
}

FARO_TEST(SampleGame, HasNoAccessibilityProblems)
{
    const FSampleProject Sample;
    FARO_EXPECT(Sample.bLoaded);
    FAssetRegistry Registry(FVirtualFileSystem::Get());
    FARO_EXPECT(Registry.Scan().empty());
    const FValidationReport Report = ValidateProject(Registry, GetInputConfigFile(), &Sample.Project);
    CollectGarbage();
    FARO_EXPECT(Report.LevelCount == 1 && Report.Issues.empty()); // un ejemplo no puede tener ni avisos
}

FARO_TEST(SampleGame, EveryFileItUsesExists)
{
    const FSampleProject Sample;
    FAssetRegistry Registry(FVirtualFileSystem::Get());
    (void)Registry.Scan();
    const FPlay Play(Sample.Project.StartLevel.View());
    FARO_EXPECT(Play.bStarted);
    if (!Play.bStarted)
    {
        return;
    }
    int32 SoundCount = 0;
    for (const AActor* const Actor : Play.Game.GetWorld()->GetAllActors())
    {
        for (const UActorComponent* const Component : Actor->GetComponents())
        {
            // Una ruta mala no impide jugar: se vería la malla de muestra o faltaría un sonido, y nadie se enteraría.
            const FString Path = [&]
            {
                if (const auto* const Sound = Cast<const UAudioComponent>(Component))
                {
                    SoundCount += Sound->SoundPath.IsEmpty() ? 0 : 1;
                    return Sound->SoundPath;
                }
                if (const auto* const Mesh = Cast<const UStaticMeshComponent>(Component))
                {
                    return Mesh->MeshPath;
                }
                const auto* const Effect = Cast<const UParticleSystemComponent>(Component);
                return Effect != nullptr ? Effect->ParticleSystemPath : FString();
            }();
            if (!Path.StartsWith("/Game"))
            {
                continue;
            }
            FARO_EXPECT(Path.EndsWith(".fasset") ? Registry.FindByReference(Path.View()) != nullptr : FVirtualFileSystem::Get().Exists(Path.View()));
        }
    }
    FARO_EXPECT(SoundCount == 3); // las olas, el fuego y la campana
}

FARO_TEST(SampleGame, IsPlayableToTheEnd)
{
    const FSampleProject Sample;
    FPlay Play(Sample.Project.StartLevel.View());
    FARO_EXPECT(Play.bStarted);
    if (!Play.bStarted)
    {
        return;
    }
    Play.Wait(0.1f);
    // Las instrucciones cuentan las teclas de ayuda y la primera meta se sabe desde el principio.
    FARO_EXPECT(!Play.Messages.empty() && Play.Messages.front().Contains("F7") && Play.Messages.front().Contains("F8"));
    FARO_EXPECT(Play.Game.GetGoalCount() == 4 && Play.Game.BuildStatusText(true).Contains("aceite"));
    // Al cobertizo, a la casa por su puerta, al mirador por la escalera y al faro por la rampa.
    FARO_EXPECT(Play.Follow({{-600, -700}, {0, -700}}) && Play.Game.GetReachedCount() == 1);
    FARO_EXPECT(Play.Follow({{-500, -700}, {-500, 600}, {350, 600}}) && Play.Game.GetReachedCount() == 2);
    FARO_EXPECT(Play.Follow({{-150, 600}, {-150, 100}, {350, -100}, {350, -900}, {900, -900}}) && Play.Game.GetReachedCount() == 3);
    FARO_EXPECT_NEAR(Play.Feet().Z, 100.0f, 1.0f); // arriba, en el mirador
    FARO_EXPECT(Play.Follow({{350, -900}, {350, 100}, {1000, 100}}) && Play.Game.IsComplete());
    FARO_EXPECT_NEAR(Play.Feet().Z, 100.0f, 1.0f);
    FARO_EXPECT(Play.Game.GetLastMessage().Contains("barco")); // el final del ejemplo, no el de serie
}

FARO_TEST(SampleGame, TutorialGameIsPlayableToTheEnd)
{
    FJsonValue Template;
    FString Error;
    Editor::FEditorWorld World;
    FARO_EXPECT(BuildTemplateLevel(EProjectTemplate::ThirdPerson, Template) && World.LoadLevel(Template, Error));
    const auto Copy = [&World](const char* Source, const char* Name, const FVector3& Location) -> AActor*
    {
        for (AActor* const Actor : World.GetAllActors())
        {
            if (Actor->ActorLabel == Source)
            {
                const TArray<AActor*> Copies = World.DuplicateActors({Actor}, {10.0f, 10.0f, 0.0f});
                Copies.front()->ActorLabel = Name;
                Copies.front()->SetActorLocation(Location);
                return Copies.front();
            }
        }
        return nullptr;
    };
    auto* const Goal = Cast<AGoalPoint>(Copy("baliza de detrás de la pared", "baliza del jardín", {0.0f, 900.0f, 0.0f}));
    FARO_EXPECT(Goal != nullptr && Copy("pared", "seto", {-450.0f, 500.0f, 125.0f}) != nullptr);
    if (Goal == nullptr)
    {
        return;
    }
    Goal->Order = 4;
    Goal->GetBeacon()->ToneFrequency = 440.0f;

    const FTempFolder Folder(L"FaroTutorialPrueba");
    FVirtualFileSystem& Files = FVirtualFileSystem::Get();
    Files.Mount("/TutorialPrueba", Folder.Path);
    FARO_EXPECT(Files.WriteTextFile("/TutorialPrueba/Nivel.json", World.SaveLevel().ToString(true).View()));
    FPlay Play(std::string_view("/TutorialPrueba/Nivel.json"));
    Files.Unmount("/TutorialPrueba");
    FARO_EXPECT(Play.bStarted && Play.Game.GetGoalCount() == 4);
    if (!Play.bStarted)
    {
        return;
    }
    FARO_EXPECT(Play.Follow({{900, -300}}) && Play.Game.GetReachedCount() == 1);
    FARO_EXPECT(Play.Follow({{1150, -200}, {1150, 500}, {600, 500}}) && Play.Game.GetReachedCount() == 2);
    FARO_EXPECT(Play.Follow({{200, 500}, {-300, 100}, {-900, 100}, {-900, -300}}) && Play.Game.GetReachedCount() == 3);
    // En línea recta se choca con el seto, y se dice su nombre.
    (void)Play.Follow({{-900, 400}, {-300, 600}});
    FARO_EXPECT(Play.Said("seto") && Play.Game.GetReachedCount() == 3);
    FARO_EXPECT(Play.Follow({{-700, 900}, {0, 900}}) && Play.Game.IsComplete());
}
