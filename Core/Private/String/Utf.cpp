// Utf.cpp — implementación de las conversiones UTF (ver Utf.h).
#include "String/Utf.h"

namespace Faro::Utf
{
    size_t DecodeUtf8(std::string_view Text, size_t Index, uint32& OutCodePoint) noexcept
    {
        const uint32 Lead = static_cast<uint8>(Text[Index]);
        if (Lead < 0x80)
        {
            OutCodePoint = Lead;
            return 1;
        }

        // El primer byte dice cuántos bytes de continuación siguen (10xxxxxx).
        size_t Continuation = 0;
        uint32 CodePoint = 0;
        uint32 Minimum = 0; // Para rechazar codificaciones "largas" de más (inseguras).
        if ((Lead & 0xE0) == 0xC0)
        {
            Continuation = 1;
            CodePoint = Lead & 0x1F;
            Minimum = 0x80;
        }
        else if ((Lead & 0xF0) == 0xE0)
        {
            Continuation = 2;
            CodePoint = Lead & 0x0F;
            Minimum = 0x800;
        }
        else if ((Lead & 0xF8) == 0xF0)
        {
            Continuation = 3;
            CodePoint = Lead & 0x07;
            Minimum = 0x10000;
        }
        else
        {
            OutCodePoint = ReplacementCharacter;
            return 1;
        }

        if (Index + Continuation >= Text.size())
        {
            OutCodePoint = ReplacementCharacter;
            return 1;
        }
        for (size_t Offset = 1; Offset <= Continuation; ++Offset)
        {
            const uint32 Byte = static_cast<uint8>(Text[Index + Offset]);
            if ((Byte & 0xC0) != 0x80)
            {
                OutCodePoint = ReplacementCharacter;
                return Offset;
            }
            CodePoint = (CodePoint << 6) | (Byte & 0x3F);
        }

        // Fuera de rango, sobrelarga o mitad de un par sustituto: no es UTF-8 válido.
        if (CodePoint < Minimum || CodePoint > 0x10FFFF || (CodePoint >= 0xD800 && CodePoint <= 0xDFFF))
        {
            OutCodePoint = ReplacementCharacter;
        }
        else
        {
            OutCodePoint = CodePoint;
        }
        return Continuation + 1;
    }

    void AppendUtf8(std::string& Out, uint32 CodePoint)
    {
        if (CodePoint > 0x10FFFF || (CodePoint >= 0xD800 && CodePoint <= 0xDFFF))
        {
            CodePoint = ReplacementCharacter;
        }
        if (CodePoint < 0x80)
        {
            Out.push_back(static_cast<char>(CodePoint));
        }
        else if (CodePoint < 0x800)
        {
            Out.push_back(static_cast<char>(0xC0 | (CodePoint >> 6)));
            Out.push_back(static_cast<char>(0x80 | (CodePoint & 0x3F)));
        }
        else if (CodePoint < 0x10000)
        {
            Out.push_back(static_cast<char>(0xE0 | (CodePoint >> 12)));
            Out.push_back(static_cast<char>(0x80 | ((CodePoint >> 6) & 0x3F)));
            Out.push_back(static_cast<char>(0x80 | (CodePoint & 0x3F)));
        }
        else
        {
            Out.push_back(static_cast<char>(0xF0 | (CodePoint >> 18)));
            Out.push_back(static_cast<char>(0x80 | ((CodePoint >> 12) & 0x3F)));
            Out.push_back(static_cast<char>(0x80 | ((CodePoint >> 6) & 0x3F)));
            Out.push_back(static_cast<char>(0x80 | (CodePoint & 0x3F)));
        }
    }

    std::wstring Utf8ToUtf16(std::string_view Text)
    {
        std::wstring Result;
        Result.reserve(Text.size());
        size_t Index = 0;
        while (Index < Text.size())
        {
            uint32 CodePoint = 0;
            Index += DecodeUtf8(Text, Index, CodePoint);
            if (CodePoint < 0x10000)
            {
                Result.push_back(static_cast<wchar_t>(CodePoint));
            }
            else
            {
                // Fuera del plano básico (emojis, por ejemplo): par sustituto en UTF-16.
                const uint32 Offset = CodePoint - 0x10000;
                Result.push_back(static_cast<wchar_t>(0xD800 + (Offset >> 10)));
                Result.push_back(static_cast<wchar_t>(0xDC00 + (Offset & 0x3FF)));
            }
        }
        return Result;
    }

    std::string Utf16ToUtf8(std::wstring_view Text)
    {
        std::string Result;
        Result.reserve(Text.size());
        for (size_t Index = 0; Index < Text.size(); ++Index)
        {
            const uint32 Unit = static_cast<uint16>(Text[Index]);
            if (Unit >= 0xD800 && Unit <= 0xDBFF && Index + 1 < Text.size())
            {
                const uint32 Low = static_cast<uint16>(Text[Index + 1]);
                if (Low >= 0xDC00 && Low <= 0xDFFF)
                {
                    AppendUtf8(Result, 0x10000 + ((Unit - 0xD800) << 10) + (Low - 0xDC00));
                    ++Index;
                    continue;
                }
            }
            // Un sustituto suelto no es texto válido: AppendUtf8 lo cambia por U+FFFD.
            AppendUtf8(Result, Unit);
        }
        return Result;
    }
}
