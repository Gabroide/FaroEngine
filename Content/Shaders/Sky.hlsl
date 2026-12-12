// Sky.hlsl — cielo de fondo: degradado cenit-horizonte-suelo y disco del sol (etapa 04C).
//
// Triángulo de pantalla completa (SV_VertexID). Cada píxel reconstruye la dirección en la que
// mira (con los ejes de la cámara y la tangente del campo de visión) y elige el color según su
// altura. Se dibuja antes que los objetos, sin profundidad: hace de "borrado" con forma de cielo.
// Los mismos colores son la luz ambiental de MeshPBR.hlsl y el color de la niebla.

cbuffer FSkyConstants : register(b0)
{
    float4 CameraForward; // w = 1 si la proyección es ortográfica
    float4 CameraRight;   // w = tangente de medio campo horizontal
    float4 CameraUp;      // w = tangente de medio campo vertical
    float4 Zenith;
    float4 Horizon;
    float4 Ground;
    float4 SunToLight;    // xyz hacia el sol
    float4 SunColor;
};

struct FSkyPixel
{
    float4 Position : SV_Position;
    float2 Ndc : TEXCOORD0;
};

FSkyPixel VSMain(uint VertexId : SV_VertexID)
{
    const float2 Corner = float2((VertexId << 1) & 2, VertexId & 2);
    FSkyPixel Output;
    Output.Ndc = Corner * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f);
    Output.Position = float4(Output.Ndc, 1.0f, 1.0f);
    return Output;
}

float3 SkyColor(float3 Direction)
{
    const float Height = Direction.z;
    // Potencias < 1: el horizonte ocupa una franja estrecha y el cenit domina hacia arriba.
    return Height >= 0.0f ? lerp(Horizon.rgb, Zenith.rgb, pow(saturate(Height), 0.6f))
                          : lerp(Horizon.rgb, Ground.rgb, pow(saturate(-Height), 0.4f));
}

float4 PSMain(FSkyPixel Input) : SV_Target
{
    float3 Direction = CameraForward.xyz;
    if (CameraForward.w < 0.5f)
    {
        Direction = normalize(CameraForward.xyz + Input.Ndc.x * CameraRight.w * CameraRight.xyz + Input.Ndc.y * CameraUp.w * CameraUp.xyz);
    }
    float3 Color = SkyColor(Direction);
    // Sol: disco de borde suave más un halo; solo en perspectiva (en ortográfica todas las
    // direcciones son la misma y el cielo es un color liso).
    if (CameraForward.w < 0.5f)
    {
        const float SunDot = dot(Direction, SunToLight.xyz);
        Color += SunColor.rgb * (smoothstep(0.9990f, 0.9996f, SunDot) + 0.25f * pow(saturate(SunDot), 64.0f));
    }
    return float4(Color, 1.0f);
}
