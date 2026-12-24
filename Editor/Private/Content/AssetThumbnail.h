// AssetThumbnail.h — miniaturas de los assets para la cuadrícula del Content Browser (etapa 08B).
//
// Se dibujan en la CPU: son pequeñas, salen de una en una y así no dependen del dispositivo gráfico del
// viewport. Solo adornan: el nombre y el tipo van siempre escritos.
//   Malla: vista de tres cuartos con el color de sus materiales. Material: una esfera. Textura: la imagen
//   sobre cuadros. Sonido: su forma de onda.
#pragma once

#include <vector>

#include "Assets/AssetRegistry.h"

namespace Faro::Editor
{
    struct FThumbnail
    {
        int32 Size = 0;
        std::vector<uint32> Pixels; // 0xAARRGGBB, por filas desde arriba
    };

    // Back y Fore: 0xRRGGBB. Un asset que no se puede leer da un aspa.
    [[nodiscard]] FThumbnail MakeAssetThumbnail(const FAssetRegistry& Registry, const FGuid& Id, int32 Size, uint32 Back, uint32 Fore);
    [[nodiscard]] FThumbnail MakeFolderThumbnail(int32 Size, uint32 Back, uint32 Fore);
    [[nodiscard]] FThumbnail MakeFileThumbnail(int32 Size, uint32 Back, uint32 Fore);
}
