// Guid.cpp — ver Guid.h.
#include "Guid.h"

#include <cstring>
#include <random>

namespace Faro
{
    namespace
    {
        [[nodiscard]] int32 HexValue(char Character) noexcept
        {
            if (Character >= '0' && Character <= '9')
            {
                return Character - '0';
            }
            if (Character >= 'a' && Character <= 'f')
            {
                return Character - 'a' + 10;
            }
            if (Character >= 'A' && Character <= 'F')
            {
                return Character - 'A' + 10;
            }
            return -1;
        }

        // Los guiones van delante de los bytes 4, 6, 8 y 10.
        [[nodiscard]] constexpr bool HasDashBefore(size_t Byte) noexcept
        {
            return Byte == 4 || Byte == 6 || Byte == 8 || Byte == 10;
        }
    }

    FGuid FGuid::NewGuid()
    {
        // En MSVC random_device usa el generador criptográfico de Windows: no hay semilla que repetir.
        std::random_device Random;
        FGuid Result;
        for (size_t Index = 0; Index < Result.Bytes.size(); Index += 4)
        {
            const uint32 Value = Random();
            std::memcpy(Result.Bytes.data() + Index, &Value, sizeof(Value));
        }
        Result.Bytes[6] = static_cast<uint8>((Result.Bytes[6] & 0x0F) | 0x40); // versión 4
        Result.Bytes[8] = static_cast<uint8>((Result.Bytes[8] & 0x3F) | 0x80); // variante del RFC
        return Result;
    }

    bool FGuid::Parse(std::string_view Text, FGuid& Out) noexcept
    {
        if (Text.size() != 36)
        {
            return false;
        }
        FGuid Result;
        size_t Position = 0;
        for (size_t Byte = 0; Byte < Result.Bytes.size(); ++Byte)
        {
            if (HasDashBefore(Byte) && Text[Position++] != '-')
            {
                return false;
            }
            const int32 High = HexValue(Text[Position]);
            const int32 Low = HexValue(Text[Position + 1]);
            if (High < 0 || Low < 0)
            {
                return false;
            }
            Result.Bytes[Byte] = static_cast<uint8>(High * 16 + Low);
            Position += 2;
        }
        Out = Result;
        return true;
    }

    FString FGuid::ToString() const
    {
        static constexpr char Digits[] = "0123456789abcdef";
        std::string Text;
        Text.reserve(36);
        for (size_t Byte = 0; Byte < Bytes.size(); ++Byte)
        {
            if (HasDashBefore(Byte))
            {
                Text += '-';
            }
            Text += Digits[Bytes[Byte] >> 4];
            Text += Digits[Bytes[Byte] & 15];
        }
        return FString(std::move(Text));
    }
}
