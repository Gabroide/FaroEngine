// GpuResources.cpp — implementación de los recursos de GPU (ver GpuResources.h).
#include "GpuResources.h"

#include <cstring>

#include "RendererModule.h"

namespace Faro::Renderer
{
    // ------------------------------------------------------------------ FGpuBuffer
    bool FGpuBuffer::Create(ID3D11Device* Device, EBufferUsage InUsage, uint32 ByteSize, const void* Initial, uint32 InStride,
                            bool bDynamic)
    {
        Release();
        if (Device == nullptr || ByteSize == 0)
        {
            return false;
        }
        D3D11_BUFFER_DESC Desc = {};
        switch (InUsage)
        {
        case EBufferUsage::Vertex:
            Desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            break;
        case EBufferUsage::Index:
            Desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
            break;
        case EBufferUsage::Constant:
            Desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            ByteSize = (ByteSize + 15u) & ~15u; // D3D11 exige múltiplos de 16
            bDynamic = true;                    // se reescriben cada fotograma
            break;
        }
        Desc.ByteWidth = ByteSize;
        // Inmutable si no cambia nunca: el controlador puede ponerlo en la memoria más rápida.
        Desc.Usage = bDynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE;
        Desc.CPUAccessFlags = bDynamic ? D3D11_CPU_ACCESS_WRITE : 0;
        if (!bDynamic && Initial == nullptr)
        {
            return false; // un búfer inmutable sin datos no sirve de nada
        }
        D3D11_SUBRESOURCE_DATA Data = {};
        Data.pSysMem = Initial;
        if (FAILED(Device->CreateBuffer(&Desc, Initial != nullptr ? &Data : nullptr, &Buffer)))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo crear un búfer de GPU de {} bytes.", ByteSize);
            return false;
        }
        Stride = InStride;
        ByteSizeValue = ByteSize;
        return true;
    }

    bool FGpuBuffer::Update(ID3D11DeviceContext* Context, const void* Data, uint32 Size)
    {
        if (Buffer == nullptr || Context == nullptr || Size > ByteSizeValue)
        {
            return false;
        }
        // WRITE_DISCARD: la GPU puede seguir leyendo la versión anterior mientras escribimos otra.
        D3D11_MAPPED_SUBRESOURCE Mapped = {};
        if (FAILED(Context->Map(Buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped)))
        {
            return false;
        }
        std::memcpy(Mapped.pData, Data, Size);
        Context->Unmap(Buffer.Get(), 0);
        return true;
    }

    // ------------------------------------------------------------------ FTexture2D
    bool FTexture2D::Create(ID3D11Device* Device, uint32 Width, uint32 Height, const uint32* Pixels)
    {
        if (Width == 0 || Height == 0 || Pixels == nullptr)
        {
            Release();
            return false;
        }
        return Create(Device, FTextureData::MakeRGBA8(Width, Height, Pixels));
    }

    bool FTexture2D::Create(ID3D11Device* Device, const FTextureData& Data)
    {
        Release();
        if (Device == nullptr || !Data.IsValid())
        {
            return false;
        }
        DXGI_FORMAT Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        switch (Data.Format)
        {
        case ETextureFormat::RGBA8:
            Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            break;
        case ETextureFormat::BC1:
            Format = DXGI_FORMAT_BC1_UNORM;
            break;
        case ETextureFormat::BC2:
            Format = DXGI_FORMAT_BC2_UNORM;
            break;
        case ETextureFormat::BC3:
            Format = DXGI_FORMAT_BC3_UNORM;
            break;
        case ETextureFormat::BC4:
            Format = DXGI_FORMAT_BC4_UNORM;
            break;
        case ETextureFormat::BC5:
            Format = DXGI_FORMAT_BC5_UNORM;
            break;
        case ETextureFormat::BC7:
            Format = DXGI_FORMAT_BC7_UNORM;
            break;
        }
        // Los comprimidos exigen que el nivel 0 sea múltiplo de 4 (un bloque son 4×4 píxeles).
        if (IsCompressed(Data.Format) && (Data.GetWidth() % 4 != 0 || Data.GetHeight() % 4 != 0))
        {
            FARO_LOG(LogRenderer, Error, "Una textura {} de {}×{} no es múltiplo de 4.", GetFormatName(Data.Format), Data.GetWidth(),
                     Data.GetHeight());
            return false;
        }
        D3D11_TEXTURE2D_DESC Desc = {};
        Desc.Width = Data.GetWidth();
        Desc.Height = Data.GetHeight();
        Desc.MipLevels = static_cast<UINT>(Data.Mips.size());
        Desc.ArraySize = 1;
        Desc.Format = Format;
        Desc.SampleDesc.Count = 1;
        Desc.Usage = D3D11_USAGE_IMMUTABLE;
        Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        TArray<D3D11_SUBRESOURCE_DATA> Levels(Data.Mips.size());
        for (size_t Level = 0; Level < Data.Mips.size(); ++Level)
        {
            Levels[Level].pSysMem = Data.Mips[Level].Bytes.data();
            Levels[Level].SysMemPitch = Data.Mips[Level].RowPitch;
        }
        if (FAILED(Device->CreateTexture2D(&Desc, Levels.data(), &Texture)) ||
            FAILED(Device->CreateShaderResourceView(Texture.Get(), nullptr, &View)))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo crear una textura {} de {}×{}.", GetFormatName(Data.Format), Data.GetWidth(),
                     Data.GetHeight());
            Release();
            return false;
        }
        MipCount = Desc.MipLevels;
        return true;
    }

    // ------------------------------------------------------------------ FSampler
    bool FSampler::Create(ID3D11Device* Device, ESamplerFilter Filter, ESamplerAddress Address)
    {
        Release();
        if (Device == nullptr)
        {
            return false;
        }
        D3D11_SAMPLER_DESC Desc = {};
        Desc.Filter = Filter == ESamplerFilter::Point    ? D3D11_FILTER_MIN_MAG_MIP_POINT
                      : Filter == ESamplerFilter::Linear ? D3D11_FILTER_MIN_MAG_MIP_LINEAR
                                                         : D3D11_FILTER_ANISOTROPIC;
        const D3D11_TEXTURE_ADDRESS_MODE Mode = Address == ESamplerAddress::Wrap ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
        Desc.AddressU = Mode;
        Desc.AddressV = Mode;
        Desc.AddressW = Mode;
        Desc.MaxAnisotropy = Filter == ESamplerFilter::Anisotropic ? 8u : 1u;
        Desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        Desc.MaxLOD = D3D11_FLOAT32_MAX;
        return SUCCEEDED(Device->CreateSamplerState(&Desc, &State));
    }

    // ------------------------------------------------------------------ FRenderTarget
    bool FRenderTarget::Create(ID3D11Device* Device, uint32 InWidth, uint32 InHeight, bool bWithDepth)
    {
        Release();
        if (Device == nullptr || InWidth == 0 || InHeight == 0)
        {
            return false;
        }
        D3D11_TEXTURE2D_DESC Desc = {};
        Desc.Width = InWidth;
        Desc.Height = InHeight;
        Desc.MipLevels = 1;
        Desc.ArraySize = 1;
        Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        Desc.SampleDesc.Count = 1;
        Desc.Usage = D3D11_USAGE_DEFAULT;
        Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        TComPtr<ID3D11Texture2D> Texture;
        if (FAILED(Device->CreateTexture2D(&Desc, nullptr, &Texture)))
        {
            return false;
        }
        return CreateFromTexture(Device, Texture.Get(), bWithDepth);
    }

    bool FRenderTarget::CreateFromTexture(ID3D11Device* Device, ID3D11Texture2D* InTexture, bool bWithDepth)
    {
        Release();
        if (Device == nullptr || InTexture == nullptr)
        {
            return false;
        }
        ColorTexture = InTexture;
        D3D11_TEXTURE2D_DESC Desc = {};
        InTexture->GetDesc(&Desc);
        Width = Desc.Width;
        Height = Desc.Height;
        const bool bReadable = (Desc.BindFlags & D3D11_BIND_SHADER_RESOURCE) != 0;
        if (FAILED(Device->CreateRenderTargetView(InTexture, nullptr, &ColorView)) ||
            (bReadable && FAILED(Device->CreateShaderResourceView(InTexture, nullptr, &ShaderView))) || (bWithDepth && !CreateDepth(Device)))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo crear un destino de dibujo de {}×{}.", Width, Height);
            Release();
            return false;
        }
        return true;
    }

    bool FRenderTarget::CreateDepth(ID3D11Device* Device)
    {
        D3D11_TEXTURE2D_DESC Desc = {};
        Desc.Width = Width;
        Desc.Height = Height;
        Desc.MipLevels = 1;
        Desc.ArraySize = 1;
        Desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        Desc.SampleDesc.Count = 1;
        Desc.Usage = D3D11_USAGE_DEFAULT;
        Desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        return SUCCEEDED(Device->CreateTexture2D(&Desc, nullptr, &DepthTexture)) &&
               SUCCEEDED(Device->CreateDepthStencilView(DepthTexture.Get(), nullptr, &DepthView));
    }

    void FRenderTarget::Release() noexcept
    {
        DepthView.Reset();
        DepthTexture.Reset();
        ShaderView.Reset();
        ColorView.Reset();
        ColorTexture.Reset();
        Width = 0;
        Height = 0;
    }

    void FRenderTarget::Bind(ID3D11DeviceContext* Context) const
    {
        ID3D11RenderTargetView* Views[] = {ColorView.Get()};
        Context->OMSetRenderTargets(1, Views, DepthView.Get());
        D3D11_VIEWPORT Viewport = {};
        Viewport.Width = static_cast<float>(Width);
        Viewport.Height = static_cast<float>(Height);
        Viewport.MaxDepth = 1.0f;
        Context->RSSetViewports(1, &Viewport);
    }

    void FRenderTarget::Clear(ID3D11DeviceContext* Context, const FLinearColor& Color) const
    {
        const float Values[4] = {Color.R, Color.G, Color.B, Color.A};
        Context->ClearRenderTargetView(ColorView.Get(), Values);
        if (DepthView != nullptr)
        {
            Context->ClearDepthStencilView(DepthView.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        }
    }

    bool FRenderTarget::ReadPixels(ID3D11Device* Device, ID3D11DeviceContext* Context, TArray<FColor>& OutPixels) const
    {
        if (ColorTexture == nullptr)
        {
            return false;
        }
        // La GPU no deja leer un destino de dibujo: se copia a una textura "staging" legible.
        D3D11_TEXTURE2D_DESC Desc = {};
        ColorTexture->GetDesc(&Desc);
        Desc.Usage = D3D11_USAGE_STAGING;
        Desc.BindFlags = 0;
        Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Desc.MiscFlags = 0;
        TComPtr<ID3D11Texture2D> Staging;
        if (FAILED(Device->CreateTexture2D(&Desc, nullptr, &Staging)))
        {
            return false;
        }
        Context->CopyResource(Staging.Get(), ColorTexture.Get());
        D3D11_MAPPED_SUBRESOURCE Mapped = {};
        if (FAILED(Context->Map(Staging.Get(), 0, D3D11_MAP_READ, 0, &Mapped)))
        {
            return false;
        }
        // BGRA 8 bits = mismo orden de bytes que FColor; se copia fila a fila por el relleno (pitch).
        OutPixels.resize(static_cast<size_t>(Width) * Height);
        for (uint32 Row = 0; Row < Height; ++Row)
        {
            std::memcpy(&OutPixels[static_cast<size_t>(Row) * Width], static_cast<const uint8*>(Mapped.pData) + Row * Mapped.RowPitch,
                        static_cast<size_t>(Width) * 4);
        }
        Context->Unmap(Staging.Get(), 0);
        return true;
    }

    // ------------------------------------------------------------------ FPipelineState
    bool FPipelineState::Create(ID3D11Device* Device, const FPipelineStateDesc& Desc)
    {
        Release();
        if (Device == nullptr)
        {
            return false;
        }
        D3D11_RASTERIZER_DESC Raster = {};
        Raster.FillMode = Desc.bWireframe ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
        Raster.CullMode = Desc.Cull == ECullMode::None ? D3D11_CULL_NONE : Desc.Cull == ECullMode::Back ? D3D11_CULL_BACK : D3D11_CULL_FRONT;
        Raster.FrontCounterClockwise = FALSE; // cara delantera = vértices en sentido horario en pantalla
        Raster.DepthClipEnable = TRUE;
        Raster.DepthBias = Desc.DepthBias;
        Raster.SlopeScaledDepthBias = Desc.SlopeScaledDepthBias;

        D3D11_BLEND_DESC BlendDesc = {};
        D3D11_RENDER_TARGET_BLEND_DESC& Target = BlendDesc.RenderTarget[0];
        Target.BlendEnable = Desc.Blend != EBlendMode::Opaque;
        Target.SrcBlend = Desc.Blend == EBlendMode::Premultiplied ? D3D11_BLEND_ONE : D3D11_BLEND_SRC_ALPHA;
        Target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        Target.BlendOp = D3D11_BLEND_OP_ADD;
        Target.SrcBlendAlpha = D3D11_BLEND_ONE;
        Target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        Target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        Target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        D3D11_DEPTH_STENCIL_DESC DepthDesc = {};
        DepthDesc.DepthEnable = Desc.bDepthTest;
        DepthDesc.DepthWriteMask = Desc.bDepthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        DepthDesc.DepthFunc = D3D11_COMPARISON_LESS;

        if (FAILED(Device->CreateRasterizerState(&Raster, &Rasterizer)) || FAILED(Device->CreateBlendState(&BlendDesc, &Blend)) ||
            FAILED(Device->CreateDepthStencilState(&DepthDesc, &Depth)))
        {
            Release();
            return false;
        }
        return true;
    }

    void FPipelineState::Release() noexcept
    {
        Rasterizer.Reset();
        Blend.Reset();
        Depth.Reset();
    }

    void FPipelineState::Bind(ID3D11DeviceContext* Context) const
    {
        Context->RSSetState(Rasterizer.Get());
        Context->OMSetBlendState(Blend.Get(), nullptr, 0xFFFFFFFFu);
        Context->OMSetDepthStencilState(Depth.Get(), 0);
    }
}
