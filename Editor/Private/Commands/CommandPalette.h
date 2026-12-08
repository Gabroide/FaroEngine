// CommandPalette.h — paleta de comandos (Ctrl+Mayús+P, o Herramientas > Paleta de comandos).
//
// Ventana modal con un cuadro de búsqueda y la lista de órdenes que coinciden (búsqueda difusa
// del registro). Pensada para los tres modos de uso:
//  - Teclado: se escribe, las flechas eligen sin salir del cuadro, Intro ejecuta y Esc cierra.
//  - Ratón: clic en la lista y botón Ejecutar, o doble clic en una orden.
//  - Lector de pantalla: el número de resultados se muestra en una etiqueta y se anuncia (con un
//    pequeño retraso para no interrumpir el eco de lo que se escribe); la orden elegida con las
//    flechas se anuncia aunque el foco siga en el cuadro de búsqueda.
#pragma once

#include <windows.h>

#include "Commands/EditorCommands.h"

namespace Faro::Editor
{
    // Muestra la paleta y espera. Devuelve el índice del comando elegido o INDEX_NONE si se
    // canceló. No ejecuta nada: quien llama devuelve antes el foco a donde estaba, para que la
    // orden actúe sobre el panel en el que se estaba trabajando.
    [[nodiscard]] int32 RunCommandPalette(HWND Owner, const FCommandRegistry& Registry, HFONT Font, float DpiScale);
}
