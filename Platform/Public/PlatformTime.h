// PlatformTime.h — reloj de alta precisión y espera precisa.
//
// El reloj se basa en QueryPerformanceCounter: monotónico (nunca retrocede aunque cambie la hora
// del sistema) y con resolución de menos de un microsegundo. Es la base del delta time.
#pragma once

#include "CoreTypes.h"

namespace Faro
{
    class FPlatformTime
    {
    public:
        // Segundos desde un instante arbitrario (el arranque del equipo). Solo sirven las diferencias.
        [[nodiscard]] static double Seconds() noexcept;
        [[nodiscard]] static uint64 Cycles64() noexcept;
        [[nodiscard]] static uint64 CyclesPerSecond() noexcept;

        // Duerme el hilo aproximadamente DurationSeconds. Usa un temporizador de alta resolución
        // (precisión ~0,5 ms en Windows 10 1803+) y remata los últimos instantes con una espera
        // activa breve: así el limitador de FPS no se pasa de largo por la granularidad de Sleep.
        static void SleepPrecise(double DurationSeconds) noexcept;
    };
}
