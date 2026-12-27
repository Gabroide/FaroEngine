// SaveGameTests.cpp — partidas guardadas (etapa 15A).
#include "SaveGame/SaveGame.h"

#include <limits>

#include "Components/AudioComponent.h"
#include "GameFramework/World.h"
#include "Project/ProjectSaveGame.h"
#include "ProjectPlay.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Tests;

namespace
{
    struct FSaves
    {
        FTempFolder Folder{L"FaroPartidasPrueba"};
        FSaves() { FVirtualFileSystem::Get().Mount(SaveGameFolder, Folder.Path); }
        ~FSaves() { FVirtualFileSystem::Get().Unmount(SaveGameFolder); }
    };
}

FARO_TEST(SaveGame, RoundTripAndNoLeftovers)
{
    const FSaves Saves;
    auto* const Save = NewObject<UProjectSaveGame>();
    Save->GoalLabels = {"Faro", "Muelle: \"norte\" ñ"};
    Save->ReachedGoals = 1;
    Save->Location = FVector3(1.5f, -20.25f, 100.0f);
    Save->Yaw = -135.0f;
    FString Error;
    FARO_EXPECT(!DoesSaveGameExist("a"));
    FARO_EXPECT(SaveGameToSlot(*Save, "a", Error) && SaveGameToSlot(*Save, "a", Error)); // la segunda pisa a la primera
    FARO_EXPECT(DoesSaveGameExist("a") && !std::filesystem::exists(Saves.Folder.Path / L"a.tmp"));
    const auto* const Loaded = LoadGameFromSlot<UProjectSaveGame>("a", Error);
    FARO_EXPECT(Loaded != nullptr);
    if (Loaded != nullptr)
    {
        FARO_EXPECT(Loaded->GoalLabels == Save->GoalLabels && Loaded->ReachedGoals == 1);
        FARO_EXPECT_NEAR(Loaded->Location.Y, -20.25f, 0.001f);
        FARO_EXPECT_NEAR(Loaded->Yaw, -135.0f, 0.001f);
    }
    FARO_EXPECT(DeleteSaveGame("a") && !DoesSaveGameExist("a"));
}

FARO_TEST(SaveGame, BadSlotsAndFilesExplainThemselves)
{
    const FSaves Saves;
    const FVirtualFileSystem& Files = FVirtualFileSystem::Get();
    FString Error;
    for (const char* const Slot : {"", "..", "a/b", "a\\b", "C:", "con espacio"})
    {
        FARO_EXPECT(!IsValidSaveSlot(Slot) && !SaveGameToSlot(*NewObject<UProjectSaveGame>(), Slot, Error));
    }
    FARO_EXPECT(LoadGameFromSlot<UProjectSaveGame>("nada", Error) == nullptr && Error.Contains("No hay ninguna"));

    FARO_EXPECT(SaveGameToSlot(*NewObject<UProjectSaveGame>(), "buena", Error));
    FString Good;
    FARO_EXPECT(Files.ReadTextFile("/Partidas/buena.json", Good));
    const auto TryLoad = [&](const FString& Text)
    {
        Error.Empty();
        FARO_EXPECT(Files.WriteTextFile("/Partidas/mala.json", Text.View()));
        return LoadGameFromSlot<UProjectSaveGame>("mala", Error) != nullptr;
    };
    FARO_EXPECT(TryLoad(Good));
    FARO_EXPECT(!TryLoad(FString(Good.View().substr(0, Good.View().size() / 2))) && Error.Contains("dañada"));
    FARO_EXPECT(!TryLoad("") && Error.Contains("dañada"));
    FARO_EXPECT(!TryLoad("[1, 2]") && Error.Contains("dañada"));
    FARO_EXPECT(!TryLoad(Good.Replace("\"Version\": 1", "\"Version\": 99")) && Error.Contains("más nueva"));
    // Una clase que existe, pero que no es una partida: no se crea.
    FARO_EXPECT(!TryLoad(Good.Replace("UProjectSaveGame", "AGoalPoint")) && Error.Contains("otro juego"));
}

