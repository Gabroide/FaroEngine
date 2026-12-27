// AssetCooker.cpp — ver AssetCooker.h.
#include "Assets/AssetCooker.h"

#include <algorithm>
#include <fstream>
#include <set>
#include <system_error>

#include "Serialization/MemoryArchive.h"
#include "String/Text.h"

namespace Faro
{
    namespace
    {
        constexpr uint32 IndexMagic = 0x584E4946; // "FINX" leído como little-endian
        constexpr uint32 IndexVersion = 1;

        [[nodiscard]] std::string MakeKey(std::string_view Path) { return FString(StripAssetExtension(Path)).ToLower().ToStdString(); }

        // "/Game/Casas/Torre" → <Directorio>/Game/Casas/Torre.fasset
        [[nodiscard]] std::filesystem::path MakeCookedPath(const std::filesystem::path& Directory, const FString& Path)
        {
            return Directory / FString::Printf("{}{}", Path.View().substr(1), AssetExtension).ToWide();
        }

        // El índice puede venir dañado o de otra persona: ninguna ruta debe salir de la carpeta.
        [[nodiscard]] bool IsSafePath(std::string_view Path)
        {
            if (!Path.starts_with('/') || Path.find_first_of(":\\") != std::string_view::npos)
            {
                return false;
            }
            while (!Path.empty())
            {
                Path.remove_prefix(1);
                const std::string_view Part = Path.substr(0, Path.find('/'));
                if (Part.empty() || Part == "." || Part == "..")
                {
                    return false;
                }
                Path.remove_prefix(Part.size());
            }
            return true;
        }

        bool ReadFile(const std::filesystem::path& Path, std::vector<uint8>& Out)
        {
            std::ifstream File(Path, std::ios::binary | std::ios::ate);
            const std::streamoff Size = File ? static_cast<std::streamoff>(File.tellg()) : -1;
            if (Size < 0)
            {
                return false;
            }
            Out.resize(static_cast<size_t>(Size));
            File.seekg(0);
            return Size == 0 || static_cast<bool>(File.read(reinterpret_cast<char*>(Out.data()), Size));
        }

        // Escribe aparte y renombra: un corte a medias no deja un archivo truncado.
        bool WriteFile(const std::filesystem::path& Path, std::span<const uint8> Data)
        {
            std::error_code Error;
            std::filesystem::create_directories(Path.parent_path(), Error);
            const std::filesystem::path Temporary = std::filesystem::path(Path) += L".tmp";
            {
                std::ofstream File(Temporary, std::ios::binary | std::ios::trunc);
                File.write(reinterpret_cast<const char*>(Data.data()), static_cast<std::streamsize>(Data.size()));
                File.close();
                if (File.fail())
                {
                    std::filesystem::remove(Temporary, Error);
                    return false;
                }
            }
            std::filesystem::rename(Temporary, Path, Error);
            return !Error;
        }
    }

