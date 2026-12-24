// PropertyUnits.h — unidades de las propiedades reflejadas, en palabras completas.
//
// Van en un solo sitio para que todas las clases digan lo mismo ("centímetros", nunca "cm"): los
// lectores de pantalla leen mal las abreviaturas y el panel Detalles muestra el valor con su unidad.
#pragma once

#include "String/Text.h"

namespace Faro::PropertyUnits
{
    [[nodiscard]] inline FText Centimeters() { return FARO_TEXT("Unidades", "Centimetros", "centímetros"); }
    [[nodiscard]] inline FText Kilograms() { return FARO_TEXT("Unidades", "Kilogramos", "kilogramos"); }
    [[nodiscard]] inline FText Seconds() { return FARO_TEXT("Unidades", "Segundos", "segundos"); }
    [[nodiscard]] inline FText Hertz() { return FARO_TEXT("Unidades", "Hercios", "hercios"); }
    [[nodiscard]] inline FText Degrees() { return FARO_TEXT("Unidades", "Grados", "grados"); }
    [[nodiscard]] inline FText DegreesPerSecond() { return FARO_TEXT("Unidades", "GradosPorSegundo", "grados por segundo"); }
    [[nodiscard]] inline FText CentimetersPerSecond()
    {
        return FARO_TEXT("Unidades", "CentimetrosPorSegundo", "centímetros por segundo");
    }
    [[nodiscard]] inline FText CentimetersPerSecondSquared()
    {
        return FARO_TEXT("Unidades", "CentimetrosPorSegundoCuadrado", "centímetros por segundo al cuadrado");
    }
}
