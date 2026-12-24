// AssetImporter.cpp — ver AssetImporter.h.
#include "Assets/AssetImporter.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>

#include "Assets/AssetPayloads.h"
#include "Json/Json.h"
#include "String/Text.h"

namespace Faro
{
    namespace
    {
        using FTextureSlot = std::pair<const char*, const Renderer::FMeshTextureRef*>;

        [[nodiscard]] FString ToText(const std::filesystem::path& Path) { return FString::FromWide(Path.wstring()); }
        [[nodiscard]] std::string ToKey(const FString& Text) { return Text.ToLower().ToStdString(); }

        [[nodiscard]] FString GetFolder(const FString& Path)
        {
            const size_t Slash = Path.View().rfind('/');
            return FString(Path.View().substr(0, Slash == std::string_view::npos ? 0 : Slash));
        }

        // Quita lo que Windows no admite en un nombre de archivo.
        [[nodiscard]] FString SanitizeName(const FString& Name)
        {
            std::string Result = Name.ToStdString();
            for (char& Character : Result)
            {
                if (static_cast<uint8>(Character) < 32 || std::strchr("<>:\"/\\|?*", Character) != nullptr)
                {
                    Character = '_';
                }
            }
            while (!Result.empty() && (Result.back() == '.' || Result.back() == ' '))
            {
                Result.pop_back();
            }
            return FString(Result.empty() ? std::string("Asset") : Result);
        }

        [[nodiscard]] std::string ReadText(const std::filesystem::path& Path)
        {
            std::ifstream File(Path, std::ios::binary);
            return {std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>()};
        }

        // "mi%20malla.bin" → "mi malla.bin".
        [[nodiscard]] std::string DecodeUri(std::string_view Uri)
        {
            std::string Result;
            for (size_t Index = 0; Index < Uri.size(); ++Index)
            {
                const auto Hex = [](char C) { return C >= '0' && C <= '9' ? C - '0' : (C | 32) >= 'a' && (C | 32) <= 'f' ? (C | 32) - 'a' + 10 : -1; };
                if (Uri[Index] == '%' && Index + 2 < Uri.size() && Hex(Uri[Index + 1]) >= 0 && Hex(Uri[Index + 2]) >= 0)
                {
                    Result += static_cast<char>(Hex(Uri[Index + 1]) * 16 + Hex(Uri[Index + 2]));
                    Index += 2;
                }
                else
                {
                    Result += Uri[Index];
                }
            }
            return Result;
        }

        // Archivos que lee una malla además del principal, sin contar texturas (son assets propios).
        // Hay que vigilarlos: al reexportar un glTF muchas veces solo cambia el .bin.
        [[nodiscard]] std::vector<std::filesystem::path> FindCompanionFiles(const std::filesystem::path& Source)
        {
            std::vector<std::filesystem::path> Result;
            const auto Add = [&](std::string_view Relative)
            {
                const std::filesystem::path Path = Source.parent_path() / std::filesystem::path(FString(Relative).ToWide());
                std::error_code Error;
                if (std::filesystem::is_regular_file(Path, Error) && std::ranges::find(Result, Path) == Result.end())
                {
                    Result.push_back(Path);
                }
            };
            const std::string Content = ReadText(Source);
            std::string_view Text = Content;
            if (ToKey(ToText(Source.extension())) == ".obj")
            {
                while (!Text.empty())
                {
                    const size_t End = Text.find('\n');
                    const FString Line = FString(Text.substr(0, End)).TrimStartAndEnd();
                    Text = End == std::string_view::npos ? std::string_view() : Text.substr(End + 1);
                    if (Line.StartsWith("mtllib ") || Line.StartsWith("mtllib\t"))
                    {
                        const FString Name = FString(Line.View().substr(7)).TrimStartAndEnd().Replace("\\", "/");
                        Add(Name.View());
                    }
                }
                return Result;
            }
            if (Text.starts_with("glTF")) // .glb: cabecera de 12 bytes y un trozo JSON (tamaño, tipo, texto)
            {
                uint32 Length = 0;
                if (Text.size() < 20)
                {
                    return Result;
                }
                std::memcpy(&Length, Text.data() + 12, sizeof(Length));
                Text = Text.substr(20, Length);
            }
            FJsonValue Root;
            if (FJsonValue::Parse(Text, Root))
            {
                const FJsonValue* const Buffers = Root.Find("buffers");
                for (int32 Index = 0; Buffers != nullptr && Index < Buffers->Num(); ++Index)
                {
                    const FJsonValue* const Uri = Buffers->GetChild(Index).Find("uri");
                    if (Uri != nullptr && Uri->IsString() && !Uri->AsString().StartsWith("data:"))
                    {
                        Add(DecodeUri(Uri->AsString().View()));
                    }
                }
            }
            return Result;
        }

