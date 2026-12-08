// Json.h — lector de JSON mínimo (árbol de valores en memoria).
//
// Por qué propio: de momento solo lo necesitan las tablas de localización, y un lector JSON
// completo cabe en unos cientos de líneas. Así evitamos una dependencia de terceros antes de
// necesitarla de verdad (la serialización llegará en otra etapa y podrá reutilizarlo o
// sustituirlo). Solo lee; no escribe.
//
// Los errores se describen con una frase en español con línea y columna, legible en voz alta:
// "Error de JSON en la línea 3, columna 7: se esperaba una coma o el cierre del objeto."
#pragma once

#include <string_view>
#include <vector>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro
{
    enum class EJsonType : uint8
    {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object,
    };

    class FJsonValue
    {
    public:
        FJsonValue() = default;

        // Analiza un documento completo. Devuelve false y rellena OutError si no es válido.
        [[nodiscard]] static bool Parse(std::string_view Text, FJsonValue& OutValue, FString* OutError = nullptr);

        [[nodiscard]] EJsonType GetType() const noexcept { return Type; }
        [[nodiscard]] bool IsNull() const noexcept { return Type == EJsonType::Null; }
        [[nodiscard]] bool IsString() const noexcept { return Type == EJsonType::String; }
        [[nodiscard]] bool IsObject() const noexcept { return Type == EJsonType::Object; }
        [[nodiscard]] bool IsArray() const noexcept { return Type == EJsonType::Array; }

        // Si el tipo no coincide devuelven el valor por defecto (sin fallar).
        [[nodiscard]] bool AsBool(bool Default = false) const noexcept { return Type == EJsonType::Bool ? BoolValue : Default; }
        [[nodiscard]] double AsNumber(double Default = 0.0) const noexcept
        {
            return Type == EJsonType::Number ? NumberValue : Default;
        }
        [[nodiscard]] const FString& AsString() const noexcept { return StringValue; }

        // Hijos de una lista o de un objeto, en el orden del archivo.
        [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Children.size()); }
        [[nodiscard]] const FJsonValue& GetChild(int32 Index) const { return Children[static_cast<size_t>(Index)]; }
        // Nombre del campo Index (solo objetos).
        [[nodiscard]] const FString& GetKey(int32 Index) const { return Keys[static_cast<size_t>(Index)]; }
        // Busca un campo de un objeto por nombre (distingue mayúsculas). nullptr si no existe.
        [[nodiscard]] const FJsonValue* Find(std::string_view Key) const noexcept;

    private:
        friend class FJsonParser;

        EJsonType Type = EJsonType::Null;
        bool BoolValue = false;
        double NumberValue = 0.0;
        FString StringValue;
        // Objetos y listas comparten Children; los objetos usan además Keys (mismo tamaño).
        std::vector<FString> Keys;
        std::vector<FJsonValue> Children;
    };
}
