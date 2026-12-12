// DemoScene.h — escena de demostración de la etapa 04A: un triángulo y un cubo girando.
//
// Sirve para comprobar de punta a punta la tubería (búferes, textura, sampler, estados,
// shaders, swap chain) hasta que existan mallas y materiales. Ejes del motor: X delante,
// Y derecha, Z arriba; la cámara mira hacia +X. El triángulo queda a la izquierda y el cubo
// (con caras de colores y un patrón de cuadros) a la derecha.
#pragma once

#include "ColorVision.h"
#include "GpuResources.h"
#include "Math/FaroMath.h"
#include "ShaderLibrary.h"

namespace Faro::Renderer
{
    // Colores con los que se dibuja: los decide la aplicación (tema del editor, alto contraste).
    //
    // Desde 04C también las opciones visuales accesibles del viewport. Las elige la aplicación
    // (preferencias del editor, ajustes del Runtime) y el renderer solo las obedece.
    struct FSceneStyle
    {
        FLinearColor Background{0.09f, 0.11f, 0.14f, 1.0f};
        FLinearColor Foreground{1.0f, 1.0f, 1.0f, 1.0f};
        // Solo los dos colores de arriba (alto contraste del sistema o el modo propio del viewport).
        bool bHighContrast = false;
        // Con alto contraste: siluetas (cada objeto relleno de primer plano sobre el fondo) en vez
        // de contornos con la textura convertida a dos tonos.
        bool bSilhouettes = false;
        // Grosor de contornos y líneas (y en el futuro de los gizmos), en píxeles físicos.
        float LinePixels = 3.0f;
        bool bShadows = true;
        bool bSkyAndFog = true; // el "entorno": cielo, niebla y suelo bajo la malla
        EColorVisionDeficiency ColorVision = EColorVisionDeficiency::None;
        EColorVisionFilter ColorVisionFilter = EColorVisionFilter::Simulate;
        // Anti-parpadeo: limita lo rápido que puede cambiar el brillo de cada píxel (ver PostProcess.h).
        bool bAntiFlicker = false;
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