        // Una importación en curso: acumula en memoria los assets nuevos y al final los escribe.
        class FImportJob
        {
        public:
            FImportJob(FAssetRegistry& InRegistry, FAssetImportResult& InResult, FString InFolder)
                : Registry(InRegistry), Result(InResult), Folder(std::move(InFolder))
            {
            }

            // Existing: el asset principal que se actualiza; nulo si es nuevo.
            bool Run(const std::filesystem::path& Source, const FAssetInfo* Existing, const FAssetImportSettings& Settings)
            {
                const EAssetType Type = FAssetImporter::GetImportType(Source);
                if (Type == EAssetType::Unknown)
                {
                    return Fail(FormatText(FARO_TEXT("Assets", "ImportarFormato", "El formato «{}» no se puede importar."), ToText(Source.extension())));
                }
                FPlanned Main = Plan(Type, SanitizeName(ToText(Source.stem())), Existing);
                Main.Asset.Header.Settings = Settings;
                if (!AddSource(Main.Asset.Header, Source))
                {
                    return Fail(FormatText(FARO_TEXT("Assets", "ImportarNoSeLee", "No se puede leer {}."), ToText(Source)));
                }
                const std::vector<FAssetDependency> OldDependencies =
                    Existing != nullptr ? Existing->Header.Dependencies : std::vector<FAssetDependency>();

                FString Error;
                const bool bRead = Type == EAssetType::StaticMesh ? ReadMesh(Source, Main, Error)
                                   : Type == EAssetType::Texture  ? ReadTexture(Source, Main.Asset, Error)
                                                                  : ReadSound(Source, Main.Asset, Error);
                if (!bRead)
                {
                    return Fail(FString::Printf("{}: {}", ToText(Source.filename()), Error));
                }
                for (const FAssetDependency& Old : OldDependencies)
                {
                    if (std::ranges::find(Main.Asset.Header.Dependencies, Old.Id, &FAssetDependency::Id) ==
                        Main.Asset.Header.Dependencies.end())
                    {
                        Result.Warnings.push_back(
                            FormatText(FARO_TEXT("Assets", "ImportarYaNoSeUsa", "{} ya no se usa en el archivo de origen. El asset se conserva."), Old.LastKnownPath));
                    }
                }
                Result.MainAsset = Main.Asset.Header.Id;
                Planned.push_back(std::move(Main));
                return Commit();
            }

        private:
            struct FPlanned
            {
                FAsset Asset;
                FString Path;
                bool bCreated = true;
            };

            bool Fail(FString Message)
            {
                Result.Error = std::move(Message);
                return false;
            }

            // Primero lo que no depende de nada: si el disco se llena a medias no quedan referencias rotas.
            bool Commit()
            {
                for (const FPlanned& Item : Planned)
                {
                    FString Error;
                    if (!Registry.Save(Item.Path, Item.Asset, Error))
                    {
                        return Fail(FormatText(FARO_TEXT("Assets", "ImportarNoGuardado", "No se ha podido guardar {}: {}"), Item.Path, Error));
                    }
                    Result.Assets.push_back({Item.Asset.Header.Id, Item.Path, Item.Asset.Header.Type, Item.bCreated});
                }
                return true;
            }

