// ProfilerModel.cpp — ver ProfilerModel.h.
#include "Profiling/ProfilerModel.h"

#include <algorithm>
#include <vector>

#include "String/TextLocalization.h"

namespace Faro::Editor
{
    namespace
    {
        // La coma o el punto los decide la traducción: así el número se lee como en el resto de la frase.
        FString FormatNumber(float Value, bool bTwoDecimals)
        {
            const FString Text = bTwoDecimals ? FString::Printf("{:.2f}", Value) : FString::Printf("{:.0f}", Value);
            return Text.Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
        }
    }

    FString FProfilerModel::FormatMs(float Milliseconds) { return FormatNumber(Milliseconds, true); }

    void FProfilerModel::SetSnapshot(FProfileSnapshot InSnapshot)
    {
        Snapshot = std::move(InSnapshot);
        Rebuild();
    }

    void FProfilerModel::SetSort(EProfilerSort InSort)
    {
        Sort = InSort;
        Rebuild();
    }

    void FProfilerModel::Rebuild()
    {
        // Todas las filas, también a cero: que una fila aparezca y desaparezca mueve de sitio a las demás.
        Rows.clear();
        for (size_t Track = 0; Track < ProfileTrackCount; ++Track)
        {
            Rows.push_back({static_cast<EProfileTrack>(Track), Snapshot.Tracks[Track]});
        }
        if (Sort != EProfilerSort::System)
        {
            std::ranges::stable_sort(Rows, [this](const FProfilerRow& A, const FProfilerRow& B)
                                     { return Sort == EProfilerSort::Average ? A.Stats.AverageMs > B.Stats.AverageMs : A.Stats.MaxMs > B.Stats.MaxMs; });
        }

        // El tramo de la derecha es siempre el más reciente, aunque haya pocos fotogramas.
        constexpr int32 FramesPerSpan = FProfiler::HistoryLength / SpanCount;
        Spans.assign(static_cast<size_t>(SpanCount), {});
        const auto Fill = [this](const TArray<float>& History, float FProfilerSpan::* Member)
        {
            const int32 Num = static_cast<int32>(History.size());
            for (int32 Index = 0; Index < Num; ++Index)
            {
                const int32 Span = SpanCount - 1 - (Num - 1 - Index) / FramesPerSpan;
                if (Span >= 0)
                {
                    float& Value = Spans[static_cast<size_t>(Span)].*Member;
                    Value = std::max(Value, History[static_cast<size_t>(Index)]);
                }
            }
        };
        Fill(Snapshot.CpuHistory, &FProfilerSpan::CpuMaxMs);
        Fill(Snapshot.GpuHistory, &FProfilerSpan::GpuMaxMs);
    }

    float FProfilerModel::GetScaleMs() const { return std::max({TargetMs * 1.25f, Snapshot.CpuMaxMs, Snapshot.GpuMaxMs}); }

    FString FProfilerModel::GetColumnTitle(int32 Column)
    {
        switch (Column)
        {
        case 0: return FARO_TEXT("Rendimiento", "ColSistema", "Sistema").ToString();
        case 1: return FARO_TEXT("Rendimiento", "ColDonde", "Dónde").ToString();
        case 2: return FARO_TEXT("Rendimiento", "ColMedia", "Media (ms)").ToString();
        case 3: return FARO_TEXT("Rendimiento", "ColMaximo", "Máximo (ms)").ToString();
        case 4: return FARO_TEXT("Rendimiento", "ColUltimo", "Último (ms)").ToString();
        case 5: return FARO_TEXT("Rendimiento", "ColPorcentaje", "Parte del total").ToString();
        default: return {};
        }
    }

    FString FProfilerModel::GetCell(const FProfilerRow& Row, int32 Column) const
    {
        const bool bGpu = IsGpuTrack(Row.Track);
        switch (Column)
        {
        case 0: return GetProfileTrackName(Row.Track).ToString();
        case 1: return bGpu ? FString("GPU") : FString("CPU");
        default: break;
        }
        if (bGpu ? Snapshot.GpuFrames == 0 : Snapshot.CpuFrames == 0)
        {
            return FARO_TEXT("Rendimiento", "SinDato", "sin datos").ToString(); // un cero parecería una medida
        }
        switch (Column)
        {
        case 2: return FormatMs(Row.Stats.AverageMs);
        case 3: return FormatMs(Row.Stats.MaxMs);
        case 4: return FormatMs(Row.Stats.LastMs);
        case 5: return FString::Printf("{} %", FormatNumber(Row.Stats.Percent, false));
        default: return {};
        }
    }

