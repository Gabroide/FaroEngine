// DemoScene.h — escena de demostración de la etapa 04A: un triángulo y un cubo girando.
//
// Sirve para comprobar de punta a punta la tubería (búferes, textura, sampler, estados,
// shaders, swap chain) hasta que existan mallas y materiales. Ejes del motor: X delante,
// Y derecha, Z arriba; la cámara mira hacia +X. El triángulo queda a la izquierda y el cubo
// (con caras de colores y un patrón de cuadros) a la derecha.
#pragma once

#include "GpuResources.h"
#include "Math/FaroMath.h"
#include "ShaderLibrary.h"

namespace Faro::Renderer
{
    // Colores con los que se dibuja: los decide la aplicación (tema del editor, alto contraste).
    struct FSceneStyle
    {
        FLinearColor Background{0.09f, 0.11f, 0.14f, 1.0f};
        FLinearColor Foreground{1.0f, 1.0f, 1.0f, 1.0f};
        bool bHighContrast = false;
    };

    class FDemoScene
    {
    public:
        FDemoScene() = default;
        ~FDemoScene() { Release(); }
        FDemoScene(const FDemoScene&) = delete;
        FDemoScene& operator=(const FDemoScene&) = delete;

        bool Initialize(FRenderDevice& Device, FShaderLibrary& Shaders);
        void Release() noexcept;
        [[nodiscard]] bool IsValid() const noexcept { return Program != nullptr && CubeVertices.IsValid(); }

        // bAnimate = false ("reducir animaciones"): las figuras se quedan quietas.
        void Tick(double DeltaSeconds, bool bAnimate);
        void Render(ID3D11DeviceContext* Context, const FRenderTarget& Target, const FSceneStyle& Style);

        [[nodiscard]] float GetAngleRadians() const noexcept { return Angle; }
        void SetAngleRadians(float Radians) noexcept { Angle = Radians; }

        // Matrices de cámara (públicas porque las pruebas las usan para saber dónde cae cada figura).
        [[nodiscard]] static FMatrix44 MakeViewMatrix(const FVector3& CameraPosition);
        [[nodiscard]] static FMatrix44 MakePerspective(float FovYRadians, float Aspect, float NearZ, float FarZ);

    private:
        void DrawObject(ID3D11DeviceContext* Context, const FMatrix44& WorldViewProj, const FSceneStyle& Style, const FGpuBuffer& Vertices,
                        const FGpuBuffer* Indices, ID3D11ShaderResourceView* Texture, const FPipelineState& State);

        FShaderProgram* Program = nullptr;
        FGpuBuffer TriangleVertices;
        FGpuBuffer CubeVertices;
        FGpuBuffer CubeIndices;
        FGpuBuffer Constants;
        FTexture2D CheckerTexture;
        FTexture2D WhiteTexture;
        FSampler Sampler;
        FPipelineState SolidState;      // cubo: se descartan las caras traseras
        FPipelineState DoubleSidedState; // triángulo: visible por ambas caras
        float Angle = 0.0f;
    };
}
