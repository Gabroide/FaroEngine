// Text.h — FText, texto visible y localizable.
//
// Regla del proyecto: todo texto que ve u oye el usuario (etiquetas, anuncios del lector de
// pantalla, nombres de propiedades en el editor) es un FText, nunca un FString suelto.
//
// Un FText localizable guarda (espacio de nombres, clave, texto fuente). No guarda la traducción:
// ToString() la busca en la tabla del idioma ACTUAL cada vez. Por eso, si el usuario cambia de
// idioma con el editor abierto, los textos cambian sin reconstruir nada. Si no hay traducción,
// se usa el texto fuente (escrito en español en el código).
//
// Uso:
//   const FText Title = FARO_TEXT("Editor", "TituloVentana", "Editor de Faro");
//   Announce(Title.ToString());
#pragma once

#include <format>
#include <string_view>

#include "String/FaroString.h"

namespace Faro
{
    class FText
    {
    public:
        // Texto vacío.
        FText() = default;

        // Texto localizable: se traduce con la entrada Namespace/Key de las tablas JSON.
        [[nodiscard]] static FText FromKey(FString Namespace, FString Key, FString Source);
        // Texto que no se traduce (un nombre propio, un número, algo que escribió el usuario).
        [[nodiscard]] static FText AsCultureInvariant(FString Text);

        // El texto en el idioma actual.
        [[nodiscard]] FString ToString() const;

        [[nodiscard]] bool IsEmpty() const noexcept { return Key.IsEmpty() && Source.IsEmpty(); }
        [[nodiscard]] bool IsCultureInvariant() const noexcept { return Key.IsEmpty(); }
        [[nodiscard]] const FString& GetNamespace() const noexcept { return Namespace; }
        [[nodiscard]] const FString& GetKey() const noexcept { return Key; }
        [[nodiscard]] const FString& GetSource() const noexcept { return Source; }

        // Igualdad de identidad (misma clave y mismo texto fuente), no del texto traducido.
        friend bool operator==(const FText& A, const FText& B) noexcept = default;

    private:
        FString Namespace;
        FString Key;
        FString Source;
    };
}

// Atajo para textos localizables escritos en el código.
#define FARO_TEXT(Namespace, Key, Source) ::Faro::FText::FromKey(Namespace, Key, Source)

template <>
struct std::formatter<Faro::FText, char> : std::formatter<std::string_view, char>
{
    template <typename TContext>
    auto format(const Faro::FText& Value, TContext& Context) const
    {
        const Faro::FString Text = Value.ToString();
        return std::formatter<std::string_view, char>::format(Text.View(), Context);
    }
};

namespace Faro
{
    // Formatea un texto traducido con marcadores {} (std::format). Si una traducción trae
    // marcadores incorrectos, se devuelve el texto sin formatear en vez de lanzar una excepción.
    template <typename... TArgs>
    [[nodiscard]] FString FormatText(const FText& Pattern, const TArgs&... Args)
    {
        const FString PatternText = Pattern.ToString();
        try
        {
            return FString(std::vformat(PatternText.View(), std::make_format_args(Args...)));
        }
        catch (const std::format_error&)
        {
            return PatternText;
        }
    }
}
