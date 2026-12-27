// AssetCooker.h — cocinado: prepara los assets para el Runtime.
//
// El juego terminado no necesita el JSON, ni saber de qué archivo salió cada asset. Cocinar copia solo
// los binarios a una carpeta aparte, con la misma estructura ("Game/Casas/Torre.fasset"), y escribe un
// índice. El Runtime abre el índice y encuentra cualquier asset sin recorrer el disco.
//
// La carpeta es desechable: se puede volver a cocinar encima, y lo que ya no existe se quita.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Assets/AssetRegistry.h"

namespace Faro
{
    inline constexpr const char* CookedIndexName = "FaroAssets.index";

    struct FCookResult
    {
        int32 AssetCount = 0;
        uint64 Bytes = 0;
        std::vector<FString> Warnings; // referencias rotas: el juego usará un sustituto
        FString Error;                 // no vacío = no se ha cocinado
    };

    // Tras cada asset. Falso = no seguir: CookAssets devuelve entonces falso con Error vacío.
    using FCookProgress = std::function<bool(int32 Done, int32 Total)>;

    // Un asset dañado detiene el cocinado; el índice anterior sigue entonces en su sitio. Directory no
    // puede estar dentro del contenido: el registro vería cada asset dos veces.
    bool CookAssets(const FAssetRegistry& Registry, const std::filesystem::path& Directory, FCookResult& Out, const FCookProgress& Progress = {});

    // Assets cocinados, solo lectura.
    class FCookedAssets
    {
    public:
        struct FEntry
        {
            FGuid Id;
            EAssetType Type = EAssetType::Unknown;
            FString Path; // virtual, sin extensión
        };

        bool Open(const std::filesystem::path& Directory, FString& OutError);
        bool Load(const FGuid& Id, FAsset& Out, FString& OutError) const;
        // Con o sin la extensión .fasset, sin distinguir mayúsculas.
        [[nodiscard]] const FEntry* FindByPath(std::string_view Path) const;
        [[nodiscard]] const std::vector<FEntry>& GetEntries() const noexcept { return Entries; } // por orden de ruta

    private:
        std::filesystem::path Directory;
        std::vector<FEntry> Entries;
        std::unordered_map<FGuid, size_t> ById;
        std::unordered_map<std::string, size_t> ByPath;
    };
}