            // Reserva identidad y ruta: las del existente, o un GUID nuevo y un nombre libre.
            [[nodiscard]] FPlanned Plan(EAssetType Type, const FString& Name, const FAssetInfo* Existing)
            {
                FPlanned Item;
                Item.Asset.Header.Type = Type;
                if (Existing != nullptr)
                {
                    Item.Asset.Header.Id = Existing->Header.Id;
                    Item.Path = Existing->Path;
                    Item.bCreated = false;
                    return Item;
                }
                Item.Asset.Header.Id = FGuid::NewGuid();
                const FString Base = FString::Printf("{}/{}", Folder, Name);
                Item.Path = Base;
                for (int32 Suffix = 2; IsTaken(Item.Path); ++Suffix)
                {
                    Item.Path = FString::Printf("{}_{}", Base, Suffix);
                }
                TakenPaths.insert(ToKey(Item.Path));
                return Item;
            }

            // Mira también el disco: un asset dañado no está en el registro, pero no hay que pisarlo.
            [[nodiscard]] bool IsTaken(const FString& Path) const
            {
                const FVirtualFileSystem& Files = Registry.GetFileSystem();
                return TakenPaths.contains(ToKey(Path)) || Registry.FindByPath(Path.View()) != nullptr ||
                       Files.Exists(Path.ToStdString() + std::string(AssetExtension)) ||
                       Files.Exists(Path.ToStdString() + std::string(AssetTextExtension));
            }

            [[nodiscard]] FString MakeSourcePath(const std::filesystem::path& Source) const
            {
                if (const std::optional<FString> Virtual = Registry.GetFileSystem().MakeVirtual(Source))
                {
                    return *Virtual;
                }
                std::error_code Error;
                const std::filesystem::path Absolute = std::filesystem::weakly_canonical(Source, Error);
                return ToText(Error ? Source : Absolute);
            }

            bool AddSource(FAssetHeader& Header, const std::filesystem::path& Source) const
            {
                FAssetSourceFile File;
                File.Path = MakeSourcePath(Source);
                if (!HashFile(Source, File.Hash))
                {
                    return false;
                }
                Header.Sources.push_back(std::move(File));
                return true;
            }

            [[nodiscard]] const FAssetInfo* FindImported(EAssetType Type, const FString& SourcePath, const FString& SubObject) const
            {
                for (const FAssetInfo* const Info : Registry.GetAssets(Type))
                {
                    const FAssetHeader& Header = Info->Header;
                    if (!Header.Sources.empty() && Header.SubObject.View() == SubObject.View() &&
                        ToKey(Header.Sources[0].Path) == ToKey(SourcePath))
                    {
                        return Info;
                    }
                }
                return nullptr;
            }

            static void StoreTexture(Renderer::FTextureData& Texture, FAsset& Asset)
            {
                if (Asset.Header.Settings.bGenerateMipmaps)
                {
                    Renderer::GenerateMipmaps(Texture); // no hace nada si ya los trae (DDS)
                }
                Asset.Payload = WriteTexturePayload(Texture);
            }

            static bool ReadTexture(const std::filesystem::path& Source, FAsset& Asset, FString& OutError)
            {
                Renderer::FTextureData Texture;
                if (!Renderer::LoadTextureFromFile(Source, Texture, OutError))
                {
                    return false;
                }
                StoreTexture(Texture, Asset);
                return true;
            }

            static bool ReadSound(const std::filesystem::path& Source, FAsset& Asset, FString& OutError)
            {
                Audio::FSoundData Sound;
                if (!Audio::ImportSound(Source, Sound, OutError, Asset.Header.Settings.bStreamOgg))
                {
                    return false;
                }
                if (Asset.Header.Settings.bForceMono)
                {
                    Sound.ConvertToMono();
                }
                Asset.Payload = WriteSoundPayload(Sound);
                return true;
            }

