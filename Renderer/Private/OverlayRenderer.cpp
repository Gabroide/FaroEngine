// OverlayRenderer.cpp — superposición del editor (ver OverlayRenderer.h).
#include "OverlayRenderer.h"

#include "RendererModule.h"

namespace Faro::Renderer
{
    namespace
    {
        struct alignas(16) FOverlayConstants
        {
            FMatrix44 Transform;
        };
    }

    bool FOverlayRenderer::Initialize(FRenderDevice& Device, FShaderLibrary& Shaders)
    {
        Release();
        FShaderProgramDesc Desc;
        Desc.Name = FString("Overlay");
        Desc.Layout = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FOverlayVertex, Position), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(FOverlayVertex, Color), D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        Program = Shaders.Load(Desc);
        // Sin profundidad (siempre encima) y con transparencia (relleno tenue del recuadro).
        // Sin descarte de caras: las tiras que forman las líneas se ven desde los dos lados.
        FPipelineStateDesc Pipeline;
        Pipeline.Cull = ECullMode::None;
        Pipeline.Blend = EBlendMode::Alpha;
        Pipeline.bDepthTest = false;
        Pipeline.bDepthWrite = false;
        ID3D11Device* D3D = Device.GetDevice();
        if (Program == nullptr || !Constants.Create(D3D, EBufferUsage::Constant, sizeof(FOverlayConstants), nullptr) ||
            !State.Create(D3D, Pipeline))
        {
            FARO_LOG(LogRenderer, Warning, "Sin superposición del editor: falta Overlay.hlsl compilado.");
            Release();
            return false;
        }
        return true;
    }

    void FOverlayRenderer::Release() noexcept
    {
        Program = nullptr;
        Constants.Release();
        Vertices.Release();
        VertexCapacity = 0;
        State.Release();
    }

    void FOverlayRenderer::Render(ID3D11Device* Device, ID3D11DeviceContext* Context, const FOverlayBatch& Batch)
    {
        const uint32 Count = static_cast<uint32>(Batch.Triangles.size()) / 3 * 3;
        if (!IsValid() || !Program->IsValid() || Count == 0)
        {
            return;
        }
        if (Count > VertexCapacity)
        {
            // Holgura del 50 %: al mover el ratón la cantidad de triángulos varía un poco.
            const uint32 NewCapacity = Count + Count / 2;
            Vertices.Release();
            if (!Vertices.Create(Device, EBufferUsage::Vertex, NewCapacity * sizeof(FOverlayVertex), nullptr, sizeof(FOverlayVertex), true))
            {
                VertexCapacity = 0;
                return;
            }
            VertexCapacity = NewCapacity;
        }
        Vertices.Update(Context, Batch.Triangles.data(), Count * sizeof(FOverlayVertex));
        FOverlayConstants Data;
        Data.Transform = Batch.Transform;
        Constants.Update(Context, &Data, sizeof(Data));

        Program->Bind(Context);
        State.Bind(Context);
        ID3D11Buffer* Buffers[] = {Constants.Get()};
        Context->VSSetConstantBuffers(0, 1, Buffers);
        ID3D11Buffer* VertexBuffers[] = {Vertices.Get()};
        const UINT Stride = sizeof(FOverlayVertex);
        const UINT Offset = 0;
        Context->IASetVertexBuffers(0, 1, VertexBuffers, &Stride, &Offset);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Context->Draw(Count, 0);
    }
}
