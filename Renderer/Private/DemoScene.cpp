// DemoScene.cpp — triángulo y cubo de la etapa 04A (ver DemoScene.h).
#include "DemoScene.h"

#include <array>
#include <cmath>

#include "RendererModule.h"

namespace Faro::Renderer
{
    namespace
    {
        struct FVertex
        {
            float Position[3];
            float Color[4];
            float UV[2];
        };

        // Debe coincidir byte a byte con FObjectConstants de Basic.hlsl.
        struct FObjectConstants
        {
            FMatrix44 WorldViewProj;
            float Foreground[4];
            float Background[4];
            float HighContrast;
            float Padding[3];
        };
        static_assert(sizeof(FObjectConstants) % 16 == 0, "Los búferes de constantes van en bloques de 16 bytes.");

        constexpr float CameraDistance = 5.0f;
        constexpr float ObjectOffset = 1.6f;      // distancia a izquierda/derecha del centro
        constexpr float RotationSpeed = 0.8f;     // radianes por segundo
        constexpr float FieldOfView = 1.0471976f; // 60°

        [[nodiscard]] FVector3 Cross(const FVector3& A, const FVector3& B) noexcept
        {
            return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X};
        }

        // Cubo de lado 1 centrado en el origen: 4 vértices por cara (cada cara con su color y sus
        // coordenadas de textura) y 2 triángulos por cara.
        void BuildCube(std::array<FVertex, 24>& Vertices, std::array<uint16, 36>& Indices)
        {
            struct FFace
            {
                FVector3 Normal;
                FVector3 U; // eje horizontal de la cara
                float Color[4];
            };
            const FFace Faces[6] = {
                {{-1, 0, 0}, {0, 1, 0}, {0.95f, 0.35f, 0.30f, 1.0f}}, // -X: la que mira a la cámara (rojo)
                {{1, 0, 0}, {0, 1, 0}, {0.30f, 0.45f, 0.95f, 1.0f}},  // +X: trasera (azul)
                {{0, -1, 0}, {0, 0, 1}, {0.35f, 0.85f, 0.40f, 1.0f}}, // -Y: izquierda (verde)
                {{0, 1, 0}, {0, 0, 1}, {0.95f, 0.85f, 0.30f, 1.0f}},  // +Y: derecha (amarillo)
                {{0, 0, -1}, {1, 0, 0}, {0.85f, 0.40f, 0.85f, 1.0f}}, // -Z: abajo (magenta)
                {{0, 0, 1}, {1, 0, 0}, {0.35f, 0.85f, 0.90f, 1.0f}},  // +Z: arriba (cian)
            };
            const float Corners[4][2] = {{-1, -1}, {-1, 1}, {1, 1}, {1, -1}}; // (u, v)
            const float UVs[4][2] = {{0, 1}, {0, 0}, {1, 0}, {1, 1}};
            for (uint16 FaceIndex = 0; FaceIndex < 6; ++FaceIndex)
            {
                const FFace& Face = Faces[FaceIndex];
                // V = U × N hace que U × V = -N: vistos desde fuera, los vértices quedan en sentido
                // horario, que es la cara delantera para D3D11 (FrontCounterClockwise = FALSE).
                const FVector3 V = Cross(Face.U, Face.Normal);
                for (int Corner = 0; Corner < 4; ++Corner)
                {
                    const FVector3 P = Face.Normal * 0.5f + Face.U * (Corners[Corner][0] * 0.5f) + V * (Corners[Corner][1] * 0.5f);
                    Vertices[FaceIndex * 4 + Corner] = {{P.X, P.Y, P.Z},
                                                        {Face.Color[0], Face.Color[1], Face.Color[2], Face.Color[3]},
                                                        {UVs[Corner][0], UVs[Corner][1]}};
                }
                const uint16 Base = static_cast<uint16>(FaceIndex * 4);
                const uint16 Quad[6] = {0, 1, 2, 0, 2, 3};
                for (int Index = 0; Index < 6; ++Index)
                {
                    Indices[FaceIndex * 6 + Index] = static_cast<uint16>(Base + Quad[Index]);
                }
            }
        }