            bool ReadMesh(const std::filesystem::path& Source, FPlanned& Main, FString& OutError)
            {
                FAssetHeader& Header = Main.Asset.Header;
                for (const std::filesystem::path& Companion : FindCompanionFiles(Source))
                {
                    AddSource(Header, Companion);
                }
                FStaticMeshAssetData Data;
                if (!Renderer::ImportMesh(Source, Data.Mesh, OutError, {.UnitScale = Header.Settings.UnitScale}) ||
                    !Data.Mesh.Validate(OutError))
                {
                    return false;
                }
                if (Header.Settings.bRecomputeNormals)
                {
                    Data.Mesh.ComputeNormals();
                    Data.Mesh.ComputeTangents();
                }
                if (Header.Settings.bImportMaterials)
                {
                    const FString MeshName = SanitizeName(ToText(Source.stem()));
                    std::set<std::string> Keys;
                    for (const Renderer::FMeshMaterialDesc& Desc : Data.Mesh.Materials)
                    {
                        // El nombre identifica el material al reimportar, aunque cambie de orden.
                        const std::string Name = Desc.Name.IsEmpty() ? std::string("Material") : Desc.Name.ToStdString();
                        std::string Key = "material:" + Name;
                        for (int32 Suffix = 2; !Keys.insert(Key).second; ++Suffix)
                        {
                            Key = std::format("material:{}#{}", Name, Suffix);
                        }
                        const FAssetDependency Material = PlanMaterial(Desc, FString(Key), MeshName, Header);
                        Data.Materials.push_back(Material.Id);
                        Header.Dependencies.push_back(Material);
                    }
                }
                Main.Asset.Payload = WriteMeshPayload(Data);
                return true;
            }

            FAssetDependency PlanMaterial(const Renderer::FMeshMaterialDesc& Desc, const FString& Key, const FString& MeshName,
                                          const FAssetHeader& Mesh)
            {
                FMaterialAssetData Data;
                Data.Desc = Desc;
                Data.Desc.BaseColorTexture = {};
                Data.Desc.MetallicRoughnessTexture = {};
                Data.Desc.NormalTexture = {};
                Data.Desc.EmissiveTexture = {};

                const FString Name = SanitizeName(FString::Printf("{}_{}", MeshName, Desc.Name.IsEmpty() ? FString("Material") : Desc.Name));
                FPlanned Item = Plan(EAssetType::Material, Name, FindImported(EAssetType::Material, Mesh.Sources[0].Path, Key));
                FAssetHeader& Header = Item.Asset.Header;
                Header.Sources.push_back(Mesh.Sources[0]);
                Header.SubObject = Key;
                Header.Settings = Mesh.Settings;

                const std::pair<FTextureSlot, FGuid*> Slots[] = {
                    {{"BaseColor", &Desc.BaseColorTexture}, &Data.BaseColorTexture},
                    {{"MetallicRoughness", &Desc.MetallicRoughnessTexture}, &Data.MetallicRoughnessTexture},
                    {{"Normal", &Desc.NormalTexture}, &Data.NormalTexture},
                    {{"Emissive", &Desc.EmissiveTexture}, &Data.EmissiveTexture},
                };
                for (const auto& [Slot, Target] : Slots)
                {
                    if (!Slot.second->IsSet())
                    {
                        continue;
                    }
                    const std::optional<FAssetDependency> Texture =
                        !Slot.second->Path.empty()
                            ? PlanTextureFile(Slot.second->Path, Mesh.Settings)
                            : PlanEmbeddedTexture(Slot.second->EmbeddedBytes, FString::Printf("texture:{}:{}", Key, Slot.first),
                                                  FString::Printf("{}_{}", Name, Slot.first), Mesh);
                    if (Texture.has_value())
                    {
                        *Target = Texture->Id;
                        if (std::ranges::find(Header.Dependencies, Texture->Id, &FAssetDependency::Id) == Header.Dependencies.end())
                        {
                            Header.Dependencies.push_back(*Texture);
                        }
                    }
                }
                Item.Asset.Payload = WriteMaterialPayload(Data);
                const FAssetDependency Dependency{Header.Id, Item.Path};
                Planned.push_back(std::move(Item));
                return Dependency;
            }

