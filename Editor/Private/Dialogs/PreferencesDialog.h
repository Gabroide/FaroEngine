// PreferencesDialog.h — diálogo modal de preferencias de accesibilidad (Editar > Preferencias,
// Ctrl+Coma).
//
// Controles comunes con etiqueta visible y letra de acceso (Alt+letra salta al control), en
// orden de tabulación de arriba abajo. F1 explica el control con el foco. "Aplicar" muestra el
// cambio en vivo sin cerrar; "Cancelar" deshace lo aplicado; "Restablecer" vuelve a los valores
// iniciales del editor (sin aplicarlos hasta Aplicar o Aceptar).
#pragma once

#include <windows.h>

#include <functional>

#include "Preferences/EditorPreferences.h"

namespace Faro::Editor
{
    struct FPreferencesDialogCallbacks
    {
        // Aplica las preferencias en vivo (fuente, colores, foco, verbosidad, sonidos).
        std::function<void(const FEditorPreferences&)> Apply;
        // Fuente vigente del editor (cambia al aplicar otra fuente o tamaño).
        std::function<HFONT()> GetFont;
        std::function<float()> GetDpiScale;
        // Abre los volúmenes por grupo (10), que tienen su propio diálogo y se guardan aparte.
        std::function<void(HWND Owner)> OpenVolume;
    };

    // Devuelve true si se aceptó. InOutPreferences queda con lo elegido (o como estaba si se canceló).
    bool RunPreferencesDialog(HWND Owner, FEditorPreferences& InOutPreferences, const FPreferencesDialogCallbacks& Callbacks);
}
