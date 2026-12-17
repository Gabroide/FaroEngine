// ColorDialog.h — selector de color accesible (etapa 07A).
//
// El mismo color se puede elegir de cuatro formas, y cambiar una actualiza las demás: una lista de
// colores con nombre, tres deslizadores (tono, saturación y brillo), los canales en números y el
// código hexadecimal. El resultado se enseña como muestra Y con palabras ("naranja, #FF8000"), que
// además se anuncian: nunca solo color.
#pragma once

#include <windows.h>

#include "Math/Color.h"
#include "String/FaroString.h"

namespace Faro::Editor
{
    // Modal. Subject: la propiedad que se edita. Devuelve false si se canceló (InOutColor intacto).
    [[nodiscard]] bool RunColorDialog(HWND Owner, const FString& Subject, FLinearColor& InOutColor, HFONT Font, float DpiScale);
}
