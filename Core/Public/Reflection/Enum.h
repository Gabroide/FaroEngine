// Enum.h — UEnum: la descripción en tiempo de ejecución de una enumeración FARO_ENUM.
//
// FARO_ENUM convierte la lista de valores en texto con el preprocesador ("Easy, Normal, Hard = 5")
// y UEnum la analiza al construirse. Por eso los valores explícitos deben ser literales enteros
// (decimales o hexadecimales 0x...), no expresiones.
#pragma once

#include <vector>

#include "CoreTypes.h"
#include "String/Name.h"
#include "String/Text.h"

namespace Faro
{
    class UEnum
    {
    public:
        struct FEntry
        {
            FName Name;
            int64 Value = 0;
        };

        UEnum(const char* InName, const char* EntriesText, bool bInSigned, uint8 InUnderlyingSize, const char* InIdentity = "");
        ~UEnum(); // lo quita del catálogo
        UEnum(const UEnum&) = delete;
        UEnum& operator=(const UEnum&) = delete;

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        [[nodiscard]] const char* GetIdentity() const noexcept { return Identity; } // ver UStruct::GetIdentity
        [[nodiscard]] FText GetDisplayName() const;
        [[nodiscard]] bool IsSigned() const noexcept { return bSigned; }
        [[nodiscard]] uint8 GetUnderlyingSize() const noexcept { return UnderlyingSize; }

        [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Entries.size()); }
        [[nodiscard]] const std::vector<FEntry>& GetEntries() const noexcept { return Entries; }
        [[nodiscard]] bool IsValidValue(int64 Value) const noexcept { return FindIndexByValue(Value) >= 0; }
        // -1 si no existe.
        [[nodiscard]] int32 FindIndexByValue(int64 Value) const noexcept;
        [[nodiscard]] int32 FindIndexByName(FName EntryName) const noexcept;
        // Nombre del código (None si el valor no existe).
        [[nodiscard]] FName GetNameByValue(int64 Value) const noexcept;
        // Nombre legible y traducible: espacio de nombres = nombre de la enumeración, clave = valor.
        [[nodiscard]] FText GetEntryDisplayName(int32 Index) const;

    private:
        FName Name;
        const char* Identity;
        bool bSigned;
        uint8 UnderlyingSize;
        std::vector<FEntry> Entries;
    };

    // Acceso cómodo: StaticEnum<EDifficulty>().
    template <typename TEnum>
    [[nodiscard]] const UEnum& StaticEnum()
    {
        return FaroStaticEnum(TEnum{});
    }
}
