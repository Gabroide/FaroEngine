// ParticleRenderer.cpp — ver ParticleRenderer.h.
#include "ParticleRenderer.h"

#include <algorithm>
#include <numeric>

#include "RendererModule.h"

namespace Faro::Renderer
{
    namespace
    {
        struct alignas(16) FParticleConstants
        {
            FMatrix44 ViewProjection;
            float Outline[4]; // color del borde en alto contraste; A = 1 si ese modo está activo
        };
    }

    TArray<FParticleVertex> BuildParticleVertices(const TArray<FParticleSprite>& Sprites, const FCamera& Camera, const FSceneStyle& Style)
    {
        const FVector3 Forward = Camera.GetForward();
        const FVector3 Right = Camera.GetRight();
        const FVector3 Up = Camera.GetUp();

        TArray<float> Depths;
        Depths.reserve(Sprites.size());
        for (const FParticleSprite& Sprite : Sprites)
        {
            Depths.push_back(FVector3::Dot(Sprite.Position - Camera.Position, Forward));
        }
        TArray<uint32> Order(Sprites.size());
        std::iota(Order.begin(), Order.end(), 0u);
        std::ranges::stable_sort(Order, [&Depths](uint32 A, uint32 B) { return Depths[A] > Depths[B]; });

        TArray<FParticleVertex> Result;
        Result.reserve(Sprites.size() * 6);
        for (const uint32 Index : Order)
        {
            const FParticleSprite& Sprite = Sprites[Index];
            const float Opacity = FMath::Clamp(Sprite.Color.A, 0.0f, 1.0f);
            float Half = Sprite.Size * 0.5f;
            FLinearColor Color = Style.Foreground;
            Color.A = 1.0f;
            if (Style.bHighContrast)
            {
                Half *= FMath::Sqrt(Opacity); // la superficie que se ve sigue siendo la misma
            }
            else
            {
                const FColor Shown = Sprite.Color.ToFColor();
                const float Scale = Opacity / 255.0f;
                Color = FLinearColor(Shown.R * Scale, Shown.G * Scale, Shown.B * Scale, Sprite.bAdditive ? 0.0f : Opacity);
            }
            if (Half <= 0.0f || Opacity <= 0.0f)
            {
                continue;
            }
            // Los dos ejes del cuadrado. La estela se mide tal como se ve: lo que va hacia la cámara no alarga.
            FVector3 AxisX = Right * Half;
            FVector3 AxisY = Up * Half;
            const FVector2 Trail(FVector3::Dot(Sprite.Stretch, Right), FVector3::Dot(Sprite.Stretch, Up));
            const float Length = FMath::Sqrt(Trail.X * Trail.X + Trail.Y * Trail.Y);
            if (Length > Half * 0.1f)
            {
                const FVector3 Along = (Right * Trail.X + Up * Trail.Y) * (1.0f / Length);
                const FVector3 Across = (Right * Trail.Y - Up * Trail.X) * (1.0f / Length);
                AxisX = Across * Half;
                AxisY = Along * (Half + Length * 0.5f);
            }
            const auto Push = [&](float X, float Y)
            {
                const FVector3 Position = Sprite.Position + AxisX * X + AxisY * Y;
                Result.push_back({{Position.X, Position.Y, Position.Z}, {X, Y}, {Color.R, Color.G, Color.B, Color.A}});
            };
            Push(-1, -1);
            Push(-1, 1);
            Push(1, 1);
            Push(-1, -1);
            Push(1, 1);
            Push(1, -1);
        }
        return Result;
    }

    bool FParticleRenderer::Initialize(FRenderDevice& Device, FShaderLibrary& Shaders)
    {
        Release();
        FShaderProgramDesc Desc;
        Desc.Name = FString("Particles");
        Desc.Layout = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FParticleVertex, Position), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(FParticleVertex, Corner), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(FParticleVertex, Color), D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        Program = Shaders.Load(Desc);
        FPipelineStateDesc Pipeline;
        Pipeline.Cull = ECullMode::None;
        Pipeline.Blend = EBlendMode::Premultiplied;
        Pipeline.bDepthWrite = false;
        ID3D11Device* const D3D = Device.GetDevice();
        if (Program == nullptr || !Constants.Create(D3D, EBufferUsage::Constant, sizeof(FParticleConstants), nullptr) || !State.Create(D3D, Pipeline))
        {
            FARO_LOG(LogRenderer, Warning, "No se dibujarán partículas: falta Particles.hlsl compilado.");
            Release();
            return false;
        }
        return true;
    }

    void FParticleRenderer::Release() noexcept
    {
        Program = nullptr;
        Constants.Release();
        Vertices.Release();
        VertexCapacity = 0;
        State.Release();
    }

    void FParticleRenderer::Render(ID3D11Device* Device, ID3D11DeviceContext* Context, const FRenderTarget& Target, const TArray<FParticleSprite>& Sprites,
                                   const FCamera& Camera, const FSceneStyle& Style)
    {
        if (!IsValid() || !Program->IsValid() || Sprites.empty() || Target.GetHeight() == 0)
        {
            return;
        }
        const TArray<FParticleVertex> Data = BuildParticleVertices(Sprites, Camera, Style);
        const uint32 Count = static_cast<uint32>(Data.size());
        if (Count == 0)
        {
            return;
        }
        if (Count > VertexCapacity)
        {
            const uint32 NewCapacity = Count + Count / 2; // la cantidad varía un poco en cada fotograma
            Vertices.Release();
            VertexCapacity = 0;
            if (!Vertices.Create(Device, EBufferUsage::Vertex, NewCapacity * sizeof(FParticleVertex), nullptr, sizeof(FParticleVertex), true))
            {
                return;
            }
            VertexCapacity = NewCapacity;
        }
        Vertices.Update(Context, Data.data(), Count * sizeof(FParticleVertex));
        FParticleConstants Values = {};
        Values.ViewProjection = Camera.GetViewProjection(static_cast<float>(Target.GetWidth()) / static_cast<float>(Target.GetHeight()));
        Values.Outline[0] = Style.Background.R;
        Values.Outline[1] = Style.Background.G;
        Values.Outline[2] = Style.Background.B;
        Values.Outline[3] = Style.bHighContrast ? 1.0f : 0.0f;
        Constants.Update(Context, &Values, sizeof(Values));

        Target.Bind(Context);
        Program->Bind(Context);
        State.Bind(Context);
        ID3D11Buffer* const Buffers[] = {Constants.Get()};
        Context->VSSetConstantBuffers(0, 1, Buffers);
        Context->PSSetConstantBuffers(0, 1, Buffers);
        ID3D11Buffer* const VertexBuffers[] = {Vertices.Get()};
        const UINT Stride = sizeof(FParticleVertex);
        const UINT Offset = 0;
        Context->IASetVertexBuffers(0, 1, VertexBuffers, &Stride, &Offset);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Context->Draw(Count, 0);
    }
}
