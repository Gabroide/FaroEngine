// AssetImporter.h — crea assets a partir de archivos de origen y los reimporta cuando cambian.
//
// Un archivo puede dar varios assets: una malla glTF crea también sus materiales y sus texturas, y
// las dependencias van malla → material → textura.
//
// Reimportar conserva los GUID: cada asset recuerda de qué archivo y de qué pieza salió, y quien lo
// usa no se entera del cambio. Todo se lee y convierte en memoria antes de escribir nada: si el
// origen está dañado, los assets anteriores quedan intactos.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Assets/AssetRegistry.h"

namespace Faro
{
    struct FImportedAsset
    {
        FGuid Id;
        FString Path;
        EAssetType Type = EAssetType::Unknown;
        bool bCreated = false; // false = ya existía y se ha actualizado
    };

    struct FAssetImportResult
    {
        FGuid MainAsset;
        std::vector<FImportedAsset> Assets; // los escritos, con el principal al final
        std::vector<FString> Warnings;      // p. ej. una textura que falta
        FString Error;
    };

    class FAssetImporter
    {
    public:
        explicit FAssetImporter(FAssetRegistry& InRegistry) : Registry(InRegistry) {}

        // Tipo del asset principal según la extensión; Unknown si no se puede importar.
        [[nodiscard]] static EAssetType GetImportType(const std::filesystem::path& Source);

        // Folder: carpeta virtual de destino ("/Game/Casas"). Si ese archivo ya se importó en ella,
        // actualiza el asset con las opciones nuevas en vez de crear otro.
        bool Import(const std::filesystem::path& Source, const FString& Folder, const FAssetImportSettings& Settings,
                    FAssetImportResult& Out);
        // Con las opciones guardadas. Un material o una textura incrustada reimportan su malla.
        bool Reimport(const FGuid& Id, FAssetImportResult& Out);

        // Ruta real de FAssetSourceFile::Path. nullopt si su punto de montaje ya no existe.
        [[nodiscard]] static std::optional<std::filesystem::path> ResolveSource(const FVirtualFileSystem& FileSystem, const FString& Path);

    private:
        FAssetRegistry& Registry;
    };

    // Vigila los archivos de origen. Se consulta de vez en cuando (Poll) en lugar de usar avisos del
    // sistema: los orígenes pueden estar en cualquier carpeta y también en unidades de red, donde
    // ReadDirectoryChangesW no es fiable. Mirar la fecha es barato; el hash solo se calcula si cambia.
    class FAssetSourceMonitor
    {
    public:
        // Assets principales cuyo origen ya no coincide con lo importado. Cada cambio se devuelve una
        // sola vez, y solo cuando el archivo lleva dos consultas igual: antes, quizá el otro programa
        // siga escribiéndolo. La primera pareja de consultas detecta lo que cambió con el editor cerrado.
        [[nodiscard]] std::vector<FGuid> Poll(const FAssetRegistry& Registry);

        // Comprobación inmediata y completa, sin esperas (orden «Reimportar modificados»).
        [[nodiscard]] static std::vector<FGuid> FindModified(const FAssetRegistry& Registry);

    private:
        struct FState
        {
            std::filesystem::file_time_type Time{};
            uint64 Size = 0;
            bool bSettled = false;
        };
        std::unordered_map<std::string, FState> States; // clave: FAssetSourceFile::Path
    };
}
