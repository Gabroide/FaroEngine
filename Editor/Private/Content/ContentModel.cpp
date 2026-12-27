// ContentModel.cpp — ver ContentModel.h.
#include "Content/ContentModel.h"

#include <algorithm>
#include <filesystem>
#include <unordered_set>

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Details/DetailsModel.h" // FoldForSearch
#include "GameFramework/Actor.h"

namespace Faro::Editor
{

    namespace
    {
        // "La malla Casa", "El sonido Lluvia".
        [[nodiscard]] FString NameWithType(const FAssetInfo& Info)
        {
            switch (Info.Header.Type)
            {
            case EAssetType::StaticMesh: return FormatText(FARO_TEXT("Editor", "ContNombreMalla", "La malla {}"), Info.GetName());
            case EAssetType::Material: return FormatText(FARO_TEXT("Editor", "ContNombreMaterial", "El material {}"), Info.GetName());
            case EAssetType::Texture: return FormatText(FARO_TEXT("Editor", "ContNombreTextura", "La textura {}"), Info.GetName());
            case EAssetType::Sound: return FormatText(FARO_TEXT("Editor", "ContNombreSonido", "El sonido {}"), Info.GetName());
            case EAssetType::SoundCue: return FormatText(FARO_TEXT("Editor", "ContNombreCue", "El Sound Cue {}"), Info.GetName());
            case EAssetType::Graph: return FormatText(FARO_TEXT("Editor", "ContNombreGrafo", "El grafo {}"), Info.GetName());
            case EAssetType::Widget: return FormatText(FARO_TEXT("Editor", "ContNombreInterfaz", "La interfaz {}"), Info.GetName());
            case EAssetType::AnimStateMachine: return FormatText(FARO_TEXT("Editor", "ContNombreAnimacion", "La máquina de estados {}"), Info.GetName());
            case EAssetType::ParticleSystem: return FormatText(FARO_TEXT("Editor", "ContNombreEfecto", "El efecto {}"), Info.GetName());
            case EAssetType::LevelSequence: return FormatText(FARO_TEXT("Editor", "ContNombreCinematica", "La cinemática {}"), Info.GetName());
            case EAssetType::Unknown: break;
            }
            return Info.GetName();
        }

        // Todas las palabras, en cualquier orden, sin distinguir mayúsculas ni tildes.
        [[nodiscard]] bool Matches(const FString& Name, const std::vector<FString>& Words)
        {
            const FString Folded = FoldForSearch(Name);
            return std::ranges::all_of(Words, [&Folded](const FString& Word) { return Folded.Contains(Word.View()); });
        }

        [[nodiscard]] FString DescribeSize(const std::filesystem::path& Path)
        {
            std::error_code Error;
            const uintmax_t Bytes = std::filesystem::file_size(Path, Error);
            return Error ? FString() : FString::Printf("{} KB", (Bytes + 1023) / 1024);
        }

        [[nodiscard]] FContentItem MakeAssetItem(const FAssetRegistry& Registry, const FAssetInfo& Info)
        {
            FContentItem Item;
            Item.Id = Info.Header.Id;
            Item.Path = Info.Path;
            Item.Type = Info.Header.Type;
            Item.Name = Info.GetName();
            Item.TypeText = GetAssetTypeDisplayName(Info.Header.Type).ToString();
            Item.FolderText = GetParentFolder(Info.Path.View());
            if (const std::optional<std::filesystem::path> Real = Registry.GetFileSystem().Resolve(Info.Path.View()))
            {
                Item.SizeText = DescribeSize(std::filesystem::path(*Real) += AssetExtension);
            }
            for (const FAssetDependency& Dependency : Info.Header.Dependencies)
            {
                if (Registry.Find(Dependency.Id) == nullptr)
                {
                    const FString Text = DescribeBrokenDependency(Registry, {Info.Header.Id, Dependency});
                    Item.Problem = Item.Problem.IsEmpty() ? Text : FString::Printf("{} {}", Item.Problem, Text);
                }
            }
            return Item;
        }

