// StabilityTests.cpp — jugar mucho rato sin que nada se acumule (etapa 15A).
//
// Cada plantilla se juega varias veces con teclas al azar (siempre las mismas: si falla, vuelve a fallar igual), guardando y
// cargando a mitad. Después de cada partida tiene que haber los mismos objetos y las mismas reservas que antes de la
// primera. El programa entero, con ventana, GPU y sonido, lo prueba Runtime.exe --sesion.
#include <array>
#include <cmath>

#include "AudioEngine.h"
#include "GameFramework/World.h"
#include "Memory.h"
#include "Object/GarbageCollector.h"
#include "ProjectPlay.h"
#include "SaveGame/SaveGame.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Tests;

namespace
{
    // Un generador propio: la secuencia de std::rand depende de la biblioteca.
    struct FRandom
    {
        uint32 State;
        uint32 Next(uint32 Count)
        {
            State = State * 1664525u + 1013904223u;
            return (State >> 16) % Count;
        }
    };

    // Devuelve si la partida ha ido bien de principio a fin.
    bool PlayAtRandom(EProjectTemplate Template, uint32 Seed)
    {
        const std::array<FKey, 8> Keys = {EKeys::Letter('W'), EKeys::Letter('A'), EKeys::Letter('S'), EKeys::Letter('D'), EKeys::SpaceBar, EKeys::Letter('C'), EKeys::Left, EKeys::Right};
        FRandom Random{Seed};
        FPlay Play(Template);
        if (!Play.bStarted)
        {
            return false;
        }
        bool bHealthy = true;
        for (int32 Turn = 0; Turn < 24; ++Turn)
        {
            const FKey Key = Keys[Random.Next(static_cast<uint32>(Keys.size()))];
            Play.Hold(Key, true);
            Play.Wait(0.25f);
            Play.Hold(Key, Random.Next(3) == 0); // a veces se queda pulsada
            if (Turn % 6 == 5)
            {
                // Puede que no se pueda (en el aire, agachado): lo que importa es que lo diga y siga.
                Play.Game.SaveToSlot();
                Play.Wait(0.1f);
                Play.Game.LoadFromSlot();
            }
            const FVector3 Feet = Play.Feet();
            bHealthy = bHealthy && std::isfinite(Feet.X) && std::isfinite(Feet.Y) && std::isfinite(Feet.Z) && std::abs(Feet.Z) < 5000.0f && !Play.Game.BuildStatusText(true).IsEmpty() &&
                       !Play.Game.DescribeSurroundings().IsEmpty();
        }
        return bHealthy;
    }

    void CheckTemplate(EProjectTemplate Template)
    {
        const FTempFolder Folder(L"FaroEstabilidadPrueba");
        FVirtualFileSystem::Get().Mount(SaveGameFolder, Folder.Path);
        const auto Clean = []
        {
            Audio::FAudioEngine::Get().StopAll();
            FGarbageCollector::Collect();
        };
        // La primera llena lo que se crea una sola vez.
        FARO_EXPECT(PlayAtRandom(Template, 1));
        Clean();
        const int32 Objects = FUObjectArray::Get().GetNumLiveObjects();
        const size_t Allocations = FMemory::GetLiveAllocationCount();
        for (uint32 Round = 2; Round <= 5; ++Round)
        {
            FARO_EXPECT(PlayAtRandom(Template, Round));
            Clean();
            FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Objects);
            FARO_EXPECT(FMemory::GetLiveAllocationCount() == Allocations);
        }
        FVirtualFileSystem::Get().Unmount(SaveGameFolder);
    }
}

// Una por plantilla: si falla, el nombre dice cuál.
FARO_TEST(Stability, Empty) { CheckTemplate(EProjectTemplate::Empty); }
FARO_TEST(Stability, ThirdPerson) { CheckTemplate(EProjectTemplate::ThirdPerson); }
FARO_TEST(Stability, FirstPerson) { CheckTemplate(EProjectTemplate::FirstPerson); }
FARO_TEST(Stability, Platformer) { CheckTemplate(EProjectTemplate::Platformer2D); }
FARO_TEST(Stability, AudioGame) { CheckTemplate(EProjectTemplate::AudioGame); }

// Dentro de una sola partida larga tampoco se acumula nada: ni avisos pendientes, ni sonidos, ni objetos.
FARO_TEST(Stability, ALongGameDoesNotGrow)
{
    FPlay Play(EProjectTemplate::AudioGame);
    FARO_EXPECT(Play.bStarted);
    Play.Wait(5.0f);
    const int32 Objects = FUObjectArray::Get().GetNumLiveObjects();
    const size_t Allocations = FMemory::GetLiveAllocationCount();
    FRandom Random{7};
    const std::array<FKey, 4> Keys = {EKeys::Letter('W'), EKeys::Letter('A'), EKeys::Letter('S'), EKeys::Letter('D')};
    for (int32 Turn = 0; Turn < 120; ++Turn)
    {
        const FKey Key = Keys[Random.Next(4)];
        Play.Hold(Key, true);
        Play.Wait(1.0f);
        Play.Hold(Key, false);
        Audio::FAudioEngine::Get().Update(1.0f);
    }
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() <= Objects);
    FARO_EXPECT(FMemory::GetLiveAllocationCount() <= Allocations + 8);
    FARO_EXPECT(Audio::FAudioEngine::Get().GetSoundCount() < 32);
}

// Lo que se destruye a mitad de partida se libera sin esperar a cerrarla.
FARO_TEST(Stability, DestroyedActorsAreFreedDuringTheGame)
{
    FPlay Play(EProjectTemplate::Empty);
    FARO_EXPECT(Play.bStarted);
    Play.Wait(FGarbageCollector::PeriodSeconds + 1.0f);
    const int32 Objects = FUObjectArray::Get().GetNumLiveObjects();
    for (int32 Count = 0; Count < 50; ++Count)
    {
        Play.Game.GetWorld()->SpawnActor<AGoalPoint>()->Destroy();
    }
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() > Objects);
    Play.Wait(FGarbageCollector::PeriodSeconds + 1.0f);
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Objects);
}
