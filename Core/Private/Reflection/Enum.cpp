// Enum.cpp — análisis de la lista de valores de FARO_ENUM (ver Enum.h).
#include "Reflection/Enum.h"

#include <charconv>

#include "Assert.h"
#include "Reflection/Property.h"
#include "Reflection/Registry.h"

namespace Faro
{
    namespace
    {
        // Admite decimal con signo y hexadecimal 0x..., que es lo que se escribe en la práctica.
        bool ParseIntegerLiteral(const FString& Text, int64& OutValue)
        {
            std::string_view View = Text.View();
            bool bNegative = false;
            if (View.starts_with('-'))
            {
                bNegative = true;
                View.remove_prefix(1);
            }
            int Base = 10;
            if (View.starts_with("0x") || View.starts_with("0X"))
            {
                Base = 16;
                View.remove_prefix(2);
            }
            // Sufijos de literal (u, l, ul...) no cambian el valor.
            while (!View.empty() && (View.back() == 'u' || View.back() == 'U' || View.back() == 'l' || View.back() == 'L'))
            {
                View.remove_suffix(1);
            }
            int64 Value = 0;
            const char* const End = View.data() + View.size();
            const std::from_chars_result Result = std::from_chars(View.data(), End, Value, Base);
            if (View.empty() || Result.ec != std::errc() || Result.ptr != End)
            {
                return false;
            }
            OutValue = bNegative ? -Value : Value;
            return true;
        }
    }

    UEnum::~UEnum() { FReflectionRegistry::Unregister(*this); }

    UEnum::UEnum(const char* InName, const char* EntriesText, bool bInSigned, uint8 InUnderlyingSize, const char* InIdentity)
        : Name(InName)
        , Identity(InIdentity)
        , bSigned(bInSigned)
        , UnderlyingSize(InUnderlyingSize)
    {
        // Mismas reglas que C++: sin valor explícito, el anterior más uno (empezando en 0).
        int64 NextValue = 0;
        for (const FString& RawEntry : FString(EntriesText).Split(","))
        {
            const FString Entry = RawEntry.TrimStartAndEnd();
            if (Entry.IsEmpty())
            {
                continue; // Coma final ("A, B,").
            }
            FString EntryName = Entry;
            const int64 EqualsIndex = Entry.Find("=");
            if (EqualsIndex != INDEX_NONE)
            {
                EntryName = Entry.Left(EqualsIndex).TrimStartAndEnd();
                const FString ValueText = Entry.Mid(EqualsIndex + 1).TrimStartAndEnd();
                int64 ExplicitValue = 0;
                if (ensuref(ParseIntegerLiteral(ValueText, ExplicitValue),
                            "FARO_ENUM {}: el valor {} de {} no es un literal entero; se usará el siguiente número.",
                            Name, ValueText, EntryName))
                {
                    NextValue = ExplicitValue;
                }
            }
            Entries.push_back(FEntry{FName(EntryName), NextValue});
            ++NextValue;
        }
        FReflectionRegistry::RegisterEnum(*this);
    }

    FText UEnum::GetDisplayName() const
    {
        return FText::FromKey("Tipos", Name.ToString(), Name.ToString());
    }

    int32 UEnum::FindIndexByValue(int64 Value) const noexcept
    {
        for (size_t Index = 0; Index < Entries.size(); ++Index)
        {
            if (Entries[Index].Value == Value)
            {
                return static_cast<int32>(Index);
            }
        }
        return -1;
    }

    int32 UEnum::FindIndexByName(FName EntryName) const noexcept
    {
        for (size_t Index = 0; Index < Entries.size(); ++Index)
        {
            if (Entries[Index].Name == EntryName)
            {
                return static_cast<int32>(Index);
            }
        }
        return -1;
    }

    FName UEnum::GetNameByValue(int64 Value) const noexcept
    {
        const int32 Index = FindIndexByValue(Value);
        return Index >= 0 ? Entries[static_cast<size_t>(Index)].Name : FName();
    }

    FText UEnum::GetEntryDisplayName(int32 Index) const
    {
        if (Index < 0 || static_cast<size_t>(Index) >= Entries.size())
        {
            return {};
        }
        const FString& EntryName = Entries[static_cast<size_t>(Index)].Name.ToString();
        return FText::FromKey(Name.ToString(), EntryName, MakeDisplayNameFromIdentifier(EntryName.View(), false));
    }
}
