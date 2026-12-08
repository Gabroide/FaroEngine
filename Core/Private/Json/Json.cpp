// Json.cpp — analizador de JSON por descenso recursivo (ver Json.h).
#include "Json/Json.h"

#include <charconv>
#include <string>

#include "String/Utf.h"

namespace Faro
{
    // Descenso recursivo: una función por cada construcción de la gramática (valor, objeto,
    // lista, texto, número). Es el método más fácil de leer y de depurar.
    class FJsonParser
    {
    public:
        explicit FJsonParser(std::string_view InText) : Text(InText) {}

        bool ParseDocument(FJsonValue& Out)
        {
            // Algunos editores de Windows guardan UTF-8 con marca BOM al principio: se ignora.
            if (Text.starts_with("\xEF\xBB\xBF"))
            {
                Position = 3;
            }
            SkipWhitespace();
            if (!ParseValue(Out, 0))
            {
                return false;
            }
            SkipWhitespace();
            if (Position != Text.size())
            {
                return Fail("hay texto de más después del valor principal");
            }
            return true;
        }

        FString Error;

    private:
        // Límite de anidamiento: un archivo malicioso con miles de "[" no debe agotar la pila.
        static constexpr int32 MaxDepth = 200;

        std::string_view Text;
        size_t Position = 0;

        bool Fail(std::string_view Reason)
        {
            int32 Line = 1;
            int32 Column = 1;
            for (size_t Index = 0; Index < Position && Index < Text.size(); ++Index)
            {
                if (Text[Index] == '\n')
                {
                    ++Line;
                    Column = 1;
                }
                else if ((static_cast<uint8>(Text[Index]) & 0xC0) != 0x80)
                {
                    ++Column; // Columnas en caracteres, no en bytes.
                }
            }
            Error = FString::Printf("Error de JSON en la línea {}, columna {}: {}.", Line, Column, Reason);
            return false;
        }

        void SkipWhitespace() noexcept
        {
            while (Position < Text.size())
            {
                const char Character = Text[Position];
                if (Character != ' ' && Character != '\t' && Character != '\n' && Character != '\r')
                {
                    break;
                }
                ++Position;
            }
        }

        bool ParseValue(FJsonValue& Out, int32 Depth)
        {
            if (Depth > MaxDepth)
            {
                return Fail("el documento está anidado a demasiada profundidad");
            }
            if (Position >= Text.size())
            {
                return Fail("el documento termina antes de lo esperado");
            }
            const char Character = Text[Position];
            switch (Character)
            {
            case '{':
                return ParseObject(Out, Depth);
            case '[':
                return ParseArray(Out, Depth);
            case '"':
                Out.Type = EJsonType::String;
                return ParseString(Out.StringValue);
            case 't':
                return ParseLiteral("true", Out, EJsonType::Bool, true);
            case 'f':
                return ParseLiteral("false", Out, EJsonType::Bool, false);
            case 'n':
                return ParseLiteral("null", Out, EJsonType::Null, false);
            default:
                if (Character == '-' || (Character >= '0' && Character <= '9'))
                {
                    return ParseNumber(Out);
                }
                return Fail("se esperaba un valor: objeto, lista, texto, número, true, false o null");
            }
        }

        bool ParseLiteral(std::string_view Word, FJsonValue& Out, EJsonType Type, bool bValue)
        {
            if (Text.substr(Position, Word.size()) != Word)
            {
                return Fail("palabra desconocida; se esperaba true, false o null");
            }
            Position += Word.size();
            Out.Type = Type;
            Out.BoolValue = bValue;
            return true;
        }

        bool ParseObject(FJsonValue& Out, int32 Depth)
        {
            Out.Type = EJsonType::Object;
            ++Position; // '{'
            SkipWhitespace();
            if (Position < Text.size() && Text[Position] == '}')
            {
                ++Position;
                return true;
            }
            while (true)
            {
                SkipWhitespace();
                if (Position >= Text.size() || Text[Position] != '"')
                {
                    return Fail("se esperaba el nombre de un campo entre comillas");
                }
                FString Key;
                if (!ParseString(Key))
                {
                    return false;
                }
                SkipWhitespace();
                if (Position >= Text.size() || Text[Position] != ':')
                {
                    return Fail("se esperaban dos puntos después del nombre del campo");
                }
                ++Position;
                SkipWhitespace();
                FJsonValue Child;
                if (!ParseValue(Child, Depth + 1))
                {
                    return false;
                }
                Out.Keys.push_back(std::move(Key));
                Out.Children.push_back(std::move(Child));
                SkipWhitespace();
                if (Position < Text.size() && Text[Position] == ',')
                {
                    ++Position;
                    continue;
                }
                if (Position < Text.size() && Text[Position] == '}')
                {
                    ++Position;
                    return true;
                }
                return Fail("se esperaba una coma o el cierre del objeto");
            }
        }

