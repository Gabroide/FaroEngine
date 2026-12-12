// Picking.hlsl — búfer de identificadores para seleccionar con el ratón (etapa 06A).
//
// Cada objeto se dibuja con su número (ObjectId, 1..N; 0 = nada) en una textura R32_UINT con
// profundidad. Al leer el píxel bajo el puntero se sabe qué objeto se ve ahí, exactamente con
// la misma forma y oclusión que en pantalla (sin aproximar con cajas ni rayos). Usa el formato
// de vértice de MeshPBR.hlsl.

cbuffer FPickingConstants : register(b0)
{
    row_major float4x4 WorldViewProj;
    uint ObjectId;
    uint3 Padding;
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
    return mul(float4(Input.Position, 1.0f), WorldViewProj);
}

uint PSMain(float4 Position : SV_Position) : SV_Target
{
    return ObjectId;
}
