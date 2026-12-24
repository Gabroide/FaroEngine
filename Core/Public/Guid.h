// Guid.h — identificador único global de 128 bits (FGuid).
//
// Por qué: la ruta de un asset cambia al renombrarlo o moverlo; su GUID, no. Las referencias entre
// assets guardan el GUID y así sobreviven a esos cambios. Se generan al azar (versión 4 del RFC 9562):
// dos personas pueden crear assets sin coordinarse y no coincidirán nunca en la práctica.
#pragma once

#include <array>
#include <compare>
#include <functional>
#include <string_view>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro
{
    struct FGuid
    {
        std::array<uint8, 16> Bytes{};

        [[nodiscard]] static FGuid NewGuid();
        // Acepta "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx", en mayúsculas o minúsculas.
        [[nodiscard]] static bool Parse(std::string_view Text, FGuid& Out) noexcept;

        // Todo ceros = "ninguno".
        [[nodiscard]] bool IsValid() const noexcept { return *this != FGuid{}; }
        [[nodiscard]] FString ToString() const;

        auto operator<=>(const FGuid&) const = default;
    };
}

template <>
struct std::hash<Faro::FGuid>
{
    size_t operator()(const Faro::FGuid& Guid) const noexcept
    {
        // Ya es aleatorio: bastan sus primeros bytes, sin mezclar más.
        size_t Result = 0;
        for (size_t Index = 0; Index < sizeof(size_t); ++Index)
        {
            Result = (Result << 8) | Guid.Bytes[Index];
        }
        return Result;
    }
};