        bool ParseArray(FJsonValue& Out, int32 Depth)
        {
            Out.Type = EJsonType::Array;
            ++Position; // '['
            SkipWhitespace();
            if (Position < Text.size() && Text[Position] == ']')
            {
                ++Position;
                return true;
            }
            while (true)
            {
                SkipWhitespace();
                FJsonValue Child;
                if (!ParseValue(Child, Depth + 1))
                {
                    return false;
                }
                Out.Children.push_back(std::move(Child));
                SkipWhitespace();
                if (Position < Text.size() && Text[Position] == ',')
                {
                    ++Position;
                    continue;
                }
                if (Position < Text.size() && Text[Position] == ']')
                {
                    ++Position;
                    return true;
                }
                return Fail("se esperaba una coma o el cierre de la lista");
            }
        }

        bool ParseHex4(uint32& OutValue)
        {
            if (Position + 4 > Text.size())
            {
                return Fail("secuencia \\u incompleta");
            }
            OutValue = 0;
            for (int32 Digit = 0; Digit < 4; ++Digit)
            {
                const char Character = Text[Position++];
                OutValue <<= 4;
                if (Character >= '0' && Character <= '9')
                {
                    OutValue |= static_cast<uint32>(Character - '0');
                }
                else if (Character >= 'a' && Character <= 'f')
                {
                    OutValue |= static_cast<uint32>(Character - 'a' + 10);
                }
                else if (Character >= 'A' && Character <= 'F')
                {
                    OutValue |= static_cast<uint32>(Character - 'A' + 10);
                }
                else
                {
                    return Fail("secuencia \\u con un dígito hexadecimal no válido");
                }
            }
            return true;
        }

        bool ParseString(FString& Out)
        {
            ++Position; // '"'
            std::string Result;
            while (Position < Text.size())
            {
                const char Character = Text[Position++];
                if (Character == '"')
                {
                    Out = FString(std::move(Result));
                    return true;
                }
                if (static_cast<uint8>(Character) < 0x20)
                {
                    return Fail("hay un carácter de control sin escapar dentro de un texto");
                }
                if (Character != '\\')
                {
                    Result.push_back(Character);
                    continue;
                }
                if (Position >= Text.size())
                {
                    break;
                }
                const char Escape = Text[Position++];
                switch (Escape)
                {
                case '"':
                case '\\':
                case '/':
                    Result.push_back(Escape);
                    break;
                case 'b':
                    Result.push_back('\b');
                    break;
                case 'f':
                    Result.push_back('\f');
                    break;
                case 'n':
                    Result.push_back('\n');
                    break;
                case 'r':
                    Result.push_back('\r');
                    break;
                case 't':
                    Result.push_back('\t');
                    break;
                case 'u':
                {
                    uint32 CodePoint = 0;
                    if (!ParseHex4(CodePoint))
                    {
                        return false;
                    }
                    // Fuera del plano básico, JSON usa dos \u seguidos (par sustituto UTF-16).
                    if (CodePoint >= 0xD800 && CodePoint <= 0xDBFF && Text.substr(Position, 2) == "\\u")
                    {
                        const size_t Saved = Position;
                        Position += 2;
                        uint32 Low = 0;
                        if (!ParseHex4(Low))
                        {
                            return false;
                        }
                        if (Low >= 0xDC00 && Low <= 0xDFFF)
                        {
                            CodePoint = 0x10000 + ((CodePoint - 0xD800) << 10) + (Low - 0xDC00);
                        }
                        else
                        {
                            Position = Saved; // No era la segunda mitad: se lee aparte.
                        }
                    }
                    Utf::AppendUtf8(Result, CodePoint); // Un sustituto suelto pasa a ser U+FFFD.
                    break;
                }
                default:
                    return Fail("secuencia de escape no válida dentro de un texto");
                }
            }
            return Fail("falta la comilla de cierre de un texto");
        }

        bool ParseNumber(FJsonValue& Out)
        {
            const size_t Start = Position;
            while (Position < Text.size())
            {
                const char Character = Text[Position];
                const bool bNumberChar = (Character >= '0' && Character <= '9') || Character == '-' || Character == '+' ||
                                         Character == '.' || Character == 'e' || Character == 'E';
                if (!bNumberChar)
                {
                    break;
                }
                ++Position;
            }
            const char* const First = Text.data() + Start;
            const char* const Last = Text.data() + Position;
            double Value = 0.0;
            const std::from_chars_result Result = std::from_chars(First, Last, Value);
            if (Result.ec != std::errc() || Result.ptr != Last)
            {
                Position = Start;
                return Fail("número no válido");
            }
            Out.Type = EJsonType::Number;
            Out.NumberValue = Value;
            return true;
        }
    };

    bool FJsonValue::Parse(std::string_view Text, FJsonValue& OutValue, FString* OutError)
    {
        FJsonParser Parser(Text);
        FJsonValue Result;
        if (!Parser.ParseDocument(Result))
        {
            if (OutError != nullptr)
            {
                *OutError = Parser.Error;
            }
            return false;
        }
        OutValue = std::move(Result);
        return true;
    }

    const FJsonValue* FJsonValue::Find(std::string_view Key) const noexcept
    {
        if (Type != EJsonType::Object)
        {
            return nullptr;
        }
        for (size_t Index = 0; Index < Keys.size(); ++Index)
        {
            if (Keys[Index].View() == Key)
            {
                return &Children[Index];
            }
        }
        return nullptr;
    }
}
