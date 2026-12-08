// JobSystem.h — sistema de trabajos sencillo con hilos de trabajo.
//
// Idea: en lugar de crear un hilo por tarea (caro), el motor crea al arrancar unos pocos hilos
// de trabajo (uno por núcleo menos el principal) que sacan "trabajos" de una cola común.
// Un trabajo es una función sin argumentos. Puede depender de otros: no entra en la cola hasta
// que todos sus requisitos han terminado.
//
//     FJobSystem& Jobs = FJobSystem::Get();
//     FJobHandle A = Jobs.Schedule([] { CargarMalla(); });
//     FJobHandle B = Jobs.Schedule([] { CalcularColisiones(); }, {A}); // espera a A
//     Jobs.Wait(B);
//     Jobs.ParallelFor(Num, 64, [&](int32 Index) { Datos[Index] *= 2; });
//
// Wait no bloquea en vano: mientras el trabajo esperado no termina, el hilo que espera ejecuta
// trabajos pendientes de la cola. Así esperar desde dentro de un trabajo no provoca un bloqueo
// mutuo aunque todos los hilos estén ocupados.
#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

#include "CoreTypes.h"

namespace Faro
{
    namespace JobSystemDetail
    {
        struct FJob;
    }

    // Referencia a un trabajo programado. Es barata de copiar. Un handle vacío cuenta como terminado.
    class FJobHandle
    {
    public:
        FJobHandle() = default;

        [[nodiscard]] bool IsValid() const noexcept { return Job != nullptr; }
        [[nodiscard]] bool IsComplete() const noexcept;

    private:
        friend class FJobSystem;
        explicit FJobHandle(std::shared_ptr<JobSystemDetail::FJob> InJob) : Job(std::move(InJob)) {}

        std::shared_ptr<JobSystemDetail::FJob> Job;
    };

    class FJobSystem
    {
    public:
        using FJobFunction = std::function<void()>;

        // NumWorkers = 0 elige automáticamente: núcleos lógicos - 1 (el hilo principal también
        // trabaja cuando espera), con un mínimo de 1.
        explicit FJobSystem(uint32 NumWorkers = 0);
        // Termina los trabajos que ya están en la cola y detiene los hilos.
        ~FJobSystem();

        FJobSystem(const FJobSystem&) = delete;
        FJobSystem& operator=(const FJobSystem&) = delete;

        // Instancia global del motor; se crea la primera vez que se pide.
        [[nodiscard]] static FJobSystem& Get();

        FJobHandle Schedule(FJobFunction Function, std::span<const FJobHandle> Prerequisites = {});
        FJobHandle Schedule(FJobFunction Function, std::initializer_list<FJobHandle> Prerequisites)
        {
            return Schedule(std::move(Function), std::span<const FJobHandle>(Prerequisites.begin(), Prerequisites.size()));
        }

        void Wait(const FJobHandle& Handle);
        void WaitAll(std::span<const FJobHandle> Handles);

        // Reparte [0, Count) en lotes de BatchSize índices y espera a que terminen todos.
        // Function recibe cada índice una sola vez; el orden entre lotes no está garantizado.
        void ParallelFor(int32 Count, int32 BatchSize, const std::function<void(int32)>& Function);

        [[nodiscard]] uint32 GetNumWorkers() const noexcept { return static_cast<uint32>(Workers.size()); }

    private:
        void Enqueue(std::shared_ptr<JobSystemDetail::FJob> Job);
        void Execute(const std::shared_ptr<JobSystemDetail::FJob>& Job);
        void WorkerMain();

        std::vector<std::thread> Workers;
        std::deque<std::shared_ptr<JobSystemDetail::FJob>> Queue;
        // Un único cerrojo protege la cola y las esperas: el sistema es sencillo a propósito.
        std::mutex QueueMutex;
        std::condition_variable WorkAvailable; // hay trabajo en la cola (o hay que salir)
        std::condition_variable JobFinished;   // algún trabajo ha terminado (despierta a Wait)
        bool bStopping = false;
    };
}
