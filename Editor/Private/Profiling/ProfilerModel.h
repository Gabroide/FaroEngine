// ProfilerModel.h — lo que enseña el panel Rendimiento, sin ventanas (etapa 15A). También en Tests.
//
// El perfilador da números (Core/Profiler.h); aquí se vuelven filas ordenadas, frases y tramos. Las frases dicen primero
// la conclusión ("va sobrado", "no llega") y luego las cifras: oír una tabla entera para saber si algo va mal es lento.
#pragma once

#include "Containers/Array.h"
#include "Profiler.h"
#include "String/FaroString.h"

namespace Faro::Editor
{
    enum class EProfilerSort : uint8
    {
        System, // CPU y luego GPU, en el orden en que ocurren
        Average,
        Maximum,
    };

    struct FProfilerRow
    {
        EProfileTrack Track = EProfileTrack::Gameplay;
        FProfileTrackStats Stats;
    };

    // Unos cuantos fotogramas seguidos, juntos: 240 barras no se pueden ni recorrer con las flechas ni acertar con el ratón.
    struct FProfilerSpan
    {
        float CpuMaxMs = 0.0f;
        float GpuMaxMs = 0.0f;
    };

    class FProfilerModel
    {
    public:
        static constexpr int32 SpanCount = 24;
        static constexpr float TargetMs = 1000.0f / 60.0f; // lo que dura un fotograma a 60 por segundo

        void SetSnapshot(FProfileSnapshot InSnapshot);
        void SetSort(EProfilerSort InSort);
        [[nodiscard]] EProfilerSort GetSort() const noexcept { return Sort; }

        [[nodiscard]] bool HasData() const noexcept { return Snapshot.CpuFrames > 0; }
        [[nodiscard]] const TArray<FProfilerRow>& GetRows() const noexcept { return Rows; }
        // Del más antiguo al más reciente. Siempre SpanCount, a cero los que aún no tienen datos.
        [[nodiscard]] const TArray<FProfilerSpan>& GetSpans() const noexcept { return Spans; }
        // Tope de la gráfica: nunca menos que el objetivo, para que su línea se vea siempre.
        [[nodiscard]] float GetScaleMs() const;

        // Una celda: 0 sistema, 1 dónde (CPU o GPU), 2 media, 3 máximo, 4 último, 5 porcentaje.
        static constexpr int32 ColumnCount = 6;
        [[nodiscard]] static FString GetColumnTitle(int32 Column);
        [[nodiscard]] FString GetCell(const FProfilerRow& Row, int32 Column) const;

        [[nodiscard]] FString DescribeSpan(int32 Index) const;
        [[nodiscard]] FString BuildSummary() const;
        // Para pegarlo en un correo o un informe: el resumen y la tabla con tabuladores.
        [[nodiscard]] FString BuildReport() const;

        [[nodiscard]] static FString FormatMs(float Milliseconds);

    private:
        void Rebuild();

        FProfileSnapshot Snapshot;
        EProfilerSort Sort = EProfilerSort::System;
        TArray<FProfilerRow> Rows;
        TArray<FProfilerSpan> Spans = TArray<FProfilerSpan>(SpanCount);
    };
}
