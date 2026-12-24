// AudioComponentTests.cpp — etapa 10: componentes de sonido y balizas en un mundo, sin dispositivo.
#include "Assets/SoundLibrary.h"
#include "Components/AudioComponent.h"
#include "Components/ShapeComponents.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Audio;

namespace
{
    constexpr const char* TestSound = "generado:prueba";

    struct FAudioWorld
    {
        UWorld* World = UWorld::CreateWorld("MundoAudio");

        FAudioWorld()
        {
            FAudioEngine::Get().SetListener({});
            FSoundLibrary::Get().AddGenerated(TestSound, MakeTone({.DurationSeconds = 0.5f}));
            World->BeginPlay();
        }
        ~FAudioWorld()
        {
            World->DestroyWorld();
            FGarbageCollector::Collect();
            FAudioEngine::Get().Shutdown();
        }
        template <typename T>
        T* Add(const FVector3& Location, void (*Setup)(T&))
        {
            AActor* Actor = World->SpawnActorDeferred<AActor>(Location);
            T* Component = Actor->CreateDefaultSubobject<T>("Sonido");
            Actor->SetActorLocation(Location);
            Setup(*Component);
            World->FinishSpawning(Actor);
            return Component;
        }
        void AddWall()
        {
            AActor* Actor = World->SpawnActorDeferred<AActor>(FVector3(300, 0, 0));
            UBoxComponent* Box = Actor->CreateDefaultSubobject<UBoxComponent>("Muro");
            Actor->SetActorLocation(FVector3(300, 0, 0));
            Box->BoxExtent = {10, 200, 200};
            Box->SetCollisionProfile(Physics::ECollisionProfile::BlockAll);
            World->FinishSpawning(Actor);
        }
        void Run(float Seconds)
        {
            constexpr float Step = 1.0f / 60.0f;
            for (float Time = 0.0f; Time < Seconds; Time += Step)
            {
                World->Tick(Step);
                FAudioEngine::Get().Update(Step);
            }
        }
    };
}

FARO_TEST(Audio, AudioComponentLifetime)
{
    FAudioWorld F;
    UAudioComponent* Once = F.Add<UAudioComponent>({500, 0, 0}, [](UAudioComponent& C) { C.SoundPath = TestSound; });
    UAudioComponent* Loop = F.Add<UAudioComponent>({0, 0, 0}, [](UAudioComponent& C) { C.SoundPath = TestSound; C.bLoop = true; });
    UAudioComponent* Manual = F.Add<UAudioComponent>({0, 0, 0}, [](UAudioComponent& C) { C.SoundPath = TestSound; C.bAutoPlay = false; });
    int32 Finished = 0;
    Once->OnAudioFinished.Add([&Finished] { ++Finished; });
    FARO_EXPECT(Once->IsPlaying() && Loop->IsPlaying() && !Manual->IsPlaying());
    F.Run(0.7f);
    FARO_EXPECT(!Once->IsPlaying() && Finished == 1 && Loop->IsPlaying());
    FARO_EXPECT(Manual->Play() && Manual->IsPlaying());
    Manual->SoundPath = "/Game/NoExiste.fasset";
    FARO_EXPECT(!Manual->Play() && !Manual->IsPlaying());
    // Al destruir el actor, su sonido se calla.
    F.World->DestroyActor(Loop->GetOwner());
    F.Run(0.1f);
    FARO_EXPECT(!FAudioEngine::Get().HasSounds());
}

FARO_TEST(Audio, AudioComponentOcclusion)
{
    FAudioWorld F;
    F.AddWall();
    const auto Setup = [](UAudioComponent& C) { C.SoundPath = TestSound; C.bLoop = true; };
    UAudioComponent* Behind = F.Add<UAudioComponent>({600, 0, 0}, Setup);
    UAudioComponent* Clear = F.Add<UAudioComponent>({200, 0, 0}, Setup);
    F.Run(0.1f);
    FARO_EXPECT(Behind->GetOcclusion() > 0.95f && Clear->GetOcclusion() == 0.0f);
    // Al asomarse deja de estar tapado, poco a poco.
    FAudioEngine::Get().SetListener({{600, 500, 0}});
    F.Run(0.15f);
    FARO_EXPECT(Behind->GetOcclusion() > 0.05f && Behind->GetOcclusion() < 0.95f);
    F.Run(1.0f);
    FARO_EXPECT(Behind->GetOcclusion() < 0.05f);
}

FARO_TEST(Audio, AudioBeacon)
{
    FAudioWorld F;
    UAudioBeaconComponent* Beacon = F.Add<UAudioBeaconComponent>({0, 500, 0}, [](UAudioBeaconComponent& C) { C.BeaconName = "Salida"; });
    FARO_EXPECT(Beacon->Group == EAudioGroup::Accessibility && Beacon->IsPlaying());
    FARO_EXPECT(Beacon->DescribeLocation() == "Salida, a la derecha, a 5 metros");
    FARO_EXPECT(Beacon->ComputeInterval(100.0f) < Beacon->ComputeInterval(1500.0f));
    FARO_EXPECT_NEAR(Beacon->ComputeInterval(10000.0f), Beacon->Interval, 1.e-4f);
    Beacon->bFasterWhenNear = false;
    // Suena, calla y vuelve a sonar.
    int32 Starts = 0;
    bool bWas = false;
    for (int32 Frame = 0; Frame < 60 * 5; ++Frame)
    {
        F.World->Tick(1.0f / 60.0f);
        const bool bNow = FAudioEngine::Get().HasSounds();
        Starts += bNow && !bWas ? 1 : 0;
        bWas = bNow;
        FAudioEngine::Get().Update(1.0f / 60.0f);
    }
    FARO_EXPECT(Starts == 3); // a los 0, 2 y 4 segundos
    Beacon->Stop();
    F.Run(3.0f);
    FARO_EXPECT(!Beacon->IsPlaying() && !FAudioEngine::Get().HasSounds());
}
