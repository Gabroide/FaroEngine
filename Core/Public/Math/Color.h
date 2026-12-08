// Color.h — colores: FColor (8 bits por canal, sRGB) y FLinearColor (float, espacio lineal).
//
// Por qué dos tipos: los colores que se ven y se teclean (#FF8000) están en sRGB, un espacio
// "curvado" para aprovechar mejor 8 bits según cómo percibe el ojo. Pero la luz se suma y se
// mezcla en espacio LINEAL. Mezclar en sRGB da degradados oscuros y sucios. Regla: FColor para
// almacenar y mostrar; FLinearColor para calcular.
//
// También incluye la luminancia relativa y la relación de contraste de WCAG 2: el editor las
// usa para garantizar foco visible y texto legible (contraste mínimo 3:1 y 4,5:1).
#pragma once

#include "Math/MathUtility.h"

namespace Faro
{
    struct FLinearColor;

    // Orden en memoria B, G, R, A: coincide con DXGI_FORMAT_B8G8R8A8_UNORM, el formato nativo
    // de las superficies de Windows, así que se copia sin reordenar canales.
    struct FColor
    {
        uint8 B = 0;
        uint8 G = 0;
        uint8 R = 0;
        uint8 A = 255;

        constexpr FColor() noexcept = default;
        constexpr FColor(uint8 InR, uint8 InG, uint8 InB, uint8 InA = 255) noexcept : B(InB), G(InG), R(InR), A(InA) {}

        // 0xRRGGBB, la forma en que se escriben los colores web (#RRGGBB). Alfa opaco.
        [[nodiscard]] static constexpr FColor FromHex(uint32 RGB) noexcept
        {
            return {static_cast<uint8>((RGB >> 16) & 0xFF), static_cast<uint8>((RGB >> 8) & 0xFF),
                    static_cast<uint8>(RGB & 0xFF)};
        }

        [[nodiscard]] FLinearColor ToLinear() const noexcept;

        [[nodiscard]] constexpr bool operator==(const FColor&) const noexcept = default;

        static const FColor White;
        static const FColor Black;
        static const FColor Transparent;
    };

    struct FLinearColor
    {
        float R = 0.0f;
        float G = 0.0f;
        float B = 0.0f;
        float A = 1.0f;

        constexpr FLinearColor() noexcept = default;
        constexpr FLinearColor(float InR, float InG, float InB, float InA = 1.0f) noexcept : R(InR), G(InG), B(InB), A(InA) {}

        // Conversión a 8 bits aplicando la curva sRGB (bSRGB = true, lo normal para mostrar)
        // o sin ella (para datos que no son color: normales, máscaras).
        [[nodiscard]] FColor ToFColor(bool bSRGB = true) const noexcept;

        // Luminancia relativa (WCAG 2): 0 negro, 1 blanco. Pondera el verde mucho más que el
        // azul porque el ojo es más sensible a él.
        [[nodiscard]] float GetLuminance() const noexcept { return 0.2126f * R + 0.7152f * G + 0.0722f * B; }

        // Relación de contraste WCAG entre dos colores opacos: de 1 (iguales) a 21 (negro y blanco).
        [[nodiscard]] static float ContrastRatio(const FLinearColor& A, const FLinearColor& B) noexcept;

        [[nodiscard]] constexpr FLinearColor operator+(const FLinearColor& C) const noexcept { return {R + C.R, G + C.G, B + C.B, A + C.A}; }
        [[nodiscard]] constexpr FLinearColor operator-(const FLinearColor& C) const noexcept { return {R - C.R, G - C.G, B - C.B, A - C.A}; }
        [[nodiscard]] constexpr FLinearColor operator*(const FLinearColor& C) const noexcept { return {R * C.R, G * C.G, B * C.B, A * C.A}; }
        [[nodiscard]] constexpr FLinearColor operator*(float S) const noexcept { return {R * S, G * S, B * S, A * S}; }

        [[nodiscard]] constexpr bool Equals(const FLinearColor& C, float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            return FMath::IsNearlyEqual(R, C.R, Tolerance) && FMath::IsNearlyEqual(G, C.G, Tolerance) &&
                   FMath::IsNearlyEqual(B, C.B, Tolerance) && FMath::IsNearlyEqual(A, C.A, Tolerance);
        }
        [[nodiscard]] constexpr bool operator==(const FLinearColor&) const noexcept = default;

        static const FLinearColor White;
        static const FLinearColor Black;
        static const FLinearColor Transparent;
        static const FLinearColor Red;
        static const FLinearColor Green;
        static const FLinearColor Blue;
    };

    inline constexpr FColor FColor::White{255, 255, 255};
    inline constexpr FColor FColor::Black{0, 0, 0};
    inline constexpr FColor FColor::Transparent{0, 0, 0, 0};

    inline constexpr FLinearColor FLinearColor::White{1.0f, 1.0f, 1.0f};
    inline constexpr FLinearColor FLinearColor::Black{0.0f, 0.0f, 0.0f};
    inline constexpr FLinearColor FLinearColor::Transparent{0.0f, 0.0f, 0.0f, 0.0f};
    inline constexpr FLinearColor FLinearColor::Red{1.0f, 0.0f, 0.0f};
    inline constexpr FLinearColor FLinearColor::Green{0.0f, 1.0f, 0.0f};
    inline constexpr FLinearColor FLinearColor::Blue{0.0f, 0.0f, 1.0f};
}
