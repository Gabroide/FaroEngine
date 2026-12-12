// ShadowMap.h — mapa de sombras de la luz direccional (etapa 04C).
//
// Cómo funciona una sombra con shadow map, en dos pasadas:
//   1. Se dibuja la escena desde la luz guardando solo la profundidad (la distancia a la luz del
//      primer objeto en cada texel). Es una textura de profundidad, sin color.
//   2. Al dibujar la escena normal, cada píxel se lleva al espacio de la luz y se compara su
//      profundidad con la guardada: si es mayor, algo se interpone entre él y la luz → sombra.
//
// La comparación la hace el hardware con un sampler de comparación (SampleCmpLevelZero), que
// además filtra entre 4 texels; el shader toma 3×3 muestras (PCF) para que el borde no se vea
// escalonado. Formato R32_TYPELESS: la misma memoria se ve como profundidad D32_FLOAT al
// escribirla y como R32_FLOAT al leerla.
#pragma once

#include "GpuResources.h"

namespace Faro::Renderer
{
    class FShadowMap
    {
    public:
        // 2048² basta para un objeto de cerca y cuesta poco (16 MB; una pasada solo de profundidad).
        static constexpr uint32 DefaultSize = 2048;
        // Registro del shader donde se lee (t4: los cuatro anteriores son del material).
        static constexpr uint32 ShaderSlot = 4;
        static constexpr uint32 SamplerSlot = 1;

        bool Create(ID3D11Device* Device, uint32 InSize = DefaultSize);
        void Release() noexcept;
        [[nodiscard]] bool IsValid() const noexcept { return DepthView != nullptr && ShaderView != nullptr; }

        // Deja la textura lista para escribir: la quita de los shaders (no puede estar a la vez
        // como entrada y como destino), la fija como profundidad sin color y la borra.
        void BeginRender(ID3D11DeviceContext* Context) const;
        // La fija como textura legible en el píxel shader, con su sampler de comparación.
        void BindForReading(ID3D11DeviceContext* Context) const;
        static void UnbindFromShaders(ID3D11DeviceContext* Context);

        [[nodiscard]] uint32 GetSize() const noexcept { return Size; }
        [[nodiscard]] ID3D11ShaderResourceView* GetShaderView() const noexcept { return ShaderView.Get(); }

    private:
        uint32 Size = 0;
        TComPtr<ID3D11Texture2D> Texture;
        TComPtr<ID3D11DepthStencilView> DepthView;
        TComPtr<ID3D11ShaderResourceView> ShaderView;
        TComPtr<ID3D11SamplerState> CompareSampler;
    };
}