        // Archivos que no son assets, solo de la propia carpeta.
        void AddLooseFiles(const FAssetRegistry& Registry, const FString& Folder, const std::vector<FString>& Words, TArray<FContentItem>& Out)
        {
            const std::optional<std::filesystem::path> Real = Registry.GetFileSystem().Resolve(Folder.View());
            std::error_code Error;
            if (!Real.has_value())
            {
                return;
            }
            const size_t First = Out.size();
            for (const std::filesystem::directory_entry& Entry : std::filesystem::directory_iterator(*Real, Error))
            {
                std::error_code EntryError;
                const FString Name = FString::FromWide(Entry.path().filename().wstring());
                const FString Lower = Name.ToLower();
                if (!Entry.is_regular_file(EntryError) || Lower.EndsWith(AssetExtension) || Lower.EndsWith(AssetTextExtension) ||
                    Lower.EndsWith(".tmp") || !Matches(Name, Words))
                {
                    continue;
                }
                FContentItem Item;
                Item.Kind = EContentItem::File;
                Item.Path = FString::Printf("{}/{}", Folder, Name);
                Item.Name = Name;
                const FString Extension = FString::FromWide(Entry.path().extension().wstring()).Replace(".", "").ToUpper();
                Item.TypeText = Extension.IsEmpty() ? FARO_TEXT("Editor", "ContArchivo", "Archivo").ToString()
                                                    : FormatText(FARO_TEXT("Editor", "ContArchivoDe", "Archivo {}"), Extension);
                Item.SizeText = DescribeSize(Entry.path());
                Item.FolderText = Folder;
                Out.push_back(std::move(Item));
            }
            std::sort(Out.begin() + static_cast<ptrdiff_t>(First), Out.end(),
                      [](const FContentItem& A, const FContentItem& B) { return FoldForSearch(A.Name).View() < FoldForSearch(B.Name).View(); });
        }

        template <typename TItem>
        void SortByName(TArray<TItem>& Items)
        {
            std::ranges::stable_sort(Items, {}, [](const TItem& Item) { return FoldForSearch(Item.Name).ToStdString(); });
        }
    }

    // --- Colecciones --------------------------------------------------------------------------------
    const FContentCollection* FContentCollections::Find(std::string_view Name) const
    {
        const auto It = std::ranges::find_if(Items, [Name](const FContentCollection& Item) { return Item.Name.EqualsIgnoreCase(Name); });
        return It != Items.end() ? &*It : nullptr;
    }

    int32 FContentCollections::Add(const FString& Name, const std::vector<FGuid>& Assets)
    {
        auto* Collection = const_cast<FContentCollection*>(Find(Name.View()));
        if (Collection == nullptr)
        {
            Collection = &Items.emplace_back();
            Collection->Name = Name;
        }
        int32 Count = 0;
        for (const FGuid& Id : Assets)
        {
            if (const FString Text = Id.ToString(); std::ranges::find(Collection->Assets, Text) == Collection->Assets.end())
            {
                Collection->Assets.push_back(Text);
                ++Count;
            }
        }
        return Count;
    }

    int32 FContentCollections::Remove(std::string_view Name, const std::vector<FGuid>& Assets)
    {
        auto* const Collection = const_cast<FContentCollection*>(Find(Name));
        int32 Count = 0;
        for (const FGuid& Id : Assets)
        {
            Count += Collection != nullptr ? static_cast<int32>(std::erase(Collection->Assets, Id.ToString())) : 0;
        }
        return Count;
    }

    bool FContentCollections::Delete(std::string_view Name)
    {
        return std::erase_if(Items, [Name](const FContentCollection& Item) { return Item.Name.EqualsIgnoreCase(Name); }) > 0;
    }

    bool FContentCollections::Rename(std::string_view Name, const FString& NewName)
    {
        auto* const Collection = const_cast<FContentCollection*>(Find(Name));
        const FContentCollection* const Other = Find(NewName.View());
        if (Collection == nullptr || NewName.IsEmpty() || (Other != nullptr && Other != Collection))
        {
            return false;
        }
        Collection->Name = NewName;
        return true;
    }

    // --- Árbol y lista ------------------------------------------------------------------------------
    FText GetAssetTypeDisplayName(EAssetType Type)
    {
        switch (Type)
        {
        case EAssetType::StaticMesh: return FARO_TEXT("Editor", "ContTipoMalla", "Malla");
        case EAssetType::Material: return FARO_TEXT("Editor", "ContTipoMaterial", "Material");
        case EAssetType::Texture: return FARO_TEXT("Editor", "ContTipoTextura", "Textura");
        case EAssetType::Sound: return FARO_TEXT("Editor", "ContTipoSonido", "Sonido");
        case EAssetType::SoundCue: return FARO_TEXT("Editor", "ContTipoCue", "Sound Cue");
        case EAssetType::Graph: return FARO_TEXT("Editor", "ContTipoGrafo", "Grafo");
        case EAssetType::Widget: return FARO_TEXT("Editor", "ContTipoInterfaz", "Interfaz");
        case EAssetType::AnimStateMachine: return FARO_TEXT("Editor", "ContTipoAnimacion", "Máquina de estados");
        case EAssetType::ParticleSystem: return FARO_TEXT("Editor", "ContTipoEfecto", "Efecto de partículas");
        case EAssetType::LevelSequence: return FARO_TEXT("Editor", "ContTipoCinematica", "Cinemática");
        case EAssetType::Unknown: break;
        }
        return FARO_TEXT("Editor", "ContTipoDesconocido", "Desconocido");
    }

