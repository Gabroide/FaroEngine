// PickingPass.h — selección con el ratón mediante un búfer de identificadores (etapa 06A).
//
// Por qué un búfer de identificadores y no rayos contra cajas: lo que se selecciona es
// exactamente lo que se ve bajo el puntero, con la forma real de la malla y respetando qué
// tapa a qué. Un rayo contra la caja de un faro "acertaría" en el aire de al lado de la torre.
//
// Cómo funciona: cada instancia se dibuja con su número (índice + 1) en una textura R32_UINT
// con profundidad, del mismo tamaño que la vista y con la misma cámara. Después se copia a la
// CPU solo el rectángulo que interesa (un píxel para un clic, el recuadro para una selección
// por área) y se reúnen los números distintos que aparecen. Solo se dibuja cuando se hace
// clic, no en cada fotograma: el coste de esperar a la GPU se paga una vez por clic.
#pragma once

#include "Containers/Array.h"
#include "GpuResources.h"
#include "Math/FaroMath.h"
#include "ShaderLibrary.h"
#include "StaticMesh.h"

namespace Faro::Renderer
{
    // Rectángulo en píxeles de la vista, [Left, Right) × [Top, Bottom).
    struct FPickRect
    {
        uint32 Left = 0;
        uint32 Top = 0;
        uint32 Right = 0;
        uint32 Bottom = 0;
    };

    class FPickingPass
    {
    public:
        FPickingPass() = default;
        ~FPickingPass() { Release(); }
        FPickingPass(const FPickingPass&) = delete;
        FPickingPass& operator=(const FPickingPass&) = delete;

        bool Initialize(FRenderDevice& Device, FShaderLibrary& Shaders);
        void Release() noexcept;
        [[nodiscard]] bool IsValid() const noexcept { return Program != nullptr && Constants.IsValid(); }

        // Dibuja Meshes[i] en Worlds[i] (misma longitud) con la vista-proyección dada en
        // un búfer de Width × Height y devuelve, sin repetir y en orden creciente, los índices de
        // las instancias visibles dentro de Rect (recortado a la vista). false si algo falla.
        bool Pick(ID3D11Device* Device, ID3D11DeviceContext* Context, const TArray<const FStaticMesh*>& Meshes,
                  const TArray<FMatrix44>& Worlds, const FMatrix44& ViewProjection, uint32 Width, uint32 Height, FPickRect Rect, TArray<uint32>& OutIndices);

    private:
        bool EnsureTargets(ID3D11Device* Device, uint32 Width, uint32 Height);

        FShaderProgram* Program = nullptr;
        FGpuBuffer Constants;
        FPipelineState State;
        TComPtr<ID3D11Texture2D> IdTexture;
        TComPtr<ID3D11RenderTargetView> IdView;
        TComPtr<ID3D11Texture2D> DepthTexture;
        TComPtr<ID3D11DepthStencilView> DepthView;
        uint32 TargetWidth = 0;
        uint32 TargetHeight = 0;
    };
}
