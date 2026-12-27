// UIRenderer.h — dibujo 2D de la interfaz de juego con Direct2D y DirectWrite.
//
// Dos piezas separadas a propósito:
//   - FUIDrawList: lista de órdenes (rectángulos, líneas, texto, imágenes) en píxeles. No toca la GPU:
//     los widgets la rellenan y las pruebas la pueden inspeccionar.
//   - FUIRenderer: ejecuta la lista sobre un FRenderTarget de Direct3D 11. Direct2D dibuja en la misma
//     textura (interoperabilidad DXGI), sin copias.
//
// DirectWrite mide y dibuja con el mismo diseño de texto: lo que se midió es lo que ocupa, también con
// texto al 225 % o con idiomas de letras anchas.
//
// Los colores son sRGB de 8 bits y se escriben tal cual (la swap chain no convierte): en alto contraste
// coinciden exactamente con los que el usuario eligió en Windows.
#pragma once

#include <memory>
#include <string_view>

#include "Containers/Array.h"
#include "GpuResources.h"
#include "Math/Color.h"
#include "Math/Vector2.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"
#include "TextureData.h"

namespace Faro::Renderer
{
    struct FUIRect
    {
        float X = 0.0f;
        float Y = 0.0f;
        float Width = 0.0f;
        float Height = 0.0f;

        [[nodiscard]] constexpr float Right() const noexcept { return X + Width; }
        [[nodiscard]] constexpr float Bottom() const noexcept { return Y + Height; }
        [[nodiscard]] constexpr FVector2 Center() const noexcept { return {X + Width * 0.5f, Y + Height * 0.5f}; }
        [[nodiscard]] constexpr bool IsEmpty() const noexcept { return Width <= 0.0f || Height <= 0.0f; }
        [[nodiscard]] constexpr bool Contains(FVector2 Point) const noexcept
        {
            return Point.X >= X && Point.X < Right() && Point.Y >= Y && Point.Y < Bottom();
        }
        // Crece (o encoge, si es negativo) lo mismo por los cuatro lados.
        [[nodiscard]] constexpr FUIRect Inflate(float Amount) const noexcept
        {
            return {X - Amount, Y - Amount, Width + 2.0f * Amount, Height + 2.0f * Amount};
        }
        [[nodiscard]] FUIRect Intersect(const FUIRect& Other) const noexcept;
    };

    FARO_ENUM(EUITextAlign, uint8, Left, Center, Right);

    struct FUITextStyle
    {
        FString Family = "Segoe UI";
        float Size = 16.0f; // altura de la letra en píxeles
        bool bBold = false;
    };

    // Medir texto sin saber quién lo dibuja: las pruebas usan uno falso de ancho fijo.
    class IUITextMeasurer
    {
    public:
        virtual ~IUITextMeasurer() = default;
        // Tamaño del texto partido en líneas para caber en MaxWidth.
        [[nodiscard]] virtual FVector2 MeasureText(std::string_view Text, const FUITextStyle& Style, float MaxWidth) = 0;
    };

    enum class EUIDrawType : uint8
    {
        FillRect,
        StrokeRect,
        Line,
        Text,
        Image,
        PushClip,
        PopClip,
    };

    struct FUIDrawCommand
    {
        EUIDrawType Type = EUIDrawType::FillRect;
        FUIRect Rect; // en una línea: X, Y = principio; Width, Height = desplazamiento hasta el final
        FColor Color;
        float Radius = 0.0f;    // esquinas redondeadas
        float Thickness = 1.0f; // contorno y líneas
        bool bDashed = false;
        FString Text;
        FUITextStyle TextStyle;
        EUITextAlign Align = EUITextAlign::Left;
        std::shared_ptr<const FTextureData> Image;
    };

    class FUIDrawList
    {
    public:
        void Clear() { Commands.clear(); }
        [[nodiscard]] bool IsEmpty() const noexcept { return Commands.empty(); }
        [[nodiscard]] const TArray<FUIDrawCommand>& GetCommands() const noexcept { return Commands; }

        void FillRect(const FUIRect& Rect, FColor Color, float Radius = 0.0f);
        // El trazo queda entero por dentro de Rect, así no lo recorta el vecino.
        void StrokeRect(const FUIRect& Rect, FColor Color, float Thickness, float Radius = 0.0f, bool bDashed = false);
        void Line(FVector2 From, FVector2 To, FColor Color, float Thickness);
        // Centrado en vertical dentro de Rect.
        void Text(const FUIRect& Rect, FString Text, const FUITextStyle& Style, FColor Color, EUITextAlign Align = EUITextAlign::Left);
        void Image(const FUIRect& Rect, std::shared_ptr<const FTextureData> Image);
        void PushClip(const FUIRect& Rect);
        void PopClip();
        // Las órdenes de otra lista, ampliadas o reducidas y después desplazadas: ver algo a otro tamaño sin
        // volver a colocarlo (DirectWrite escala la letra en proporción, así que las líneas se parten igual).
        void Append(const FUIDrawList& Other, FVector2 Offset, float Scale);

    private:
        TArray<FUIDrawCommand> Commands;
    };

    class FUIRenderer final : public IUITextMeasurer
    {
    public:
        FUIRenderer();
        ~FUIRenderer() override;
        FUIRenderer(const FUIRenderer&) = delete;
        FUIRenderer& operator=(const FUIRenderer&) = delete;

        // No necesita dispositivo: se puede medir antes de tener ventana.
        [[nodiscard]] FVector2 MeasureText(std::string_view Text, const FUITextStyle& Style, float MaxWidth) override;

        // Dibuja encima de lo que haya en Target. Crea lo que necesite la primera vez. Falso si no se pudo.
        bool Render(const FRenderTarget& Target, const FUIDrawList& List);
        // Lo mismo en una ventana sin Direct3D (el diseñador de interfaces del editor), sobre un fondo liso. La
        // ventana tiene que ser siempre la misma; el tamaño puede cambiar.
        bool RenderToWindow(void* Window, const FUIDrawList& List, FColor Background);
        // Suelta todo lo ligado a la GPU. Obligatorio antes de redimensionar la swap chain o de perder el
        // dispositivo; el siguiente Render lo rehace.
        // bSameDevice: solo va a cambiar la textura (otro tamaño), y lo caro de rehacer se conserva.
        void ReleaseTarget(bool bSameDevice = false) noexcept;

    private:
        struct FImpl;
        std::unique_ptr<FImpl> Impl;
    };
}
