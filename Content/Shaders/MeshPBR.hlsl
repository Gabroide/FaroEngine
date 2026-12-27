// MeshPBR.hlsl — shader de las mallas con material PBR metálico/rugosidad (04B; luces en 04C).
//
// Puntos de entrada fijos VSMain y PSMain; matrices por filas con vectores fila (V' = V · M).
//
// Iluminación (04C), por cada luz: BRDF de Cook-Torrance (distribución GGX, sombreado de Smith
// y Fresnel de Schlick) para el brillo especular + Lambert para el difuso. El sol (direccional)
// se multiplica por su sombra, leída del shadow map con 3×3 comparaciones (PCF). Las puntuales y
// los focos se atenúan con la distancia (misma fórmula que ComputeLightAttenuation en C++). La
// luz ambiental es hemisférica (cielo arriba, suelo abajo) y al final se mezcla la niebla.
//
// Alto contraste: solo los dos colores del sistema, sin luces, sombras ni niebla.
//   - Contornos (HighContrast = 1): las zonas claras de la textura pasan a primer plano y las
//     oscuras a fondo (la textura se conserva como FORMA) y los bordes de la silueta (N·V
//     pequeño) se pintan en primer plano.
//   - Siluetas (HighContrast = 2): el objeto entero en primer plano sobre el fondo.
// En ambos, antes se dibuja una pasada de CONTORNO (OutlineWidth > 0): la malla inflada a lo
// largo de sus normales, solo caras traseras y en primer plano. Lo que asoma alrededor del
// objeto es un trazo de grosor fijo en píxeles que cierra siempre la silueta.

cbuffer FMeshObjectConstants : register(b0)
{
    row_major float4x4 WorldViewProj;
    row_major float4x4 World;    // escala uniforme: también vale para las normales
    float4 CameraPosition;       // xyz = posición; w = 1 si la proyección es ortográfica
    float4 CameraForward;        // xyz = dirección de la mirada (para la ortográfica)
    float4 Foreground;           // color de primer plano del sistema (alto contraste)
    float4 Background;           // color de fondo del sistema (alto contraste)
    float HighContrast;          // 0 = colores normales, 1 = contornos, 2 = siluetas
    float OutlineWidth;          // > 0: pasada de contorno; unidades del mundo que se infla la malla
    float2 ObjectPadding;
};

cbuffer FMaterialConstants : register(b1)
{
    float4 BaseColorFactor;
    float4 EmissiveFactor;       // rgb ya multiplicado por la intensidad
    float MetallicFactor;
    float RoughnessFactor;
    float NormalScale;
    float MaterialPadding;
};

Texture2D BaseColorTexture : register(t0);
Texture2D MetallicRoughnessTexture : register(t1); // G = rugosidad, B = metálico
Texture2D NormalTexture : register(t2);
Texture2D EmissiveTexture : register(t3);
Texture2D<float> ShadowMap : register(t4);
SamplerState MaterialSampler : register(s0);
SamplerComparisonState ShadowSampler : register(s1);

// Debe coincidir con FLightingConstants (Lighting.h).
struct FLocalLight
{
    float4 PositionRange;     // xyz posición (cm), w alcance (cm)
    float4 ColorIntensity;    // rgb color, w intensidad a 1 m
    float4 DirectionCosOuter; // xyz dirección del foco, w coseno exterior
    float4 Params;            // x coseno interior, y 1 = foco
};

cbuffer FLightingConstants : register(b2)
{
    row_major float4x4 ShadowViewProj;
    float4 SunToLight;  // xyz hacia el sol, w intensidad
    float4 SunColor;
    float4 SkyZenith;   // w intensidad ambiental
    float4 SkyHorizon;
    float4 SkyGround;
    float4 Fog;         // x densidad por cm, y inicio en cm, z 1 = activa
    float4 Shadow;      // x 1 = activa, y tamaño de texel, z sesgo, w desplazamiento por la normal (cm)
    uint LocalLightCount;
    uint3 LightPadding;
    FLocalLight LocalLights[4];
};

static const float Pi = 3.14159265f;

#ifdef FARO_SKINNED
#include "Skinning.hlsli"
#endif

struct FVertexInput
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float4 Tangent : TANGENT;
    float2 UV : TEXCOORD0;
#ifdef FARO_SKINNED
    uint4 Joints : BLENDINDICES;
    float4 Weights : BLENDWEIGHT;
#endif
};

struct FPixelInput
{
    float4 Position : SV_Position;
    float3 WorldPosition : POSITION1;
    float3 Normal : NORMAL;
    float4 Tangent : TANGENT;
    float2 UV : TEXCOORD0;
};

