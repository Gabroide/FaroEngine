// ContentShell.h — lo que el Content Browser le pide a Windows: confirmar y mandar a la Papelera (08B).
#pragma once

#include <windows.h>

#include <filesystem>
#include <vector>

#include "String/FaroString.h"

namespace Faro::Editor
{
    struct FConfirmDesc
    {
        FString Title;
        FString Question; // la frase grande: «¿Eliminar Casa?»
        FString Details;
        FString Accept; // qué hace el botón, no «Sí»
        bool bWarning = false; // icono de aviso; el texto de Details dice de qué
    };

    // Diálogo de tareas de Windows, que los lectores leen entero. El botón de fábrica es Cancelar.
    [[nodiscard]] bool RunConfirmDialog(HWND Owner, const FConfirmDesc& Desc);

    // Carpeta elegida con el diálogo de Windows. Vacía = cancelado.
    [[nodiscard]] std::filesystem::path AskForFolder(HWND Owner, const FString& Title);

    // Si en esa unidad no hay Papelera, Windows avisa de que el borrado sería definitivo y se puede
    // cancelar. false = no se ha borrado todo.
    [[nodiscard]] bool MoveToRecycleBin(HWND Owner, const std::vector<std::filesystem::path>& Paths);
}
