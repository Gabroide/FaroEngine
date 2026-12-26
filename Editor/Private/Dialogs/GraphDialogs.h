// GraphDialogs.h — diálogos del editor de grafos (etapa 11C): elegir un nodo, dar valor a un pin y crear una
// variable. Todos se pueden completar solo con el ratón: los números tienen botones de subir y bajar, y los
// nombres llegan ya propuestos.
#pragma once

#include <windows.h>

#include <functional>

#include "Graph/GraphCatalog.h"

namespace Faro::Editor
{
    // Lista con búsqueda. Índice de la entrada elegida, o INDEX_NONE.
    [[nodiscard]] int32 RunNodeSearchDialog(HWND Owner, const FString& Title, const TArray<FGraphCatalogEntry>& Entries, HFONT Font);
    // El mismo diálogo para elegir un pin: Name es el pin y Category, cómo está ahora. Accept, el texto del botón.
    [[nodiscard]] int32 RunPinSearchDialog(HWND Owner, const FString& Title, const TArray<FGraphCatalogEntry>& Pins, const FText& Accept, HFONT Font);

    // Número, vector, rotación o texto. Los sí o no y los colores no pasan por aquí.
    [[nodiscard]] bool RunPinValueDialog(HWND Owner, const FString& Title, Scripting::EGraphType Type, Scripting::FGraphValue& InOutValue, HFONT Font);

    // Create hace el trabajo; si devuelve un error, el diálogo lo enseña y sigue abierto.
    bool RunVariableDialog(HWND Owner, const FString& SuggestedName, const std::function<FString(FName Name, const Scripting::FGraphType& Type)>& Create,
                           HFONT Font);
}
