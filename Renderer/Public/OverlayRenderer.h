// OverlayRenderer.h — dibujo de la superposición del editor (etapa 06A).
//
// Recibe triángulos ya construidos en la CPU (gizmos, caja de selección, recuadro de arrastre)
// y los dibuja encima de la escena, sin profundidad: un gizmo detrás de una pared tiene que
// seguir viéndose y pudiéndose agarrar. Quien construye la geometría (el editor) decide colores,
// grosores y formas; aquí solo se sube a la GPU y se dibuja. Así la lógica de los gizmos se
// prueba sin GPU y el renderer no sabe nada de edición.
#pragma once

#include "Containers/Array.h"
#include "GpuResources.h"
#include "Math/FaroMath.h"
#include "ShaderLibrary.h"

namespace Faro::Renderer
{
    // Vértice de la superposición: posición (mundo o pantalla normalizada) y color RGBA lineal
    // tal cual se escribirá (la swap chain no es sRGB: mismos valores que GDI).
    struct FOverlayVertex
    {
        float Position[3];
        float Color[4];
    };
    static_assert(sizeof(FOverlayVertex) == 28, "FOverlayVertex debe medir 28 bytes (formato de Overlay.hlsl).");

    // Una tanda: triángulos y la matriz que los lleva a recorte (vista-proyección o identidad).
    struct FOverlayBatch
    {
        TArray<FOverlayVertex> Triangles; // de tres en tres
        FMatrix44 Transform;
    };

    class FOverlayRenderer
    {
    public:
        FOverlayRenderer() = default;
        ~FOverlayRenderer() { Release(); }
        FOverlayRenderer(const FOverlayRenderer&) = delete;
        FOverlayRenderer& operator=(const FOverlayRenderer&) = delete;

        bool Initialize(FRenderDevice& Device, FShaderLibrary& Shaders);
        void Release() noexcept;
        [[nodiscard]] bool IsValid() const noexcept { return Program != nullptr && Constants.IsValid(); }

        // Dibuja en el destino ya fijado. El búfer de vértices crece si hace falta (nunca encoge:
        // la superposición mide parecido de un fotograma a otro).
        void Render(ID3D11Device* Device, ID3D11DeviceContext* Context, const FOverlayBatch& Batch);

    private:
        FShaderProgram* Program = nullptr;
        FGpuBuffer Constants;
        FGpuBuffer Vertices;
        uint32 VertexCapacity = 0;
        FPipelineState State;
    };
}