FPixelInput VSMain(FVertexInput Input)
{
    FPixelInput Output;
#ifdef FARO_SKINNED
    // Primero la pose y después todo lo demás: el contorno se infla con la normal ya girada.
    const float4x4 Skin = GetSkinMatrix(Input.Joints, Input.Weights);
    Input.Position = mul(float4(Input.Position, 1.0f), Skin).xyz;
    Input.Normal = mul(float4(Input.Normal, 0.0f), Skin).xyz;
    Input.Tangent.xyz = mul(float4(Input.Tangent.xyz, 0.0f), Skin).xyz;
#endif
    float3 Position = Input.Position + Input.Normal * OutlineWidth;
    Output.Position = mul(float4(Position, 1.0f), WorldViewProj);
    Output.WorldPosition = mul(float4(Input.Position, 1.0f), World).xyz;
    Output.Normal = mul(float4(Input.Normal, 0.0f), World).xyz;
    Output.Tangent = float4(mul(float4(Input.Tangent.xyz, 0.0f), World).xyz, Input.Tangent.w);
    Output.UV = Input.UV;
    return Output;
}

// --- BRDF ---------------------------------------------------------------------------------
float DistributionGGX(float NdotH, float Roughness)
{
    const float Alpha = Roughness * Roughness;
    const float Alpha2 = Alpha * Alpha;
    const float Denominator = NdotH * NdotH * (Alpha2 - 1.0f) + 1.0f;
    return Alpha2 / max(Pi * Denominator * Denominator, 1e-6f);
}

float GeometrySmith(float NdotV, float NdotL, float Roughness)
{
    const float K = (Roughness + 1.0f) * (Roughness + 1.0f) / 8.0f; // remapeo para luces directas
    return (NdotV / (NdotV * (1.0f - K) + K)) * (NdotL / (NdotL * (1.0f - K) + K));
}

float3 FresnelSchlick(float CosTheta, float3 F0)
{
    return F0 + (1.0f - F0) * pow(1.0f - CosTheta, 5.0f);
}

// Luz que sale hacia la cámara por una luz que llega desde L con "radiancia" Radiance.
// Convención del motor: una superficie blanca mate de cara a una luz de intensidad 1 da 1.
float3 ShadeLight(float3 N, float3 V, float3 L, float3 Radiance, float3 Albedo, float3 F0, float Metallic, float Roughness)
{
    // Un solo retorno: con /Od, fxc avisa de variables "quizá sin iniciar" si hay retornos tempranos.
    float3 Result = float3(0.0f, 0.0f, 0.0f);
    const float NdotL = saturate(dot(N, L));
    if (NdotL > 0.0f)
    {
        const float3 H = normalize(V + L);
        const float NdotV = max(dot(N, V), 1e-4f);
        const float3 F = FresnelSchlick(saturate(dot(H, V)), F0);
        const float3 Specular = DistributionGGX(saturate(dot(N, H)), Roughness) * GeometrySmith(NdotV, NdotL, Roughness) * F /
                                max(4.0f * NdotV * NdotL, 1e-4f);
        const float3 Diffuse = (1.0f - F) * (1.0f - Metallic) * Albedo / Pi;
        Result = (Diffuse + Specular) * Pi * Radiance * NdotL;
    }
    return Result;
}

// 1 = iluminado, 0 = en sombra. Se desplaza el punto un poco a lo largo de la normal antes de
// llevarlo al espacio de la luz: evita que la superficie se haga sombra a sí misma ("acné").
float SampleSunShadow(float3 WorldPosition, float3 GeometryNormal)
{
    float Lit = 9.0f; // sin sombra (o fuera de la caja de la luz): iluminado
    if (Shadow.x > 0.5f)
    {
        const float3 Offset = WorldPosition + GeometryNormal * Shadow.w;
        const float4 LightSpace = mul(float4(Offset, 1.0f), ShadowViewProj);
        const float2 UV = LightSpace.xy * float2(0.5f, -0.5f) + 0.5f;
        const float Depth = LightSpace.z - Shadow.z;
        if (Depth < 1.0f)
        {
            Lit = 0.0f;
            [unroll] for (int Y = -1; Y <= 1; ++Y)
            {
                [unroll] for (int X = -1; X <= 1; ++X)
                {
                    Lit += ShadowMap.SampleCmpLevelZero(ShadowSampler, UV + float2(X, Y) * Shadow.y, Depth);
                }
            }
        }
    }
    return Lit / 9.0f;
}

float3 AmbientLight(float3 N)
{
    const float Up = N.z * 0.5f + 0.5f;
    const float3 Sky = lerp(SkyHorizon.rgb, SkyZenith.rgb, saturate(N.z));
    return lerp(SkyGround.rgb, Sky, Up) * SkyZenith.w;
}

