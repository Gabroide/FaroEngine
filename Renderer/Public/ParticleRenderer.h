// ParticleRenderer.h — dibujo de partículas (etapa 13C).
//
// Recibe partículas ya simuladas en la CPU y las dibuja como cuadrados que miran a la cámara. Se tapan con la
// escena (leen la profundidad) pero no entre ellas (no la escriben): por eso van de lejos a cerca.
//
// Mezcla con alfa PREMULTIPLICADO: una partícula normal escribe su opacidad y una aditiva escribe 0, con lo que
// solo suma luz. Así las dos clases caben en la misma tanda, bien ordenadas entre sí.
//
// ALTO CONTRASTE: discos lisos del color de primer plano con borde del de fondo. La opacidad pasa a ser tamaño: una
// partícula que se apaga encoge en vez de quedarse en un tono intermedio que ese modo no admite.
#pragma once

#include "Camera.h"
#include "Containers/Array.h"
#include "DemoScene.h" // FSceneStyle
#include "GpuResources.h"
#include "Math/FaroMath.h"
#include "ShaderLibrary.h"

namespace Faro::Renderer
{
    struct FParticleSprite
    {
        FVector3 Position{0.0f};
        FVector3 Stretch{0.0f}; // cuánto se alarga, y hacia dónde, en cm del mundo (una chispa deja estela)
        float Size = 1.0f;      // diámetro en cm
        FLinearColor Color;     // A = opacidad
        bool bAdditive = false;
    };

    struct FParticleVertex
    {
        float Position[3];
        float Corner[2]; // de -1 a 1 dentro del cuadrado
        float Color[4];  // premultiplicado, en los mismos valores que la pantalla
    };
    static_assert(sizeof(FParticleVertex) == 36, "FParticleVertex debe medir 36 bytes (formato de Particles.hlsl).");

    // Seis vértices por partícula visible, de la más lejana a la más cercana.
    [[nodiscard]] TArray<FParticleVertex> BuildParticleVertices(const TArray<FParticleSprite>& Sprites, const FCamera& Camera, const FSceneStyle& Style);

    class FParticleRenderer
    {
    public:
        FParticleRenderer() = default;
        ~FParticleRenderer() { Release(); }
        FParticleRenderer(const FParticleRenderer&) = delete;
        FParticleRenderer& operator=(const FParticleRenderer&) = delete;

        bool Initialize(FRenderDevice& Device, FShaderLibrary& Shaders);
        void Release() noexcept;
        [[nodiscard]] bool IsValid() const noexcept { return Program != nullptr && Constants.IsValid(); }

        // Dibuja en Target, que ya debe tener la escena y su profundidad.
        void Render(ID3D11Device* Device, ID3D11DeviceContext* Context, const FRenderTarget& Target, const TArray<FParticleSprite>& Sprites, const FCamera& Camera,
                    const FSceneStyle& Style);

    private:
        FShaderProgram* Program = nullptr;
        FGpuBuffer Constants;
        FGpuBuffer Vertices;
        uint32 VertexCapacity = 0;
        FPipelineState State;
    };
}
