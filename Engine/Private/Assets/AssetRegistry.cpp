// AssetRegistry.cpp — ver AssetRegistry.h.
#include "Assets/AssetRegistry.h"
#include "String/Text.h"

#include <algorithm>
#include <filesystem>
#include <set>
#include <system_error>
#include <unordered_set>

namespace Faro
{
    namespace
    {
        [[nodiscard]] std::string MakePathKey(std::string_view Path) { return FString(Path).ToLower().ToStdString(); }
    }

    FString FAssetInfo::GetName() const
    {
        return GetPathName(Path.View());
    }

    FString GetPathName(std::string_view Path)
    {
        const size_t Slash = Path.rfind('/');
        return FString(Slash == std::string_view::npos ? Path : Path.substr(Slash + 1));
    }

    FString GetParentFolder(std::string_view Path)
    {
        const size_t Slash = Path.rfind('/');
        return FString(Slash == std::string_view::npos ? std::string_view() : Path.substr(0, Slash));
    }

    std::string_view StripAssetExtension(std::string_view Path) noexcept
    {
        return Path.ends_with(AssetExtension) ? Path.substr(0, Path.size() - AssetExtension.size()) : Path;
    }

    bool IsPathInside(std::string_view Path, std::string_view Folder)
    {
        const std::string Key = MakePathKey(Path);
        const std::string FolderKey = MakePathKey(Folder);
        return Key == FolderKey || Key.starts_with(FolderKey + "/");
    }

    bool ValidateAssetName(std::string_view Name, FString& OutError)
    {
        if (Name.empty())
        {
            OutError = FARO_TEXT("Assets", "NombreVacio", "El nombre no puede quedar vacío.").ToString();
            return false;
        }
        constexpr size_t MaxNameLength = 100; // bytes: deja sitio de sobra para la ruta y la extensión
        if (Name.size() > MaxNameLength)
        {
            OutError = FARO_TEXT("Assets", "NombreLargo", "El nombre es demasiado largo.").ToString();
            return false;
        }
        const bool bControl = std::ranges::any_of(Name, [](char Character) { return static_cast<uint8>(Character) < 32; });
        if (bControl || Name.find_first_of("/\\:*?\"<>|") != std::string_view::npos)
        {
            OutError = FARO_TEXT("Assets", "NombreCaracteres",
                                 "El nombre no puede llevar barras, dos puntos, asterisco, interrogación, comillas, mayor, menor ni barra vertical.")
                           .ToString();
            return false;
        }
        if (Name.front() == ' ' || Name.front() == '.' || Name.back() == ' ' || Name.back() == '.')
        {
            OutError = FARO_TEXT("Assets", "NombreExtremos", "El nombre no puede empezar ni terminar con un espacio o un punto.").ToString();
            return false;
        }
        // Nombres de dispositivos: Windows no deja crear archivos que se llamen así, ni con extensión.
        const std::string Stem = MakePathKey(Name.substr(0, Name.find('.')));
        const bool bNumbered = Stem.size() == 4 && (Stem.starts_with("com") || Stem.starts_with("lpt")) && Stem[3] >= '0' && Stem[3] <= '9';
        if (bNumbered || Stem == "con" || Stem == "prn" || Stem == "aux" || Stem == "nul")
        {
            OutError = FormatText(FARO_TEXT("Assets", "NombreReservado", "Windows reserva el nombre {}. Elige otro."), Name);
            return false;
        }
        return true;
    }

    FString DescribeBrokenDependency(const FAssetRegistry& Registry, const FBrokenDependency& Broken)
    {
        const FAssetInfo* const Owner = Registry.Find(Broken.Owner);
        const FString OwnerName = Owner != nullptr ? Owner->GetName() : FString();
        const FString MissingName = GetPathName(Broken.Missing.LastKnownPath.View());
        // Del que falta solo queda la ruta, pero su tipo se deduce de quién lo usa.
        switch (Owner != nullptr ? Owner->Header.Type : EAssetType::Unknown)
        {
        case EAssetType::StaticMesh:
            return FormatText(FARO_TEXT("Assets", "RotaMaterial", "{} usa el material {}, que ya no existe."), OwnerName, MissingName);
        case EAssetType::Material:
            return FormatText(FARO_TEXT("Assets", "RotaTextura", "{} usa la textura {}, que ya no existe."), OwnerName, MissingName);
        default: return FormatText(FARO_TEXT("Assets", "RotaOtro", "{} usa {}, que ya no existe."), OwnerName, MissingName);
        }
    }