        void CopyColor(float (&Out)[4], const FLinearColor& Color) noexcept
        {
            Out[0] = Color.R;
            Out[1] = Color.G;
            Out[2] = Color.B;
            Out[3] = Color.A;
        }
    }

    FMatrix44 FDemoScene::MakeViewMatrix(const FVector3& CameraPosition)
    {
        // Mundo (X delante, Y derecha, Z arriba) → vista de D3D (x derecha, y arriba, z hacia
        // dentro de la pantalla). Fila i = imagen del eje i: X→z, Y→x, Z→y. Es una rotación
        // (determinante +1), así que no invierte el sentido de giro de los triángulos.
        const FMatrix44 Axes({0, 0, 1, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 0, 1});
        return FMatrix44::MakeTranslation(CameraPosition * -1.0f) * Axes;
    }

    FMatrix44 FDemoScene::MakePerspective(float FovYRadians, float Aspect, float NearZ, float FarZ)
    {
        // Perspectiva de mano izquierda con profundidad 0..1 (igual que XMMatrixPerspectiveFovLH).
        const float H = 1.0f / std::tan(FovYRadians * 0.5f);
        const float W = H / Aspect;
        const float Q = FarZ / (FarZ - NearZ);
        return FMatrix44({W, 0, 0, 0}, {0, H, 0, 0}, {0, 0, Q, 1}, {0, 0, -Q * NearZ, 0});
    }

    bool FDemoScene::Initialize(FRenderDevice& Device, FShaderLibrary& Shaders)
    {
        Release();
        ID3D11Device* D3D = Device.GetDevice();
        if (D3D == nullptr)
        {
            return false;
        }

        FShaderProgramDesc ProgramDesc;
        ProgramDesc.Name = FString("Basic");
        ProgramDesc.Layout = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, Position), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(FVertex, Color), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(FVertex, UV), D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        Program = Shaders.Load(ProgramDesc);

        // Triángulo en el plano Y-Z (de cara a la cámara), con un color por vértice.
        const FVertex Triangle[3] = {
            {{0.0f, -0.9f, -0.8f}, {1.0f, 0.35f, 0.35f, 1.0f}, {0.0f, 1.0f}},
            {{0.0f, 0.0f, 0.9f}, {0.35f, 1.0f, 0.45f, 1.0f}, {0.5f, 0.0f}},
            {{0.0f, 0.9f, -0.8f}, {0.40f, 0.55f, 1.0f, 1.0f}, {1.0f, 1.0f}},
        };
        std::array<FVertex, 24> Cube{};
        std::array<uint16, 36> Indices{};
        BuildCube(Cube, Indices);

        // Patrón de cuadros 8×8: da forma a las caras además del color (y en alto contraste,
        // es lo único que distingue unas zonas de otras).
        constexpr uint32 CheckerSize = 64;
        std::array<uint32, CheckerSize * CheckerSize> Checker{};
        for (uint32 Y = 0; Y < CheckerSize; ++Y)
        {
            for (uint32 X = 0; X < CheckerSize; ++X)
            {
                const bool bLight = ((X / 8) + (Y / 8)) % 2 == 0;
                Checker[Y * CheckerSize + X] = bLight ? 0xFFFFFFFFu : 0xFF595959u;
            }
        }
        const uint32 White = 0xFFFFFFFFu;

        const bool bOk = Program != nullptr &&
                         TriangleVertices.Create(D3D, EBufferUsage::Vertex, sizeof(Triangle), Triangle, sizeof(FVertex)) &&
                         CubeVertices.Create(D3D, EBufferUsage::Vertex, sizeof(Cube), Cube.data(), sizeof(FVertex)) &&
                         CubeIndices.Create(D3D, EBufferUsage::Index, sizeof(Indices), Indices.data(), sizeof(uint16)) &&
                         Constants.Create(D3D, EBufferUsage::Constant, sizeof(FObjectConstants), nullptr) &&
                         CheckerTexture.Create(D3D, CheckerSize, CheckerSize, Checker.data()) && WhiteTexture.Create(D3D, 1, 1, &White) &&
                         Sampler.Create(D3D, ESamplerFilter::Point, ESamplerAddress::Wrap) && SolidState.Create(D3D, {}) &&
                         DoubleSidedState.Create(D3D, {ECullMode::None});
        if (!bOk)
        {
            FARO_LOG(LogRenderer, Error, "La escena de demostración no se pudo crear.");
            Release();
            return false;
        }
        return true;
    }

    void FDemoScene::Release() noexcept
    {
        // El programa es de la biblioteca de shaders: aquí solo se olvida el puntero.
        Program = nullptr;
        TriangleVertices.Release();
        CubeVertices.Release();
        CubeIndices.Release();
        Constants.Release();
        CheckerTexture.Release();
        WhiteTexture.Release();
        Sampler.Release();
        SolidState.Release();
        DoubleSidedState.Release();
    }

    void FDemoScene::Tick(double DeltaSeconds, bool bAnimate)
    {
        if (bAnimate)
        {
            Angle = std::fmod(Angle + static_cast<float>(DeltaSeconds) * RotationSpeed, 6.2831853f);
        }
    }

    void FDemoScene::Render(ID3D11DeviceContext* Context, const FRenderTarget& Target, const FSceneStyle& Style)
    {
        if (!IsValid() || !Program->IsValid() || Target.GetHeight() == 0)
        {
            return;
        }
        const float Aspect = static_cast<float>(Target.GetWidth()) / static_cast<float>(Target.GetHeight());
        const FMatrix44 ViewProj = MakeViewMatrix({-CameraDistance, 0.0f, 0.0f}) * MakePerspective(FieldOfView, Aspect, 0.1f, 100.0f);

        Program->Bind(Context);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* ConstantBuffers[] = {Constants.Get()};
        Context->VSSetConstantBuffers(0, 1, ConstantBuffers);
        Context->PSSetConstantBuffers(0, 1, ConstantBuffers);
        ID3D11SamplerState* Samplers[] = {Sampler.Get()};
        Context->PSSetSamplers(0, 1, Samplers);

        // Triángulo: gira sobre el eje X (el de la mirada), como una rueda vista de frente.
        const FMatrix44 TriangleWorld = FMatrix44::MakeRotation(FQuat({1, 0, 0}, Angle)) * FMatrix44::MakeTranslation({0, -ObjectOffset, 0});
        DrawObject(Context, TriangleWorld * ViewProj, Style, TriangleVertices, nullptr, WhiteTexture.GetView(), DoubleSidedState);

        // Cubo: inclinación sobre Y y giro sobre Z (vertical), para que se vean varias caras.
        const FMatrix44 CubeWorld = FMatrix44::MakeRotation(FQuat({0, 1, 0}, Angle * 0.5f)) * FMatrix44::MakeRotation(FQuat({0, 0, 1}, Angle)) *
                                    FMatrix44::MakeTranslation({0, ObjectOffset, 0});
        DrawObject(Context, CubeWorld * ViewProj, Style, CubeVertices, &CubeIndices, CheckerTexture.GetView(), SolidState);
    }

    void FDemoScene::DrawObject(ID3D11DeviceContext* Context, const FMatrix44& WorldViewProj, const FSceneStyle& Style,
                                const FGpuBuffer& Vertices, const FGpuBuffer* Indices, ID3D11ShaderResourceView* Texture,
                                const FPipelineState& State)
    {
        FObjectConstants Data = {};
        Data.WorldViewProj = WorldViewProj;
        CopyColor(Data.Foreground, Style.Foreground);
        CopyColor(Data.Background, Style.Background);
        Data.HighContrast = Style.bHighContrast ? 1.0f : 0.0f;
        Constants.Update(Context, &Data, sizeof(Data));

        State.Bind(Context);
        ID3D11ShaderResourceView* Views[] = {Texture};
        Context->PSSetShaderResources(0, 1, Views);
        ID3D11Buffer* Buffers[] = {Vertices.Get()};
        const UINT Stride = Vertices.GetStride();
        const UINT Offset = 0;
        Context->IASetVertexBuffers(0, 1, Buffers, &Stride, &Offset);
        if (Indices != nullptr)
        {
            Context->IASetIndexBuffer(Indices->Get(), DXGI_FORMAT_R16_UINT, 0);
            Context->DrawIndexed(Indices->GetCount(), 0, 0);
        }
        else
        {
            Context->Draw(Vertices.GetCount(), 0);
        }
    }
}
