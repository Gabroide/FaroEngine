// ShadowDepth.hlsl — pasada de profundidad desde la luz direccional (etapa 04C).
//
// Solo importa la profundidad que escribe el rasterizador: el píxel shader no devuelve color
// (no hay destino de color fijado). Usa el mismo formato de vértice que MeshPBR.hlsl.

cbuffer FShadowConstants : register(b0)
{
    row_major float4x4 WorldLightViewProj;
};

struct FVertexInput
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float4 Tangent : TANGENT;
    float2 UV : TEXCOORD0;
};

float4 VSMain(FVertexInput Input) : SV_Position
{
    return mul(float4(Input.Position, 1.0f), WorldLightViewProj);
}

void PSMain(float4 Position : SV_Position)
{
}
