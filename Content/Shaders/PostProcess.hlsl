// PostProcess.hlsl — pasada final: matriz de daltonismo y anti-parpadeo (etapa 04C).
//
// Un solo triángulo que cubre la pantalla, generado con SV_VertexID (sin búfer de vértices):
// los vértices 0, 1, 2 caen en (-1, 1), (3, 1) y (-1, -3); lo que sobra fuera se recorta.
// Se lee con Load (texel exacto, sin filtrar): entrada y salida tienen el mismo tamaño.

cbuffer FPostConstants : register(b0)
{
    float4 ColorRow0;
    float4 ColorRow1;
    float4 ColorRow2;
    float MaxStep;      // cambio máximo por canal en este fotograma (anti-parpadeo)
    float HistoryValid; // 1 si History tiene el fotograma anterior
    float AntiFlicker;  // 1 = activo
    float Padding;
};

Texture2D SceneColor : register(t0);
Texture2D History : register(t1);

float4 VSMain(uint VertexId : SV_VertexID) : SV_Position
{
    const float2 Corner = float2((VertexId << 1) & 2, VertexId & 2);
    return float4(Corner * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
}

float4 PSMain(float4 Position : SV_Position) : SV_Target
{
    const int3 Texel = int3(Position.xy, 0);
    const float3 Source = SceneColor.Load(Texel).rgb;
    float3 Color = saturate(float3(dot(ColorRow0.xyz, Source), dot(ColorRow1.xyz, Source), dot(ColorRow2.xyz, Source)));
    if (AntiFlicker > 0.5f && HistoryValid > 0.5f)
    {
        const float3 Previous = History.Load(Texel).rgb;
        Color = Previous + clamp(Color - Previous, -MaxStep, MaxStep);
    }
    return float4(Color, 1.0f);
}
