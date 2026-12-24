// AssetPickerDialog.h — elegir un archivo de contenido escribiendo parte de su nombre (etapa 07A).
//
// Lista los archivos de las carpetas montadas (/Engine y, cuando exista, /Game) con las extensiones
// que admite la propiedad. Se maneja como la búsqueda de actores: escribir filtra, las flechas
// eligen sin salir del cuadro, Intro acepta y Esc cancela. La primera opción es no poner ninguno.
#pragma once

#include <windows.h>

#include <functional>

#include "String/FaroString.h"

namespace Faro::Editor
{
    // ¿Existe el archivo? Admite rutas virtuales ("/Engine/Meshes/A.gltf") y relativas a Content.
    [[nodiscard]] bool DoesAssetExist(const FString& Path);

    // Descarta archivos que tienen la extensión pero no sirven.
    using FAssetPathFilter = std::function<bool(const FString& Path)>;
    // Modal. Subject: la propiedad. Extensions: "gltf;obj". Devuelve false si se canceló.
    // bAllowNone: ofrecer «(ninguno)» (ruta vacía). Sin él sale elegido el primer archivo.
    [[nodiscard]] bool RunAssetPickerDialog(HWND Owner, const FString& Subject, const FString& Extensions, FString& InOutPath, HFONT Font,
                                            float DpiScale, bool bAllowNone = true, const FAssetPathFilter& Accept = {});
}
