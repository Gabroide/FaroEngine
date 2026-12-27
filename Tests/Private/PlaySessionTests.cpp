// PlaySessionTests.cpp — etapa 14B: jugar y simular dentro del editor. Lo que más importa es lo que no pasa: el nivel que se
// está editando no cambia, pase lo que pase en la partida.
#include "Components/ShapeComponents.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "Input/InputConfig.h"
#include "Object/GarbageCollector.h"
#include "Play/PlaySession.h"
#include "Project/ProjectTemplates.h"
#include "TestFramework.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using Editor::EPlayMode;

namespace
{
    constexpr float Frame = 1.0f / 60.0f;

    // El editor con el nivel de una plantilla y las teclas de serie.
    struct FBench
    {
        FInputConfig Config;
        std::vector<std::unique_ptr<FInputMappingContext>> Contexts;
        FInputMapper Mapper;
        FInputState State;
        Editor::FEditorWorld World;
        Editor::FPlaySession Session; // antes de Mapper en el cierre
        TArray<FString> Messages;
        FString Error;
        double Now = 0.0;
        bool bReady = false;

        FBench()
        {
            FJsonValue Level;
            bReady = LoadInputConfig(GetInputConfigFile(), Config, Error) && BuildTemplateLevel(EProjectTemplate::ThirdPerson, Level) && World.LoadLevel(Level, Error);
            Config.Apply(Mapper, Contexts);
        }
        bool Start(EPlayMode Mode)
        {
            const FJsonValue Copy = UWorld::SaveLevelToJson(*World.GetWorld()->GetPersistentLevel());
            return Session.Start(Mode, Copy, Mapper, [this](const FString& Text, EGameCue, const char*) { Messages.push_back(Text); }, Error);
        }
        void Run(float Seconds)
        {
            for (float Time = 0.0f; Time < Seconds; Time += Frame)
            {
                Mapper.Update(State, Now);
                Session.Tick(Frame);
                State.EndFrame();
                Now += Frame;
            }
        }
        [[nodiscard]] FVector3 Feet() const { return Session.GetPlayer()->GetPawn()->GetActorLocation(); }
        [[nodiscard]] FString Text() const { return World.SaveLevel().ToString(true); }
    };
}

FARO_TEST(PlaySession, PlayingLeavesTheLevelUntouched)
{
    FBench Bench;
    FARO_EXPECT(Bench.bReady);
    AActor* const Chosen = Bench.World.GetAllActors()[0];
    Bench.World.GetSelection().Set({Chosen});
    const FString Before = Bench.Text();
    FARO_EXPECT(Bench.Start(EPlayMode::Play) && Bench.Session.IsActive() && Bench.Session.HasControl());
    FARO_EXPECT(Bench.Session.GetWorld() != Bench.World.GetWorld());
    Bench.Run(0.2f);
    const FVector3 Origin = Bench.Feet();
    Bench.State.SetButton(EKeys::Letter('W'), true, Bench.Now);
    Bench.Run(1.0f);
    FARO_EXPECT(FVector3::Distance(Bench.Feet(), Origin) > 100.0f);
    Bench.Session.Stop();
    FARO_EXPECT(!Bench.Session.IsActive() && Bench.Session.GetPlayer() == nullptr);
    // Los mismos actores, no unos iguales: la selección y el historial guardan punteros a ellos.
    FARO_EXPECT(Bench.Text() == Before && Bench.World.GetAllActors()[0] == Chosen && Bench.World.GetSelection().GetPrimary() == Chosen);
}

FARO_TEST(PlaySession, ReleasedControlStopsThePlayerButNotTheGame)
{
    FBench Bench;
    FARO_EXPECT(Bench.Start(EPlayMode::Play));
    Bench.Run(0.2f);
    Bench.Session.SetControl(false);
    const FVector3 Origin = Bench.Feet();
    const uint64 Time = Bench.Session.GetWorld()->GetFrameNumber();
    Bench.State.SetButton(EKeys::Letter('W'), true, Bench.Now);
    Bench.Run(0.5f);
    FARO_EXPECT(FVector3::Distance(Bench.Feet(), Origin) < 1.0f && Bench.Session.GetWorld()->GetFrameNumber() > Time);
    FARO_EXPECT(Bench.Session.DescribeState().Contains("editor"));
    Bench.Session.SetControl(true);
    Bench.Run(0.5f);
    FARO_EXPECT(FVector3::Distance(Bench.Feet(), Origin) > 50.0f);
}

