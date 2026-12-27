// ProfilerTests.cpp — perfilador de CPU y GPU y lo que enseña el panel Rendimiento (etapa 15A).
#include "Profiler.h"

#include <chrono>
#include <thread>

#include "GpuProfiler.h"
#include "Profiling/ProfilerModel.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    constexpr size_t Index(EProfileTrack Track) { return static_cast<size_t>(Track); }
    bool Contains(const FString& Text, const char* Part) { return Text.View().find(Part) != std::string_view::npos; }

    void Spin(double Milliseconds)
    {
        const auto End = std::chrono::steady_clock::now() + std::chrono::duration<double, std::milli>(Milliseconds);
        while (std::chrono::steady_clock::now() < End)
        {
        }
    }

    // Deja el perfilador como estaba: es de todo el proceso.
    struct FProfilerSession
    {
        FProfilerSession()
        {
            FProfiler::Get().Reset();
            FProfiler::Get().SetEnabled(true);
        }
        ~FProfilerSession()
        {
            FProfiler::Get().SetEnabled(false);
            FProfiler::Get().Reset();
        }
    };

    FProfileSnapshot MakeSnapshot(float CpuMs, float GpuMs)
    {
        FProfileSnapshot Snapshot;
        Snapshot.CpuFrames = 30;
        Snapshot.GpuFrames = GpuMs > 0.0f ? 30 : 0;
        Snapshot.CpuAverageMs = Snapshot.CpuMaxMs = CpuMs;
        Snapshot.GpuAverageMs = Snapshot.GpuMaxMs = GpuMs;
        Snapshot.Tracks[Index(EProfileTrack::Physics)] = {CpuMs, CpuMs, CpuMs, 100.0f};
        Snapshot.Tracks[Index(EProfileTrack::GpuScene)] = {GpuMs, GpuMs, GpuMs, 100.0f};
        Snapshot.CpuHistory.assign(30, CpuMs);
        Snapshot.GpuHistory.assign(static_cast<size_t>(Snapshot.GpuFrames), GpuMs);
        return Snapshot;
    }
}

FARO_TEST(Profiler, NestedScopesDoNotCountTwice)
{
    const FProfilerSession Session;
    {
        const FProfileFrameScope Frame;
        FARO_PROFILE_SCOPE(EProfileTrack::Gameplay);
        Spin(2.0);
        {
            FARO_PROFILE_SCOPE(EProfileTrack::Physics);
            Spin(6.0);
        }
    }
    const FProfileSnapshot Snapshot = FProfiler::Get().TakeSnapshot();
    FARO_EXPECT(Snapshot.CpuFrames == 1);
    const float Gameplay = Snapshot.Tracks[Index(EProfileTrack::Gameplay)].AverageMs;
    const float Physics = Snapshot.Tracks[Index(EProfileTrack::Physics)].AverageMs;
    // Solo cotas inferiores y la suma: con el equipo cargado, cualquiera de los dos puede tardar de más.
    FARO_EXPECT(Gameplay >= 1.9f && Physics >= 5.9f);
    float Sum = 0.0f;
    float Percent = 0.0f;
    for (size_t Track = 0; Track < FirstGpuTrack; ++Track)
    {
        Sum += Snapshot.Tracks[Track].AverageMs;
        Percent += Snapshot.Tracks[Track].Percent;
    }
    FARO_EXPECT_NEAR(Sum, Snapshot.CpuAverageMs, 0.01f);
    FARO_EXPECT_NEAR(Percent, 100.0f, 0.1f);
}

FARO_TEST(Profiler, IdleFramesOtherThreadsAndDisabledDoNotCount)
{
    const FProfilerSession Session;
    {
        const FProfileFrameScope Idle;
        FARO_PROFILE_SCOPE(EProfileTrack::Audio);
    }
    FARO_EXPECT(FProfiler::Get().TakeSnapshot().CpuFrames == 0);
    {
        const FProfileFrameScope Frame;
        std::thread([] { FARO_PROFILE_SCOPE(EProfileTrack::Render); Spin(1.0); }).join();
    }
    FARO_EXPECT(FProfiler::Get().TakeSnapshot().CpuFrames == 0);
    FProfiler::Get().SetEnabled(false);
    {
        const FProfileFrameScope Frame;
        FARO_PROFILE_SCOPE(EProfileTrack::Render);
        Spin(0.1);
    }
    FARO_EXPECT(FProfiler::Get().TakeSnapshot().CpuFrames == 0);
}