            // Una textura en su propio archivo se comparte entre todas las mallas que la usan, y si ya
            // estaba importada conserva sus opciones. Si falta, se avisa y la malla se importa igual.
            std::optional<FAssetDependency> PlanTextureFile(const std::filesystem::path& Source, const FAssetImportSettings& Settings)
            {
                const FString SourcePath = MakeSourcePath(Source);
                const auto [It, bNew] = Textures.try_emplace("file:" + ToKey(SourcePath));
                if (!bNew)
                {
                    return It->second;
                }
                const FAssetInfo* const Existing = FindImported(EAssetType::Texture, SourcePath, FString());
                FAssetHeader Probe;
                const bool bReadable = AddSource(Probe, Source);
                if (Existing != nullptr && bReadable && Existing->Header.Sources[0].Hash == Probe.Sources[0].Hash)
                {
                    It->second = FAssetDependency{Existing->Header.Id, Existing->Path};
                    return It->second;
                }
                FAsset Asset;
                Asset.Header.Settings = Existing != nullptr ? Existing->Header.Settings : Settings;
                FString Error = FARO_TEXT("Assets", "ImportarTexturaIlegible", "no se encuentra o no se puede leer.").ToString();
                if (!bReadable || !ReadTexture(Source, Asset, Error))
                {
                    Result.Warnings.push_back(FormatText(FARO_TEXT("Assets", "ImportarTextura", "Textura {}: {}"), ToText(Source.filename()), Error));
                    if (Existing != nullptr)
                    {
                        It->second = FAssetDependency{Existing->Header.Id, Existing->Path}; // se queda la que había
                    }
                    return It->second;
                }
                It->second = AddTexture(std::move(Asset), std::move(Probe.Sources), FString(), SanitizeName(ToText(Source.stem())), Existing);
                return It->second;
            }

            std::optional<FAssetDependency> PlanEmbeddedTexture(const std::vector<uint8>& Bytes, const FString& SubObject,
                                                                const FString& Name, const FAssetHeader& Mesh)
            {
                // Varios materiales pueden usar la misma imagen incrustada: se guarda una vez.
                const auto [It, bNew] = Textures.try_emplace(std::format("bytes:{:016x}:{}", HashBytes(Bytes), Bytes.size()));
                if (!bNew)
                {
                    return It->second;
                }
                const FAssetInfo* const Existing = FindImported(EAssetType::Texture, Mesh.Sources[0].Path, SubObject);
                Renderer::FTextureData Texture;
                FString Error;
                if (!Renderer::LoadTextureFromMemory(Bytes.data(), Bytes.size(), Texture, Error))
                {
                    Result.Warnings.push_back(FormatText(FARO_TEXT("Assets", "ImportarTexturaIncrustada", "Textura incrustada {}: {}"), Name, Error));
                    if (Existing != nullptr)
                    {
                        It->second = FAssetDependency{Existing->Header.Id, Existing->Path};
                    }
                    return It->second;
                }
                FAsset Asset;
                Asset.Header.Settings = Mesh.Settings;
                StoreTexture(Texture, Asset);
                It->second = AddTexture(std::move(Asset), {Mesh.Sources[0]}, SubObject, Name, Existing);
                return It->second;
            }

            FAssetDependency AddTexture(FAsset Asset, std::vector<FAssetSourceFile> Sources, const FString& SubObject,
                                        const FString& Name, const FAssetInfo* Existing)
            {
                FPlanned Item = Plan(EAssetType::Texture, Name, Existing);
                Item.Asset.Header.Settings = Asset.Header.Settings;
                Item.Asset.Header.Sources = std::move(Sources);
                Item.Asset.Header.SubObject = SubObject;
                Item.Asset.Payload = std::move(Asset.Payload);
                const FAssetDependency Dependency{Item.Asset.Header.Id, Item.Path};
                Planned.push_back(std::move(Item));
                return Dependency;
            }

            FAssetRegistry& Registry;
            FAssetImportResult& Result;
            FString Folder;
            std::vector<FPlanned> Planned; // cada asset, después de aquellos de los que depende
            std::set<std::string> TakenPaths;
            std::unordered_map<std::string, std::optional<FAssetDependency>> Textures;
        };

