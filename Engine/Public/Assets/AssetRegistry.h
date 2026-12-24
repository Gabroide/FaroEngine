// AssetRegistry.h — catálogo de los assets de los puntos de montaje: GUID, tipo, ruta y dependencias.
//
// Solo guarda cabeceras: saber qué hay y quién usa a quién no obliga a cargar mallas ni texturas.
// La ruta de un asset es virtual y sin extensión: "/Game/Casas/Torre".
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Assets/Asset.h"
#include "FileSystem/VirtualFileSystem.h"

namespace Faro
{
    struct FAssetInfo
    {
        FAssetHeader Header;
        FString Path;

        // Último tramo de la ruta: "Torre".
        [[nodiscard]] FString GetName() const;
    };

    struct FBrokenDependency
    {
        FGuid Owner;
        FAssetDependency Missing;
    };

    class FAssetRegistry;
    // "Torre usa el material Madera, que ya no existe."
    [[nodiscard]] FString DescribeBrokenDependency(const FAssetRegistry& Registry, const FBrokenDependency& Broken);

    // Quita archivos o carpetas del disco. Lo pone quien borra: el editor los manda a la Papelera de
    // reciclaje; las pruebas los eliminan. Devuelve false si no ha podido.
    using FFileRemover = std::function<bool(const std::vector<std::filesystem::path>& Paths)>;

    // Nombre válido para un asset o una carpeta (sin barras, caracteres prohibidos por Windows...).
    bool ValidateAssetName(std::string_view Name, FString& OutError);
    // "/Game/Casas/Torre.fasset" → "/Game/Casas/Torre". Lo demás queda igual.
    [[nodiscard]] std::string_view StripAssetExtension(std::string_view Path) noexcept;
    [[nodiscard]] FString GetParentFolder(std::string_view Path); // "/Game/Casas/Torre" → "/Game/Casas"
    [[nodiscard]] FString GetPathName(std::string_view Path);     // último tramo
    // ¿Es Path la carpeta Folder o algo de dentro? Sin distinguir mayúsculas.
    [[nodiscard]] bool IsPathInside(std::string_view Path, std::string_view Folder);

    class FAssetRegistry
    {
    public:
        // FileSystem debe vivir más que el registro.
        explicit FAssetRegistry(const FVirtualFileSystem& InFileSystem) : FileSystem(InFileSystem) {}

        // Vuelve a leer todos los montajes. Devuelve un mensaje por cada archivo que no se ha podido
        // registrar (dañado o con un GUID repetido); los demás se registran igualmente.
        std::vector<FString> Scan();

        // Guarda en disco y registra. Sustituye al asset con ese GUID; falla si la ruta es de otro.
        bool Save(const FString& Path, const FAsset& Asset, FString& OutError);
        bool Load(const FGuid& Id, FAsset& Out, FString& OutError) const;

        // Los punteros valen hasta el siguiente Scan o Save.
        [[nodiscard]] const FAssetInfo* Find(const FGuid& Id) const;
        [[nodiscard]] const FAssetInfo* FindByPath(std::string_view Path) const; // sin distinguir mayúsculas
        // Como FindByPath, pero admite la extensión .fasset y sigue los cambios de nombre hechos en esta
        // sesión: así, una ruta antigua que vuelve al deshacer un cambio del nivel sigue valiendo.
        [[nodiscard]] const FAssetInfo* FindByReference(std::string_view Path) const;

        // --- Cambios de sitio (08B) ---------------------------------------------------------------
        // El GUID no cambia, así que quien usa el asset no lo pierde. Solo se reescriben los assets que
        // mencionan la ruta antigua en sus mensajes o como origen.
        bool MoveAsset(const FGuid& Id, const FString& NewPath, FString& OutError);
        bool MoveFolder(const FString& Folder, const FString& NewFolder, FString& OutError);
        bool CreateFolder(const FString& Folder, FString& OutError) const;
        bool DeleteAsset(const FGuid& Id, const FFileRemover& Remover, FString& OutError);
        // Con todo lo que contiene, también los archivos que no son assets.
        bool DeleteFolder(const FString& Folder, const FFileRemover& Remover, FString& OutError);
        // Carpetas de todos los montajes, incluidas las vacías y los propios montajes, por orden de ruta.
        [[nodiscard]] std::vector<FString> GetFolders() const;

        // Por orden de ruta. Unknown = todos.
        [[nodiscard]] std::vector<const FAssetInfo*> GetAssets(EAssetType Type = EAssetType::Unknown) const;
        [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Assets.size()); }

        // Lo que Id necesita. bRecursive: también lo que necesitan sus dependencias. Sin repetir, sin Id
        // aunque haya ciclos, e incluye los GUID que no están registrados.
        [[nodiscard]] std::vector<FGuid> GetDependencies(const FGuid& Id, bool bRecursive = false) const;
        // Quién usa Id directamente, por orden de ruta.
        [[nodiscard]] std::vector<FGuid> GetReferencers(const FGuid& Id) const;
        // Dependencias que apuntan a assets que no existen.
        [[nodiscard]] std::vector<FBrokenDependency> FindBrokenDependencies() const;

        [[nodiscard]] const FVirtualFileSystem& GetFileSystem() const noexcept { return FileSystem; }

    private:
        void Register(FAssetInfo Info);
        void Unregister(const FGuid& Id);
        // ¿Es un punto de montaje, o contiene alguno? Esas carpetas no se mueven ni se borran.
        [[nodiscard]] bool ContainsMountPoint(const FString& Folder) const;
        // Tras mover: pone al día la última ruta conocida de Moved en quienes los usan y los orígenes
        // que estaban dentro de OldFolder.
        void RefreshMentions(const std::vector<FGuid>& Moved, std::string_view OldFolder, std::string_view NewFolder);

        const FVirtualFileSystem& FileSystem;
        std::unordered_map<FGuid, FAssetInfo> Assets;
        std::unordered_map<std::string, FGuid> IdsByPath; // clave: ruta en minúsculas
        std::unordered_map<std::string, FGuid> Redirects; // rutas que tuvo un asset en esta sesión
    };
}