    std::vector<FString> GetContentFolders(const FAssetRegistry& Registry)
    {
        std::vector<FString> Folders = Registry.GetFolders();
        std::erase_if(Folders, [](const FString& Path) { return IsPathInside(Path.View(), "/Saved"); });
        // El orden de las rutas pondría "/Game/Casa vieja" entre "/Game/Casa" y sus hijas: se compara por
        // tramos, para que cada carpeta vaya seguida de lo suyo. El contenido del juego, primero.
        std::ranges::stable_sort(Folders, {},
                                 [](const FString& Path)
                                 {
                                     std::vector<std::string> Key;
                                     for (const FString& Part : Path.Split("/", true))
                                     {
                                         Key.push_back(FoldForSearch(Part).ToStdString());
                                     }
                                     Key.insert(Key.begin(), !Key.empty() && Key.front() == "game" ? "0" : "1");
                                     return Key;
                                 });
        return Folders;
    }

    TArray<FContentTreeNode> BuildContentTree(const FAssetRegistry& Registry, const FContentCollections& Collections)
    {
        TArray<FContentTreeNode> Nodes;
        for (const FString& Folder : GetContentFolders(Registry))
        {
            FContentTreeNode Node;
            Node.Place = {EContentPlace::Folder, Folder};
            Node.Depth = static_cast<int32>(std::ranges::count(Folder.View(), '/')) - 1;
            Node.Text = Folder == "/Game"     ? FARO_TEXT("Editor", "ContRaizJuego", "Juego (/Game)").ToString()
                        : Folder == "/Engine" ? FARO_TEXT("Editor", "ContentRaizMotor", "Motor (/Engine)").ToString()
                                              : GetPathName(Folder.View());
            Nodes.push_back(std::move(Node));
        }
        if (!Collections.Items.empty())
        {
            Nodes.push_back({{EContentPlace::CollectionsRoot, FString()}, 0, FARO_TEXT("Editor", "ContColecciones", "Colecciones").ToString()});
            TArray<FContentCollection> Sorted = Collections.Items;
            SortByName(Sorted);
            for (const FContentCollection& Collection : Sorted)
            {
                Nodes.push_back({{EContentPlace::Collection, Collection.Name}, 1, Collection.Name});
            }
        }
        return Nodes;
    }

    TArray<FContentItem> BuildContentItems(const FAssetRegistry& Registry, const FContentCollections& Collections, const FContentFilter& Filter)
    {
        const std::vector<FString> Words = FoldForSearch(Filter.Search).Split(" ", true);
        const bool bFolder = Filter.Place.Kind == EContentPlace::Folder;
        TArray<FContentItem> Folders;
        TArray<FContentItem> Assets;
        if (Filter.Place.Kind == EContentPlace::CollectionsRoot)
        {
            return Assets;
        }
        if (bFolder && Filter.Type == EAssetType::Unknown)
        {
            for (const FString& Folder : Registry.GetFolders())
            {
                const bool bHere = Words.empty() ? GetParentFolder(Folder.View()).EqualsIgnoreCase(Filter.Place.Path.View())
                                                 : IsPathInside(Folder.View(), Filter.Place.Path.View()) && Folder != Filter.Place.Path;
                const FString Name = GetPathName(Folder.View());
                if (bHere && Matches(Name, Words))
                {
                    FContentItem Item;
                    Item.Kind = EContentItem::Folder;
                    Item.Path = Folder;
                    Item.Name = Name;
                    Item.TypeText = FARO_TEXT("Editor", "ContentTipoCarpeta", "Carpeta").ToString();
                    Item.FolderText = GetParentFolder(Folder.View());
                    Folders.push_back(std::move(Item));
                }
            }
            SortByName(Folders);
        }
        const FContentCollection* const Collection = bFolder ? nullptr : Collections.Find(Filter.Place.Path.View());
        for (const FAssetInfo* const Info : Registry.GetAssets(Filter.Type))
        {
            bool bHere = false;
            if (!bFolder)
            {
                bHere = Collection != nullptr && std::ranges::find(Collection->Assets, Info->Header.Id.ToString()) != Collection->Assets.end();
            }
            else
            {
                bHere = Words.empty() ? GetParentFolder(Info->Path.View()).EqualsIgnoreCase(Filter.Place.Path.View())
                                      : IsPathInside(Info->Path.View(), Filter.Place.Path.View());
            }
            if (bHere && Matches(Info->GetName(), Words))
            {
                Assets.push_back(MakeAssetItem(Registry, *Info));
            }
        }
        SortByName(Assets);
        Folders.insert(Folders.end(), std::make_move_iterator(Assets.begin()), std::make_move_iterator(Assets.end()));
        if (bFolder && Filter.Type == EAssetType::Unknown)
        {
            AddLooseFiles(Registry, Filter.Place.Path, Words, Folders);
        }
        return Folders;
    }

