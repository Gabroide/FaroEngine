// GpuProfiler.h — cuánto tarda la GPU en cada pasada (etapa 15A).
//
// La GPU trabaja en diferido: preguntar "¿cuánto ha tardado?" justo después de dibujar obligaría a esperarla y
// falsearía la medida. Por eso las marcas de tiempo se leen fotogramas después, sin bloquear. Si aún no están, se deja
// de medir ese fotograma en vez de esperar.
//
// Uso, dentro de un fotograma:  Begin → dibujar sombras → Mark(GpuShadows) → dibujar escena → Mark(GpuScene) → End.
// Cada marca cierra la pasada que acaba de terminar.
#pragma once

#include <array>

#include "Profiler.h"
#include "RenderDevice.h"

namespace Faro::Renderer
{
    class FGpuProfiler
    {
    public:
        // Sin contadores (algún controlador no los tiene) devuelve false, y lo demás no hace nada.
        bool Initialize(ID3D11Device* Device);
        void Release();

        void Begin(ID3D11DeviceContext* Context);
        void Mark(ID3D11DeviceContext* Context, EProfileTrack FinishedPass);
        void End(ID3D11DeviceContext* Context);

    private:
        static constexpr size_t PassCount = ProfileTrackCount - FirstGpuTrack;
        // Los fotogramas que la GPU puede llevar de retraso, y uno más.
        static constexpr size_t FrameCount = 5;

        struct FFrame
        {
            TComPtr<ID3D11Query> Disjoint; // si la frecuencia del reloj cambió a mitad, las marcas no valen
            std::array<TComPtr<ID3D11Query>, PassCount + 1> Stamps;
            std::array<EProfileTrack, PassCount> Passes{};
            size_t PassesUsed = 0;
            bool bPending = false;
        };

        void Collect(ID3D11DeviceContext* Context);

        std::array<FFrame, FrameCount> Frames;
        size_t WriteIndex = 0;
        size_t ReadIndex = 0;
        bool bReady = false;
        bool bMeasuring = false;
    };
}
