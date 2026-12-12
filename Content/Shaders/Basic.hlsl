// Basic.hlsl — shader de la escena de demostración (etapa 04A).
//
// Puntos de entrada fijos: VSMain y PSMain (los espera FShaderLibrary y el Custom Build Tool).
// Las matrices llegan por filas y con vectores fila (convención del motor, V' = V · M): por eso
// row_major y mul(vector, matriz).
//
// Alto contraste: con HighContrast = 1 solo se usan los dos colores del sistema (primer plano y
// fondo). El patrón de cuadros de la textura se conserva como FORMA, así el cubo se distingue
// sin depender de los colores de sus caras. El borde de cada cara se pinta siempre en primer
// plano: así la silueta queda cerrada aunque un cuadro oscuro (color de fondo) toque el borde.

cbuffer FObjectConstants : register(b0)
{
    row_major float4x4 WorldViewProj;
    float4 Foreground;   // color de primer plano del sistema (alto contraste)
    float4 Background;   // color de fondo del sistema (alto contraste)
    float HighContrast;  // 0 = colores normales, 1 = solo colores del sistema
    float3 Padding;
};

Texture2D BaseTexture : register(t0);
SamplerState BaseSampler : register(s0);

struct FVertexInput
{
    float3 Position : POSITION;
    float4 Color : COLOR;
    float2 UV : TEXCOORD0;
};

struct FPixelInput
{
    float4 Position : SV_Position;
    float4 Color : COLOR;
    float2 UV : TEXCOORD0;
};

FPixelInput VSMain(FVertexInput Input)
{
    FPixelInput Output;
    Output.Position = mul(float4(Input.Position, 1.0f), WorldViewProj);
    Output.Color = Input.Color;
    Output.UV = Input.UV;
    return Output;
}

float4 PSMain(FPixelInput Input) : SV_Target
{
    float4 Texel = BaseTexture.Sample(BaseSampler, Input.UV);
    float4 Normal = Input.Color * Texel;
    // Cuadro claro → primer plano; cuadro oscuro → fondo (contraste exacto del tema del sistema).
    float EdgeDistance = min(min(Input.UV.x, 1.0f - Input.UV.x), min(Input.UV.y, 1.0f - Input.UV.y));
    float IsEdge = step(EdgeDistance, 0.06f);
    float4 Contrast = lerp(Background, Foreground, max(step(0.5f, Texel.r), IsEdge));
    return lerp(Normal, Contrast, HighContrast);
}
