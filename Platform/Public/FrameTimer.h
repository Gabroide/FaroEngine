// FrameTimer.h — delta time, paso fijo y limitador de FPS.
//
// Es lógica pura: recibe la hora actual como parámetro en lugar de leer el reloj. Por qué:
// así las pruebas pueden simular fotogramas de cualquier duración (incluso un parón de varios
// segundos) sin esperar de verdad, y el resultado es determinista.
//
// Uso en el bucle (ver FEngineLoop):
//     double Delta = Timer.BeginFrame(FPlatformTime::Seconds());
//     while (Timer.ConsumeFixedStep()) { FixedTick(Timer.GetFixedStep()); }
//     Tick(Delta); Render(Timer.GetFixedAlpha());
//     FPlatformTime::SleepPrecise(Timer.GetTimeToWait(FPlatformTime::Seconds()));
#pragma once

#include "CoreTypes.h"

namespace Faro
{
    struct FFrameTimerSettings
    {
        // Tope del delta: tras un parón (depurador, arrastrar la ventana) no se simula un salto
        // gigante que atravesaría paredes; el juego simplemente "pierde" ese tiempo.
        double MaxDeltaSeconds = 0.25;
        // Paso fijo para física y lógica determinista (60 Hz por defecto).
        double FixedStepSeconds = 1.0 / 60.0;
        // Pasos fijos máximos por fotograma: evita la "espiral de la muerte" (simular tarda más
        // que el tiempo simulado, así que cada fotograma acumula más trabajo pendiente).
        int32 MaxFixedStepsPerFrame = 8;
        // 0 = sin límite.
        double TargetFps = 0.0;
    };

    class FFrameTimer
    {
    public:
        explicit FFrameTimer(const FFrameTimerSettings& InSettings = {}) : Settings(InSettings) {}

        void SetSettings(const FFrameTimerSettings& InSettings) noexcept { Settings = InSettings; }
        [[nodiscard]] const FFrameTimerSettings& GetSettings() const noexcept { return Settings; }
        void SetTargetFps(double Fps) noexcept { Settings.TargetFps = Fps > 0.0 ? Fps : 0.0; }

        // Pone el reloj en marcha sin generar delta (el primer fotograma no "recupera" el arranque).
        void Reset(double NowSeconds) noexcept;

        // Empieza un fotograma: calcula el delta (con tope) y lo suma al acumulador de paso fijo.
        double BeginFrame(double NowSeconds) noexcept;

        // Devuelve true mientras quede un paso fijo por simular en este fotograma.
        bool ConsumeFixedStep() noexcept;

        // Fracción [0, 1) del siguiente paso fijo ya transcurrida: para interpolar al dibujar.
        [[nodiscard]] double GetFixedAlpha() const noexcept;

        // Segundos que conviene esperar antes del siguiente fotograma para no pasar de TargetFps.
        [[nodiscard]] double GetTimeToWait(double NowSeconds) const noexcept;

        [[nodiscard]] double GetDeltaSeconds() const noexcept { return DeltaSeconds; }
        [[nodiscard]] double GetUnclampedDeltaSeconds() const noexcept { return UnclampedDeltaSeconds; }
        [[nodiscard]] double GetFixedStep() const noexcept { return Settings.FixedStepSeconds; }
        [[nodiscard]] double GetTotalSeconds() const noexcept { return TotalSeconds; }
        [[nodiscard]] uint64 GetFrameCount() const noexcept { return FrameCount; }
        // Tiempo de simulación fija descartado por el tope de pasos (útil para diagnosticar).
        [[nodiscard]] double GetDroppedFixedSeconds() const noexcept { return DroppedFixedSeconds; }

    private:
        FFrameTimerSettings Settings;
        double FrameStartSeconds = 0.0;
        double DeltaSeconds = 0.0;
        double UnclampedDeltaSeconds = 0.0;
        double Accumulator = 0.0;
        double TotalSeconds = 0.0;
        double DroppedFixedSeconds = 0.0;
        int32 FixedStepsThisFrame = 0;
        uint64 FrameCount = 0;
        bool bStarted = false;
    };
}