    std::vector<FString> FAssetRegistry::Scan()
    {
        Assets.clear();
        IdsByPath.clear();
        std::vector<FString> Problems;

        // Un conjunto ordenado: cada asset tiene uno o dos archivos, y con el orden fijo, si hay GUID
        // repetidos, gana siempre el mismo. MakeVirtual da la misma ruta a un archivo de un montaje
        // anidado (/Game vive dentro de /Engine), así que tampoco aparece dos veces.
        std::set<std::string> Paths;
        for (const FString& MountPoint : FileSystem.GetMountPoints())
        {
            const std::optional<std::filesystem::path> Directory = FileSystem.Resolve(MountPoint.View());
            std::error_code Error;
            if (!Directory.has_value() || !std::filesystem::is_directory(*Directory, Error))
            {
                continue;
            }
            std::filesystem::recursive_directory_iterator It(
                *Directory, std::filesystem::directory_options::skip_permission_denied, Error);
            for (const std::filesystem::recursive_directory_iterator End; !Error && It != End; It.increment(Error))
            {
                const FString FileName = FString::FromWide(It->path().filename().wstring()).ToLower();
                const std::string_view Extension = FileName.EndsWith(AssetTextExtension) ? AssetTextExtension
                                                   : FileName.EndsWith(AssetExtension)  ? AssetExtension
                                                                                        : std::string_view();
                std::error_code FileError;
                if (Extension.empty() || !It->is_regular_file(FileError))
                {
                    continue;
                }
                if (const std::optional<FString> Virtual = FileSystem.MakeVirtual(It->path()))
                {
                    Paths.insert(Virtual->ToStdString().substr(0, Virtual->View().size() - Extension.size()));
                }
            }
            if (Error)
            {
                Problems.push_back(FormatText(FARO_TEXT("Assets", "RegistroCarpeta", "No se ha podido leer toda la carpeta {}."), MountPoint));
            }
        }

        for (const std::string& Path : Paths)
        {
            FAssetInfo Info;
            Info.Path = FString(Path);
            const std::optional<std::filesystem::path> Real = FileSystem.Resolve(Path);
            FString Error;
            if (!Real.has_value() || !LoadAssetHeader(*Real, Info.Header, Error))
            {
                Problems.push_back(FString::Printf("{}: {}", Path, Error));
                continue;
            }
            if (const FAssetInfo* const Existing = Find(Info.Header.Id))
            {
                // Suele ser una copia hecha con el Explorador. No se elige por el usuario cuál cambia.
                Problems.push_back(FormatText(FARO_TEXT("Assets", "RegistroRepetido", "{}: tiene el mismo identificador que {} y no se ha registrado."), Path,
                                                   Existing->Path));
                continue;
            }
            Register(std::move(Info));
        }
        for (const FString& Problem : Problems)
        {
            FARO_LOG(LogAssets, Warning, "{}", Problem);
        }
        return Problems;
    }

    void FAssetRegistry::Register(FAssetInfo Info)
    {
        const FGuid Id = Info.Header.Id;
        if (const FAssetInfo* const Previous = Find(Id))
        {
            IdsByPath.erase(MakePathKey(Previous->Path.View()));
        }
        IdsByPath[MakePathKey(Info.Path.View())] = Id;
        Assets[Id] = std::move(Info);
    }

    void FAssetRegistry::Unregister(const FGuid& Id)
    {
        if (const FAssetInfo* const Info = Find(Id))
        {
            IdsByPath.erase(MakePathKey(Info->Path.View()));
            Assets.erase(Id);
        }
    }

    const FAssetInfo* FAssetRegistry::FindByReference(std::string_view Path) const
    {
        Path = StripAssetExtension(Path);
        if (const FAssetInfo* const Info = FindByPath(Path))
        {
            return Info;
        }
        const auto It = Redirects.find(MakePathKey(Path));
        return It != Redirects.end() ? Find(It->second) : nullptr;
    }

