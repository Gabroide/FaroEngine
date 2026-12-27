// EngineLoop.cpp — implementación del bucle principal (ver EngineLoop.h).
#include "EngineLoop.h"

#include <optional>

#include "PlatformTime.h"
#include "Profiler.h"
#include "Window.h"

namespace Faro
{
    namespace
    {
        // Pausa con la ventana minimizada: suficiente para atender mensajes con agilidad.
        constexpr double MinimizedSleepSeconds = 0.05;
    }

    FEngineLoop::FEngineLoop(const FFrameTimerSettings& TimerSettings) : Timer(TimerSettings) {}

    bool FEngineLoop::RunFrame()
    {
        if (!FWindow::PumpMessages())
        {
            bExitRequested = true;
        }
        if (bExitRequested)
        {
            return false;
        }

        // Después de los mensajes de Windows (un menú abierto no es un fotograma lento) y sin la espera del final.
        std::optional<FProfileFrameScope> Profile(std::in_place);
        const double Now = FPlatformTime::Seconds();
        if (!bStarted)
        {
            Timer.Reset(Now);
            FpsWindowStart = Now;
            bStarted = true;
        }

        const double Delta = Timer.BeginFrame(Now);
        OnPreTick.Broadcast(Delta);
        while (Timer.ConsumeFixedStep())
        {
            OnFixedTick.Broadcast(Timer.GetFixedStep());
        }
        OnTick.Broadcast(Delta);
        OnPostTick.Broadcast(Delta);

        const bool bVisible = Window == nullptr || (Window->IsOpen() && !Window->IsMinimized());
        if (bVisible)
        {
            OnRender.Broadcast(Timer.GetFixedAlpha());
        }

        ++FpsWindowFrames;
        const double AfterFrame = FPlatformTime::Seconds();
        if (AfterFrame - FpsWindowStart >= 1.0)
        {
            AverageFps = static_cast<double>(FpsWindowFrames) / (AfterFrame - FpsWindowStart);
            FpsWindowStart = AfterFrame;
            FpsWindowFrames = 0;
        }

        Profile.reset();
        FPlatformTime::SleepPrecise(bVisible ? Timer.GetTimeToWait(AfterFrame) : MinimizedSleepSeconds);
        return !bExitRequested;
    }

    uint64 FEngineLoop::Run()
    {
        uint64 Frames = 0;
        while (RunFrame())
        {
            ++Frames;
        }
        return Frames;
    }
}
