// FaroString.h — FString, la cadena de texto del motor.
//
// Por qué UTF-8 y no UTF-16 (como TCHAR en Unreal): UTF-8 es el formato de los archivos de texto,
// JSON y del código fuente (/utf-8), así que no hay conversiones al leer o escribir. Win32 sí
// trabaja en UTF-16: la conversión se hace solo en la frontera (ToWide/FromWide), al llamar a la API.
//
// Ojo: Len() cuenta BYTES, no letras. "año" tiene 3 letras y 4 bytes. Para letras, CharCount().
// Los índices de Find, Left, Mid... también son en bytes.
//
// Por qué una clase propia y no std::string a secas: nos deja añadir operaciones del motor
// (mayúsculas Unicode, conversión a Win32, formato) con nombres coherentes, y cambiar la
// representación interna en el futuro sin tocar el resto del código.
#pragma once

#include <compare>
#include <cstddef>
#include <format>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "CoreTypes.h"

namespace Faro
{
    // Índice que significa "no encontrado" (como en Unreal).
    inline constexpr int64 INDEX_NONE = -1;

    class FString
    {
    public:
        FString() = default;
        // Constructores implícitos: un literal "texto" (UTF-8 gracias a /utf-8) es un FString válido.
        FString(const char* Text) : Data(Text != nullptr ? Text : "") {}
        FString(std::string_view Text) : Data(Text) {}
        FString(const std::string& Text) : Data(Text) {}
        FString(std::string&& Text) noexcept : Data(std::move(Text)) {}
        explicit FString(std::u8string_view Text) : Data(reinterpret_cast<const char*>(Text.data()), Text.size()) {}

        // --- Tamaño y acceso -----------------------------------------------------------------
        [[nodiscard]] int64 Len() const noexcept { return static_cast<int64>(Data.size()); }
        [[nodiscard]] bool IsEmpty() const noexcept { return Data.empty(); }
        // Número de caracteres Unicode (puntos de código), no de bytes.
        [[nodiscard]] int64 CharCount() const noexcept;
        void Empty() noexcept { Data.clear(); }
        void Reserve(int64 Bytes) { Data.reserve(static_cast<size_t>(Bytes > 0 ? Bytes : 0)); }

        // Cadena terminada en cero, como *Str en Unreal.
        [[nodiscard]] const char* operator*() const noexcept { return Data.c_str(); }
        [[nodiscard]] const char* GetData() const noexcept { return Data.c_str(); }
        [[nodiscard]] std::string_view View() const noexcept { return Data; }
        [[nodiscard]] const std::string& ToStdString() const noexcept { return Data; }
        // Conversión implícita a string_view: así las funciones que reciben std::string_view
        // aceptan FString, std::string y literales sin copias. Cuidado con los temporales.
        operator std::string_view() const noexcept { return Data; }

        // --- Conversión UTF-16 (solo para hablar con Win32) ---------------------------------
        // Las secuencias inválidas se sustituyen por U+FFFD, el carácter de reemplazo.
        [[nodiscard]] std::wstring ToWide() const;
        [[nodiscard]] static FString FromWide(std::wstring_view Wide);

        // --- Construcción ----------------------------------------------------------------------
        FString& Append(std::string_view Text)
        {
            Data.append(Text);
            return *this;
        }
        FString& AppendChar(char Character)
        {
            Data.push_back(Character);
            return *this;
        }
        // Un único operador += (con FString) para no crear ambigüedades con los literales.
        FString& operator+=(const FString& Other) { return Append(Other.Data); }

        friend FString operator+(const FString& A, const FString& B)
        {
            std::string Result;
            Result.reserve(A.Data.size() + B.Data.size());
            Result.append(A.Data).append(B.Data);
            return FString(std::move(Result));
        }

        template <typename... TArgs>
        [[nodiscard]] static FString Printf(std::format_string<TArgs...> Format, TArgs&&... Args)
        {
            return FString(std::format(Format, std::forward<TArgs>(Args)...));
        }

        [[nodiscard]] static FString Join(const std::vector<FString>& Parts, std::string_view Separator);

        // --- Búsqueda (distingue mayúsculas; índices en bytes) ---------------------------------
        [[nodiscard]] int64 Find(std::string_view Sub, int64 StartIndex = 0) const noexcept;
        [[nodiscard]] bool Contains(std::string_view Sub) const noexcept { return Find(Sub) != INDEX_NONE; }
        [[nodiscard]] bool StartsWith(std::string_view Prefix) const noexcept { return View().starts_with(Prefix); }
        [[nodiscard]] bool EndsWith(std::string_view Suffix) const noexcept { return View().ends_with(Suffix); }
        // Compara sin distinguir mayúsculas (Unicode: "ÁRBOL" es igual que "árbol").
        [[nodiscard]] bool EqualsIgnoreCase(std::string_view Other) const;

        // --- Subcadenas y transformaciones (devuelven una cadena nueva) ----------------------
        [[nodiscard]] FString Left(int64 Count) const;
        [[nodiscard]] FString Right(int64 Count) const;
        [[nodiscard]] FString Mid(int64 Start, int64 Count = INT64_MAX) const;
        // Quita espacios, tabuladores y saltos de línea al principio y al final.
        [[nodiscard]] FString TrimStartAndEnd() const;
        [[nodiscard]] FString Replace(std::string_view From, std::string_view To) const;
        // Divide por un separador. Con bCullEmpty, descarta los trozos vacíos.
        [[nodiscard]] std::vector<FString> Split(std::string_view Separator, bool bCullEmpty = false) const;
        // Mayúsculas y minúsculas Unicode (la ñ y las vocales con tilde también cambian).
        [[nodiscard]] FString ToLower() const;
        [[nodiscard]] FString ToUpper() const;

        // --- Números ---------------------------------------------------------------------------
        // Devuelven false si el texto (sin espacios alrededor) no es un número completo.
        [[nodiscard]] bool ToInt64(int64& OutValue) const noexcept;
        [[nodiscard]] bool ToDouble(double& OutValue) const noexcept;

        // --- Comparación (byte a byte) ---------------------------------------------------------
        friend bool operator==(const FString& A, const FString& B) noexcept { return A.Data == B.Data; }
        friend std::strong_ordering operator<=>(const FString& A, const FString& B) noexcept
        {
            return A.Data.compare(B.Data) <=> 0;
        }

    private:
        std::string Data;
    };
}

template <>
struct std::hash<Faro::FString>
{
    size_t operator()(const Faro::FString& Value) const noexcept { return std::hash<std::string_view>{}(Value.View()); }
};

// Permite usar FString directamente en std::format y en FARO_LOG.
template <>
struct std::formatter<Faro::FString, char> : std::formatter<std::string_view, char>
{
    template <typename TContext>
    auto format(const Faro::FString& Value, TContext& Context) const
    {
        return std::formatter<std::string_view, char>::format(Value.View(), Context);
    }
};