    bool FAssetRegistry::ContainsMountPoint(const FString& Folder) const
    {
        const std::optional<std::filesystem::path> Real = FileSystem.Resolve(Folder.View());
        const std::vector<FString> MountPoints = FileSystem.GetMountPoints();
        return std::ranges::any_of(MountPoints,
                                   [&](const FString& MountPoint)
                                   {
                                       const std::optional<std::filesystem::path> Mount = FileSystem.Resolve(MountPoint.View());
                                       return Real.has_value() && Mount.has_value() &&
                                              IsPathInside(FString::FromWide(Mount->lexically_normal().generic_wstring()).View(),
                                                           FString::FromWide(Real->lexically_normal().generic_wstring()).View());
                                   });
    }

    bool FAssetRegistry::MoveAsset(const FGuid& Id, const FString& NewPath, FString& OutError)
    {
        const FAssetInfo* const Info = Find(Id);
        if (Info == nullptr)
        {
            OutError = FARO_TEXT("Assets", "RegistroNoEsta", "el asset no está registrado.").ToString();
            return false;
        }
        if (!ValidateAssetName(GetPathName(NewPath.View()).View(), OutError))
        {
            return false;
        }
        const FString OldPath = Info->Path;
        const std::optional<std::filesystem::path> From = FileSystem.Resolve(OldPath.View());
        const std::optional<std::filesystem::path> To = FileSystem.Resolve(NewPath.View());
        if (!From.has_value() || !To.has_value())
        {
            OutError = FormatText(FARO_TEXT("Assets", "RutaNoValida", "La ruta {} no es válida."), NewPath);
            return false;
        }
        const std::string_view Extensions[] = {AssetExtension, AssetTextExtension};
        std::error_code Error;
        // Cambiar solo mayúsculas da el mismo archivo en Windows: ahí «ya existe» sería él mismo.
        if (MakePathKey(OldPath.View()) != MakePathKey(NewPath.View()))
        {
            for (const std::string_view Extension : Extensions)
            {
                if (FindByPath(NewPath.View()) != nullptr || std::filesystem::exists(std::filesystem::path(*To) += Extension, Error))
                {
                    OutError = FormatText(FARO_TEXT("Assets", "YaExisteAsset", "Ya hay un asset llamado {} en {}."), GetPathName(NewPath.View()),
                                          GetParentFolder(NewPath.View()));
                    return false;
                }
            }
        }
        std::filesystem::create_directories(To->parent_path(), Error);
        std::vector<std::string_view> Moved;
        for (const std::string_view Extension : Extensions)
        {
            const std::filesystem::path Source = std::filesystem::path(*From) += Extension;
            std::error_code MoveError;
            if (!std::filesystem::exists(Source, MoveError))
            {
                continue;
            }
            std::filesystem::rename(Source, std::filesystem::path(*To) += Extension, MoveError);
            if (MoveError)
            {
                // Los dos archivos del asset se mueven juntos o ninguno.
                for (const std::string_view Done : Moved)
                {
                    std::filesystem::rename(std::filesystem::path(*To) += Done, std::filesystem::path(*From) += Done, Error);
                }
                OutError = FormatText(FARO_TEXT("Assets", "NoSePuedeMover", "Windows no ha dejado mover {}. Puede que esté abierto en otro programa."),
                                      OldPath);
                return false;
            }
            Moved.push_back(Extension);
        }
        if (Moved.empty())
        {
            OutError = FormatText(FARO_TEXT("Assets", "ArchivoNoEsta", "Los archivos de {} ya no están en el disco."), OldPath);
            return false;
        }
        Register(FAssetInfo{Info->Header, NewPath});
        Redirects[MakePathKey(OldPath.View())] = Id;
        RefreshMentions({Id}, {}, {});
        return true;
    }

