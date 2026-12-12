// Lighting.cpp — empaquetado de luces y matriz de sombra (ver Lighting.h).
#include "Lighting.h"

#include "Camera.h"

namespace Faro::Renderer
{
    namespace
    {
        void Copy4(float (&Out)[4], float X, float Y, float Z, float W) noexcept
        {
            Out[0] = X;
            Out[1] = Y;
            Out[2] = Z;
            Out[3] = W;
        }
        void CopyColor(float (&Out)[4], const FLinearColor& Color, float W) noexcept { Copy4(Out, Color.R, Color.G, Color.B, W); }
    }

    FLightingConstants PackLighting(const FSceneLighting& Lighting, const FLightingPackOptions& Options) noexcept
    {
        FLightingConstants Out = {};
        Out.ShadowViewProj = Options.ShadowViewProj;
        // El shader quiere el vector HACIA la luz (el que se compara con la normal en N·L).
        FVector3 ToSun = (-Lighting.Sun.Direction).GetSafeNormal();
        if (ToSun.IsNearlyZero())
        {
            ToSun = {0, 0, 1}; // dirección nula en un archivo: sol en el cenit
        }
        Copy4(Out.SunToLight, ToSun.X, ToSun.Y, ToSun.Z, FMath::Max(Lighting.Sun.Intensity, 0.0f));
        CopyColor(Out.SunColor, Lighting.Sun.Color, 1.0f);
        CopyColor(Out.SkyZenith, Lighting.Sky.Zenith, FMath::Max(Lighting.Sky.AmbientIntensity, 0.0f));
        CopyColor(Out.SkyHorizon, Lighting.Sky.Horizon, 1.0f);
        CopyColor(Out.SkyGround, Lighting.Sky.Ground, 1.0f);
        Copy4(Out.Fog, FMath::Max(Lighting.Sky.FogDensity, 0.0f), FMath::Max(Lighting.Sky.FogStart, 0.0f), Options.bFog ? 1.0f : 0.0f, 0.0f);
        const bool bShadows = Options.bShadows && Lighting.Sun.bCastShadows;
        Copy4(Out.Shadow, bShadows ? 1.0f : 0.0f, Options.ShadowTexelSize, Options.ShadowBias, Options.ShadowNormalOffset);

        for (const FLocalLight& Light : Lighting.LocalLights)
        {
            if (!Light.bEnabled || Light.Range <= 0.0f || Out.LocalLightCount >= MaxLocalLights)
            {
                continue;
            }
            FLocalLightGpu& Gpu = Out.LocalLights[Out.LocalLightCount++];
            Copy4(Gpu.PositionRange, Light.Position.X, Light.Position.Y, Light.Position.Z, Light.Range);
            CopyColor(Gpu.ColorIntensity, Light.Color, FMath::Max(Light.Intensity, 0.0f));
            const bool bSpot = Light.Type == ELocalLightType::Spot;
            FVector3 Direction = Light.Direction.GetSafeNormal();
            if (Direction.IsNearlyZero())
            {
                Direction = {0, 0, -1};
            }
            // Ángulos limitados: el interior nunca mayor que el exterior (si no, el cono no tendría
            // borde suave y la división del shader sería por cero o negativa).
            const float Outer = FMath::Clamp(Light.OuterConeDegrees, 1.0f, 89.0f);
            const float Inner = FMath::Clamp(Light.InnerConeDegrees, 0.0f, Outer - 0.5f);
            Copy4(Gpu.DirectionCosOuter, Direction.X, Direction.Y, Direction.Z, FMath::Cos(FMath::DegreesToRadians(Outer)));
            Copy4(Gpu.Params, FMath::Cos(FMath::DegreesToRadians(Inner)), bSpot ? 1.0f : 0.0f, 0.0f, 0.0f);
        }
        return Out;
    }

    float ComputeLightAttenuation(float DistanceCm, float RangeCm) noexcept
    {
        if (RangeCm <= 0.0f || DistanceCm >= RangeCm)
        {
            return 0.0f;
        }
        // Ventana (1 - (d/r)^4)^2: vale 1 cerca y baja a 0 en r con pendiente nula (sin corte).
        const float Ratio = DistanceCm / RangeCm;
        const float Ratio2 = Ratio * Ratio;
        const float Window = FMath::Clamp(1.0f - Ratio2 * Ratio2, 0.0f, 1.0f);
        const float Metres = DistanceCm / 100.0f;
        return Window * Window / (Metres * Metres + 1.0f);
    }

    float ComputeSpotFactor(float CosAngle, float CosInner, float CosOuter) noexcept
    {
        const float Span = FMath::Max(CosInner - CosOuter, 1e-4f);
        const float T = FMath::Clamp((CosAngle - CosOuter) / Span, 0.0f, 1.0f);
        return T * T; // curva suave: el borde del cono no se ve como una línea
    }

    FMatrix44 MakeDirectionalShadowMatrix(const FVector3& LightDirection, const FVector3& Center, float Radius) noexcept
    {
        FVector3 Direction = LightDirection.GetSafeNormal();
        if (Direction.IsNearlyZero())
        {
            Direction = {0, 0, -1};
        }
        const float SafeRadius = FMath::Max(Radius, 1.0f);
        // La "cámara" de la luz se coloca fuera de la esfera, mirando en la dirección de viaje; la
        // caja ortográfica mide el diámetro en ancho y alto, y en profundidad cubre la esfera entera.
        const FVector3 Eye = Center - Direction * (SafeRadius * 2.0f);
        const FMatrix44 View = FCamera::MakeLookTo(Eye, Direction);
        const FMatrix44 Projection = FCamera::MakeOrthographic(SafeRadius * 2.0f, SafeRadius * 2.0f, SafeRadius, SafeRadius * 3.0f);
        return View * Projection;
    }
}