    bool CookAssets(const FAssetRegistry& Registry, const std::filesystem::path& Directory, FCookResult& Out, const FCookProgress& Progress)
    {
        Out = {};
        if (Directory.empty() || Registry.GetFileSystem().MakeVirtual(Directory).has_value())
        {
            Out.Error = FARO_TEXT("Assets", "CocinarDentro", "Los assets cocinados no se pueden guardar dentro del contenido. Elige otra carpeta.").ToString();
            return false;
        }
        // Lo cocinado la vez anterior, para quitar lo que ya no exista. Si no había nada, no pasa nada.
        FCookedAssets Previous;
        FString Ignored;
        Previous.Open(Directory, Ignored);

        FMemoryWriter Index;
        Index.WriteValue(IndexMagic);
        Index.WriteValue(IndexVersion);
        const std::vector<const FAssetInfo*> Assets = Registry.GetAssets();
        Index.WriteValue(static_cast<uint32>(Assets.size()));
        std::set<std::string> Current;
        for (const FAssetInfo* const Info : Assets)
        {
            FAsset Asset;
            FString Error;
            if (!Registry.Load(Info->Header.Id, Asset, Error))
            {
                Out.Error = FString::Printf("{}: {}", Info->Path, Error);
                return false;
            }
            // Rutas del equipo de quien lo importó y opciones de importar: el juego no las necesita.
            Asset.Header.Sources.clear();
            Asset.Header.Settings = {};
            const std::vector<uint8> Binary = WriteAssetBinary(Asset);
            if (!WriteFile(MakeCookedPath(Directory, Info->Path), Binary))
            {
                Out.Error = FormatText(FARO_TEXT("Assets", "CocinarNoEscribe", "No se puede escribir en {}. Comprueba el espacio y los permisos."),
                                       FString::FromWide(Directory.wstring()));
                return false;
            }
            Index.WriteBytes(Info->Header.Id.Bytes.data(), Info->Header.Id.Bytes.size());
            Index.WriteValue(static_cast<uint8>(Info->Header.Type));
            Index.WriteString(Info->Path.View());
            Current.insert(MakeKey(Info->Path.View()));
            ++Out.AssetCount;
            Out.Bytes += Binary.size();
            if (Progress && !Progress(Out.AssetCount, static_cast<int32>(Assets.size())))
            {
                return false;
            }
        }
        if (!WriteFile(Directory / CookedIndexName, Index.GetBuffer()))
        {
            Out.Error = FormatText(FARO_TEXT("Assets", "CocinarNoEscribe", "No se puede escribir en {}. Comprueba el espacio y los permisos."),
                                   FString::FromWide(Directory.wstring()));
            return false;
        }
        // Al final, con el índice nuevo ya escrito. Solo archivos que cocinó el motor: nunca otros.
        for (const FCookedAssets::FEntry& Entry : Previous.GetEntries())
        {
            if (!Current.contains(MakeKey(Entry.Path.View())))
            {
                std::error_code Error;
                std::filesystem::remove(MakeCookedPath(Directory, Entry.Path), Error);
            }
        }
        for (const FBrokenDependency& Broken : Registry.FindBrokenDependencies())
        {
            Out.Warnings.push_back(DescribeBrokenDependency(Registry, Broken));
        }
        return true;
    }

    bool FCookedAssets::Open(const std::filesystem::path& InDirectory, FString& OutError)
    {
        Entries.clear();
        ById.clear();
        ByPath.clear();
        Directory = InDirectory;
        std::vector<uint8> Bytes;
        if (!ReadFile(Directory / CookedIndexName, Bytes))
        {
            OutError = FormatText(FARO_TEXT("Assets", "CocinadoNoHay", "En {} no hay assets cocinados."), FString::FromWide(Directory.wstring()));
            return false;
        }
        FMemoryReader Reader(Bytes);
        const bool bKnown = Reader.ReadValue<uint32>() == IndexMagic && Reader.ReadValue<uint32>() == IndexVersion;
        const uint32 Count = Reader.ReadValue<uint32>();
        std::vector<FEntry> Result;
        bool bValid = bKnown;
        for (uint32 Index = 0; Index < Count && bValid && !Reader.HasError(); ++Index)
        {
            FEntry Entry;
            Reader.ReadBytes(Entry.Id.Bytes.data(), Entry.Id.Bytes.size());
            const uint8 Type = Reader.ReadValue<uint8>();
            Entry.Type = static_cast<EAssetType>(Type);
            Entry.Path = Reader.ReadString();
            bValid = Type <= static_cast<uint8>(LastAssetType) && IsSafePath(Entry.Path.View());
            Result.push_back(std::move(Entry));
        }
        if (!bValid || Reader.HasError() || Reader.Remaining() != 0)
        {
            OutError = FARO_TEXT("Assets", "CocinadoDanado", "El índice de los assets cocinados está dañado o es de otra versión. Vuelve a cocinar.").ToString();
            return false;
        }
        Entries = std::move(Result);
        for (size_t Index = 0; Index < Entries.size(); ++Index)
        {
            ById[Entries[Index].Id] = Index;
            ByPath[MakeKey(Entries[Index].Path.View())] = Index;
        }
        return true;
    }

    bool FCookedAssets::Load(const FGuid& Id, FAsset& Out, FString& OutError) const
    {
        const auto It = ById.find(Id);
        std::vector<uint8> Bytes;
        if (It == ById.end() || !ReadFile(MakeCookedPath(Directory, Entries[It->second].Path), Bytes))
        {
            OutError = FARO_TEXT("Assets", "CocinadoFalta", "el asset no está entre los cocinados.").ToString();
            return false;
        }
        return ReadAssetBinary(Bytes, Out, OutError);
    }

    const FCookedAssets::FEntry* FCookedAssets::FindByPath(std::string_view Path) const
    {
        const auto It = ByPath.find(MakeKey(Path));
        return It != ByPath.end() ? &Entries[It->second] : nullptr;
    }
}
