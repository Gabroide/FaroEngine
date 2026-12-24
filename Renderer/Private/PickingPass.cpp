// PickingPass.cpp — búfer de identificadores (ver PickingPass.h).
#include "PickingPass.h"

#include <algorithm>

#include "Material.h"
#include "RendererModule.h"

namespace Faro::Renderer
{
    namespace
    {
        struct alignas(16) FPickingConstants
        {
            FMatrix44 WorldViewProj;
            uint32 ObjectId = 0;
            uint32 Padding[3] = {};
        };
    }

    bool FPickingPass::Initialize(FRenderDevice& Device, FShaderLibrary& Shaders)
    {
        Release();
        FShaderProgramDesc Desc;
        Desc.Name = FString("Picking");
        Desc.Layout = FMaterial::GetVertexLayout();
        Program = Shaders.Load(Desc);
        // Sin descarte de caras: una malla abierta vista por dentro también se puede seleccionar.
        FPipelineStateDesc Pipeline;
        Pipeline.Cull = ECullMode::None;
        ID3D11Device* D3D = Device.GetDevice();
        if (Program == nullptr || !Constants.Create(D3D, EBufferUsage::Constant, sizeof(FPickingConstants), nullptr) ||
            !State.Create(D3D, Pipeline))
        {
            FARO_LOG(LogRenderer, Warning, "Sin selección con el ratón: falta Picking.hlsl compilado.");
            Release();
            return false;
        }
        return true;
    }

    void FPickingPass::Release() noexcept
    {
        Program = nullptr;
        Constants.Release();
        State.Release();
        IdView.Reset();
        IdTexture.Reset();
        DepthView.Reset();
        DepthTexture.Reset();
        TargetWidth = 0;
        TargetHeight = 0;
    }

