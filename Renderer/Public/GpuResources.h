// GpuResources.h — recursos de GPU encapsulados: búferes, texturas, samplers, render targets
// y estados de la tubería.
//
// Cada clase es dueña de sus objetos COM (TComPtr) y los suelta en Release() o al destruirse.
// Ninguna guarda puntero al FRenderDevice: reciben el ID3D11Device/Context en cada llamada,
// así no hay referencias colgantes cuando el dispositivo se recrea tras una pérdida.
#pragma once

#include "Containers/Array.h"
#include "Math/Color.h"
#include "RenderDevice.h"

namespace Faro::Renderer
{
    enum class EBufferUsage : uint8
    {
        Vertex,
        Index,    // índices de 16 bits
        Constant, // siempre dinámico; tamaño redondeado a múltiplos de 16 bytes
    };

    class FGpuBuffer
    {
    public:
        // Stride: bytes por elemento (vértice o índice). Initial puede ser nulo si bDynamic.
        bool Create(ID3D11Device* Device, EBufferUsage InUsage, uint32 ByteSize, const void* Initial, uint32 InStride = 0,
                    bool bDynamic = false);
        void Release() noexcept { Buffer.Reset(); }
        // Sustituye el contenido entero (solo búferes dinámicos).
        bool Update(ID3D11DeviceContext* Context, const void* Data, uint32 Size);

        [[nodiscard]] ID3D11Buffer* Get() const noexcept { return Buffer.Get(); }
        [[nodiscard]] uint32 GetStride() const noexcept { return Stride; }
        [[nodiscard]] uint32 GetCount() const noexcept { return Stride != 0 ? ByteSizeValue / Stride : 0; }
        [[nodiscard]] bool IsValid() const noexcept { return Buffer != nullptr; }

    private:
        TComPtr<ID3D11Buffer> Buffer;
        uint32 Stride = 0;
        uint32 ByteSizeValue = 0;
    };

    // Textura 2D inmutable RGBA de 8 bits por canal, legible desde los shaders.
    class FTexture2D
    {
    public:
        // Pixels: Width*Height valores 0xAABBGGRR (orden de bytes R, G, B, A en memoria).
        bool Create(ID3D11Device* Device, uint32 Width, uint32 Height, const uint32* Pixels);
        void Release() noexcept
        {
            View.Reset();
            Texture.Reset();
        }
        [[nodiscard]] ID3D11ShaderResourceView* GetView() const noexcept { return View.Get(); }

    private:
        TComPtr<ID3D11Texture2D> Texture;
        TComPtr<ID3D11ShaderResourceView> View;
    };

    enum class ESamplerFilter : uint8
    {
        Point,
        Linear,
        Anisotropic,
    };
    enum class ESamplerAddress : uint8
    {
        Wrap,
        Clamp,
    };

    class FSampler
    {
    public:
        bool Create(ID3D11Device* Device, ESamplerFilter Filter, ESamplerAddress Address);
        void Release() noexcept { State.Reset(); }
        [[nodiscard]] ID3D11SamplerState* Get() const noexcept { return State.Get(); }

    private:
        TComPtr<ID3D11SamplerState> State;
    };

    // Destino de dibujo: color (+ profundidad opcional). Sirve igual para el búfer de una swap
    // chain que para una textura fuera de pantalla (pruebas, futuras capturas).
    class FRenderTarget
    {
    public:
        // Fuera de pantalla, BGRA 8 bits (el mismo formato que la swap chain).
        bool Create(ID3D11Device* Device, uint32 InWidth, uint32 InHeight, bool bWithDepth);
        // Sobre una textura existente (el búfer trasero de la swap chain).
        bool CreateFromTexture(ID3D11Device* Device, ID3D11Texture2D* InTexture, bool bWithDepth);
        void Release() noexcept;

        // Lo fija como destino y ajusta el viewport a su tamaño completo.
        void Bind(ID3D11DeviceContext* Context) const;
        void Clear(ID3D11DeviceContext* Context, const FLinearColor& Color) const;
        // Copia el color a la CPU (lento: pruebas y capturas). Devuelve false si falla.
        bool ReadPixels(ID3D11Device* Device, ID3D11DeviceContext* Context, TArray<FColor>& OutPixels) const;

        [[nodiscard]] uint32 GetWidth() const noexcept { return Width; }
        [[nodiscard]] uint32 GetHeight() const noexcept { return Height; }
        [[nodiscard]] bool IsValid() const noexcept { return ColorView != nullptr; }

    private:
        bool CreateDepth(ID3D11Device* Device);

        TComPtr<ID3D11Texture2D> ColorTexture;
        TComPtr<ID3D11RenderTargetView> ColorView;
        TComPtr<ID3D11Texture2D> DepthTexture;
        TComPtr<ID3D11DepthStencilView> DepthView;
        uint32 Width = 0;
        uint32 Height = 0;
    };

    enum class ECullMode : uint8
    {
        None,
        Back,
        Front,
    };
    enum class EBlendMode : uint8
    {
        Opaque,
        Alpha,
    };

    struct FPipelineStateDesc
    {
        ECullMode Cull = ECullMode::Back;
        EBlendMode Blend = EBlendMode::Opaque;
        bool bWireframe = false;
        bool bDepthTest = true;
        bool bDepthWrite = true;
    };

    // Rasterizador + mezcla + profundidad en un solo objeto, para fijarlos juntos.
    class FPipelineState
    {
    public:
        bool Create(ID3D11Device* Device, const FPipelineStateDesc& Desc);
        void Release() noexcept;
        void Bind(ID3D11DeviceContext* Context) const;

    private:
        TComPtr<ID3D11RasterizerState> Rasterizer;
        TComPtr<ID3D11BlendState> Blend;
        TComPtr<ID3D11DepthStencilState> Depth;
    };
}
