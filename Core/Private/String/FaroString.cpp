// FaroString.cpp — implementación de FString (ver FaroString.h).
#include "String/FaroString.h"

#include <charconv>

#include <windows.h>

#include "String/Utf.h"

namespace Faro
{
    namespace
    {
        bool IsAscii(std::string_view Text) noexcept
        {
            for (const char Character : Text)
            {
                if (static_cast<uint8>(Character) >= 0x80)
                {
                    return false;
                }
            }
            return true;
        }

        bool IsWhitespace(char Character) noexcept
        {
            return Character == ' ' || Character == '\t' || Character == '\n' || Character == '\r' ||
                   Character == '\v' || Character == '\f';
        }

        // Cambia mayúsculas/minúsculas. El texto ASCII (identificadores, nombres de propiedades)
        // se resuelve aquí mismo, sin conversiones; el resto lo hace Windows con las tablas
        // Unicode invariantes (independientes del idioma del usuario, así "I" no cambia de forma
        // distinta en turco que en español).
        FString MapCase(const FString& Text, bool bToLower)
        {
            if (IsAscii(Text.View()))
            {
                std::string Result(Text.View());
                for (char& Character : Result)
                {
                    if (bToLower && Character >= 'A' && Character <= 'Z')
                    {
                        Character = static_cast<char>(Character - 'A' + 'a');
                    }
                    else if (!bToLower && Character >= 'a' && Character <= 'z')
                    {
                        Character = static_cast<char>(Character - 'a' + 'A');
                    }
                }
                return FString(std::move(Result));
            }

            const std::wstring Wide = Text.ToWide();
            const DWORD Flags = bToLower ? LCMAP_LOWERCASE : LCMAP_UPPERCASE;
            const int32 Needed = LCMapStringEx(LOCALE_NAME_INVARIANT, Flags, Wide.data(), static_cast<int>(Wide.size()),
                                               nullptr, 0, nullptr, nullptr, 0);
            if (Needed <= 0)
            {
                return Text;
            }
            std::wstring Mapped(static_cast<size_t>(Needed), L'\0');
            LCMapStringEx(LOCALE_NAME_INVARIANT, Flags, Wide.data(), static_cast<int>(Wide.size()), Mapped.data(), Needed,
                          nullptr, nullptr, 0);
            return FString::FromWide(Mapped);
        }
    }

    int64 FString::CharCount() const noexcept
    {
        // Cada carácter empieza por un byte que NO es de continuación (10xxxxxx).
        int64 Count = 0;
        for (const char Character : Data)
        {
            if ((static_cast<uint8>(Character) & 0xC0) != 0x80)
            {
                ++Count;
            }
        }
        return Count;
    }

    std::wstring FString::ToWide() const
    {
        return Utf::Utf8ToUtf16(Data);
    }

    FString FString::FromWide(std::wstring_view Wide)
    {
        return FString(Utf::Utf16ToUtf8(Wide));
    }

    FString FString::Join(const std::vector<FString>& Parts, std::string_view Separator)
    {
        std::string Result;
        for (size_t Index = 0; Index < Parts.size(); ++Index)
        {
            if (Index > 0)
            {
                Result.append(Separator);
            }
            Result.append(Parts[Index].View());
        }
        return FString(std::move(Result));
    }

    int64 FString::Find(std::string_view Sub, int64 StartIndex) const noexcept
    {
        if (StartIndex < 0 || StartIndex > Len())
        {
            return INDEX_NONE;
        }
        const size_t Position = Data.find(Sub, static_cast<size_t>(StartIndex));
        return Position == std::string::npos ? INDEX_NONE : static_cast<int64>(Position);
    }

