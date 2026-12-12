// FindActorDialog.h — Buscar actor por nombre (Ctrl+F con el foco en el viewport, etapa 06B).
//
// Igual que la paleta de comandos: un cuadro de búsqueda y la lista de actores cuyo nombre
// contiene lo escrito (sin distinguir mayúsculas, en orden natural). Las flechas eligen sin
// salir del cuadro, Intro selecciona el actor y Esc cierra. Con ratón: clic en la lista y
// botón Seleccionar, o doble clic. El número de resultados se ve en una etiqueta y se anuncia
// con un pequeño retraso para no tapar el eco de lo que se escribe.
#pragma once

#include <windows.h>

#include <functional>

#include "Containers/Array.h"
#include "String/FaroString.h"

namespace Faro
{
    class AActor;
}

namespace Faro::Editor
{
    // Describe da el texto de cada actor en la lista (nombre primero, luego dónde está).
    // Devuelve el actor elegido o nulo si se canceló.
    [[nodiscard]] AActor* RunFindActorDialog(HWND Owner, const TArray<AActor*>& Actors, const std::function<FString(const AActor*)>& Describe,
                                             HFONT Font, float DpiScale);
}
