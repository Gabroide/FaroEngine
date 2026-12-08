// TextViewerDialog.h — ventana modal para leer un texto largo (ayuda de atajos F1).
//
// Un cuadro de mensaje no se desplaza: con texto grande o al 200 % se sale de la pantalla y el
// lector lo lee de golpe. Aquí el texto va en un cuadro de solo lectura con barra de
// desplazamiento: se recorre por líneas con las flechas (el lector lee cada una), se puede
// seleccionar y copiar, y se cierra con Esc, Intro o el botón Cerrar.
#pragma once

#include <windows.h>

#include "String/FaroString.h"

namespace Faro::Editor
{
    void ShowTextViewer(HWND Owner, const FString& Title, const FString& Text, HFONT Font, float DpiScale);
}
