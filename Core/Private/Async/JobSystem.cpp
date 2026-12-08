// JobSystem.cpp — implementación del sistema de trabajos (ver JobSystem.h).
#include "Async/JobSystem.h"

#include <algorithm>

#include "Assert.h"

namespace Faro
{
    namespace JobSystemDetail
    {
        struct FJob
        {
            FJobSystem::FJobFunction Function;
            // Requisitos aún sin terminar, más 1 de "guarda" mientras Schedule registra los
            // requisitos: así el trabajo no puede entrar en la cola a medio configurar.
            std::atomic<int32> PendingPrerequisites{1};
            std::atomic<bool> bComplete{false};
            // Protege Dependents frente a la carrera "me apunto como dependiente" / "acabo de terminar".
            std::mutex Mutex;
            std::vector<std::shared_ptr<FJob>> Dependents;
        };
    }

    using JobSystemDetail::FJob;

    bool FJobHandle::IsComplete() const noexcept
    {
        return Job == nullptr || Job->bComplete.load(std::memory_order_acquire);
    }

    FJobSystem::FJobSystem(uint32 NumWorkers)
    {
        if (NumWorkers == 0)
        {
            const uint32 Hardware = std::thread::hardware_concurrency();
            NumWorkers = std::max<uint32>(1, Hardware > 1 ? Hardware - 1 : 1);
        }
        Workers.reserve(NumWorkers);
        for (uint32 Index = 0; Index < NumWorkers; ++Index)
        {
            Workers.emplace_back([this] { WorkerMain(); });
        }
    }

    FJobSystem::~FJobSystem()
    {
        {
            std::lock_guard Lock(QueueMutex);
            bStopping = true;
        }
        WorkAvailable.notify_all();
        for (std::thread& Worker : Workers)
        {
            Worker.join();
        }
    }

    FJobSystem& FJobSystem::Get()
    {
        // Estático local: se crea al primer uso y se destruye al salir del programa.
        static FJobSystem Instance;
        return Instance;
    }

    FJobHandle FJobSystem::Schedule(FJobFunction Function, std::span<const FJobHandle> Prerequisites)
    {
        checkf(Function != nullptr, "No se puede programar un trabajo sin función.");
        auto Job = std::make_shared<FJob>();
        Job->Function = std::move(Function);

        for (const FJobHandle& Prerequisite : Prerequisites)
        {
            if (!Prerequisite.Job)
            {
                continue;
            }
            std::lock_guard Lock(Prerequisite.Job->Mutex);
            // Se comprueba bajo el cerrojo del requisito: si ya terminó, no hay que esperarlo;
            // si no, al terminar verá este trabajo en su lista de dependientes.
            if (!Prerequisite.Job->bComplete.load(std::memory_order_acquire))
            {
                Job->PendingPrerequisites.fetch_add(1, std::memory_order_relaxed);
                Prerequisite.Job->Dependents.push_back(Job);
            }
        }

        // Se retira la guarda: si no queda ningún requisito pendiente, el trabajo ya puede ejecutarse.
        if (Job->PendingPrerequisites.fetch_sub(1, std::memory_order_acq_rel) == 1)
        {
            Enqueue(Job);
        }
        return FJobHandle(Job);
    }

    void FJobSystem::Enqueue(std::shared_ptr<FJob> Job)
    {
        {
            std::lock_guard Lock(QueueMutex);
            Queue.push_back(std::move(Job));
        }
        WorkAvailable.notify_one();
        // Un hilo dentro de Wait también puede ejecutar este trabajo.
        JobFinished.notify_all();
    }

    void FJobSystem::Execute(const std::shared_ptr<FJob>& Job)
    {
        Job->Function();
        Job->Function = nullptr; // libera lo capturado cuanto antes

        std::vector<std::shared_ptr<FJob>> Dependents;
        {
            std::lock_guard Lock(Job->Mutex);
            Job->bComplete.store(true, std::memory_order_release);
            Dependents.swap(Job->Dependents);
        }
        for (const std::shared_ptr<FJob>& Dependent : Dependents)
        {
            if (Dependent->PendingPrerequisites.fetch_sub(1, std::memory_order_acq_rel) == 1)
            {
                Enqueue(Dependent);
            }
        }

        // Se toma el cerrojo antes de avisar para que ningún Wait se pierda el aviso entre
        // "compruebo que no ha terminado" y "me duermo".
        {
            std::lock_guard Lock(QueueMutex);
        }
        JobFinished.notify_all();
    }

    void FJobSystem::WorkerMain()
    {
        for (;;)
        {
            std::shared_ptr<FJob> Job;
            {
                std::unique_lock Lock(QueueMutex);
                WorkAvailable.wait(Lock, [this] { return bStopping || !Queue.empty(); });
                if (Queue.empty())
                {
                    return; // solo se sale con la cola vacía: lo ya encolado se termina
                }
                Job = std::move(Queue.front());
                Queue.pop_front();
            }
            Execute(Job);
        }
    }

    void FJobSystem::Wait(const FJobHandle& Handle)
    {
        while (!Handle.IsComplete())
        {
            std::shared_ptr<FJob> Job;
            {
                std::unique_lock Lock(QueueMutex);
                JobFinished.wait(Lock, [this, &Handle] { return Handle.IsComplete() || !Queue.empty(); });
                if (Handle.IsComplete())
                {
                    return;
                }
                Job = std::move(Queue.front());
                Queue.pop_front();
            }
            // Ayudar en lugar de esperar de brazos cruzados.
            Execute(Job);
        }
    }

    void FJobSystem::WaitAll(std::span<const FJobHandle> Handles)
    {
        for (const FJobHandle& Handle : Handles)
        {
            Wait(Handle);
        }
    }

    void FJobSystem::ParallelFor(int32 Count, int32 BatchSize, const std::function<void(int32)>& Function)
    {
        if (Count <= 0)
        {
            return;
        }
        BatchSize = std::max(1, BatchSize);

        std::vector<FJobHandle> Handles;
        Handles.reserve(static_cast<size_t>((Count + BatchSize - 1) / BatchSize));
        for (int32 Begin = 0; Begin < Count; Begin += BatchSize)
        {
            const int32 End = std::min(Count, Begin + BatchSize);
            // Function se captura por referencia: ParallelFor no vuelve hasta que todos terminan.
            Handles.push_back(Schedule([Begin, End, &Function] {
                for (int32 Index = Begin; Index < End; ++Index)
                {
                    Function(Index);
                }
            }));
        }
        WaitAll(Handles);
    }
}
