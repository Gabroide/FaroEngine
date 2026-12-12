// Overlay.hlsl — superposición del editor (etapa 06A): gizmos, caja de selección y recuadro.
//
// Triángulos con color por vértice, sin luz ni textura: lo que se dibuja encima de la escena
// tiene que verse igual con cualquier iluminación. Transform lleva cada vértice a recorte:
// la vista-proyección de la cámara para lo que está en el mundo, o la identidad para lo que ya
// viene en coordenadas de pantalla normalizadas (el recuadro de selección).

cbuffer FOverlayConstants : register(b0)
{
    row_major float4x4 Transform;
};

struct FVertexInput
{
    float3 Position : POSITION;
    float4 Color : COLOR0;
};

struct FVertexOutput
{
    float4 Position : SV_Position;
    float4 Color : COLOR0;
};

FVertexOutput VSMain(FVertexInput Input)
{
    FVertexOutput Output;
    Output.Position = mul(float4(Input.Position, 1.0f), Transform);
    Output.Color = Input.Color;
    return Output;
}

float4 PSMain(FVertexOutput Input) : SV_Target
{
    return Input.Color;
}
