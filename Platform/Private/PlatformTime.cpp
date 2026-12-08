// PlatformTime.cpp — implementación del reloj (ver PlatformTime.h).
#include "PlatformTime.h"

#include <windows.h>

#include <thread>

namespace Faro
{
    namespace
    {
        uint64 QueryFrequency() noexcept
        {
            LARGE_INTEGER Frequency{};
            QueryPerformanceFrequency(&Frequency); // nunca falla en Windows XP o posterior
            return static_cast<uint64>(Frequency.QuadPart);
        }

        // La frecuencia no cambia mientras el equipo está encendido: se lee una vez.
        const uint64 GFrequency = QueryFrequency();
        const double GSecondsPerCycle = 1.0 / static_cast<double>(GFrequency);

        // Margen que se cubre con espera activa: suficiente para absorber el retraso típico del
        // planificador sin quemar CPU de más.
        constexpr double SpinMarginSeconds = 0.001;
    }

    uint64 FPlatformTime::Cycles64() noexcept
    {
        LARGE_INTEGER Counter{};
        QueryPerformanceCounter(&Counter);
        return static_cast<uint64>(Counter.QuadPart);
    }

    uint64 FPlatformTime::CyclesPerSecond() noexcept
    {
        return GFrequency;
    }

    double FPlatformTime::Seconds() noexcept
    {
        return static_cast<double>(Cycles64()) * GSecondsPerCycle;
    }

    void FPlatformTime::SleepPrecise(double DurationSeconds) noexcept
    {
        if (DurationSeconds <= 0.0)
        {
            return;
        }
        const double Deadline = Seconds() + DurationSeconds;

        const double CoarseSeconds = DurationSeconds - SpinMarginSeconds;
        if (CoarseSeconds > 0.0)
        {
            // Un temporizador por hilo: crearlo en cada fotograma sería un gasto inútil.
            thread_local HANDLE Timer =
                CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            if (Timer != nullptr)
            {
                LARGE_INTEGER DueTime{};
                // Negativo = relativo; unidades de 100 ns.
                DueTime.QuadPart = -static_cast<LONGLONG>(CoarseSeconds * 10'000'000.0);
                if (SetWaitableTimerEx(Timer, &DueTime, 0, nullptr, nullptr, nullptr, 0))
                {
                    WaitForSingleObject(Timer, INFINITE);
                }
            }
            else
            {
                Sleep(static_cast<DWORD>(CoarseSeconds * 1000.0));
            }
        }

        while (Seconds() < Deadline)
        {
            std::this_thread::yield();
        }
    }
}
