// Value.h — tipos de propiedad reflejables y FValue, el valor genérico.
//
// La reflexión necesita leer y escribir propiedades sin conocer su tipo al compilar (el editor
// no sabe que "Health" es un float). FValue es una "caja" que puede contener cualquiera de los
// tipos admitidos; EPropertyType dice cuál.
//
// Tipos admitidos: bool, int32, int64, float, double, FString, FName, FText, FVector3, FRotator,
// FLinearColor, enumeraciones FARO_ENUM (viajan dentro de FValue como int64) y structs FARO_STRUCT
// (no caben en FValue: se accede a sus campos con su propio UStruct) y TArray de cualquiera de
// ellos (tampoco caben: se recorren con las operaciones de lista de FProperty).
#pragma once

#include <concepts>
#include <type_traits>
#include <utility>
#include <variant>

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "Math/Color.h"
#include "Math/Rotator.h"
#include "Math/Vector3.h"
#include "String/FaroString.h"
#include "String/Name.h"
#include "String/Text.h"

namespace Faro
{
    class UStruct;
    class UEnum;

    enum class EPropertyType : uint8
    {
        Bool,
        Int32,
        Int64,
        Float,
        Double,
        String,
        Name,
        Text,
        Vector3,
        Rotator,
        LinearColor,
        Enum,
        Struct,
        Array,
    };

    // std::monostate = "sin valor" (una función void, un struct, una propiedad no encontrada).
    using FValue = std::variant<std::monostate, bool, int32, int64, float, double, FString, FName, FText, FVector3,
                                FRotator, FLinearColor>;

    // Nombre del tipo para leerlo en voz alta ("número decimal", "sí o no"...).
    [[nodiscard]] FText GetPropertyTypeDisplayName(EPropertyType Type);
    // Texto del valor en formato invariante (punto decimal, true/false). Para registros, pruebas
    // y depuración; el editor dará su propio formato localizado.
    [[nodiscard]] FString ValueToString(const FValue& Value);

    namespace Reflection
    {
        // Un struct es reflejable si tiene StaticStruct() (lo añade FARO_STRUCT o FARO_CLASS).
        template <typename T>
        concept CReflectedStruct = requires {
            { T::StaticStruct() } -> std::convertible_to<const UStruct&>;
        };

        // Una enumeración es reflejable si FARO_ENUM le creó su función FaroStaticEnum, que se
        // encuentra por ADL (búsqueda en el espacio de nombres de la propia enumeración).
        template <typename T>
        concept CReflectedEnum = std::is_enum_v<T> && requires(T Value) {
            { FaroStaticEnum(Value) } -> std::convertible_to<const UEnum&>;
        };

        template <typename T>
        struct TPropertyTypeOf; // Sin definir: un tipo no admitido da error al compilar.

        // clang-format off
        template <> struct TPropertyTypeOf<bool>         { static constexpr EPropertyType Value = EPropertyType::Bool; };
        template <> struct TPropertyTypeOf<int32>        { static constexpr EPropertyType Value = EPropertyType::Int32; };
        template <> struct TPropertyTypeOf<int64>        { static constexpr EPropertyType Value = EPropertyType::Int64; };
        template <> struct TPropertyTypeOf<float>        { static constexpr EPropertyType Value = EPropertyType::Float; };
        template <> struct TPropertyTypeOf<double>       { static constexpr EPropertyType Value = EPropertyType::Double; };
        template <> struct TPropertyTypeOf<FString>      { static constexpr EPropertyType Value = EPropertyType::String; };
        template <> struct TPropertyTypeOf<FName>        { static constexpr EPropertyType Value = EPropertyType::Name; };
        template <> struct TPropertyTypeOf<FText>        { static constexpr EPropertyType Value = EPropertyType::Text; };
        template <> struct TPropertyTypeOf<FVector3>     { static constexpr EPropertyType Value = EPropertyType::Vector3; };
        template <> struct TPropertyTypeOf<FRotator>     { static constexpr EPropertyType Value = EPropertyType::Rotator; };
        template <> struct TPropertyTypeOf<FLinearColor> { static constexpr EPropertyType Value = EPropertyType::LinearColor; };
        // clang-format on

        template <typename T>
        [[nodiscard]] consteval EPropertyType GetPropertyType()
        {
            if constexpr (CReflectedEnum<T>)
            {
                return EPropertyType::Enum;
            }
            else if constexpr (CReflectedStruct<T>)
            {
                return EPropertyType::Struct;
            }
            else if constexpr (TIsTArray<T>::value)
            {
                return EPropertyType::Array;
            }
            else
            {
                return TPropertyTypeOf<T>::Value;
            }
        }

        [[nodiscard]] constexpr bool IsNumericType(EPropertyType Type) noexcept
        {
            return Type == EPropertyType::Int32 || Type == EPropertyType::Int64 || Type == EPropertyType::Float ||
                   Type == EPropertyType::Double;
        }

        // Lee un número de un FValue sea cual sea su tipo numérico. Para enteros, rechaza
        // decimales con parte fraccionaria y valores fuera de rango (no se trunca en silencio).
        [[nodiscard]] bool TryGetInteger(const FValue& Value, int64& OutValue) noexcept;
        [[nodiscard]] bool TryGetDouble(const FValue& Value, double& OutValue) noexcept;

        // Convierte un FValue al tipo T. false si el tipo no es compatible.
        template <typename T>
        [[nodiscard]] bool TryGetFromValue(const FValue& Value, T& OutValue)
        {
            if constexpr (std::is_same_v<T, bool>)
            {
                const bool* Stored = std::get_if<bool>(&Value);
                if (Stored != nullptr)
                {
                    OutValue = *Stored;
                }
                return Stored != nullptr;
            }
            else if constexpr (std::is_enum_v<T>)
            {
                int64 Integer = 0;
                if (!TryGetInteger(Value, Integer) || !std::in_range<std::underlying_type_t<T>>(Integer))
                {
                    return false;
                }
                OutValue = static_cast<T>(Integer);
                return true;
            }
            else if constexpr (std::is_integral_v<T>)
            {
                int64 Integer = 0;
                if (!TryGetInteger(Value, Integer) || !std::in_range<T>(Integer))
                {
                    return false;
                }
                OutValue = static_cast<T>(Integer);
                return true;
            }
            else if constexpr (std::is_floating_point_v<T>)
            {
                double Number = 0.0;
                if (!TryGetDouble(Value, Number))
                {
                    return false;
                }
                OutValue = static_cast<T>(Number);
                return true;
            }
            else
            {
                const T* Stored = std::get_if<T>(&Value);
                if (Stored != nullptr)
                {
                    OutValue = *Stored;
                }
                return Stored != nullptr;
            }
        }

        template <typename T>
        [[nodiscard]] FValue MakeValue(const T& Value)
        {
            if constexpr (std::is_enum_v<T>)
            {
                return FValue(static_cast<int64>(Value));
            }
            else
            {
                return FValue(Value);
            }
        }
    }
}
