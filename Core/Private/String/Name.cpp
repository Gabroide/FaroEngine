// Name.cpp — tabla global de nombres (ver Name.h).
#include "String/Name.h"

#include <deque>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>

namespace Faro
{
    namespace
    {
        // La tabla se crea en el primer uso (variable estática local): así funciona aunque un
        // FName global se construya antes que cualquier otra variable global.
        struct FNameTable
        {
            // Lecturas concurrentes, escrituras exclusivas: casi todo son búsquedas.
            std::shared_mutex Mutex;
            // deque y no vector: añadir al final no mueve los elementos existentes, así que las
            // referencias que devuelve ToString() siguen siendo válidas para siempre.
            std::deque<FString> Entries;
            // Clave en minúsculas → índice. Por eso la comparación no distingue mayúsculas.
            std::unordered_map<std::string, uint32> Lookup;

            FNameTable()
            {
                Entries.emplace_back("None");
                Lookup.emplace("none", 0);
            }
        };

        FNameTable& GetTable()
        {
            static FNameTable Table;
            return Table;
        }

        uint32 FindIndex(FNameTable& Table, const std::string& Key)
        {
            std::shared_lock Lock(Table.Mutex);
            const auto Found = Table.Lookup.find(Key);
            return Found != Table.Lookup.end() ? Found->second : UINT32_MAX;
        }
    }

    FName::FName(std::string_view Text)
    {
        if (Text.empty())
        {
            return;
        }
        FNameTable& Table = GetTable();
        std::string Key(FString(Text).ToLower().View());

        const uint32 Existing = FindIndex(Table, Key);
        if (Existing != UINT32_MAX)
        {
            Index = Existing;
            return;
        }

        std::unique_lock Lock(Table.Mutex);
        // Otro hilo pudo añadirlo entre la lectura y este cerrojo: se comprueba de nuevo.
        const auto [Iterator, bInserted] = Table.Lookup.try_emplace(std::move(Key), static_cast<uint32>(Table.Entries.size()));
        if (bInserted)
        {
            Table.Entries.emplace_back(Text);
        }
        Index = Iterator->second;
    }

    FName FName::Find(std::string_view Text)
    {
        FName Result;
        if (!Text.empty())
        {
            const uint32 Existing = FindIndex(GetTable(), std::string(FString(Text).ToLower().View()));
            Result.Index = Existing != UINT32_MAX ? Existing : 0;
        }
        return Result;
    }

    const FString& FName::ToString() const
    {
        FNameTable& Table = GetTable();
        std::shared_lock Lock(Table.Mutex);
        return Table.Entries[Index];
    }
}