float4 PSMain(FPixelInput Input) : SV_Target
{
    if (OutlineWidth > 0.0f || HighContrast > 1.5f)
    {
        return Foreground; // contorno, o silueta rellena
    }
    float4 Base = BaseColorFactor * BaseColorTexture.Sample(MaterialSampler, Input.UV);
    float4 MetalRough = MetallicRoughnessTexture.Sample(MaterialSampler, Input.UV);
    float Metallic = saturate(MetallicFactor * MetalRough.b);
    float Roughness = clamp(RoughnessFactor * MetalRough.g, 0.04f, 1.0f); // 0 exacto haría un brillo infinitamente fino

    // Espacio tangente: T hacia +U, B = w · (N × T) hacia arriba en la imagen (convención glTF).
    float3 N = normalize(Input.Normal);
    float3 T = Input.Tangent.xyz - N * dot(N, Input.Tangent.xyz);
    T = dot(T, T) > 1e-8f ? normalize(T) : float3(0.0f, 0.0f, 0.0f);
    float3 B = cross(N, T) * Input.Tangent.w;
    float3 TangentNormal = NormalTexture.Sample(MaterialSampler, Input.UV).xyz * 2.0f - 1.0f;
    TangentNormal.xy *= NormalScale;
    float3 Shading = normalize(T * TangentNormal.x + B * TangentNormal.y + N * max(TangentNormal.z, 1e-3f));

    float3 V = CameraPosition.w > 0.5f ? -CameraForward.xyz : normalize(CameraPosition.xyz - Input.WorldPosition);

    if (HighContrast > 0.5f)
    {
        float Luminance = dot(Base.rgb, float3(0.2126f, 0.7152f, 0.0722f));
        float Silhouette = step(dot(N, V), 0.3f);
        return lerp(Background, Foreground, max(step(0.5f, Luminance), Silhouette));
    }

    const float3 Albedo = Base.rgb;
    const float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), Albedo, Metallic);

    // Sol con sombra.
    float3 Color = ShadeLight(Shading, V, SunToLight.xyz, SunColor.rgb * SunToLight.w, Albedo, F0, Metallic, Roughness) *
                   SampleSunShadow(Input.WorldPosition, N);

    // Puntuales y focos.
    for (uint Index = 0; Index < LocalLightCount; ++Index)
    {
        const FLocalLight Light = LocalLights[Index];
        const float3 ToLight = Light.PositionRange.xyz - Input.WorldPosition;
        const float Distance = length(ToLight);
        const float3 L = ToLight / max(Distance, 1e-3f);
        // Atenuación (= ComputeLightAttenuation): ventana suave por inverso del cuadrado en metros.
        const float Ratio = Distance / Light.PositionRange.w;
        const float Window = saturate(1.0f - Ratio * Ratio * Ratio * Ratio);
        const float Metres = Distance / 100.0f;
        float Attenuation = Window * Window / (Metres * Metres + 1.0f);
        if (Light.Params.y > 0.5f)
        {
            // Cono (= ComputeSpotFactor).
            const float CosAngle = dot(-L, Light.DirectionCosOuter.xyz);
            const float Spot = saturate((CosAngle - Light.DirectionCosOuter.w) / max(Light.Params.x - Light.DirectionCosOuter.w, 1e-4f));
            Attenuation *= Spot * Spot;
        }
        Color += ShadeLight(Shading, V, L, Light.ColorIntensity.rgb * Light.ColorIntensity.w * Attenuation, Albedo, F0, Metallic,
                            Roughness);
    }

    // Ambiente hemisférico: difuso + un reflejo aproximado del cielo (más nítido cuanto más liso).
    const float NdotV = saturate(dot(Shading, V));
    const float3 AmbientFresnel = F0 + (max(1.0f - Roughness, F0) - F0) * pow(1.0f - NdotV, 5.0f);
    const float3 Reflected = reflect(-V, Shading);
    Color += AmbientLight(Shading) * Albedo * (1.0f - Metallic) +
             AmbientFresnel * lerp(SkyHorizon.rgb, SkyZenith.rgb, saturate(Reflected.z)) * SkyZenith.w * (1.0f - 0.7f * Roughness);

    Color += EmissiveFactor.rgb * EmissiveTexture.Sample(MaterialSampler, Input.UV).rgb;

    // Niebla exponencial con el color del horizonte (el mismo del cielo de fondo).
    if (Fog.z > 0.5f)
    {
        const float ViewDistance = CameraPosition.w > 0.5f ? 0.0f : distance(CameraPosition.xyz, Input.WorldPosition);
        const float FogAmount = 1.0f - exp(-Fog.x * max(ViewDistance - Fog.y, 0.0f));
        Color = lerp(Color, SkyHorizon.rgb, saturate(FogAmount));
    }
    return float4(Color, Base.a);
}
