// Color.cpp — conversiones sRGB ↔ lineal y contraste WCAG (ver Color.h).
#include "Math/Color.h"

#include <cmath>

namespace Faro
{
    namespace
    {
        // Curvas oficiales de sRGB (IEC 61966-2-1), con su tramo lineal cerca del negro.
        float SRGBToLinear(float Value)
        {
            return Value <= 0.04045f ? Value / 12.92f : std::pow((Value + 0.055f) / 1.055f, 2.4f);
        }

        float LinearToSRGB(float Value)
        {
            return Value <= 0.0031308f ? Value * 12.92f : 1.055f * std::pow(Value, 1.0f / 2.4f) - 0.055f;
        }

        uint8 QuantizeChannel(float Value)
        {
            // +0.5 redondea al entero más cercano en vez de truncar (0.999 → 255, no 254).
            return static_cast<uint8>(FMath::Clamp(Value, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    }

    FLinearColor FColor::ToLinear() const noexcept
    {
        constexpr float Inv255 = 1.0f / 255.0f;
        return {SRGBToLinear(R * Inv255), SRGBToLinear(G * Inv255), SRGBToLinear(B * Inv255), A * Inv255};
    }

    FColor FLinearColor::ToFColor(bool bSRGB) const noexcept
    {
        if (bSRGB)
        {
            return {QuantizeChannel(LinearToSRGB(FMath::Clamp(R, 0.0f, 1.0f))),
                    QuantizeChannel(LinearToSRGB(FMath::Clamp(G, 0.0f, 1.0f))),
                    QuantizeChannel(LinearToSRGB(FMath::Clamp(B, 0.0f, 1.0f))), QuantizeChannel(A)};
        }
        return {QuantizeChannel(R), QuantizeChannel(G), QuantizeChannel(B), QuantizeChannel(A)};
    }

    float FLinearColor::ContrastRatio(const FLinearColor& First, const FLinearColor& Second) noexcept
    {
        const float L1 = First.GetLuminance();
        const float L2 = Second.GetLuminance();
        const float Lighter = FMath::Max(L1, L2);
        const float Darker = FMath::Min(L1, L2);
        // El 0,05 modela el reflejo de la luz ambiente en la pantalla (definición de WCAG).
        return (Lighter + 0.05f) / (Darker + 0.05f);
    }
}