    // --- Referencias --------------------------------------------------------------------------------
    namespace
    {
        // Las propiedades de un actor que apuntan a un asset.
        [[nodiscard]] TArray<FString*> GetAssetPaths(AActor& Actor)
        {
            TArray<FString*> Paths;
            if (auto* const Mesh = Actor.FindComponentByClass<UStaticMeshComponent>())
            {
                Paths.push_back(&Mesh->MeshPath);
            }
            for (UAudioComponent* const Sound : Actor.GetComponentsByClass<UAudioComponent>())
            {
                Paths.push_back(&Sound->SoundPath);
            }
            std::erase_if(Paths, [](const FString* Path) { return !Path->EndsWith(AssetExtension); });
            return Paths;
        }
    }

    TArray<AActor*> FindActorsUsingAsset(const TArray<AActor*>& Actors, const FAssetRegistry& Registry, const FGuid& Id)
    {
        TArray<AActor*> Result;
        for (AActor* const Actor : Actors)
        {
            const TArray<FString*> Paths = GetAssetPaths(*Actor);
            if (std::any_of(Paths.begin(), Paths.end(),
                            [&](const FString* Path)
                            {
                                const FAssetInfo* const Info = Registry.FindByReference(Path->View());
                                return Info != nullptr && Info->Header.Id == Id;
                            }))
            {
                Result.push_back(Actor);
            }
        }
        return Result;
    }

    std::function<bool(const FString& Path)> MakeAssetTypeFilter(const FAssetRegistry* Registry, const FString& Types)
    {
        if (Registry == nullptr || Types.IsEmpty())
        {
            return {};
        }
        return [Registry, Wanted = Types.Split(";", true)](const FString& Path)
        {
            if (!Path.EndsWith(AssetExtension))
            {
                return true;
            }
            const FAssetInfo* const Info = Registry->FindByReference(Path.View());
            return Info != nullptr && std::find(Wanted.begin(), Wanted.end(), GetAssetTypeName(Info->Header.Type)) != Wanted.end();
        };
    }

    int32 RefreshActorMeshPaths(const TArray<AActor*>& Actors, const FAssetRegistry& Registry)
    {
        int32 Count = 0; // actores cambiados
        for (AActor* const Actor : Actors)
        {
            bool bChanged = false;
            for (FString* const Path : GetAssetPaths(*Actor))
            {
                const FAssetInfo* const Info = Registry.FindByReference(Path->View());
                const FString Current = Info != nullptr ? FString::Printf("{}{}", Info->Path, AssetExtension) : *Path;
                bChanged |= Current != *Path;
                *Path = Current;
            }
            Count += bChanged ? 1 : 0;
        }
        return Count;
    }

