// ImportDialog.h — opciones de importación de assets (Archivo > Importar, etapa 08A).
//
// Solo muestra las opciones de los tipos que se van a importar: con un sonido no hay que recorrer con
// Tab las de las mallas. La carpeta y la escala son listas desplegables en las que también se puede
// escribir, así que se rellenan igual de bien con ratón que con teclado. Un valor no válido no cierra
// el diálogo: se anuncia y el foco vuelve a su campo.
#pragma once

#include <windows.h>

#include "Assets/Asset.h"
#include "Containers/Array.h"
#include "String/FaroString.h"

namespace Faro::Editor
{
    struct FImportDialogValues
    {
        FString Subject; // "Casa.gltf", o "Casa.gltf y otros 2 archivos"
        bool bHasMeshes = false;
        bool bHasTextures = false;
        bool bHasSounds = false;
        FString Folder = "/Game";
        FAssetImportSettings Settings;
    };

    // Modal. true si se aceptó; entonces Folder y Settings llevan lo elegido.
    [[nodiscard]] bool RunImportDialog(HWND Owner, FImportDialogValues& InOutValues, HFONT Font);
}