    FString FProfilerModel::DescribeSpan(int32 Index) const
    {
        if (Index < 0 || Index >= SpanCount)
        {
            return {};
        }
        const FProfilerSpan& Span = Spans[static_cast<size_t>(Index)];
        if (Span.CpuMaxMs <= 0.0f && Span.GpuMaxMs <= 0.0f)
        {
            return FARO_TEXT("Rendimiento", "TramoVacio", "Sin datos").ToString();
        }
        FString Text = Snapshot.GpuFrames > 0 ? FormatText(FARO_TEXT("Rendimiento", "Tramo", "CPU {} milisegundos, GPU {}"), FormatMs(Span.CpuMaxMs), FormatMs(Span.GpuMaxMs))
                                              : FormatText(FARO_TEXT("Rendimiento", "TramoCpu", "CPU {} milisegundos"), FormatMs(Span.CpuMaxMs));
        if (std::max(Span.CpuMaxMs, Span.GpuMaxMs) > TargetMs)
        {
            Text = Text + FARO_TEXT("Rendimiento", "TramoLento", ", por encima del objetivo").ToString();
        }
        return Text;
    }

    FString FProfilerModel::BuildSummary() const
    {
        if (!HasData())
        {
            return FARO_TEXT("Rendimiento", "SinDatos", "Todavía no hay medidas. Juega o simula en el editor, o mueve la vista 3D, y aparecerán aquí.").ToString();
        }
        std::vector<FString> Parts;
        // Las medias pueden ir bien y notarse tirones: se miran las dos cosas.
        const float Average = std::max(Snapshot.CpuAverageMs, Snapshot.GpuAverageMs);
        const float Maximum = std::max(Snapshot.CpuMaxMs, Snapshot.GpuMaxMs);
        Parts.push_back((Average > TargetMs   ? FARO_TEXT("Rendimiento", "VeredictoLento", "No llega a 60 fotogramas por segundo.")
                         : Maximum > TargetMs ? FARO_TEXT("Rendimiento", "VeredictoTirones", "Llega a 60 fotogramas por segundo, con algún tirón.")
                                              : FARO_TEXT("Rendimiento", "VeredictoBien", "Llega a 60 fotogramas por segundo sin tirones."))
                            .ToString());
        Parts.push_back(FormatText(FARO_TEXT("Rendimiento", "ResumenCpu", "CPU: {} milisegundos de media y {} como máximo."), FormatMs(Snapshot.CpuAverageMs),
                                   FormatMs(Snapshot.CpuMaxMs)));
        Parts.push_back(Snapshot.GpuFrames > 0 ? FormatText(FARO_TEXT("Rendimiento", "ResumenGpu", "GPU: {} milisegundos de media y {} como máximo."),
                                                            FormatMs(Snapshot.GpuAverageMs), FormatMs(Snapshot.GpuMaxMs))
                                               : FARO_TEXT("Rendimiento", "SinGpu", "La GPU no da tiempos.").ToString());
        // Lo que más ocupa de lo que se puede mejorar: esperar a la pantalla no es un problema.
        const FProfilerRow* Heaviest = nullptr;
        for (const FProfilerRow& Row : Rows)
        {
            if (Row.Track != EProfileTrack::Present && Row.Track != EProfileTrack::Other && (Heaviest == nullptr || Row.Stats.AverageMs > Heaviest->Stats.AverageMs))
            {
                Heaviest = &Row;
            }
        }
        if (Heaviest != nullptr && Heaviest->Stats.AverageMs > 0.0f)
        {
            Parts.push_back(FormatText(FARO_TEXT("Rendimiento", "ResumenMayor", "Lo que más ocupa: {}, en la {}, {} milisegundos."), GetProfileTrackName(Heaviest->Track),
                                       IsGpuTrack(Heaviest->Track) ? "GPU" : "CPU", FormatMs(Heaviest->Stats.AverageMs)));
        }
        if (Snapshot.FramesPerSecond > 0.0f)
        {
            Parts.push_back(FormatText(FARO_TEXT("Rendimiento", "ResumenFps", "Ritmo real: {} fotogramas por segundo."), FormatNumber(Snapshot.FramesPerSecond, false)));
        }
        Parts.push_back(FormatText(FARO_TEXT("Rendimiento", "ResumenMuestra", "Medido en los últimos {} fotogramas."), Snapshot.CpuFrames));
        return FString::Join(Parts, " ");
    }

    FString FProfilerModel::BuildReport() const
    {
        std::vector<FString> Lines = {BuildSummary()};
        for (int32 Row = -1; Row < static_cast<int32>(Rows.size()); ++Row)
        {
            std::vector<FString> Cells;
            for (int32 Column = 0; Column < ColumnCount; ++Column)
            {
                Cells.push_back(Row < 0 ? GetColumnTitle(Column) : GetCell(Rows[static_cast<size_t>(Row)], Column));
            }
            Lines.push_back(FString::Join(Cells, "\t"));
        }
        return FString::Join(Lines, "\r\n");
    }
}