FARO_TEST(SaveGame, AGameContinuesWhereItWasSaved)
{
    const FSaves Saves;
    FVector3 Place;
    {
        FPlay Play(EProjectTemplate::ThirdPerson);
        FARO_EXPECT(Play.bStarted && !Play.Game.LoadFromSlot() && Play.Said("No hay ninguna partida"));
        FARO_EXPECT(Play.Follow({{900, -300}}) && Play.Game.GetReachedCount() == 1);
        FARO_EXPECT(Play.Game.SaveToSlot() && Play.Said("Partida guardada, con 1 de 3"));
        Place = Play.Feet();
        // En el aire no se guarda, y la partida anterior sigue ahí.
        Play.Hold(EKeys::SpaceBar, true);
        Play.Wait(0.2f);
        FARO_EXPECT(!Play.Game.SaveToSlot() && Play.Said("pies en el suelo"));
    }
    FPlay Play(EProjectTemplate::ThirdPerson); // como si se hubiera cerrado el juego
    Play.Wait(0.2f);
    FARO_EXPECT(Play.Game.GetReachedCount() == 0 && Play.Game.LoadFromSlot());
    FARO_EXPECT(Play.Game.GetReachedCount() == 1 && Play.Said("Partida cargada. Balizas: 1 de 3. Siguiente:"));
    FARO_EXPECT(Play.Game.GetPlayedSeconds() > 1.0);
    int32 Sounding = 0;
    for (AActor* const Actor : Play.Game.GetWorld()->GetAllActors())
    {
        const auto* const Goal = Cast<AGoalPoint>(Actor);
        Sounding += Goal != nullptr && Goal->GetBeacon()->IsPlaying() ? 1 : 0;
    }
    FARO_EXPECT(Sounding == 1);
    Play.Wait(0.2f);
    FARO_EXPECT_NEAR(Play.Feet().X, Place.X, 1.0f);
    FARO_EXPECT_NEAR(Play.Feet().Y, Place.Y, 1.0f);
    // Y se puede acabar.
    FARO_EXPECT(Play.Follow({{1150, -200}, {1150, 500}, {600, 500}, {200, 500}, {-500, 200}, {-900, 100}, {-900, -300}}) && Play.Game.IsComplete());
}

FARO_TEST(SaveGame, ASaveThatDoesNotFitLeavesTheGameAlone)
{
    const FSaves Saves;
    FPlay Play(EProjectTemplate::ThirdPerson);
    Play.Wait(0.2f);
    FARO_EXPECT(Play.Game.SaveToSlot());
    FString Error;
    const FVector3 Before = Play.Feet();
    const auto TryWith = [&](const auto& Change)
    {
        auto* const Save = LoadGameFromSlot<UProjectSaveGame>(FProjectGame::QuickSlot, Error);
        Change(*Save);
        return SaveGameToSlot(*Save, "cambiada", Error) && Play.Game.LoadFromSlot("cambiada");
    };
    FARO_EXPECT(TryWith([](UProjectSaveGame&) {}));
    FARO_EXPECT(!TryWith([](UProjectSaveGame& Save) { Save.GoalLabels.pop_back(); }) && Play.Said("El nivel ha cambiado"));
    FARO_EXPECT(!TryWith([](UProjectSaveGame& Save) { Save.ReachedGoals = 99; }));
    FARO_EXPECT(!TryWith([](UProjectSaveGame& Save) { Save.ReachedGoals = -1; }));
    FARO_EXPECT(!TryWith([](UProjectSaveGame& Save) { Save.Location.X = 1.0e20f; }));
    FARO_EXPECT(Play.Game.GetReachedCount() == 0);
    FARO_EXPECT_NEAR(Play.Feet().X, Before.X, 0.01f);

    // La partida de una plantilla no vale para otra.
    FPlay Other(EProjectTemplate::AudioGame);
    FARO_EXPECT(!Other.Game.LoadFromSlot() && Other.Said("No se ha cargado"));
}
