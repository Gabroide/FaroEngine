// Particles.hlsl — partículas (etapa 13C): cuadrados que miran a la cámara con un disco dentro.
//
// El disco se calcula, sin textura: opaco en el centro y transparente en el borde. El color llega con el alfa
// ya multiplicado; en las partículas aditivas el alfa es 0 y solo suman luz.
// En alto contraste (Outline.a = 1) el disco es liso, con un borde del color de fondo que lo separa de lo demás.

cbuffer FParticleConstants : register(b0)
{
    row_major float4x4 ViewProjection;
    float4 Outline;
};

struct FVertexInput
{
    float3 Position : POSITION;
    float2 Corner : TEXCOORD0;
    float4 Color : COLOR0;
};

struct FVertexOutput
{
    float4 Position : SV_Position;
    float2 Corner : TEXCOORD0;
    float4 Color : COLOR0;
};

FVertexOutput VSMain(FVertexInput Input)
{
    FVertexOutput Output;
    Output.Position = mul(float4(Input.Position, 1.0f), ViewProjection);
    Output.Corner = Input.Corner;
    Output.Color = Input.Color;
    return Output;
}

float4 PSMain(FVertexOutput Input) : SV_Target
{
    const float Distance = dot(Input.Corner, Input.Corner); // al cuadrado: 1 en el borde del disco
    clip(1.0f - Distance);
    if (Outline.a > 0.5f)
    {
        return Distance < 0.6f ? float4(Input.Color.rgb, 1.0f) : float4(Outline.rgb, 1.0f);
    }
    const float Softness = (1.0f - Distance) * (1.0f - Distance);
    return Input.Color * Softness;
}
