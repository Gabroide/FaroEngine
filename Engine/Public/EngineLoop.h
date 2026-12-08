// EngineLoop.h — bucle principal del motor.
//
// Cada fotograma, en este orden:
//   1. Mensajes del sistema (si llega WM_QUIT, el bucle termina).
//   2. PreTick(Delta)      — preparar el fotograma (entrada, cargas terminadas...).
//   3. FixedTick(Paso) ×N  — física y lógica determinista a paso fijo (0..N veces).
//   4. Tick(Delta)         — lógica del juego con delta variable.
//   5. PostTick(Delta)     — tareas que necesitan el mundo ya actualizado (cámara, sonido 3D).
//   6. Render(Alpha)       — dibujar; Alpha sirve para interpolar entre pasos fijos.
//   7. Limitador de FPS    — espera lo que sobre si hay TargetFps.
//
// Los sistemas se enganchan con los delegados, sin que el bucle los conozca.
// Con la ventana minimizada no se dibuja y se duerme un poco: no tiene sentido gastar CPU,
// batería ni ventiladores en algo que nadie ve.
#pragma once

#include "Delegate.h"
#include "FrameTimer.h"

namespace Faro
{
    class FWindow;

    class FEngineLoop
    {
    public:
        explicit FEngineLoop(const FFrameTimerSettings& TimerSettings = {});

        // Ventana cuya minimización pausa el dibujo. Puede ser nula (p. ej. servidor o pruebas).
        void SetWindow(FWindow* InWindow) noexcept { Window = InWindow; }

        // Ejecuta un fotograma. Devuelve false cuando hay que salir.
        bool RunFrame();
        // Ejecuta fotogramas hasta que se pida salir. Devuelve el número de fotogramas ejecutados.
        uint64 Run();

        void RequestExit() noexcept { bExitRequested = true; }
        [[nodiscard]] bool IsExitRequested() const noexcept { return bExitRequested; }

        [[nodiscard]] FFrameTimer& GetTimer() noexcept { return Timer; }
        [[nodiscard]] const FFrameTimer& GetTimer() const noexcept { return Timer; }
        // FPS medios del último segundo (0 hasta completar el primero).
        [[nodiscard]] double GetAverageFps() const noexcept { return AverageFps; }

        TMulticastDelegate<double /*DeltaSeconds*/> OnPreTick;
        TMulticastDelegate<double /*FixedStepSeconds*/> OnFixedTick;
        TMulticastDelegate<double /*DeltaSeconds*/> OnTick;
        TMulticastDelegate<double /*DeltaSeconds*/> OnPostTick;
        TMulticastDelegate<double /*Alpha*/> OnRender;

    private:
        FFrameTimer Timer;
        FWindow* Window = nullptr;
        bool bExitRequested = false;
        bool bStarted = false;
        double FpsWindowStart = 0.0;
        uint64 FpsWindowFrames = 0;
        double AverageFps = 0.0;
    };
}
