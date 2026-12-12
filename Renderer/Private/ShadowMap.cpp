// ShadowMap.cpp — textura de profundidad de la luz (ver ShadowMap.h).
#include "ShadowMap.h"

#include "RendererModule.h"

namespace Faro::Renderer
{
    bool FShadowMap::Create(ID3D11Device* Device, uint32 InSize)
    {
        Release();
        if (Device == nullptr || InSize == 0)
        {
            return false;
        }
        D3D11_TEXTURE2D_DESC Desc = {};
        Desc.Width = InSize;
        Desc.Height = InSize;
        Desc.MipLevels = 1;
        Desc.ArraySize = 1;
        Desc.Format = DXGI_FORMAT_R32_TYPELESS;
        Desc.SampleDesc.Count = 1;
        Desc.Usage = D3D11_USAGE_DEFAULT;
        Desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

        D3D11_DEPTH_STENCIL_VIEW_DESC DepthDesc = {};
        DepthDesc.Format = DXGI_FORMAT_D32_FLOAT;
        DepthDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;

        D3D11_SHADER_RESOURCE_VIEW_DESC ViewDesc = {};
        ViewDesc.Format = DXGI_FORMAT_R32_FLOAT;
        ViewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        ViewDesc.Texture2D.MipLevels = 1;

        // Fuera del mapa (bordes) la comparación da "iluminado": BORDER con profundidad 1 (lo
        // más lejos posible) hace que nada quede detrás y no aparezcan sombras falsas en los lados.
        D3D11_SAMPLER_DESC SamplerDesc = {};
        SamplerDesc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        SamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
        SamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
        SamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        SamplerDesc.BorderColor[0] = 1.0f;
        SamplerDesc.BorderColor[1] = 1.0f;
        SamplerDesc.BorderColor[2] = 1.0f;
        SamplerDesc.BorderColor[3] = 1.0f;
        SamplerDesc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        SamplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

        if (FAILED(Device->CreateTexture2D(&Desc, nullptr, &Texture)) ||
            FAILED(Device->CreateDepthStencilView(Texture.Get(), &DepthDesc, &DepthView)) ||
            FAILED(Device->CreateShaderResourceView(Texture.Get(), &ViewDesc, &ShaderView)) ||
            FAILED(Device->CreateSamplerState(&SamplerDesc, &CompareSampler)))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo crear el mapa de sombras de {}×{}.", InSize, InSize);
            Release();
            return false;
        }
        Size = InSize;
        return true;
    }

    void FShadowMap::Release() noexcept
    {
        CompareSampler.Reset();
        ShaderView.Reset();
        DepthView.Reset();
        Texture.Reset();
        Size = 0;
    }

    void FShadowMap::UnbindFromShaders(ID3D11DeviceContext* Context)
    {
        ID3D11ShaderResourceView* Null[] = {nullptr};
        Context->PSSetShaderResources(ShaderSlot, 1, Null);
    }

    void FShadowMap::BeginRender(ID3D11DeviceContext* Context) const
    {
        UnbindFromShaders(Context);
        Context->OMSetRenderTargets(0, nullptr, DepthView.Get());
        D3D11_VIEWPORT Viewport = {};
        Viewport.Width = static_cast<float>(Size);
        Viewport.Height = static_cast<float>(Size);
        Viewport.MaxDepth = 1.0f;
        Context->RSSetViewports(1, &Viewport);
        Context->ClearDepthStencilView(DepthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    }

    void FShadowMap::BindForReading(ID3D11DeviceContext* Context) const
    {
        ID3D11ShaderResourceView* Views[] = {ShaderView.Get()};
        Context->PSSetShaderResources(ShaderSlot, 1, Views);
        ID3D11SamplerState* Samplers[] = {CompareSampler.Get()};
        Context->PSSetSamplers(SamplerSlot, 1, Samplers);
    }
}