    FString DescribeAssetReferences(const FAssetRegistry& Registry, const TArray<AActor*>& Actors, const FGuid& Id)
    {
        const FAssetInfo* const Info = Registry.Find(Id);
        if (Info == nullptr)
        {
            return FARO_TEXT("Editor", "ContRefNoEsta", "El asset ya no existe.").ToString();
        }
        std::vector<FString> Lines;
        Lines.push_back(FString::Printf("{}: {}", GetAssetTypeDisplayName(Info->Header.Type), Info->Path));
        if (!Info->Header.Sources.empty())
        {
            Lines.push_back(FormatText(FARO_TEXT("Editor", "ContRefOrigen", "Importado de {}"), Info->Header.Sources.front().Path));
        }
        Lines.emplace_back();

        const std::vector<FGuid> Users = Registry.GetReferencers(Id);
        const TArray<AActor*> ActorUsers = FindActorsUsingAsset(Actors, Registry, Id);
        const size_t UserCount = Users.size() + ActorUsers.size();
        Lines.push_back(UserCount == 0 ? FARO_TEXT("Editor", "ContRefNadie", "Nadie lo usa: ni otros assets ni el nivel abierto.").ToString()
                                       : FormatText(FARO_TEXT("Editor", "ContRefUsado", "Lo usan ({}):"), UserCount));
        for (const FGuid& User : Users)
        {
            const FAssetInfo* const Other = Registry.Find(User);
            Lines.push_back(FString::Printf("{}: {}", GetAssetTypeDisplayName(Other->Header.Type), Other->Path));
        }
        for (const AActor* const Actor : ActorUsers)
        {
            Lines.push_back(FormatText(FARO_TEXT("Editor", "ContRefActor", "Actor del nivel: {}"), Actor->GetActorLabel()));
        }
        Lines.emplace_back();

        const std::vector<FAssetDependency>& Dependencies = Info->Header.Dependencies;
        Lines.push_back(Dependencies.empty() ? FARO_TEXT("Editor", "ContRefNoUsa", "No usa otros assets.").ToString()
                                             : FormatText(FARO_TEXT("Editor", "ContRefUsa", "Usa ({}):"), Dependencies.size()));
        for (const FAssetDependency& Dependency : Dependencies)
        {
            const FAssetInfo* const Other = Registry.Find(Dependency.Id);
            Lines.push_back(Other != nullptr
                                ? FString::Printf("{}: {}", GetAssetTypeDisplayName(Other->Header.Type), Other->Path)
                                : FormatText(FARO_TEXT("Editor", "ContRefFalta", "Falta: {}, que ya no existe."), Dependency.LastKnownPath));
        }
        return FString::Join(Lines, "\r\n");
    }

    std::vector<FGuid> GatherAssets(const FAssetRegistry& Registry, const TArray<FContentItem>& Items)
    {
        std::vector<FGuid> Result;
        for (const FAssetInfo* const Info : Registry.GetAssets())
        {
            const bool bChosen = std::ranges::any_of(Items,
                                                     [Info](const FContentItem& Item)
                                                     {
                                                         return Item.Kind == EContentItem::Asset    ? Item.Id == Info->Header.Id
                                                                : Item.Kind == EContentItem::Folder ? IsPathInside(Info->Path.View(), Item.Path.View())
                                                                                                    : false;
                                                     });
            if (bChosen)
            {
                Result.push_back(Info->Header.Id);
            }
        }
        return Result;
    }

    TArray<FString> DescribeUsesOf(const FAssetRegistry& Registry, const TArray<AActor*>& Actors, const std::vector<FGuid>& Ids)
    {
        const std::unordered_set<FGuid> Doomed(Ids.begin(), Ids.end());
        TArray<FString> Result;
        for (const FGuid& Id : Ids)
        {
            const FAssetInfo* const Info = Registry.Find(Id);
            if (Info == nullptr)
            {
                continue;
            }
            for (const FGuid& User : Registry.GetReferencers(Id))
            {
                if (!Doomed.contains(User))
                {
                    Result.push_back(FormatText(FARO_TEXT("Editor", "ContUsoAsset", "{} usa {}."), NameWithType(*Registry.Find(User)), Info->GetName()));
                }
            }
            for (const AActor* const Actor : FindActorsUsingAsset(Actors, Registry, Id))
            {
                Result.push_back(FormatText(FARO_TEXT("Editor", "ContUsoActor", "El actor {} del nivel usa {}."), Actor->GetActorLabel(), Info->GetName()));
            }
        }
        return Result;
    }

    FString MakeFreeFolderName(const FAssetRegistry& Registry, const FString& Parent)
    {
        const FString Base = FARO_TEXT("Editor", "ContCarpetaNueva", "Carpeta nueva").ToString();
        for (int32 Number = 1;; ++Number)
        {
            const FString Name = Number == 1 ? Base : FString::Printf("{} {}", Base, Number);
            if (!Registry.GetFileSystem().Exists(FString::Printf("{}/{}", Parent, Name).View()))
            {
                return Name;
            }
        }
    }
}
