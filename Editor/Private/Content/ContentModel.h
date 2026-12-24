// ContentModel.h — qué enseña el Content Browser y qué dice, sin ventanas (etapa 08B).
//
// El árbol tiene las carpetas de cada montaje y, debajo, las colecciones: listas de assets hechas por el
// usuario, que no mueven nada en el disco. La lista de la derecha enseña lo que hay en el sitio elegido
// o, si se busca, lo que coincide en él y en todas sus subcarpetas.
#pragma once

#include <functional>

#include <vector>

#include "Assets/AssetRegistry.h"
#include "Containers/Array.h"
#include "Reflection/Reflection.h"
#include "String/Text.h"

namespace Faro
{
    class AActor;
}

namespace Faro::Editor
{
    // Saved/Config/ContentCollections.json.
    struct FContentCollection
    {
        FARO_STRUCT(FContentCollection)
        FARO_PROPERTY("Colección", FString, Name);
        FARO_PROPERTY("Colección", TArray<FString>, Assets); // GUID: sobreviven a los cambios de nombre
    };

    struct FContentCollections
    {
        FARO_STRUCT(FContentCollections)
        FARO_PROPERTY("Colecciones", int32, Version) = 1;
        FARO_PROPERTY("Colecciones", TArray<FContentCollection>, Items);

        [[nodiscard]] const FContentCollection* Find(std::string_view Name) const; // sin distinguir mayúsculas
        // Crea la colección si no existe. Devuelve cuántos no estaban ya.
        int32 Add(const FString& Name, const std::vector<FGuid>& Assets);
        int32 Remove(std::string_view Name, const std::vector<FGuid>& Assets);
        bool Delete(std::string_view Name);
        // false si no existe o si otra ya se llama así.
        bool Rename(std::string_view Name, const FString& NewName);
    };

    enum class EContentPlace : uint8
    {
        Folder,
        CollectionsRoot, // solo agrupa; no enseña nada
        Collection,
    };

    struct FContentPlace
    {
        EContentPlace Kind = EContentPlace::Folder;
        FString Path; // ruta virtual de la carpeta, o nombre de la colección

        bool operator==(const FContentPlace&) const = default;
    };

    struct FContentTreeNode
    {
        FContentPlace Place;
        int32 Depth = 0;
        FString Text;
    };

    enum class EContentItem : uint8
    {
        Folder,
        Asset,
        File, // archivo suelto (un shader, un origen): se ve, pero no se maneja desde aquí
    };

    struct FContentItem
    {
        EContentItem Kind = EContentItem::Asset;
        FGuid Id;     // solo assets
        FString Path; // virtual; los archivos, con extensión
        EAssetType Type = EAssetType::Unknown;
        FString Name;
        FString TypeText;
        FString SizeText;
        FString FolderText;
        FString Problem; // "Usa el material Madera, que ya no existe."; vacío si no hay

        // Mismo elemento, aunque hayan cambiado sus textos.
        [[nodiscard]] bool IsSame(const FContentItem& Other) const
        {
            return Kind == Other.Kind && (Kind == EContentItem::Asset ? Id == Other.Id : Path == Other.Path);
        }
        bool operator==(const FContentItem&) const = default;
    };

    struct FContentFilter
    {
        FContentPlace Place;
        FString Search;
        EAssetType Type = EAssetType::Unknown; // Unknown = todos
    };

    [[nodiscard]] FText GetAssetTypeDisplayName(EAssetType Type);

    // Carpetas en las que se guarda contenido, cada una seguida de las suyas. /Saved no: es del editor.
    [[nodiscard]] std::vector<FString> GetContentFolders(const FAssetRegistry& Registry);
    [[nodiscard]] TArray<FContentTreeNode> BuildContentTree(const FAssetRegistry& Registry, const FContentCollections& Collections);
    // Carpetas, assets y archivos, en ese orden y cada grupo por nombre.
    [[nodiscard]] TArray<FContentItem> BuildContentItems(const FAssetRegistry& Registry, const FContentCollections& Collections,
                                                         const FContentFilter& Filter);

    // Actores cuya malla es ese asset.
    [[nodiscard]] TArray<AActor*> FindActorsUsingAsset(const TArray<AActor*>& Actors, const FAssetRegistry& Registry, const FGuid& Id);
    // Pone la ruta actual en los actores que guardan una antigua. Devuelve cuántos ha cambiado.
    // Para elegir un asset: deja pasar los .fasset de esos tipos ("Sound;SoundCue") y cualquier otro archivo.
    // Vacía (sin filtro) si Types lo está o no hay registro. Registry debe vivir más que la función.
    [[nodiscard]] std::function<bool(const FString& Path)> MakeAssetTypeFilter(const FAssetRegistry* Registry, const FString& Types);
    // También los sonidos.
    int32 RefreshActorMeshPaths(const TArray<AActor*>& Actors, const FAssetRegistry& Registry);

    // Quién usa el asset y qué usa él, en líneas para leer con las flechas.
    [[nodiscard]] FString DescribeAssetReferences(const FAssetRegistry& Registry, const TArray<AActor*>& Actors, const FGuid& Id);

    // Assets que se borrarían: los elegidos y los de dentro de las carpetas elegidas, sin repetir.
    [[nodiscard]] std::vector<FGuid> GatherAssets(const FAssetRegistry& Registry, const TArray<FContentItem>& Items);
    // Una frase por cada uso que se rompería: "La malla Casa usa el material Pared." Los usos entre assets
    // que se borran juntos no cuentan. Vacío = nadie los echará de menos.
    [[nodiscard]] TArray<FString> DescribeUsesOf(const FAssetRegistry& Registry, const TArray<AActor*>& Actors, const std::vector<FGuid>& Ids);

    // "Carpeta nueva", o "Carpeta nueva 2" si ya existe.
    [[nodiscard]] FString MakeFreeFolderName(const FAssetRegistry& Registry, const FString& Parent);
}
