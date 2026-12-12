// TransformDialog.h — Transformación exacta (Ctrl+T con el foco en el viewport, etapa 06B).
//
// Nueve cuadros de texto en tres bloques (posición, rotación y escala), cada uno con su
// etiqueta visible, la unidad escrita a su derecha (centímetros, grados, veces) y un nombre
// accesible que también la incluye: el lector dice "Posición X, en centímetros, 150". Se
// admiten coma o punto decimal. Al aceptar, un valor que no es un número no cierra el diálogo:
// se anuncia cuál está mal, suena el aviso y el foco vuelve a ese cuadro con el texto marcado.
#pragma once

#include <windows.h>

#include "Math/FaroMath.h"
#include "String/FaroString.h"

namespace Faro::Editor
{
    struct FTransformDialogValues
    {
        FVector3 Location = FVector3::Zero;
        FRotator Rotation = FRotator::Zero;
        FVector3 Scale = FVector3::One;
    };

    // Subject: lo que se edita ("Faro_3", o "Faro_3 y otros 2 actores"). true si se aceptó.
    [[nodiscard]] bool RunTransformDialog(HWND Owner, const FString& Subject, FTransformDialogValues& InOutValues, HFONT Font, float DpiScale);
}