    bool FAssetRegistry::CreateFolder(const FString& Folder, FString& OutError) const
    {
        if (!ValidateAssetName(GetPathName(Folder.View()).View(), OutError))
        {
            return false;
        }
        const std::optional<std::filesystem::path> Real = FileSystem.Resolve(Folder.View());
        std::error_code Error;
        if (Real.has_value() && std::filesystem::exists(*Real, Error))
        {
            OutError = FormatText(FARO_TEXT("Assets", "YaExisteCarpeta", "Ya existe la carpeta {}."), Folder);
            return false;
        }
        if (!Real.has_value() || !std::filesystem::create_directories(*Real, Error))
        {
            OutError = FormatText(FARO_TEXT("Assets", "NoSePuedeCrearCarpeta", "No se ha podido crear la carpeta {}."), Folder);
            return false;
        }
        return true;
    }

    bool FAssetRegistry::MoveFolder(const FString& Folder, const FString& NewFolder, FString& OutError)
    {
        if (!ValidateAssetName(GetPathName(NewFolder.View()).View(), OutError))
        {
            return false;
        }
        const std::optional<std::filesystem::path> From = FileSystem.Resolve(Folder.View());
        const std::optional<std::filesystem::path> To = FileSystem.Resolve(NewFolder.View());
        if (!From.has_value() || !To.has_value() || GetParentFolder(NewFolder.View()).IsEmpty())
        {
            OutError = FormatText(FARO_TEXT("Assets", "RutaNoValida", "La ruta {} no es válida."), NewFolder);
            return false;
        }
        if (ContainsMountPoint(Folder))
        {
            OutError = FormatText(FARO_TEXT("Assets", "CarpetaRaiz", "La carpeta {} es una raíz del contenido: no se puede mover, renombrar ni borrar."),
                                  Folder);
            return false;
        }
        const bool bSameKey = MakePathKey(Folder.View()) == MakePathKey(NewFolder.View());
        if (!bSameKey && IsPathInside(NewFolder.View(), Folder.View()))
        {
            OutError = FARO_TEXT("Assets", "CarpetaDentroDeSi", "Una carpeta no se puede mover dentro de sí misma.").ToString();
            return false;
        }
        std::error_code Error;
        if (!bSameKey && std::filesystem::exists(*To, Error))
        {
            OutError = FormatText(FARO_TEXT("Assets", "YaExisteCarpeta", "Ya existe la carpeta {}."), NewFolder);
            return false;
        }
        std::filesystem::create_directories(To->parent_path(), Error);
        std::filesystem::rename(*From, *To, Error);
        if (Error)
        {
            OutError = FormatText(FARO_TEXT("Assets", "NoSePuedeMover", "Windows no ha dejado mover {}. Puede que esté abierto en otro programa."),
                                  Folder);
            return false;
        }
        std::vector<FAssetInfo> Moved;
        for (const FAssetInfo* const Info : GetAssets())
        {
            if (IsPathInside(Info->Path.View(), Folder.View()))
            {
                Moved.push_back(*Info);
            }
        }
        std::vector<FGuid> Ids;
        for (FAssetInfo& Info : Moved)
        {
            Redirects[MakePathKey(Info.Path.View())] = Info.Header.Id;
            Info.Path = FString::Printf("{}{}", NewFolder, Info.Path.View().substr(Folder.View().size()));
            Ids.push_back(Info.Header.Id);
            Register(std::move(Info));
        }
        RefreshMentions(Ids, Folder.View(), NewFolder.View());
        return true;
    }

    void FAssetRegistry::RefreshMentions(const std::vector<FGuid>& Moved, std::string_view OldFolder, std::string_view NewFolder)
    {
        const std::unordered_set<FGuid> MovedIds(Moved.begin(), Moved.end());
        // Copia de la lista: guardar cambia el registro mientras se recorre.
        std::vector<FAssetInfo> Changed;
        for (const auto& [Id, Info] : Assets)
        {
            FAssetInfo Copy = Info;
            for (FAssetDependency& Dependency : Copy.Header.Dependencies)
            {
                if (MovedIds.contains(Dependency.Id))
                {
                    Dependency.LastKnownPath = Find(Dependency.Id)->Path;
                }
            }
            for (FAssetSourceFile& Source : Copy.Header.Sources)
            {
                if (!OldFolder.empty() && IsPathInside(Source.Path.View(), OldFolder))
                {
                    Source.Path = FString::Printf("{}{}", NewFolder, Source.Path.View().substr(OldFolder.size()));
                }
            }
            if (Copy.Header != Info.Header)
            {
                Changed.push_back(std::move(Copy));
            }
        }
        for (FAssetInfo& Info : Changed)
        {
            // Si no se puede reescribir no se pierde nada: la referencia va por GUID.
            FAsset Asset;
            FString Error;
            if (Load(Info.Header.Id, Asset, Error))
            {
                Asset.Header = Info.Header;
                Save(Info.Path, Asset, Error);
            }
            if (!Error.IsEmpty())
            {
                FARO_LOG(LogAssets, Warning, "{}: {}", Info.Path, Error);
            }
        }
    }

