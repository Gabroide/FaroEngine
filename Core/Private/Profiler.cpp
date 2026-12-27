// Profiler.cpp — ver Profiler.h.
#include "Profiler.h"

#include <windows.h>

#include <algorithm>
#include <chrono>

namespace Faro
{
    namespace
    {
        // Por encima, el bucle estaba parado (el editor en reposo): no es un fotograma lento.
        constexpr double MaxIntervalSeconds = 0.5;

        double Now() noexcept { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

        constexpr size_t ToIndex(EProfileTrack Track) noexcept { return static_cast<size_t>(Track); }
    }

    FText GetProfileTrackName(EProfileTrack Track)
    {
        switch (Track)
        {
        case EProfileTrack::Gameplay: return FARO_TEXT("Rendimiento", "Juego", "Lógica del juego");
        case EProfileTrack::Physics: return FARO_TEXT("Rendimiento", "Fisica", "Física y movimiento");
        case EProfileTrack::Animation: return FARO_TEXT("Rendimiento", "Animacion", "Animación");
        case EProfileTrack::Particles: return FARO_TEXT("Rendimiento", "Particulas", "Partículas");
        case EProfileTrack::Audio: return FARO_TEXT("Rendimiento", "Audio", "Sonido");
        case EProfileTrack::UI: return FARO_TEXT("Rendimiento", "Interfaz", "Interfaz");
        case EProfileTrack::Render: return FARO_TEXT("Rendimiento", "Dibujo", "Preparar el dibujo");
        case EProfileTrack::GarbageCollection: return FARO_TEXT("Rendimiento", "Recolector", "Recolector de memoria");
        case EProfileTrack::Present: return FARO_TEXT("Rendimiento", "Espera", "Esperar a la pantalla");
        case EProfileTrack::Other: return FARO_TEXT("Rendimiento", "Otros", "Otros, sin medir");
        case EProfileTrack::GpuShadows: return FARO_TEXT("Rendimiento", "GpuSombras", "Sombras");
        case EProfileTrack::GpuScene: return FARO_TEXT("Rendimiento", "GpuEscena", "Escena");
        case EProfileTrack::GpuParticles: return FARO_TEXT("Rendimiento", "GpuParticulas", "Dibujar partículas");
        case EProfileTrack::GpuOverlay: return FARO_TEXT("Rendimiento", "GpuSuperposicion", "Ayudas del editor");
        case EProfileTrack::GpuUI: return FARO_TEXT("Rendimiento", "GpuInterfaz", "Dibujar la interfaz");
        case EProfileTrack::GpuPostProcess: return FARO_TEXT("Rendimiento", "GpuPosproceso", "Filtros de imagen");
        case EProfileTrack::Count: break;
        }
        return {};
    }

    FProfiler& FProfiler::Get()
    {
        static FProfiler Instance;
        return Instance;
    }

    void FProfiler::SetEnabled(bool bInEnabled)
    {
        bEnabled = bInEnabled;
        PreviousStart = 0.0; // el hueco apagado no es un intervalo
    }

    void FProfiler::Reset()
    {
        Cpu = {};
        Gpu = {};
        PreviousStart = 0.0;
        ++Revision;
    }

    bool FProfiler::BeginFrame()
    {
        if (!bEnabled || bInFrame)
        {
            return false;
        }
        bInFrame = true;
        FrameThread = GetCurrentThreadId();
        OpenScope = nullptr;
        Current = {};
        FrameStart = Now();
        const double Interval = FrameStart - PreviousStart;
        if (PreviousStart > 0.0 && Interval < MaxIntervalSeconds)
        {
            Current.IntervalMs = static_cast<float>(Interval * 1000.0);
        }
        return true;
    }

    void FProfiler::EndFrame()
    {
        if (!bInFrame)
        {
            return;
        }
        bInFrame = false;
        if (!bEnabled || (Current.Times[ToIndex(EProfileTrack::Gameplay)] <= 0.0f && Current.Times[ToIndex(EProfileTrack::Render)] <= 0.0f))
        {
            return;
        }
        PreviousStart = FrameStart;
        Current.WorkMs = static_cast<float>((Now() - FrameStart) * 1000.0);
        float Measured = 0.0f;
        for (size_t Index = 0; Index < FirstGpuTrack; ++Index)
        {
            Measured += Current.Times[Index];
        }
        Current.Times[ToIndex(EProfileTrack::Other)] = std::max(0.0f, Current.WorkMs - Measured);
        Cpu.Add(Current);
        ++Revision;
    }

