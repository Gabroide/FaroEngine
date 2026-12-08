// FrameTimer.cpp — implementación de FFrameTimer (ver FrameTimer.h).
#include "FrameTimer.h"

#include <algorithm>
#include <cmath>

namespace Faro
{
    void FFrameTimer::Reset(double NowSeconds) noexcept
    {
        FrameStartSeconds = NowSeconds;
        DeltaSeconds = 0.0;
        UnclampedDeltaSeconds = 0.0;
        Accumulator = 0.0;
        FixedStepsThisFrame = 0;
        bStarted = true;
    }

    double FFrameTimer::BeginFrame(double NowSeconds) noexcept
    {
        if (!bStarted)
        {
            Reset(NowSeconds);
        }
        // max(0, …): si alguien pasa una hora anterior, no hay delta negativo.
        UnclampedDeltaSeconds = std::max(0.0, NowSeconds - FrameStartSeconds);
        DeltaSeconds = std::min(UnclampedDeltaSeconds, Settings.MaxDeltaSeconds);
        FrameStartSeconds = NowSeconds;
        TotalSeconds += DeltaSeconds;
        Accumulator += DeltaSeconds;
        FixedStepsThisFrame = 0;
        ++FrameCount;
        return DeltaSeconds;
    }

    bool FFrameTimer::ConsumeFixedStep() noexcept
    {
        const double Step = Settings.FixedStepSeconds;
        // Tolerancia relativa: sumar deltas en coma flotante deja restos como 0,00999999 en vez
        // de 0,01, y sin ella se perdería un paso que en realidad está completo.
        const double Epsilon = Step * 1e-6;
        if (Step <= 0.0 || Accumulator + Epsilon < Step)
        {
            return false;
        }
        if (FixedStepsThisFrame >= Settings.MaxFixedStepsPerFrame)
        {
            // Se descartan los pasos completos sobrantes y se conserva la fracción, para que
            // GetFixedAlpha siga teniendo sentido.
            const double Remainder = std::fmod(Accumulator, Step);
            DroppedFixedSeconds += Accumulator - Remainder;
            Accumulator = Remainder;
            return false;
        }
        Accumulator = std::max(0.0, Accumulator - Step);
        ++FixedStepsThisFrame;
        return true;
    }

    double FFrameTimer::GetFixedAlpha() const noexcept
    {
        const double Step = Settings.FixedStepSeconds;
        return Step > 0.0 ? std::clamp(Accumulator / Step, 0.0, 1.0) : 0.0;
    }

    double FFrameTimer::GetTimeToWait(double NowSeconds) const noexcept
    {
        if (Settings.TargetFps <= 0.0)
        {
            return 0.0;
        }
        const double TargetFrame = 1.0 / Settings.TargetFps;
        return std::max(0.0, TargetFrame - (NowSeconds - FrameStartSeconds));
    }
}
