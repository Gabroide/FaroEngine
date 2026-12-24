// AssetPayloads.h — qué hay dentro de los datos de cada tipo de asset.
//
// Las referencias a otros assets van por GUID. La lista Dependencies de la cabecera repite esos GUID
// para que el registro conozca el grafo sin abrir los datos; quien escribe un asset llena las dos.
// Las lecturas validan todo (tamaños, índices, rangos): lo que devuelven se puede subir a la GPU o
// reproducir sin más comprobaciones.
#pragma once

#include <span>
#include <vector>

#include "Guid.h"
#include "MeshData.h"
#include "SoundCue.h"
#include "SoundData.h"
#include "TextureData.h"

namespace Faro
{
    struct FStaticMeshAssetData
    {
        // Mesh.Materials solo conserva el nombre de cada hueco; los valores están en el asset Material.
        Renderer::FMeshData Mesh;
        std::vector<FGuid> Materials; // uno por hueco; no válido = material por defecto
    };

    struct FMaterialAssetData
    {
        // Las FMeshTextureRef de Desc van vacías: las texturas son los GUID de abajo.
        Renderer::FMeshMaterialDesc Desc;
        FGuid BaseColorTexture;
        FGuid MetallicRoughnessTexture;
        FGuid NormalTexture;
        FGuid EmissiveTexture;
    };

    [[nodiscard]] std::vector<uint8> WriteMeshPayload(const FStaticMeshAssetData& Data);
    [[nodiscard]] std::vector<uint8> WriteMaterialPayload(const FMaterialAssetData& Data);
    [[nodiscard]] std::vector<uint8> WriteTexturePayload(const Renderer::FTextureData& Data);
    [[nodiscard]] std::vector<uint8> WriteSoundPayload(const Audio::FSoundData& Data);
    // Los sonidos del cue van también en las dependencias de la cabecera.
    [[nodiscard]] std::vector<uint8> WriteSoundCuePayload(const Audio::FSoundCue& Cue);

    bool ReadMeshPayload(std::span<const uint8> Bytes, FStaticMeshAssetData& Out, FString& OutError);
    bool ReadMaterialPayload(std::span<const uint8> Bytes, FMaterialAssetData& Out, FString& OutError);
    bool ReadTexturePayload(std::span<const uint8> Bytes, Renderer::FTextureData& Out, FString& OutError);
    bool ReadSoundPayload(std::span<const uint8> Bytes, Audio::FSoundData& Out, FString& OutError);
    bool ReadSoundCuePayload(std::span<const uint8> Bytes, Audio::FSoundCue& Out, FString& OutError);
}
