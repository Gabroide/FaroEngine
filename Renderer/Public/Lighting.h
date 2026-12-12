// Lighting.h — luces de la escena, cielo y niebla (etapa 04C).
//
// Tres tipos de luz, como en Unreal:
//   - Direccional (el sol): rayos paralelos que llegan de una dirección; ilumina todo por igual y
//     es la única que proyecta sombra (un shadow map ortográfico, ver ShadowMap.h).
//   - Puntual: emite en todas direcciones desde un punto y se apaga con la distancia (Range).
//   - Foco: una puntual limitada a un cono (ángulos interior y exterior; entre ambos se difumina).
//
// El cielo es un degradado de tres colores (cenit, horizonte, suelo) que sirve a la vez de fondo
// y de luz ambiental (luz "hemisférica": lo que mira hacia arriba recibe el color del cenit, lo
// que mira hacia abajo el del suelo). La niebla es exponencial con la distancia a la cámara y
// toma el color del horizonte, así los objetos lejanos se funden con el fondo.
//
// La parte pura (tipos, atenuación, empaquetado del búfer de constantes, matriz de la sombra) no
// toca Direct3D: Tests la comprueba sin GPU. Las fórmulas de atenuación y cono son las mismas
// que usa MeshPBR.hlsl; si se cambia una, hay que cambiar la otra.
#pragma once

#include "Containers/Array.h"
#include "Math/FaroMath.h"

namespace Faro::Renderer
{
    enum class ELocalLightType : uint8
    {
        Point,
        Spot,
    };

    struct FDirectionalLight
    {
        // Dirección en la que VIAJA la luz (del sol hacia la escena), normalizada al empaquetar.
        FVector3 Direction{-0.55f, -0.35f, -0.76f};
        FLinearColor Color{1.0f, 0.96f, 0.88f, 1.0f};
        float Intensity = 1.0f;
        bool bCastShadows = true;
    };

    struct FLocalLight
    {
        ELocalLightType Type = ELocalLightType::Point;
        FVector3 Position{0.0f};
        FVector3 Direction{0.0f, 0.0f, -1.0f}; // solo foco: hacia dónde apunta
        FLinearColor Color{1.0f, 1.0f, 1.0f, 1.0f};
        // Intensidad a 1 metro de distancia (las distancias del motor van en cm).
        float Intensity = 1.0f;
        float Range = 1000.0f;           // cm: a esta distancia la luz ya es exactamente 0
        float InnerConeDegrees = 20.0f;  // foco: semiángulo con luz plena
        float OuterConeDegrees = 30.0f;  // foco: semiángulo donde se apaga
        bool bEnabled = true;
    };

    struct FSkyFog
    {
        FLinearColor Zenith{0.24f, 0.42f, 0.70f, 1.0f};
        FLinearColor Horizon{0.70f, 0.78f, 0.86f, 1.0f};
        FLinearColor Ground{0.28f, 0.26f, 0.24f, 1.0f};
        float AmbientIntensity = 0.55f;
        float FogDensity = 0.0005f; // por cm
        float FogStart = 500.0f;    // cm: hasta aquí no hay niebla
    };

    inline constexpr uint32 MaxLocalLights = 4;

    struct FSceneLighting
    {
        FDirectionalLight Sun;
        TArray<FLocalLight> LocalLights; // solo cuentan las MaxLocalLights primeras encendidas
        FSkyFog Sky;
    };

    // --- Distribución en memoria del cbuffer FLightingConstants de MeshPBR.hlsl -----------------
    struct FLocalLightGpu
    {
        float PositionRange[4];     // xyz posición (cm), w alcance (cm)
        float ColorIntensity[4];    // rgb color, w intensidad
        float DirectionCosOuter[4]; // xyz dirección del foco, w coseno del ángulo exterior
        float Params[4];            // x coseno del ángulo interior, y 1 = foco / 0 = puntual
    };
    struct FLightingConstants
    {
        FMatrix44 ShadowViewProj;   // mundo → espacio de la luz (x, y en -1..1, z en 0..1)
        float SunToLight[4];        // xyz hacia el sol (opuesta a la de viaje), w intensidad
        float SunColor[4];
        float SkyZenith[4];         // w = intensidad ambiental
        float SkyHorizon[4];
        float SkyGround[4];
        float Fog[4];               // x densidad (por cm), y inicio (cm), z 1 = activa
        float Shadow[4];            // x 1 = activa, y tamaño de un texel (UV), z sesgo, w desplazamiento por la normal (cm)
        uint32 LocalLightCount;
        uint32 Padding[3];
        FLocalLightGpu LocalLights[MaxLocalLights];
    };
    static_assert(sizeof(FLightingConstants) % 16 == 0, "Los búferes de constantes van en bloques de 16 bytes.");

    struct FLightingPackOptions
    {
        FMatrix44 ShadowViewProj;
        bool bShadows = true;
        bool bFog = true;
        float ShadowTexelSize = 1.0f / 2048.0f;
        float ShadowBias = 0.0015f;
        float ShadowNormalOffset = 2.0f; // cm
    };

    [[nodiscard]] FLightingConstants PackLighting(const FSceneLighting& Lighting, const FLightingPackOptions& Options) noexcept;

    // 1 en la luz, 0 a partir de Range; inverso del cuadrado (en metros) suavizado por una
    // ventana para que llegue a 0 justo en el alcance sin escalón visible.
    [[nodiscard]] float ComputeLightAttenuation(float DistanceCm, float RangeCm) noexcept;
    // 1 dentro del cono interior, 0 fuera del exterior, transición suave entre ambos.
    [[nodiscard]] float ComputeSpotFactor(float CosAngle, float CosInner, float CosOuter) noexcept;

    // Vista y proyección ortográfica de la luz direccional que encierran una esfera (la zona que
    // recibe sombra). Devuelve el producto vista · proyección.
    [[nodiscard]] FMatrix44 MakeDirectionalShadowMatrix(const FVector3& LightDirection, const FVector3& Center, float Radius) noexcept;
}
