// ColorText.cpp — ver ColorText.h.
#include "Details/ColorText.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace Faro::Editor
{
    FHsvColor LinearToHsv(const FLinearColor& Color)
    {
        const FColor Srgb = Color.ToFColor(true);
        const float R = static_cast<float>(Srgb.R) / 255.0f;
        const float G = static_cast<float>(Srgb.G) / 255.0f;
        const float B = static_cast<float>(Srgb.B) / 255.0f;
        const float Max = std::max({R, G, B});
        const float Delta = Max - std::min({R, G, B});
        FHsvColor Hsv;
        Hsv.Value = Max;
        Hsv.Saturation = Max > 0.0f ? Delta / Max : 0.0f;
        if (Delta > 0.0f)
        {
            if (Max == R)
            {
                Hsv.Hue = 60.0f * ((G - B) / Delta);
            }
            else if (Max == G)
            {
                Hsv.Hue = 60.0f * ((B - R) / Delta + 2.0f);
            }
            else
            {
                Hsv.Hue = 60.0f * ((R - G) / Delta + 4.0f);
            }
            if (Hsv.Hue < 0.0f)
            {
                Hsv.Hue += 360.0f;
            }
        }
        return Hsv;
    }

    FLinearColor HsvToLinear(const FHsvColor& Hsv, float Alpha)
    {
        const float Hue = std::fmod(std::max(Hsv.Hue, 0.0f), 360.0f) / 60.0f;
        const float Chroma = Hsv.Value * Hsv.Saturation;
        const float Second = Chroma * (1.0f - std::fabs(std::fmod(Hue, 2.0f) - 1.0f));
        const float Base = Hsv.Value - Chroma;
        const float Table[6][3] = {{Chroma, Second, 0.0f}, {Second, Chroma, 0.0f}, {0.0f, Chroma, Second},
                                   {0.0f, Second, Chroma}, {Second, 0.0f, Chroma}, {Chroma, 0.0f, Second}};
        const float* const Rgb = Table[static_cast<int>(Hue) % 6];
        const auto ToByte = [Base](float Channel) {
            return static_cast<uint8>(std::clamp(std::lround((Channel + Base) * 255.0f), 0L, 255L));
        };
        FLinearColor Result = FColor(ToByte(Rgb[0]), ToByte(Rgb[1]), ToByte(Rgb[2])).ToLinear();
        Result.A = Alpha;
        return Result;
    }

    FString FormatHexColor(const FLinearColor& Color)
    {
        const FColor Srgb = Color.ToFColor(true);
        // Por copia: FString::Printf recibe referencias y los canales son campos del color.
        const int R = Srgb.R;
        const int G = Srgb.G;
        const int B = Srgb.B;
        const int A = Srgb.A;
        return A == 255 ? FString::Printf("#{:02X}{:02X}{:02X}", R, G, B) : FString::Printf("#{:02X}{:02X}{:02X}{:02X}", R, G, B, A);
    }

    bool TryParseHexColor(const FString& Text, FLinearColor& InOutColor)
    {
        std::string Digits(Text.TrimStartAndEnd().View());
        if (!Digits.empty() && Digits.front() == '#')
        {
            Digits.erase(0, 1);
        }
        if (Digits.size() == 3) // #F80 = #FF8800
        {
            Digits = {Digits[0], Digits[0], Digits[1], Digits[1], Digits[2], Digits[2]};
        }
        if (Digits.size() != 6 && Digits.size() != 8)
        {
            return false;
        }
        int Bytes[4] = {0, 0, 0, 0};
        for (size_t Index = 0; Index < Digits.size(); ++Index)
        {
            const char Digit = Digits[Index];
            int Value = 0;
            if (Digit >= '0' && Digit <= '9')
            {
                Value = Digit - '0';
            }
            else if (Digit >= 'a' && Digit <= 'f')
            {
                Value = Digit - 'a' + 10;
            }
            else if (Digit >= 'A' && Digit <= 'F')
            {
                Value = Digit - 'A' + 10;
            }
            else
            {
                return false;
            }
            Bytes[Index / 2] = Bytes[Index / 2] * 16 + Value;
        }
        const float Alpha = Digits.size() == 8 ? static_cast<float>(Bytes[3]) / 255.0f : InOutColor.A;
        InOutColor = FColor(static_cast<uint8>(Bytes[0]), static_cast<uint8>(Bytes[1]), static_cast<uint8>(Bytes[2])).ToLinear();
        InOutColor.A = Alpha;
        return true;
    }

    FString DescribeColor(const FLinearColor& Color)
    {
        const FHsvColor Hsv = LinearToHsv(Color);
        if (Hsv.Value < 0.1f)
        {
            return FARO_TEXT("Colores", "Negro", "negro").ToString();
        }
        if (Hsv.Saturation < 0.1f)
        {
            if (Hsv.Value > 0.95f)
            {
                return FARO_TEXT("Colores", "Blanco", "blanco").ToString();
            }
            if (Hsv.Value > 0.7f)
            {
                return FARO_TEXT("Colores", "GrisClaro", "gris claro").ToString();
            }
            return Hsv.Value > 0.35f ? FARO_TEXT("Colores", "Gris", "gris").ToString()
                                     : FARO_TEXT("Colores", "GrisOscuro", "gris oscuro").ToString();
        }
        // El marrón no es un tono propio: es un naranja con poco brillo.
        if (Hsv.Hue >= 15.0f && Hsv.Hue < 45.0f && Hsv.Value < 0.65f)
        {
            return FARO_TEXT("Colores", "Marron", "marrón").ToString();
        }
        struct FHueName
        {
            float End;
            FText Name;
        };
        const FHueName Names[] = {
            {15.0f, FARO_TEXT("Colores", "Rojo", "rojo")},         {45.0f, FARO_TEXT("Colores", "Naranja", "naranja")},
            {70.0f, FARO_TEXT("Colores", "Amarillo", "amarillo")}, {160.0f, FARO_TEXT("Colores", "Verde", "verde")},
            {200.0f, FARO_TEXT("Colores", "Cian", "cian")},        {255.0f, FARO_TEXT("Colores", "Azul", "azul")},
            {290.0f, FARO_TEXT("Colores", "Violeta", "violeta")},  {345.0f, FARO_TEXT("Colores", "Magenta", "magenta")},
            {361.0f, FARO_TEXT("Colores", "Rojo", "rojo")},
        };
        FString Name;
        for (const FHueName& Candidate : Names)
        {
            if (Hsv.Hue < Candidate.End)
            {
                Name = Candidate.Name.ToString();
                break;
            }
        }
        if (Hsv.Value < 0.55f)
        {
            return FARO_TEXT("Colores", "Oscuro", "{} oscuro").ToString().Replace("{}", Name.View());
        }
        if (Hsv.Saturation < 0.5f)
        {
            return FARO_TEXT("Colores", "Claro", "{} claro").ToString().Replace("{}", Name.View());
        }
        return Name;
    }

    const TArray<FNamedColor>& GetNamedColors()
    {
        static const TArray<FNamedColor> Colors = {
            {FARO_TEXT("Colores", "Blanco", "blanco"), FColor(255, 255, 255)},
            {FARO_TEXT("Colores", "GrisClaro", "gris claro"), FColor(200, 200, 200)},
            {FARO_TEXT("Colores", "Gris", "gris"), FColor(128, 128, 128)},
            {FARO_TEXT("Colores", "GrisOscuro", "gris oscuro"), FColor(64, 64, 64)},
            {FARO_TEXT("Colores", "Negro", "negro"), FColor(0, 0, 0)},
            {FARO_TEXT("Colores", "Rojo", "rojo"), FColor(255, 0, 0)},
            {FARO_TEXT("Colores", "Naranja", "naranja"), FColor(255, 128, 0)},
            {FARO_TEXT("Colores", "Marron", "marrón"), FColor(140, 80, 30)},
            {FARO_TEXT("Colores", "Amarillo", "amarillo"), FColor(255, 255, 0)},
            {FARO_TEXT("Colores", "Verde", "verde"), FColor(0, 255, 0)},
            {FARO_TEXT("Colores", "Cian", "cian"), FColor(0, 255, 255)},
            {FARO_TEXT("Colores", "Azul", "azul"), FColor(0, 0, 255)},
            {FARO_TEXT("Colores", "Violeta", "violeta"), FColor(128, 0, 255)},
            {FARO_TEXT("Colores", "Magenta", "magenta"), FColor(255, 0, 255)},
        };
        return Colors;
    }
}
