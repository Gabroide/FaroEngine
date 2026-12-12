// TimerTests.cpp — FTimerManager: una vez y en bucle, retardo inicial, recuperación con fotogramas
// largos, orden determinista, pausa, borrado desde un disparo, próximo tick y temporizadores
// ligados a objetos (dentro de un UWorld).
#include <string>
#include <vector>

#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "TimerManager.h"

using namespace Faro;

namespace TimerTestTypes
{
    class ATimerTestActor : public AActor
    {
        FARO_CLASS(ATimerTestActor, AActor)
    public:
        int32 Fired = 0;
        void OnTimer() { ++Fired; }
    };
    FARO_IMPLEMENT_CLASS(ATimerTestActor);
}

using namespace TimerTestTypes;

FARO_TEST(Timers, OnceAndLooping)
{
    FTimerManager Timers;
    int32 Once = 0;
    int32 Loop = 0;
    FTimerHandle OnceHandle;
    FTimerHandle LoopHandle;
    Timers.SetTimer(OnceHandle, FTimerDelegate::CreateLambda([&] { ++Once; }), 0.5f);
    Timers.SetTimer(LoopHandle, FTimerDelegate::CreateLambda([&] { ++Loop; }), 0.25f, true);
    FARO_EXPECT(OnceHandle.IsValid() && LoopHandle.IsValid() && !(OnceHandle == LoopHandle));
    FARO_EXPECT(Timers.IsTimerActive(OnceHandle));
    FARO_EXPECT_NEAR(Timers.GetTimerRemaining(OnceHandle), 0.5f);

    Timers.Tick(0.25f);
    FARO_EXPECT(Once == 0 && Loop == 1);
    FARO_EXPECT_NEAR(Timers.GetTimerElapsed(OnceHandle), 0.25f);
    Timers.Tick(0.25f);
    FARO_EXPECT(Once == 1 && Loop == 2);
    // Un temporizador de una sola vez deja de existir al dispararse.
    FARO_EXPECT(!Timers.TimerExists(OnceHandle));
    FARO_EXPECT_NEAR(Timers.GetTimerRemaining(OnceHandle), -1.0f);

    // Recuperación: 0,8 s con intervalo 0,25 → 3 disparos más y quedan 0,2 s... para el cuarto.
    Timers.Tick(0.8f);
    FARO_EXPECT(Loop == 5);
    FARO_EXPECT_NEAR(Timers.GetTimerRemaining(LoopHandle), 0.2f, 0.001f);

    Timers.ClearTimer(LoopHandle);
    FARO_EXPECT(!LoopHandle.IsValid() && Timers.GetNumTimers() == 0);
    Timers.Tick(10.0f);
    FARO_EXPECT(Loop == 5);

    // Intervalo <= 0: solo borra.
    FTimerHandle Invalid;
    Timers.SetTimer(Invalid, FTimerDelegate::CreateLambda([&] { ++Once; }), 0.0f);
    FARO_EXPECT(!Invalid.IsValid());
}

FARO_TEST(Timers, FirstDelayPauseAndReplace)
{
    FTimerManager Timers;
    int32 Count = 0;
    FTimerHandle Handle;
    // Primer disparo a los 0,1 s y después cada 1 s.
    Timers.SetTimer(Handle, FTimerDelegate::CreateLambda([&] { ++Count; }), 1.0f, true, 0.1f);
    Timers.Tick(0.1f);
    FARO_EXPECT(Count == 1);
    FARO_EXPECT_NEAR(Timers.GetTimerRemaining(Handle), 1.0f, 0.001f);

    // En pausa no corre el tiempo del temporizador.
    Timers.Tick(0.4f);
    Timers.PauseTimer(Handle);
    FARO_EXPECT(Timers.IsTimerPaused(Handle) && !Timers.IsTimerActive(Handle) && Timers.TimerExists(Handle));
    Timers.Tick(5.0f);
    FARO_EXPECT(Count == 1);
    FARO_EXPECT_NEAR(Timers.GetTimerRemaining(Handle), 0.6f, 0.001f);
    Timers.UnPauseTimer(Handle);
    Timers.Tick(0.6f);
    FARO_EXPECT(Count == 2);

    // Volver a programar con el mismo identificador sustituye al anterior.
    int32 Other = 0;
    const FTimerHandle Old = Handle;
    Timers.SetTimer(Handle, FTimerDelegate::CreateLambda([&] { ++Other; }), 0.5f);
    FARO_EXPECT(!Timers.TimerExists(Old) && Timers.GetNumTimers() == 1);
    Timers.Tick(1.0f);
    FARO_EXPECT(Count == 2 && Other == 1);
}