        // Assets con los que se reimporta un archivo: los principales, no sus piezas.
        [[nodiscard]] std::vector<const FAssetInfo*> GetImportedAssets(const FAssetRegistry& Registry)
        {
            std::vector<const FAssetInfo*> Result = Registry.GetAssets();
            std::erase_if(Result, [](const FAssetInfo* Info)
                          { return Info->Header.Sources.empty() || !Info->Header.SubObject.IsEmpty(); });
            return Result;
        }

        // Assets con algún origen en Hashes cuyo hash ya no es el importado.
        [[nodiscard]] std::vector<FGuid> CompareHashes(const FAssetRegistry& Registry, const std::unordered_map<std::string, uint64>& Hashes)
        {
            std::vector<FGuid> Result;
            for (const FAssetInfo* const Info : GetImportedAssets(Registry))
            {
                const bool bModified = std::ranges::any_of(Info->Header.Sources, [&](const FAssetSourceFile& Source)
                {
                    const auto It = Hashes.find(Source.Path.ToStdString());
                    return It != Hashes.end() && It->second != Source.Hash;
                });
                if (bModified)
                {
                    Result.push_back(Info->Header.Id);
                }
            }
            return Result;
        }
    }

    EAssetType FAssetImporter::GetImportType(const std::filesystem::path& Source)
    {
        const std::string Extension = ToKey(ToText(Source.extension()));
        const auto IsAny = [&](std::initializer_list<std::string_view> List) { return std::ranges::find(List, Extension) != List.end(); };
        if (IsAny({".gltf", ".glb", ".obj"}))
        {
            return EAssetType::StaticMesh;
        }
        if (IsAny({".png", ".jpg", ".jpeg", ".tga", ".dds"}))
        {
            return EAssetType::Texture;
        }
        return IsAny({".wav", ".ogg"}) ? EAssetType::Sound : EAssetType::Unknown;
    }

    std::optional<std::filesystem::path> FAssetImporter::ResolveSource(const FVirtualFileSystem& FileSystem, const FString& Path)
    {
        return Path.StartsWith("/") ? FileSystem.Resolve(Path.View()) : std::optional(std::filesystem::path(Path.ToWide()));
    }

    bool FAssetImporter::Import(const std::filesystem::path& Source, const FString& Folder, const FAssetImportSettings& Settings,
                                FAssetImportResult& Out)
    {
        Out = {};
        FString Destination = Folder.Replace("\\", "/");
        while (Destination.EndsWith("/"))
        {
            Destination = Destination.Left(Destination.Len() - 1);
        }
        const std::optional<std::filesystem::path> Real = Registry.GetFileSystem().Resolve(Destination.View());
        if (!Real.has_value())
        {
            Out.Error = FormatText(FARO_TEXT("Assets", "ImportarCarpeta", "La carpeta de destino {} no es válida. Debe empezar por /Game."), Folder);
            return false;
        }

        const FAssetInfo* Existing = nullptr;
        std::error_code Error;
        for (const FAssetInfo* const Info : GetImportedAssets(Registry))
        {
            const std::optional<std::filesystem::path> Previous =
                ResolveSource(Registry.GetFileSystem(), Info->Header.Sources[0].Path);
            if (ToKey(GetFolder(Info->Path)) == ToKey(Destination) && Info->Header.Type == GetImportType(Source) &&
                Previous.has_value() && std::filesystem::equivalent(*Previous, Source, Error))
            {
                Existing = Info;
                break;
            }
        }
        return FImportJob(Registry, Out, Destination).Run(Source, Existing, Settings);
    }