    bool FString::EqualsIgnoreCase(std::string_view Other) const
    {
        if (IsAscii(Data) && IsAscii(Other))
        {
            if (Data.size() != Other.size())
            {
                return false;
            }
            for (size_t Index = 0; Index < Data.size(); ++Index)
            {
                char A = Data[Index];
                char B = Other[Index];
                A = (A >= 'A' && A <= 'Z') ? static_cast<char>(A - 'A' + 'a') : A;
                B = (B >= 'A' && B <= 'Z') ? static_cast<char>(B - 'A' + 'a') : B;
                if (A != B)
                {
                    return false;
                }
            }
            return true;
        }
        return ToLower() == FString(Other).ToLower();
    }

    FString FString::Left(int64 Count) const
    {
        if (Count <= 0)
        {
            return {};
        }
        return FString(View().substr(0, static_cast<size_t>(Count)));
    }

    FString FString::Right(int64 Count) const
    {
        if (Count <= 0)
        {
            return {};
        }
        if (Count >= Len())
        {
            return *this;
        }
        return FString(View().substr(static_cast<size_t>(Len() - Count)));
    }

    FString FString::Mid(int64 Start, int64 Count) const
    {
        if (Start < 0)
        {
            Count += Start;
            Start = 0;
        }
        if (Count <= 0 || Start >= Len())
        {
            return {};
        }
        return FString(View().substr(static_cast<size_t>(Start), static_cast<size_t>(Count)));
    }

    FString FString::TrimStartAndEnd() const
    {
        size_t First = 0;
        size_t Last = Data.size();
        while (First < Last && IsWhitespace(Data[First]))
        {
            ++First;
        }
        while (Last > First && IsWhitespace(Data[Last - 1]))
        {
            --Last;
        }
        return FString(View().substr(First, Last - First));
    }

    FString FString::Replace(std::string_view From, std::string_view To) const
    {
        if (From.empty())
        {
            return *this;
        }
        std::string Result;
        size_t Position = 0;
        while (true)
        {
            const size_t Found = Data.find(From, Position);
            if (Found == std::string::npos)
            {
                Result.append(Data, Position, std::string::npos);
                break;
            }
            Result.append(Data, Position, Found - Position);
            Result.append(To);
            Position = Found + From.size();
        }
        return FString(std::move(Result));
    }

    std::vector<FString> FString::Split(std::string_view Separator, bool bCullEmpty) const
    {
        std::vector<FString> Parts;
        if (Separator.empty())
        {
            if (!bCullEmpty || !IsEmpty())
            {
                Parts.push_back(*this);
            }
            return Parts;
        }
        size_t Position = 0;
        while (true)
        {
            const size_t Found = Data.find(Separator, Position);
            const std::string_view Part = View().substr(Position, Found == std::string::npos ? std::string::npos : Found - Position);
            if (!bCullEmpty || !Part.empty())
            {
                Parts.emplace_back(Part);
            }
            if (Found == std::string::npos)
            {
                break;
            }
            Position = Found + Separator.size();
        }
        return Parts;
    }

    FString FString::ToLower() const
    {
        return MapCase(*this, true);
    }

    FString FString::ToUpper() const
    {
        return MapCase(*this, false);
    }

    bool FString::ToInt64(int64& OutValue) const noexcept
    {
        const FString Trimmed = TrimStartAndEnd();
        std::string_view Text = Trimmed.View();
        if (Text.starts_with('+'))
        {
            Text.remove_prefix(1);
        }
        const char* const End = Text.data() + Text.size();
        const std::from_chars_result Result = std::from_chars(Text.data(), End, OutValue);
        return !Text.empty() && Result.ec == std::errc() && Result.ptr == End;
    }

    bool FString::ToDouble(double& OutValue) const noexcept
    {
        const FString Trimmed = TrimStartAndEnd();
        std::string_view Text = Trimmed.View();
        if (Text.starts_with('+'))
        {
            Text.remove_prefix(1);
        }
        const char* const End = Text.data() + Text.size();
        const std::from_chars_result Result = std::from_chars(Text.data(), End, OutValue);
        return !Text.empty() && Result.ec == std::errc() && Result.ptr == End;
    }
}
