// MemoryArchive.h — escritura y lectura de bytes en memoria (base del formato binario).
//
// Los números se guardan en little-endian, que es el orden nativo de x64 (la única plataforma
// del motor): se copian con memcpy, sin conversión. Si algún día hubiera una plataforma
// big-endian, solo habría que tocar WriteValue/ReadValue.
//
// El lector nunca lee fuera del búfer: si se acaba, marca el error, devuelve ceros y todas las
// lecturas siguientes fallan. Así un archivo truncado o dañado no puede colgar el motor; quien
// lee comprueba HasError() al final (o en los puntos que le interesen).
#pragma once

#include <cstring>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro
{
    class FMemoryWriter
    {
    public:
        template <typename T>
            requires std::is_arithmetic_v<T>
        void WriteValue(T Value)
        {
            WriteBytes(&Value, sizeof(T));
        }

        void WriteBytes(const void* Data, size_t Size)
        {
            const auto* const Bytes = static_cast<const uint8*>(Data);
            Buffer.insert(Buffer.end(), Bytes, Bytes + Size);
        }

        // Longitud (uint32) + bytes UTF-8, sin terminador.
        void WriteString(std::string_view Text)
        {
            WriteValue(static_cast<uint32>(Text.size()));
            WriteBytes(Text.data(), Text.size());
        }

        // Reserva un uint32 para rellenarlo después (por ejemplo, un tamaño que aún no se sabe).
        [[nodiscard]] size_t ReserveUInt32()
        {
            const size_t Offset = Buffer.size();
            WriteValue(uint32{0});
            return Offset;
        }
        void PatchUInt32(size_t Offset, uint32 Value) { std::memcpy(Buffer.data() + Offset, &Value, sizeof(Value)); }

        [[nodiscard]] size_t Tell() const noexcept { return Buffer.size(); }
        [[nodiscard]] const std::vector<uint8>& GetBuffer() const noexcept { return Buffer; }
        [[nodiscard]] std::vector<uint8> TakeBuffer() noexcept { return std::move(Buffer); }

    private:
        std::vector<uint8> Buffer;
    };

    class FMemoryReader
    {
    public:
        explicit FMemoryReader(std::span<const uint8> InData) : Data(InData) {}

        template <typename T>
            requires std::is_arithmetic_v<T>
        [[nodiscard]] T ReadValue()
        {
            T Value{};
            ReadBytes(&Value, sizeof(T));
            return Value;
        }

        bool ReadBytes(void* Out, size_t Size)
        {
            if (bError || Size > Data.size() - Offset)
            {
                bError = true;
                std::memset(Out, 0, Size);
                return false;
            }
            std::memcpy(Out, Data.data() + Offset, Size);
            Offset += Size;
            return true;
        }

        [[nodiscard]] FString ReadString()
        {
            const uint32 Length = ReadValue<uint32>();
            if (bError || Length > Data.size() - Offset)
            {
                bError = true;
                return FString();
            }
            FString Result(std::string_view(reinterpret_cast<const char*>(Data.data() + Offset), Length));
            Offset += Length;
            return Result;
        }

        bool Skip(size_t Size)
        {
            if (bError || Size > Data.size() - Offset)
            {
                bError = true;
                return false;
            }
            Offset += Size;
            return true;
        }

        [[nodiscard]] bool HasError() const noexcept { return bError; }
        [[nodiscard]] size_t Tell() const noexcept { return Offset; }
        [[nodiscard]] size_t Remaining() const noexcept { return Data.size() - Offset; }

    private:
        std::span<const uint8> Data;
        size_t Offset = 0;
        bool bError = false;
    };
}
