// ColorText.h — colores leídos, escritos y descritos con palabras (etapa 07A), sin ventanas.
//
// Un color no puede mostrarse solo como una muestra: quien no la ve necesita saber cuál es. Aquí
// un FLinearColor se convierte en "#RRGGBB" (sRGB, como en la web), en un nombre ("naranja claro")
// y en tono, saturación y brillo, que es como se elige un color con deslizadores.
#pragma once

#include "Containers/Array.h"
#include "Math/Color.h"
#include "String/FaroString.h"
#include "String/Text.h"

namespace Faro::Editor
{
    // Tono 0–360, saturación y brillo 0–1, sobre los valores sRGB (los que se perciben).
    struct FHsvColor
    {
        float Hue = 0.0f;
        float Saturation = 0.0f;
        float Value = 0.0f;
    };

    struct FNamedColor
    {
        FText Name;
        FColor Color;
    };

    [[nodiscard]] FHsvColor LinearToHsv(const FLinearColor& Color);
    [[nodiscard]] FLinearColor HsvToLinear(const FHsvColor& Hsv, float Alpha);

    // "#FF8000", o "#FF800080" si no es opaco. Los valores fuera de 0–1 se recortan.
    [[nodiscard]] FString FormatHexColor(const FLinearColor& Color);
    // Admite #RGB, #RRGGBB y #RRGGBBAA, con o sin almohadilla y en mayúsculas o minúsculas.
    // Sin canal alfa, conserva el de InOutColor.
    [[nodiscard]] bool TryParseHexColor(const FString& Text, FLinearColor& InOutColor);

    // "rojo", "azul oscuro", "gris claro"…
    [[nodiscard]] FString DescribeColor(const FLinearColor& Color);
    // Colores básicos para elegir de una lista.
    [[nodiscard]] const TArray<FNamedColor>& GetNamedColors();
}