FARO_TEST(Timers, DeterministicOrderAndChangesWhileFiring)
{
    FTimerManager Timers;
    std::vector<std::string> Order;
    FTimerHandle A;
    FTimerHandle B;
    FTimerHandle C;
    FTimerHandle Spawned;
    // B vence antes que A aunque se cree después; C vence a la vez que A pero es posterior.
    Timers.SetTimer(A, FTimerDelegate::CreateLambda([&] { Order.push_back("A"); }), 0.3f);
    Timers.SetTimer(B,
                    FTimerDelegate::CreateLambda(
                        [&]
                        {
                            Order.push_back("B");
                            // Desde un disparo: borrar a C y crear otro con intervalo minúsculo.
                            Timers.ClearTimer(C);
                            Timers.SetTimer(Spawned, FTimerDelegate::CreateLambda([&] { Order.push_back("S"); }), 0.0001f);
                        }),
                    0.1f);
    Timers.SetTimer(C, FTimerDelegate::CreateLambda([&] { Order.push_back("C"); }), 0.3f);

    Timers.Tick(1.0f);
    // El creado durante el disparo espera al siguiente fotograma.
    FARO_EXPECT(Order.size() == 2 && Order[0] == "B" && Order[1] == "A");
    Timers.Tick(0.016f);
    FARO_EXPECT(Order.size() == 3 && Order[2] == "S");

    // Mismo vencimiento: orden de creación.
    Order.clear();
    FTimerHandle X;
    FTimerHandle Y;
    Timers.SetTimer(X, FTimerDelegate::CreateLambda([&] { Order.push_back("X"); }), 0.5f);
    Timers.SetTimer(Y, FTimerDelegate::CreateLambda([&] { Order.push_back("Y"); }), 0.5f);
    Timers.Tick(0.5f);
    FARO_EXPECT(Order.size() == 2 && Order[0] == "X" && Order[1] == "Y");

    // Próximo tick: se dispara aunque el fotograma dure cero.
    int32 NextTick = 0;
    const FTimerHandle Next = Timers.SetTimerForNextTick(FTimerDelegate::CreateLambda([&] { ++NextTick; }));
    FARO_EXPECT(Timers.TimerExists(Next));
    Timers.Tick(0.0f);
    FARO_EXPECT(NextTick == 1 && !Timers.TimerExists(Next));
}

FARO_TEST(Timers, WorldTimersFollowOwnerLifetime)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoTemporizadores");
    auto* Actor = World->SpawnActor<ATimerTestActor>();
    FTimerManager& Timers = World->GetTimerManager();
    FTimerHandle Handle;
    Timers.SetTimer(Handle, Actor, &ATimerTestActor::OnTimer, 0.1f, true);

    // El mundo no juega: sus temporizadores no avanzan.
    World->Tick(1.0f);
    FARO_EXPECT(Actor->Fired == 0);
    World->BeginPlay();
    World->Tick(0.25f);
    FARO_EXPECT(Actor->Fired == 2);

    FTimerHandle Second;
    Timers.SetTimer(Second, Actor, &ATimerTestActor::OnTimer, 5.0f);
    FARO_EXPECT(Timers.ClearAllTimersForObject(Actor) == 2);
    FARO_EXPECT(!Timers.TimerExists(Handle));

    // Destruido el dueño, su temporizador desaparece sin dispararse (nunca se llama a un muerto).
    Timers.SetTimer(Handle, Actor, &ATimerTestActor::OnTimer, 0.1f, true);
    Actor->Destroy();
    FGarbageCollector::Collect();
    FARO_EXPECT(!Timers.TimerExists(Handle));
    World->Tick(1.0f);
    FARO_EXPECT(Timers.GetNumTimers() == 0);

    World->DestroyWorld();
    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
}
