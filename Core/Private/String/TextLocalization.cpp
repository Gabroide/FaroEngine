// TextLocalization.cpp — tablas de traducción (ver TextLocalization.h).
#include "String/TextLocalization.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>

#include "Json/Json.h"

FARO_DEFINE_LOG_CATEGORY(LogLocalization, Log);

namespace Faro
{
    namespace
    {
        // Una tabla: "EspacioDeNombres\x1FClave" → texto. El separador \x1F (separador de
        // unidad ASCII) no aparece en nombres reales, así "A.B"+"C" no choca con "A"+"B.C".
        using FCultureTable = std::unordered_map<std::string, FString>;

        struct FLocalizationState
        {
            std::shared_mutex Mutex;
            std::map<std::string, FCultureTable> Cultures; // map: idiomas ordenados.
            std::string CurrentCulture = "es";
            std::atomic<uint64> Revision{0};
        };

        FLocalizationState& GetState()
        {
            static FLocalizationState State;
            return State;
        }

        std::string MakeLookupKey(std::string_view Namespace, std::string_view Key)
        {
            std::string Result;
            Result.reserve(Namespace.size() + Key.size() + 1);
            Result.append(Namespace).push_back('\x1F');
            Result.append(Key);
            return Result;
        }

        std::string NormalizeCulture(std::string_view Culture)
        {
            return std::string(FString(Culture).TrimStartAndEnd().ToLower().View());
        }
    }

    void FTextLocalization::SetCurrentCulture(std::string_view Culture)
    {
        FLocalizationState& State = GetState();
        std::unique_lock Lock(State.Mutex);
        State.CurrentCulture = NormalizeCulture(Culture);
        State.Revision.fetch_add(1, std::memory_order_release);
    }

    FString FTextLocalization::GetCurrentCulture()
    {
        FLocalizationState& State = GetState();
        std::shared_lock Lock(State.Mutex);
        return FString(State.CurrentCulture);
    }

    std::vector<FString> FTextLocalization::GetAvailableCultures()
    {
        FLocalizationState& State = GetState();
        std::shared_lock Lock(State.Mutex);
        std::vector<FString> Result;
        for (const auto& [Culture, Table] : State.Cultures)
        {
            Result.emplace_back(Culture);
        }
        return Result;
    }

    bool FTextLocalization::LoadCultureFromJson(std::string_view Culture, std::string_view JsonText, FString* OutError)
    {
        FString Error;
        FJsonValue Root;
        if (!FJsonValue::Parse(JsonText, Root, &Error))
        {
            if (OutError != nullptr)
            {
                *OutError = Error;
            }
            return false;
        }
        if (!Root.IsObject())
        {
            if (OutError != nullptr)
            {
                *OutError = "La tabla de localización debe ser un objeto JSON con espacios de nombres.";
            }
            return false;
        }

        // Se construye la tabla completa antes de tocar el estado: si algo falla a mitad, el
        // idioma que ya estaba cargado sigue intacto.
        FCultureTable Table;
        for (int32 NamespaceIndex = 0; NamespaceIndex < Root.Num(); ++NamespaceIndex)
        {
            const FString& Namespace = Root.GetKey(NamespaceIndex);
            const FJsonValue& Entries = Root.GetChild(NamespaceIndex);
            if (!Entries.IsObject())
            {
                if (OutError != nullptr)
                {
                    *OutError = FString::Printf("El espacio de nombres {} debe ser un objeto con claves y textos.", Namespace);
                }
                return false;
            }
            for (int32 EntryIndex = 0; EntryIndex < Entries.Num(); ++EntryIndex)
            {
                const FJsonValue& Value = Entries.GetChild(EntryIndex);
                if (!Value.IsString())
                {
                    if (OutError != nullptr)
                    {
                        *OutError = FString::Printf("La clave {} del espacio de nombres {} debe tener un texto entre comillas.",
                                                    Entries.GetKey(EntryIndex), Namespace);
                    }
                    return false;
                }
                Table.insert_or_assign(MakeLookupKey(Namespace, Entries.GetKey(EntryIndex)), Value.AsString());
            }
        }

        FLocalizationState& State = GetState();
        std::unique_lock Lock(State.Mutex);
        State.Cultures.insert_or_assign(NormalizeCulture(Culture), std::move(Table));
        State.Revision.fetch_add(1, std::memory_order_release);
        return true;
    }

    bool FTextLocalization::LoadCultureFromFile(std::string_view Culture, const std::filesystem::path& FilePath,
                                                FString* OutError)
    {
        std::ifstream File(FilePath, std::ios::binary);
        if (!File)
        {
            if (OutError != nullptr)
            {
                *OutError = FString::Printf("No se pudo abrir el archivo de localización {}.",
                                            FString::FromWide(FilePath.wstring()));
            }
            return false;
        }
        const std::string Contents((std::istreambuf_iterator<char>(File)), std::istreambuf_iterator<char>());
        return LoadCultureFromJson(Culture, Contents, OutError);
    }

    int32 FTextLocalization::LoadCulturesFromDirectory(const std::filesystem::path& Directory)
    {
        std::error_code ErrorCode;
        std::filesystem::directory_iterator Iterator(Directory, ErrorCode);
        if (ErrorCode)
        {
            FARO_LOG(LogLocalization, Error, "No se pudo leer la carpeta de localización {}.",
                     FString::FromWide(Directory.wstring()));
            return 0;
        }

        int32 Loaded = 0;
        for (const std::filesystem::directory_entry& Entry : Iterator)
        {
            if (!Entry.is_regular_file() || Entry.path().extension() != L".json")
            {
                continue;
            }
            const FString Culture = FString::FromWide(Entry.path().stem().wstring());
            FString Error;
            if (LoadCultureFromFile(Culture, Entry.path(), &Error))
            {
                ++Loaded;
            }
            else
            {
                FARO_LOG(LogLocalization, Error, "No se cargó el idioma {}. {}", Culture, Error);
            }
        }
        return Loaded;
    }

    void FTextLocalization::UnloadAll()
    {
        FLocalizationState& State = GetState();
        std::unique_lock Lock(State.Mutex);
        State.Cultures.clear();
        State.Revision.fetch_add(1, std::memory_order_release);
    }

    std::optional<FString> FTextLocalization::FindTranslation(std::string_view Namespace, std::string_view Key)
    {
        FLocalizationState& State = GetState();
        std::shared_lock Lock(State.Mutex);
        const auto Culture = State.Cultures.find(State.CurrentCulture);
        if (Culture == State.Cultures.end())
        {
            return std::nullopt;
        }
        const auto Found = Culture->second.find(MakeLookupKey(Namespace, Key));
        if (Found == Culture->second.end())
        {
            return std::nullopt;
        }
        return Found->second;
    }

    uint64 FTextLocalization::GetRevision() noexcept
    {
        return GetState().Revision.load(std::memory_order_acquire);
    }
}