    bool FPickingPass::EnsureTargets(ID3D11Device* Device, uint32 Width, uint32 Height)
    {
        if (IdView != nullptr && TargetWidth == Width && TargetHeight == Height)
        {
            return true;
        }
        IdView.Reset();
        IdTexture.Reset();
        DepthView.Reset();
        DepthTexture.Reset();
        D3D11_TEXTURE2D_DESC Desc = {};
        Desc.Width = Width;
        Desc.Height = Height;
        Desc.MipLevels = 1;
        Desc.ArraySize = 1;
        Desc.Format = DXGI_FORMAT_R32_UINT;
        Desc.SampleDesc.Count = 1;
        Desc.Usage = D3D11_USAGE_DEFAULT;
        Desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(Device->CreateTexture2D(&Desc, nullptr, &IdTexture)) ||
            FAILED(Device->CreateRenderTargetView(IdTexture.Get(), nullptr, &IdView)))
        {
            return false;
        }
        Desc.Format = DXGI_FORMAT_D32_FLOAT;
        Desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(Device->CreateTexture2D(&Desc, nullptr, &DepthTexture)) ||
            FAILED(Device->CreateDepthStencilView(DepthTexture.Get(), nullptr, &DepthView)))
        {
            IdView.Reset();
            IdTexture.Reset();
            return false;
        }
        TargetWidth = Width;
        TargetHeight = Height;
        return true;
    }

    bool FPickingPass::Pick(ID3D11Device* Device, ID3D11DeviceContext* Context, const TArray<const FStaticMesh*>& Meshes,
                            const TArray<FMatrix44>& Worlds, const FMatrix44& ViewProjection, uint32 Width, uint32 Height, FPickRect Rect, TArray<uint32>& OutIndices)
    {
        OutIndices.clear();
        Rect.Right = std::min(Rect.Right, Width);
        Rect.Bottom = std::min(Rect.Bottom, Height);
        if (!IsValid() || !Program->IsValid() || Meshes.size() != Worlds.size() || Width == 0 || Height == 0 || Rect.Left >= Rect.Right ||
            Rect.Top >= Rect.Bottom)
        {
            return false;
        }
        if (!EnsureTargets(Device, Width, Height))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo crear el búfer de selección de {} por {} píxeles.", Width, Height);
            return false;
        }

        // 1. Dibujar los identificadores (0 = fondo).
        const float Zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        Context->ClearRenderTargetView(IdView.Get(), Zero);
        Context->ClearDepthStencilView(DepthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        ID3D11RenderTargetView* Views[] = {IdView.Get()};
        Context->OMSetRenderTargets(1, Views, DepthView.Get());
        D3D11_VIEWPORT Viewport = {0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height), 0.0f, 1.0f};
        Context->RSSetViewports(1, &Viewport);
        Program->Bind(Context);
        State.Bind(Context);
        ID3D11Buffer* Buffers[] = {Constants.Get()};
        Context->VSSetConstantBuffers(0, 1, Buffers);
        Context->PSSetConstantBuffers(0, 1, Buffers);
        const UINT Stride = sizeof(FMeshVertex);
        const UINT Offset = 0;
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        for (size_t Index = 0; Index < Worlds.size(); ++Index)
        {
            const FStaticMesh& Mesh = *Meshes[Index];
            if (!Mesh.IsGpuReady())
            {
                continue;
            }
            ID3D11Buffer* VertexBuffers[] = {Mesh.GetVertexBuffer().Get()};
            Context->IASetVertexBuffers(0, 1, VertexBuffers, &Stride, &Offset);
            Context->IASetIndexBuffer(Mesh.GetIndexBuffer().Get(), DXGI_FORMAT_R32_UINT, 0);
            FPickingConstants Data;
            Data.WorldViewProj = Worlds[Index] * ViewProjection;
            Data.ObjectId = static_cast<uint32>(Index + 1);
            Constants.Update(Context, &Data, sizeof(Data));
            Context->DrawIndexed(static_cast<UINT>(Mesh.GetData().Indices.size()), 0, 0);
        }
        // Se suelta el destino: el siguiente fotograma fija el suyo.
        Context->OMSetRenderTargets(0, nullptr, nullptr);

        // 2. Copiar solo el rectángulo a una textura legible por la CPU.
        const uint32 RectWidth = Rect.Right - Rect.Left;
        const uint32 RectHeight = Rect.Bottom - Rect.Top;
        D3D11_TEXTURE2D_DESC StagingDesc = {};
        StagingDesc.Width = RectWidth;
        StagingDesc.Height = RectHeight;
        StagingDesc.MipLevels = 1;
        StagingDesc.ArraySize = 1;
        StagingDesc.Format = DXGI_FORMAT_R32_UINT;
        StagingDesc.SampleDesc.Count = 1;
        StagingDesc.Usage = D3D11_USAGE_STAGING;
        StagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        TComPtr<ID3D11Texture2D> Staging;
        if (FAILED(Device->CreateTexture2D(&StagingDesc, nullptr, &Staging)))
        {
            return false;
        }
        const D3D11_BOX Box = {Rect.Left, Rect.Top, 0, Rect.Right, Rect.Bottom, 1};
        Context->CopySubresourceRegion(Staging.Get(), 0, 0, 0, 0, IdTexture.Get(), 0, &Box);
        D3D11_MAPPED_SUBRESOURCE Mapped = {};
        if (FAILED(Context->Map(Staging.Get(), 0, D3D11_MAP_READ, 0, &Mapped)))
        {
            return false;
        }

        // 3. Números distintos (un recuadro grande repite el mismo objeto miles de veces).
        TArray<bool> Seen(Worlds.size() + 1, false);
        for (uint32 Row = 0; Row < RectHeight; ++Row)
        {
            const auto* Pixels = reinterpret_cast<const uint32*>(static_cast<const uint8*>(Mapped.pData) + Row * Mapped.RowPitch);
            for (uint32 Column = 0; Column < RectWidth; ++Column)
            {
                const uint32 Id = Pixels[Column];
                if (Id != 0 && Id <= Worlds.size())
                {
                    Seen[Id] = true;
                }
            }
        }
        Context->Unmap(Staging.Get(), 0);
        for (size_t Id = 1; Id < Seen.size(); ++Id)
        {
            if (Seen[Id])
            {
                OutIndices.push_back(static_cast<uint32>(Id - 1));
            }
        }
        return true;
    }
}