    bool FAssetRegistry::DeleteAsset(const FGuid& Id, const FFileRemover& Remover, FString& OutError)
    {
        const FAssetInfo* const Info = Find(Id);
        const std::optional<std::filesystem::path> Real = Info != nullptr ? FileSystem.Resolve(Info->Path.View()) : std::nullopt;
        if (!Real.has_value())
        {
            OutError = FARO_TEXT("Assets", "RegistroNoEsta", "el asset no está registrado.").ToString();
            return false;
        }
        std::vector<std::filesystem::path> Files;
        std::error_code Error;
        for (const std::string_view Extension : {AssetExtension, AssetTextExtension})
        {
            if (const std::filesystem::path File = std::filesystem::path(*Real) += Extension; std::filesystem::exists(File, Error))
            {
                Files.push_back(File);
            }
        }
        const bool bRemoved = Files.empty() || Remover(Files);
        // Se mira el disco, no solo la respuesta: con un archivo que quede, el asset sigue existiendo.
        if (!bRemoved || std::ranges::any_of(Files, [&Error](const std::filesystem::path& File) { return std::filesystem::exists(File, Error); }))
        {
            OutError = FormatText(FARO_TEXT("Assets", "NoSePuedeBorrar", "No se ha podido borrar {}."), Info->Path);
            return false;
        }
        Unregister(Id);
        return true;
    }

    bool FAssetRegistry::DeleteFolder(const FString& Folder, const FFileRemover& Remover, FString& OutError)
    {
        if (ContainsMountPoint(Folder))
        {
            OutError = FormatText(FARO_TEXT("Assets", "CarpetaRaiz", "La carpeta {} es una raíz del contenido: no se puede mover, renombrar ni borrar."),
                                  Folder);
            return false;
        }
        const std::optional<std::filesystem::path> Real = FileSystem.Resolve(Folder.View());
        std::error_code Error;
        if (!Real.has_value() || (std::filesystem::exists(*Real, Error) && (!Remover({*Real}) || std::filesystem::exists(*Real, Error))))
        {
            OutError = FormatText(FARO_TEXT("Assets", "NoSePuedeBorrar", "No se ha podido borrar {}."), Folder);
            return false;
        }
        std::vector<FGuid> Inside;
        for (const auto& [Id, Info] : Assets)
        {
            if (IsPathInside(Info.Path.View(), Folder.View()))
            {
                Inside.push_back(Id);
            }
        }
        for (const FGuid& Id : Inside)
        {
            Unregister(Id);
        }
        return true;
    }

    std::vector<FString> FAssetRegistry::GetFolders() const
    {
        std::set<std::string> Paths;
        for (const FString& MountPoint : FileSystem.GetMountPoints())
        {
            // El montaje sale aunque su carpeta aún no exista: se crea al guardar o crear algo en ella.
            Paths.insert(MountPoint.ToStdString());
            const std::optional<std::filesystem::path> Directory = FileSystem.Resolve(MountPoint.View());
            std::error_code Error;
            if (!Directory.has_value() || !std::filesystem::is_directory(*Directory, Error))
            {
                continue;
            }
            std::filesystem::recursive_directory_iterator It(
                *Directory, std::filesystem::directory_options::skip_permission_denied, Error);
            for (const std::filesystem::recursive_directory_iterator End; !Error && It != End; It.increment(Error))
            {
                std::error_code EntryError;
                if (It->is_directory(EntryError))
                {
                    // Como en Scan: lo de un montaje anidado sale una sola vez, con su propia ruta.
                    if (const std::optional<FString> Virtual = FileSystem.MakeVirtual(It->path()))
                    {
                        Paths.insert(Virtual->ToStdString());
                    }
                }
            }
        }
        std::vector<FString> Result(Paths.begin(), Paths.end());
        return Result;
    }

