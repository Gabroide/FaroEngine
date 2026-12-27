// SettingsDialog.h — diálogo de ajustes hecho por reflexión, con buscador (etapa 14B).
//
// No conoce ningún ajuste: enseña las filas que saca FDetailsModel del objeto que se le da, agrupadas por categorías. Cada
// una lleva el control que le toca (casilla, lista, número o texto), su nombre y, con F1, su explicación y su valor de serie.
#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "Details/DetailsModel.h"
#include "Settings/EditorSettings.h"

namespace Faro::Editor
{
    struct FSettingsDialogDesc
    {
        FString Title;
        UObject* Object = nullptr;
        // Valores que se eligen de una lista; vacía si no.
        std::function<TArray<FSettingChoice>(const FDetailsRow& Row)> GetChoices;
        // Botón Aplicar: prueba los valores sin cerrar. Sin ella no hay botón. Puede corregir los del objeto.
        std::function<void()> Apply;
        // La letra del editor, que Aplicar puede cambiar.
        std::function<HFONT()> GetFont;
        // Al aceptar, con el diálogo aún abierto: vacío si vale; si no, qué pasa, y no se cierra. OutProperty: de qué ajuste es.
        std::function<FString(FName& OutProperty)> Accept;
        // Un botón más, para lo que tiene su propio diálogo.
        FText ExtraLabel;
        FString ExtraHelp;
        std::function<void(HWND Owner)> Extra;
    };

    // Los cambios van directos al objeto. Falso si se cancela: quien llama tira el objeto y deshace lo aplicado.
    bool RunSettingsDialog(HWND Owner, HFONT Font, const FSettingsDialogDesc& Desc);

    // Familias de letra legibles instaladas en Windows, en orden alfabético.
    [[nodiscard]] std::vector<std::wstring> EnumerateFontFaces();
}
