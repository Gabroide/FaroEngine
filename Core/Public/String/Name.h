// Name.h — FName, nombre internado.
//
// Un FName guarda solo un índice a una tabla global de cadenas. Por qué:
//  - Comparar dos FName es comparar dos enteros (rápido), no dos cadenas.
//  - Cada texto distinto se guarda una sola vez, aunque haya miles de copias del nombre.
// Se usa para identificadores: nombres de propiedades, clases, categorías, claves...
// NO es para texto visible (eso es FText) ni para texto que se edita (eso es FString).
//
// Como en Unreal, la comparación NO distingue mayúsculas: "Health" y "health" son el mismo
// FName. Se conserva la forma con la que el nombre se vio por primera vez.
// El FName vacío o "None" es el nombre nulo (índice 0).
#pragma once

#include <compare>
#include <format>
#include <functional>
#include <string_view>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro
{
    class FName
    {
    public:
        FName() = default;
        // Implícitos a propósito: FindProperty("Health") debe poder escribirse tal cual.
        FName(const char* Text) : FName(std::string_view(Text != nullptr ? Text : "")) {}
        FName(const FString& Text) : FName(Text.View()) {}
        FName(std::string_view Text);

        // Busca un nombre SIN añadirlo a la tabla. Devuelve None si no existe todavía.
        // Útil para consultas con texto del usuario: no llenamos la tabla de nombres inútiles.
        [[nodiscard]] static FName Find(std::string_view Text);

        [[nodiscard]] bool IsNone() const noexcept { return Index == 0; }
        [[nodiscard]] uint32 GetIndex() const noexcept { return Index; }
        // La referencia es estable durante toda la vida del programa.
        [[nodiscard]] const FString& ToString() const;

        friend bool operator==(FName A, FName B) noexcept { return A.Index == B.Index; }
        // Orden por índice (rápido, para mapas); no es orden alfabético.
        friend std::strong_ordering operator<=>(FName A, FName B) noexcept { return A.Index <=> B.Index; }

    private:
        uint32 Index = 0;
    };
}

template <>
struct std::hash<Faro::FName>
{
    size_t operator()(Faro::FName Value) const noexcept { return std::hash<uint32>{}(Value.GetIndex()); }
};

template <>
struct std::formatter<Faro::FName, char> : std::formatter<std::string_view, char>
{
    template <typename TContext>
    auto format(Faro::FName Value, TContext& Context) const
    {
        return std::formatter<std::string_view, char>::format(Value.ToString().View(), Context);
    }
};
