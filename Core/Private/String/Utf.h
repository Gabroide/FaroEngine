// Utf.h — conversión entre UTF-8, UTF-16 y puntos de código (uso interno de Core).
//
// Por qué a mano y no con MultiByteToWideChar: así Core no depende de Windows para algo tan
// básico, el comportamiento ante texto inválido es el mismo en todas partes (U+FFFD) y el
// algoritmo queda a la vista para quien estudie el código.
#pragma once

#include <string>
#include <string_view>

#include "CoreTypes.h"

namespace Faro::Utf
{
    inline constexpr uint32 ReplacementCharacter = 0xFFFD;

    // Lee un punto de código en Text[Index]. Devuelve cuántos bytes ha consumido (al menos 1).
    // Si la secuencia no es UTF-8 válido, OutCodePoint vale U+FFFD.
    size_t DecodeUtf8(std::string_view Text, size_t Index, uint32& OutCodePoint) noexcept;

    // Añade un punto de código codificado en UTF-8.
    void AppendUtf8(std::string& Out, uint32 CodePoint);

    std::wstring Utf8ToUtf16(std::string_view Text);
    std::string Utf16ToUtf8(std::wstring_view Text);
}
