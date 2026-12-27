// Profiler.h — perfilador de CPU y GPU por sistema (etapa 15A).
//
// Uso:
//   FProfileFrameScope Frame;                          // una vez por vuelta del bucle principal
//   FARO_PROFILE_SCOPE(EProfileTrack::Physics);        // hasta el final del bloque
//
// Decisiones:
//   - Tiempo EXCLUSIVO: lo que mide un ámbito anidado se descuenta de quien lo contiene. Así los sistemas suman el
//     fotograma y los porcentajes se entienden sin ver un árbol: "Física, 40 %" no incluye nada de otro sistema.
//   - Lo que nadie mide sale como "Otros": el hueco se dice, no se esconde.
//   - Solo se mide el hilo que abre los fotogramas. Los ámbitos de otros hilos no hacen nada (y no necesitan cerrojos).
//   - La GPU va por su cuenta: sus tiempos llegan varios fotogramas tarde (ver Renderer/GpuProfiler.h), así que
//     tiene su propio historial.
#pragma once

#include <array>

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "String/Text.h"

namespace Faro
{
    enum class EProfileTrack : uint8
    {
        // CPU
        Gameplay,
        Physics,
        Animation,
        Particles,
        Audio,
        UI,
        Render,
        GarbageCollection,
        Present, // esperar a la pantalla: no es trabajo, pero ocupa el hilo
        Other,   // lo que ningún ámbito mide; se calcula al cerrar el fotograma
        // GPU
        GpuShadows,
        GpuScene,
        GpuParticles,
        GpuOverlay,
        GpuUI,
        GpuPostProcess,
        Count
    };

    inline constexpr size_t ProfileTrackCount = static_cast<size_t>(EProfileTrack::Count);
    inline constexpr size_t FirstGpuTrack = static_cast<size_t>(EProfileTrack::GpuShadows);

    [[nodiscard]] constexpr bool IsGpuTrack(EProfileTrack Track) noexcept { return static_cast<size_t>(Track) >= FirstGpuTrack; }
    [[nodiscard]] FText GetProfileTrackName(EProfileTrack Track);

    using FProfileTimes = std::array<float, ProfileTrackCount>; // milisegundos

    struct FProfileFrame
    {
        float WorkMs = 0.0f;     // de principio a fin del fotograma, con la espera a la pantalla
        float IntervalMs = 0.0f; // desde el principio del anterior; 0 si no iba seguido
        FProfileTimes Times{};
    };

    struct FProfileTrackStats
    {
        float LastMs = 0.0f;
        float AverageMs = 0.0f;
        float MaxMs = 0.0f;
        float Percent = 0.0f; // de la media del fotograma (de CPU o de GPU, según la pista)
    };

    struct FProfileSnapshot
    {
        int32 CpuFrames = 0;
        int32 GpuFrames = 0; // 0: la GPU no da tiempos (o aún no han llegado)
        float CpuAverageMs = 0.0f; // sin la espera a la pantalla
        float CpuMaxMs = 0.0f;
        float GpuAverageMs = 0.0f;
        float GpuMaxMs = 0.0f;
        float FramesPerSecond = 0.0f; // 0 si no se dibuja sin parar
        std::array<FProfileTrackStats, ProfileTrackCount> Tracks{};
        TArray<float> CpuHistory; // del más antiguo al más reciente, sin la espera a la pantalla
        TArray<float> GpuHistory;
    };

    class FProfiler
    {
    public:
        // Cuatro segundos a 60 FPS: bastante para una media estable y corto para ver el efecto de un cambio.
        static constexpr int32 HistoryLength = 240;

        [[nodiscard]] static FProfiler& Get();

        // Apagado (de serie), un ámbito cuesta una comparación.
        void SetEnabled(bool bInEnabled);
        [[nodiscard]] bool IsEnabled() const noexcept { return bEnabled; }
        void Reset();

        // Devuelve si lo ha abierto: dentro de otro fotograma (un bucle modal) no hace nada.
        bool BeginFrame();
        // Un fotograma en el que ni se jugó ni se dibujó no se guarda: el editor en reposo da vueltas sin trabajo, y
        // bajaría las medias.
        void EndFrame();
        void AddGpuFrame(const FProfileTimes& Times);

        [[nodiscard]] FProfileSnapshot TakeSnapshot() const;
        // Sube con cada fotograma guardado: para saber si hay algo nuevo que mostrar.
        [[nodiscard]] uint64 GetRevision() const noexcept { return Revision; }

    private:
        friend class FProfileScope;
        FProfiler() = default;

        // Anillo: se llena y luego pisa lo más antiguo.
        template <typename T>
        struct TRing
        {
            std::array<T, HistoryLength> Items{};
            int32 Next = 0;
            int32 Num = 0;
            void Add(const T& Item)
            {
                Items[static_cast<size_t>(Next)] = Item;
                Next = (Next + 1) % HistoryLength;
                Num = Num < HistoryLength ? Num + 1 : HistoryLength;
            }
            // 0 es el más antiguo.
            [[nodiscard]] const T& At(int32 Index) const { return Items[static_cast<size_t>((Next - Num + Index + HistoryLength) % HistoryLength)]; }
        };

        bool bEnabled = false;
        bool bInFrame = false;
        uint32 FrameThread = 0;
        double FrameStart = 0.0;
        double PreviousStart = 0.0;
        FProfileFrame Current;
        class FProfileScope* OpenScope = nullptr;
        TRing<FProfileFrame> Cpu;
        TRing<FProfileTimes> Gpu;
        uint64 Revision = 0;
    };

    class FProfileFrameScope
    {
    public:
        FProfileFrameScope() : bOpened(FProfiler::Get().BeginFrame()) {}
        ~FProfileFrameScope()
        {
            if (bOpened)
            {
                FProfiler::Get().EndFrame();
            }
        }
        FProfileFrameScope(const FProfileFrameScope&) = delete;
        FProfileFrameScope& operator=(const FProfileFrameScope&) = delete;

    private:
        bool bOpened;
    };

    class FProfileScope
    {
    public:
        explicit FProfileScope(EProfileTrack InTrack);
        ~FProfileScope();
        FProfileScope(const FProfileScope&) = delete;
        FProfileScope& operator=(const FProfileScope&) = delete;

    private:
        EProfileTrack Track;
        bool bActive = false;
        double Start = 0.0;
        double ChildSeconds = 0.0;
        FProfileScope* Parent = nullptr;
    };
}

#define FARO_PROFILE_JOIN2(A, B) A##B
#define FARO_PROFILE_JOIN(A, B) FARO_PROFILE_JOIN2(A, B)
#define FARO_PROFILE_SCOPE(Track) const ::Faro::FProfileScope FARO_PROFILE_JOIN(ProfileScope, __LINE__)(Track)