FARO_TEST(Profiler, HistoryKeepsOnlyTheLastFrames)
{
    const FProfilerSession Session;
    FProfileTimes Times{};
    for (int32 Frame = 0; Frame < FProfiler::HistoryLength + 10; ++Frame)
    {
        Times[Index(EProfileTrack::GpuScene)] = static_cast<float>(Frame);
        FProfiler::Get().AddGpuFrame(Times);
    }
    const FProfileSnapshot Snapshot = FProfiler::Get().TakeSnapshot();
    FARO_EXPECT(Snapshot.GpuFrames == FProfiler::HistoryLength);
    FARO_EXPECT_NEAR(Snapshot.GpuHistory.front(), 10.0f, 0.001f);
    FARO_EXPECT_NEAR(Snapshot.Tracks[Index(EProfileTrack::GpuScene)].LastMs, static_cast<float>(FProfiler::HistoryLength + 9), 0.001f);
}

FARO_TEST(Profiler, GpuTimesArriveWithoutWaiting)
{
    const FProfilerSession Session;
    Renderer::FRenderDevice Device;
    FARO_EXPECT(Device.Initialize({.bUseWarp = true}));
    Renderer::FGpuProfiler Gpu;
    if (!Gpu.Initialize(Device.GetDevice()))
    {
        return; // un controlador sin contadores: el panel lo dice con palabras
    }
    for (int32 Frame = 0; Frame < 200 && FProfiler::Get().TakeSnapshot().GpuFrames == 0; ++Frame)
    {
        Gpu.Begin(Device.GetContext());
        Gpu.Mark(Device.GetContext(), EProfileTrack::GpuShadows);
        Gpu.Mark(Device.GetContext(), EProfileTrack::GpuScene);
        Gpu.End(Device.GetContext());
        Device.GetContext()->Flush();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    FARO_EXPECT(FProfiler::Get().TakeSnapshot().GpuFrames > 0);
    Gpu.Release();
    FARO_EXPECT(Device.ReportLiveObjects(true) <= 0);
}

FARO_TEST(ProfilerModel, SummarySaysTheVerdictFirst)
{
    FProfilerModel Model;
    FARO_EXPECT(!Model.HasData() && Contains(Model.BuildSummary(), "Todavía no hay medidas"));
    Model.SetSnapshot(MakeSnapshot(4.0f, 2.0f));
    FARO_EXPECT(Model.BuildSummary().View().starts_with("Llega a 60"));
    FARO_EXPECT(Contains(Model.BuildSummary(), "Física y movimiento, en la CPU, 4,00 milisegundos"));
    Model.SetSnapshot(MakeSnapshot(4.0f, 30.0f));
    FARO_EXPECT(Model.BuildSummary().View().starts_with("No llega a 60"));
    FProfileSnapshot Hitch = MakeSnapshot(4.0f, 2.0f);
    Hitch.CpuMaxMs = 40.0f;
    Model.SetSnapshot(Hitch);
    FARO_EXPECT(Contains(Model.BuildSummary(), "algún tirón"));
}

FARO_TEST(ProfilerModel, RowsSortAndMissingGpuIsNotZero)
{
    FProfilerModel Model;
    Model.SetSnapshot(MakeSnapshot(4.0f, 9.0f));
    FARO_EXPECT(Model.GetRows().size() == ProfileTrackCount && Model.GetRows().front().Track == EProfileTrack::Gameplay);
    Model.SetSort(EProfilerSort::Average);
    FARO_EXPECT(Model.GetRows()[0].Track == EProfileTrack::GpuScene && Model.GetRows()[1].Track == EProfileTrack::Physics);
    Model.SetSnapshot(MakeSnapshot(4.0f, 0.0f));
    FARO_EXPECT(Model.GetRows()[0].Track == EProfileTrack::Physics); // el orden elegido se conserva
    FARO_EXPECT(Model.GetCell({EProfileTrack::GpuScene, {}}, 2) == "sin datos");
    FARO_EXPECT(Contains(Model.BuildReport(), "\t") && Contains(Model.BuildReport(), "La GPU no da tiempos"));
}

FARO_TEST(ProfilerModel, SpansEndWithTheMostRecent)
{
    FProfilerModel Model;
    FProfileSnapshot Snapshot = MakeSnapshot(4.0f, 2.0f);
    Snapshot.CpuHistory.back() = 25.0f;
    Snapshot.CpuMaxMs = 25.0f;
    Model.SetSnapshot(Snapshot);
    FARO_EXPECT(Model.GetSpans().size() == static_cast<size_t>(FProfilerModel::SpanCount));
    FARO_EXPECT_NEAR(Model.GetSpans().back().CpuMaxMs, 25.0f, 0.001f);
    FARO_EXPECT(Model.DescribeSpan(0) == "Sin datos");
    FARO_EXPECT(Contains(Model.DescribeSpan(FProfilerModel::SpanCount - 1), "por encima del objetivo"));
    FARO_EXPECT(!Contains(Model.DescribeSpan(FProfilerModel::SpanCount - 2), "objetivo"));
    FARO_EXPECT(Model.GetScaleMs() >= 25.0f);
}
