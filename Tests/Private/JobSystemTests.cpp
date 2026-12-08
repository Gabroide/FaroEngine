// JobSystemTests.cpp — pruebas del sistema de trabajos y del delegado multidifusión.
#include <atomic>
#include <mutex>
#include <vector>

#include "Async/JobSystem.h"
#include "Delegate.h"
#include "TestFramework.h"

using namespace Faro;

FARO_TEST(JobSystem, RunsSingleJob)
{
    FJobSystem Jobs(2);
    std::atomic<int32> Value{0};
    FJobHandle Handle = Jobs.Schedule([&Value] { Value = 42; });
    Jobs.Wait(Handle);
    FARO_EXPECT(Handle.IsComplete());
    FARO_EXPECT(Value.load() == 42);
}

FARO_TEST(JobSystem, EmptyHandleIsComplete)
{
    FJobSystem Jobs(1);
    FJobHandle Empty;
    FARO_EXPECT(!Empty.IsValid());
    FARO_EXPECT(Empty.IsComplete());
    Jobs.Wait(Empty); // no debe bloquearse
}

FARO_TEST(JobSystem, ManyJobsAllRun)
{
    FJobSystem Jobs(4);
    std::atomic<int32> Counter{0};
    std::vector<FJobHandle> Handles;
    for (int32 Index = 0; Index < 1000; ++Index)
    {
        Handles.push_back(Jobs.Schedule([&Counter] { Counter.fetch_add(1); }));
    }
    Jobs.WaitAll(Handles);
    FARO_EXPECT(Counter.load() == 1000);
}

FARO_TEST(JobSystem, DependenciesRunInOrder)
{
    FJobSystem Jobs(4);
    std::mutex Mutex;
    std::vector<int32> Order;
    auto Record = [&](int32 Value) {
        std::lock_guard Lock(Mutex);
        Order.push_back(Value);
    };

    // Rombo: A -> (B, C) -> D. D solo puede ir al final; A siempre primero.
    FJobHandle A = Jobs.Schedule([&] { Record(1); });
    FJobHandle B = Jobs.Schedule([&] { Record(2); }, {A});
    FJobHandle C = Jobs.Schedule([&] { Record(3); }, {A});
    FJobHandle D = Jobs.Schedule([&] { Record(4); }, {B, C});
    Jobs.Wait(D);

    FARO_EXPECT(Order.size() == 4);
    FARO_EXPECT(Order.front() == 1);
    FARO_EXPECT(Order.back() == 4);
    FARO_EXPECT(B.IsComplete() && C.IsComplete());
}

FARO_TEST(JobSystem, LongDependencyChain)
{
    // Cadena de 200 trabajos: cada uno lee el resultado del anterior. Si alguno corriera antes
    // que su requisito, el total no cuadraría.
    FJobSystem Jobs(3);
    int64 Total = 0; // sin atomic a propósito: la cadena garantiza que no hay accesos simultáneos
    FJobHandle Previous;
    for (int32 Index = 1; Index <= 200; ++Index)
    {
        Previous = Jobs.Schedule([&Total, Index] { Total += Index; }, {Previous});
    }
    Jobs.Wait(Previous);
    FARO_EXPECT(Total == 200 * 201 / 2);
}

FARO_TEST(JobSystem, PrerequisiteAlreadyFinished)
{
    FJobSystem Jobs(2);
    std::atomic<int32> Value{0};
    FJobHandle First = Jobs.Schedule([&Value] { Value = 1; });
    Jobs.Wait(First);
    FJobHandle Second = Jobs.Schedule([&Value] { Value = Value * 10; }, {First});
    Jobs.Wait(Second);
    FARO_EXPECT(Value.load() == 10);
}

FARO_TEST(JobSystem, ParallelForVisitsEveryIndexOnce)
{
    FJobSystem Jobs(4);
    constexpr int32 Count = 10'007; // primo: el último lote queda incompleto
    std::vector<std::atomic<int32>> Visits(Count);
    Jobs.ParallelFor(Count, 64, [&Visits](int32 Index) { Visits[static_cast<size_t>(Index)].fetch_add(1); });

    bool bAllOnce = true;
    for (const std::atomic<int32>& Visit : Visits)
    {
        bAllOnce = bAllOnce && Visit.load() == 1;
    }
    FARO_EXPECT(bAllOnce);

    // Casos límite: nada que hacer y lote mayor que el total.
    std::atomic<int32> Calls{0};
    Jobs.ParallelFor(0, 16, [&Calls](int32) { Calls.fetch_add(1); });
    Jobs.ParallelFor(5, 1000, [&Calls](int32) { Calls.fetch_add(1); });
    FARO_EXPECT(Calls.load() == 5);
}

FARO_TEST(JobSystem, WaitInsideJobDoesNotDeadlock)
{
    // Con un único hilo de trabajo, un trabajo que espera a otro solo progresa si Wait ayuda
    // a vaciar la cola en lugar de bloquearse.
    FJobSystem Jobs(1);
    std::atomic<int32> Value{0};
    FJobHandle Outer = Jobs.Schedule([&] {
        FJobHandle Inner = Jobs.Schedule([&Value] { Value = 7; });
        Jobs.Wait(Inner);
        Value = Value * 2;
    });
    Jobs.Wait(Outer);
    FARO_EXPECT(Value.load() == 14);
}

FARO_TEST(JobSystem, DestructorFinishesQueuedJobs)
{
    std::atomic<int32> Counter{0};
    {
        FJobSystem Jobs(2);
        for (int32 Index = 0; Index < 100; ++Index)
        {
            Jobs.Schedule([&Counter] { Counter.fetch_add(1); });
        }
    }
    FARO_EXPECT(Counter.load() == 100);
}

FARO_TEST(JobSystem, AutomaticWorkerCount)
{
    FJobSystem Jobs;
    FARO_EXPECT(Jobs.GetNumWorkers() >= 1);
    FARO_EXPECT(FJobSystem::Get().GetNumWorkers() >= 1);
}

FARO_TEST(Delegate, AddBroadcastRemove)
{
    TMulticastDelegate<int32> Delegate;
    int32 Sum = 0;
    FDelegateHandle First = Delegate.Add([&Sum](int32 Value) { Sum += Value; });
    FDelegateHandle Second = Delegate.Add([&Sum](int32 Value) { Sum += Value * 10; });
    FARO_EXPECT(First.IsValid() && Second.IsValid() && !(First == Second));
    Delegate.Broadcast(2);
    FARO_EXPECT(Sum == 22);

    FARO_EXPECT(Delegate.Remove(First));
    FARO_EXPECT(!Delegate.Remove(First));
    Delegate.Broadcast(1);
    FARO_EXPECT(Sum == 32);
    FARO_EXPECT(Delegate.Num() == 1);
}

FARO_TEST(Delegate, RemoveDuringBroadcast)
{
    TMulticastDelegate<> Delegate;
    int32 Calls = 0;
    FDelegateHandle Self;
    Self = Delegate.Add([&] {
        ++Calls;
        Delegate.Remove(Self); // darse de baja desde dentro no rompe el recorrido
    });
    Delegate.Add([&] { ++Calls; });
    Delegate.Broadcast();
    Delegate.Broadcast();
    FARO_EXPECT(Calls == 3);
}
