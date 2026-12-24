// NameDialog.h — pedir un nombre o una carpeta: renombrar, carpeta nueva, mover y colecciones (08B).
//
// Un solo campo. Con Items es una lista desplegable en la que también se puede escribir. Aceptar llama a
// Apply, que hace el trabajo: si devuelve un error, el diálogo sigue abierto, lo enseña y lo dice, y el
// foco vuelve al campo con lo escrito, para corregirlo sin empezar de nuevo.
#pragma once

#include <windows.h>

#include <functional>

#include "Containers/Array.h"
#include "String/FaroString.h"

namespace Faro::Editor
{
    struct FNameDialogDesc
    {
        FString Title;
        FString Label;  // «Nombre nuevo de Casa», sin dos puntos
        FString Accept; // texto del botón
        FString Help;   // F1
        FString Value;
        TArray<FString> Items;
        std::function<FString(const FString& Value)> Apply; // vacío = hecho
    };

    // Modal. true si Apply terminó bien.
    bool RunNameDialog(HWND Owner, const FNameDialogDesc& Desc, HFONT Font);
}