    bool FAssetImporter::Reimport(const FGuid& Id, FAssetImportResult& Out)
    {
        Out = {};
        const FAssetInfo* Info = Registry.Find(Id);
        if (Info == nullptr || Info->Header.Sources.empty())
        {
            Out.Error = FARO_TEXT("Assets", "ReimportarSinOrigen", "El asset no está registrado o no se importó de ningún archivo.").ToString();
            return false;
        }
        if (!Info->Header.SubObject.IsEmpty())
        {
            const FAssetInfo* Owner = nullptr;
            for (const FAssetInfo* const Candidate : GetImportedAssets(Registry))
            {
                const std::vector<FGuid> Dependencies = Registry.GetDependencies(Candidate->Header.Id, true);
                if (ToKey(Candidate->Header.Sources[0].Path) == ToKey(Info->Header.Sources[0].Path) &&
                    std::ranges::find(Dependencies, Id) != Dependencies.end())
                {
                    Owner = Candidate;
                    break;
                }
            }
            if (Owner == nullptr)
            {
                Out.Error = FormatText(FARO_TEXT("Assets", "ReimportarSuelto", "{} salió de una malla que ya no lo usa: no se puede reimportar por separado."), Info->Path);
                return false;
            }
            Info = Owner;
        }
        const std::optional<std::filesystem::path> Source = ResolveSource(Registry.GetFileSystem(), Info->Header.Sources[0].Path);
        std::error_code Error;
        if (!Source.has_value() || !std::filesystem::is_regular_file(*Source, Error))
        {
            Out.Error = FormatText(FARO_TEXT("Assets", "ReimportarOrigenFalta", "No se encuentra el archivo de origen {}."), Info->Header.Sources[0].Path);
            return false;
        }
        const FAssetImportSettings Settings = Info->Header.Settings;
        return FImportJob(Registry, Out, GetFolder(Info->Path)).Run(*Source, Info, Settings);
    }

    std::vector<FGuid> FAssetSourceMonitor::Poll(const FAssetRegistry& Registry)
    {
        std::set<std::string> Paths;
        for (const FAssetInfo* const Info : GetImportedAssets(Registry))
        {
            for (const FAssetSourceFile& Source : Info->Header.Sources)
            {
                Paths.insert(Source.Path.ToStdString());
            }
        }
        std::erase_if(States, [&](const auto& Item) { return !Paths.contains(Item.first); });

        std::unordered_map<std::string, uint64> Settled;
        for (const std::string& Path : Paths)
        {
            const std::optional<std::filesystem::path> Real = FAssetImporter::ResolveSource(Registry.GetFileSystem(), FString(Path));
            std::error_code TimeError;
            std::error_code SizeError;
            const auto Time = Real.has_value() ? std::filesystem::last_write_time(*Real, TimeError) : std::filesystem::file_time_type{};
            const uint64 Size = Real.has_value() ? std::filesystem::file_size(*Real, SizeError) : 0;
            if (!Real.has_value() || TimeError || SizeError)
            {
                States.erase(Path); // no está; si vuelve, se comprobará de nuevo
                continue;
            }
            const auto [It, bNew] = States.try_emplace(Path);
            FState& State = It->second;
            if (bNew || State.Time != Time || State.Size != Size)
            {
                State = FState{Time, Size, false};
                continue;
            }
            uint64 Hash = 0;
            // Si el otro programa lo tiene bloqueado, se reintenta en la próxima consulta.
            if (!State.bSettled && HashFile(*Real, Hash))
            {
                State.bSettled = true;
                Settled.emplace(Path, Hash);
            }
        }
        return Settled.empty() ? std::vector<FGuid>() : CompareHashes(Registry, Settled);
    }

    std::vector<FGuid> FAssetSourceMonitor::FindModified(const FAssetRegistry& Registry)
    {
        std::unordered_map<std::string, uint64> Hashes;
        for (const FAssetInfo* const Info : GetImportedAssets(Registry))
        {
            for (const FAssetSourceFile& Source : Info->Header.Sources)
            {
                const std::optional<std::filesystem::path> Real = FAssetImporter::ResolveSource(Registry.GetFileSystem(), Source.Path);
                uint64 Hash = 0;
                if (!Hashes.contains(Source.Path.ToStdString()) && Real.has_value() && HashFile(*Real, Hash))
                {
                    Hashes.emplace(Source.Path.ToStdString(), Hash);
                }
            }
        }
        return CompareHashes(Registry, Hashes);
    }
}