    void FProfiler::AddGpuFrame(const FProfileTimes& Times)
    {
        if (bEnabled)
        {
            Gpu.Add(Times);
        }
    }

    FProfileSnapshot FProfiler::TakeSnapshot() const
    {
        FProfileSnapshot Out;
        Out.CpuFrames = Cpu.Num;
        Out.GpuFrames = Gpu.Num;
        const auto Accumulate = [&Out](size_t Track, float Milliseconds, bool bLast)
        {
            FProfileTrackStats& Stats = Out.Tracks[Track];
            Stats.AverageMs += Milliseconds; // de momento, la suma
            Stats.MaxMs = std::max(Stats.MaxMs, Milliseconds);
            if (bLast)
            {
                Stats.LastMs = Milliseconds;
            }
        };

        float IntervalSum = 0.0f;
        int32 Intervals = 0;
        for (int32 Index = 0; Index < Cpu.Num; ++Index)
        {
            const FProfileFrame& Frame = Cpu.At(Index);
            for (size_t Track = 0; Track < FirstGpuTrack; ++Track)
            {
                Accumulate(Track, Frame.Times[Track], Index == Cpu.Num - 1);
            }
            const float Work = std::max(0.0f, Frame.WorkMs - Frame.Times[ToIndex(EProfileTrack::Present)]);
            Out.CpuHistory.push_back(Work);
            Out.CpuAverageMs += Work;
            Out.CpuMaxMs = std::max(Out.CpuMaxMs, Work);
            if (Frame.IntervalMs > 0.0f)
            {
                IntervalSum += Frame.IntervalMs;
                ++Intervals;
            }
        }
        for (int32 Index = 0; Index < Gpu.Num; ++Index)
        {
            const FProfileTimes& Times = Gpu.At(Index);
            float Total = 0.0f;
            for (size_t Track = FirstGpuTrack; Track < ProfileTrackCount; ++Track)
            {
                Accumulate(Track, Times[Track], Index == Gpu.Num - 1);
                Total += Times[Track];
            }
            Out.GpuHistory.push_back(Total);
            Out.GpuAverageMs += Total;
            Out.GpuMaxMs = std::max(Out.GpuMaxMs, Total);
        }

        Out.CpuAverageMs /= static_cast<float>(std::max(1, Cpu.Num));
        Out.GpuAverageMs /= static_cast<float>(std::max(1, Gpu.Num));
        Out.FramesPerSecond = IntervalSum > 0.0f ? 1000.0f * static_cast<float>(Intervals) / IntervalSum : 0.0f;
        for (size_t Track = 0; Track < ProfileTrackCount; ++Track)
        {
            const bool bGpu = Track >= FirstGpuTrack;
            FProfileTrackStats& Stats = Out.Tracks[Track];
            Stats.AverageMs /= static_cast<float>(std::max(1, bGpu ? Gpu.Num : Cpu.Num));
        }
        // El total de CPU de los porcentajes sí lleva la espera: es una fila más, y las filas tienen que sumar 100.
        const float CpuTotal = Out.CpuAverageMs + Out.Tracks[ToIndex(EProfileTrack::Present)].AverageMs;
        for (size_t Track = 0; Track < ProfileTrackCount; ++Track)
        {
            const float Total = Track >= FirstGpuTrack ? Out.GpuAverageMs : CpuTotal;
            Out.Tracks[Track].Percent = Total > 0.0f ? 100.0f * Out.Tracks[Track].AverageMs / Total : 0.0f;
        }
        return Out;
    }

    FProfileScope::FProfileScope(EProfileTrack InTrack) : Track(InTrack)
    {
        FProfiler& Profiler = FProfiler::Get();
        // El orden importa: otro hilo solo llega a leer bInFrame y FrameThread, y nunca coincide con el suyo.
        if (!Profiler.bEnabled || !Profiler.bInFrame || Profiler.FrameThread != GetCurrentThreadId())
        {
            return;
        }
        bActive = true;
        Parent = Profiler.OpenScope;
        Profiler.OpenScope = this;
        Start = Now();
    }

    FProfileScope::~FProfileScope()
    {
        if (!bActive)
        {
            return;
        }
        FProfiler& Profiler = FProfiler::Get();
        const double Elapsed = Now() - Start;
        Profiler.Current.Times[ToIndex(Track)] += static_cast<float>(std::max(0.0, Elapsed - ChildSeconds) * 1000.0);
        if (Parent != nullptr)
        {
            Parent->ChildSeconds += Elapsed;
        }
        Profiler.OpenScope = Parent;
    }
}