    bool FAssetRegistry::Save(const FString& Path, const FAsset& Asset, FString& OutError)
    {
        const std::optional<std::filesystem::path> Real = FileSystem.Resolve(Path.View());
        if (!Real.has_value())
        {
            OutError = FormatText(FARO_TEXT("Assets", "RegistroRuta", "la ruta {} no es válida."), Path);
            return false;
        }
        const FAssetInfo* const Occupant = FindByPath(Path.View());
        if (Occupant != nullptr && Occupant->Header.Id != Asset.Header.Id)
        {
            OutError = FormatText(FARO_TEXT("Assets", "RegistroOcupada", "ya hay otro asset en {}."), Path);
            return false;
        }
        if (!SaveAsset(*Real, Asset, OutError))
        {
            return false;
        }
        Register(FAssetInfo{Asset.Header, Path});
        return true;
    }

    bool FAssetRegistry::Load(const FGuid& Id, FAsset& Out, FString& OutError) const
    {
        const FAssetInfo* const Info = Find(Id);
        const std::optional<std::filesystem::path> Real =
            Info != nullptr ? FileSystem.Resolve(Info->Path.View()) : std::nullopt;
        if (!Real.has_value())
        {
            OutError = FARO_TEXT("Assets", "RegistroNoEsta", "el asset no está registrado.").ToString();
            return false;
        }
        return LoadAsset(*Real, Out, OutError);
    }

    const FAssetInfo* FAssetRegistry::Find(const FGuid& Id) const
    {
        const auto It = Assets.find(Id);
        return It != Assets.end() ? &It->second : nullptr;
    }

    const FAssetInfo* FAssetRegistry::FindByPath(std::string_view Path) const
    {
        const auto It = IdsByPath.find(MakePathKey(Path));
        return It != IdsByPath.end() ? Find(It->second) : nullptr;
    }

    std::vector<const FAssetInfo*> FAssetRegistry::GetAssets(EAssetType Type) const
    {
        std::vector<const FAssetInfo*> Result;
        for (const auto& [Id, Info] : Assets)
        {
            if (Type == EAssetType::Unknown || Info.Header.Type == Type)
            {
                Result.push_back(&Info);
            }
        }
        std::ranges::sort(Result, {}, [](const FAssetInfo* Info) { return Info->Path.View(); });
        return Result;
    }

    std::vector<FGuid> FAssetRegistry::GetDependencies(const FGuid& Id, bool bRecursive) const
    {
        std::vector<FGuid> Result;
        std::unordered_set<FGuid> Seen{Id};
        const auto AddDirect = [&](const FGuid& Owner)
        {
            if (const FAssetInfo* const Info = Find(Owner))
            {
                for (const FAssetDependency& Dependency : Info->Header.Dependencies)
                {
                    if (Seen.insert(Dependency.Id).second)
                    {
                        Result.push_back(Dependency.Id);
                    }
                }
            }
        };
        AddDirect(Id);
        // La propia lista hace de cola: crece mientras se recorre (copia: push_back invalida referencias).
        for (size_t Index = 0; bRecursive && Index < Result.size(); ++Index)
        {
            const FGuid Next = Result[Index];
            AddDirect(Next);
        }
        return Result;
    }

    std::vector<FGuid> FAssetRegistry::GetReferencers(const FGuid& Id) const
    {
        std::vector<FGuid> Result;
        for (const FAssetInfo* const Info : GetAssets())
        {
            if (std::ranges::find(Info->Header.Dependencies, Id, &FAssetDependency::Id) != Info->Header.Dependencies.end())
            {
                Result.push_back(Info->Header.Id);
            }
        }
        return Result;
    }

    std::vector<FBrokenDependency> FAssetRegistry::FindBrokenDependencies() const
    {
        std::vector<FBrokenDependency> Result;
        for (const FAssetInfo* const Info : GetAssets())
        {
            for (const FAssetDependency& Dependency : Info->Header.Dependencies)
            {
                if (Find(Dependency.Id) == nullptr)
                {
                    Result.push_back(FBrokenDependency{Info->Header.Id, Dependency});
                }
            }
        }
        return Result;
    }
}