FARO_TEST(PlaySession, PauseFreezesTheWorld)
{
    FBench Bench;
    FARO_EXPECT(Bench.Start(EPlayMode::Play));
    Bench.Run(0.2f);
    Bench.Session.SetPaused(true);
    const uint64 Time = Bench.Session.GetWorld()->GetFrameNumber();
    Bench.Run(0.5f);
    FARO_EXPECT(Bench.Session.GetWorld()->GetFrameNumber() == Time && Bench.Session.DescribeStatus().Contains("pausa"));
    // El control se puede devolver y recuperar en pausa sin que la partida se reanude sola.
    Bench.Session.SetControl(false);
    Bench.Session.SetControl(true);
    FARO_EXPECT(Bench.Session.IsPaused() && !Bench.Session.GetPlayer()->IsInputEnabled());
    Bench.Session.SetPaused(false);
    Bench.Run(0.1f);
    FARO_EXPECT(Bench.Session.GetWorld()->GetFrameNumber() > Time && Bench.Session.GetPlayer()->IsInputEnabled());
}

FARO_TEST(PlaySession, SimulationHasNoPlayerAndTellsWhatMoved)
{
    FBench Bench;
    // Una caja con física, en el aire.
    AActor* const Box = Bench.World.GetWorld()->SpawnActorDeferred(AActor::StaticClass(), {0, 0, 600}, FRotator::Zero, {.Name = "Caja"});
    auto* const Shape = Box->CreateDefaultSubobject<UBoxComponent>("Colision");
    Box->SetRootComponent(Shape);
    Shape->SetBodyType(Physics::EBodyType::Dynamic);
    Bench.World.GetWorld()->FinishSpawning(Box);
    AActor* const Balloon = Bench.World.GetWorld()->SpawnActorDeferred(AActor::StaticClass(), {0, 0, 90000}, FRotator::Zero, {.Name = "Globo"});
    Balloon->SetRootComponent(Balloon->CreateDefaultSubobject<UStaticMeshComponent>("Malla"));
    Bench.World.GetWorld()->FinishSpawning(Balloon);
    const FString Before = Bench.Text();
    FARO_EXPECT(Bench.Start(EPlayMode::Simulate) && Bench.Session.GetPlayer() == nullptr);
    Bench.Session.SetControl(true);
    FARO_EXPECT(!Bench.Session.HasControl()); // no hay a quién controlar
    FARO_EXPECT(Bench.Session.DescribeStatus().Contains("Ningún actor"));
    Bench.Run(1.5f);
    const AActor* const Fallen = Bench.Session.GetWorld()->FindActor("Caja");
    FARO_EXPECT(Fallen != nullptr && Fallen->GetActorLocation().Z < 300.0f);
    FARO_EXPECT(Bench.Session.DescribeStatus().Contains("Caja") && Bench.Session.DescribeSurroundings().Contains("altura"));
    // Desplazar la cámara dice qué queda en el centro.
    // Lejos de todo lo demás y a dos metros de un actor que se ve. La caja, sin malla, no cuenta.
    FARO_EXPECT(Bench.Session.DescribeNearest({0, 0, 90200}).Contains("Globo, a 2 metros"));
    Bench.Session.Stop();
    FARO_EXPECT(Bench.Text() == Before && Box->GetActorLocation().Z == 600.0f);
}

FARO_TEST(PlaySession, ABadLevelIsRefusedWithAReason)
{
    FBench Bench;
    for (const EPlayMode Mode : {EPlayMode::Play, EPlayMode::Simulate})
    {
        Bench.Error = FString();
        FARO_EXPECT(!Bench.Session.Start(Mode, FJsonValue::MakeArray(), Bench.Mapper, {}, Bench.Error));
        FARO_EXPECT(!Bench.Error.IsEmpty() && !Bench.Session.IsActive());
    }
    // Un fallo no impide empezar después.
    FARO_EXPECT(Bench.Start(EPlayMode::Play));
    // Y empezar otra vez termina la anterior.
    FARO_EXPECT(Bench.Start(EPlayMode::Simulate) && Bench.Session.GetMode() == EPlayMode::Simulate);
}
