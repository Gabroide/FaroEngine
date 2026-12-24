// SoundData.cpp — ver SoundData.h.
#include "SoundData.h"
#include "String/Text.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>

#define STB_VORBIS_HEADER_ONLY
#include <stb/stb_vorbis.c>

namespace Faro::Audio
{
    namespace
    {
        constexpr uint16 FormatPcm = 1;
        constexpr uint16 FormatFloat = 3;
        constexpr uint16 FormatExtensible = 0xFFFE;

        template <typename T>
        [[nodiscard]] T ReadAt(std::span<const uint8> Data, size_t Offset) noexcept
        {
            T Value{};
            std::memcpy(&Value, Data.data() + Offset, sizeof(T));
            return Value;
        }

        [[nodiscard]] bool HasTag(std::span<const uint8> Data, size_t Offset, const char* Tag) noexcept
        {
            return Data.size() >= Offset + 4 && std::memcmp(Data.data() + Offset, Tag, 4) == 0;
        }

        [[nodiscard]] int16 FloatToSample(double Value) noexcept
        {
            // NaN en un archivo dañado = silencio (y clamp con NaN no está definido).
            return std::isnan(Value) ? int16{0} : static_cast<int16>(std::lround(std::clamp(Value, -1.0, 1.0) * 32767.0));
        }

        // Se recorta a los 16 bits altos: los bajos quedan por debajo de lo audible.
        [[nodiscard]] int16 ReadSample(std::span<const uint8> Data, size_t Offset, uint16 Format, uint16 Bits) noexcept
        {
            if (Format == FormatFloat)
            {
                return FloatToSample(Bits == 32 ? static_cast<double>(ReadAt<float>(Data, Offset)) : ReadAt<double>(Data, Offset));
            }
            if (Bits == 8)
            {
                return static_cast<int16>((static_cast<int32>(Data[Offset]) - 128) * 256); // 8 bits va sin signo
            }
            return ReadAt<int16>(Data, Offset + Bits / 8 - 2);
        }
    }

    void FSoundData::ConvertToMono()
    {
        if (ChannelCount <= 1)
        {
            return;
        }
        const size_t FrameCount = GetFrameCount();
        for (size_t Frame = 0; Frame < FrameCount; ++Frame)
        {
            int32 Sum = 0;
            for (size_t Channel = 0; Channel < ChannelCount; ++Channel)
            {
                Sum += Samples[Frame * ChannelCount + Channel];
            }
            Samples[Frame] = static_cast<int16>(Sum / ChannelCount);
        }
        Samples.resize(FrameCount);
        ChannelCount = 1;
    }

    bool ImportWav(std::span<const uint8> Data, FSoundData& Out, FString& OutError)
    {
        if (!HasTag(Data, 0, "RIFF") || !HasTag(Data, 8, "WAVE"))
        {
            OutError = FARO_TEXT("Assets", "SonidoNoWav", "no es un archivo WAV.").ToString();
            return false;
        }
        FSoundData Result;
        uint16 Format = 0;
        uint16 Bits = 0;
        std::span<const uint8> Samples;
        for (size_t Offset = 12; Data.size() - Offset >= 8;)
        {
            const size_t Begin = Offset + 8;
            // Algunos programas dejan un tamaño mayor que el archivo en el último trozo: se recorta.
            const size_t Size = std::min<size_t>(ReadAt<uint32>(Data, Offset + 4), Data.size() - Begin);
            if (HasTag(Data, Offset, "fmt ") && Size >= 16)
            {
                Format = ReadAt<uint16>(Data, Begin);
                Result.ChannelCount = ReadAt<uint16>(Data, Begin + 2);
                Result.SampleRate = ReadAt<uint32>(Data, Begin + 4);
                Bits = ReadAt<uint16>(Data, Begin + 14);
                if (Format == FormatExtensible && Size >= 40)
                {
                    Format = ReadAt<uint16>(Data, Begin + 24); // comienzo del GUID SubFormat
                }
            }
            else if (HasTag(Data, Offset, "data"))
            {
                Samples = Data.subspan(Begin, Size);
            }
            // Los trozos empiezan en posición par.
            Offset = std::min(Begin + Size + (Size & 1), Data.size());
        }
        const bool bPcm = Format == FormatPcm && (Bits == 8 || Bits == 16 || Bits == 24 || Bits == 32);
        const bool bFloat = Format == FormatFloat && (Bits == 32 || Bits == 64);
        if (!bPcm && !bFloat)
        {
            OutError = FormatText(FARO_TEXT("Assets", "SonidoCodificacion", "el WAV usa una codificación no admitida (formato {}, {} bits). Conviértelo a PCM."), Format, Bits);
            return false;
        }
        const size_t SampleSize = Bits / 8u;
        const size_t FrameSize = SampleSize * std::max<size_t>(Result.ChannelCount, 1);
        const size_t SampleCount = Samples.size() / FrameSize * Result.ChannelCount;
        Result.Samples.resize(SampleCount);
        for (size_t Index = 0; Index < SampleCount; ++Index)
        {
            Result.Samples[Index] = ReadSample(Samples, Index * SampleSize, Format, Bits);
        }
        if (!Result.IsValid())
        {
            OutError = FARO_TEXT("Assets", "SonidoWavVacio", "el WAV no contiene sonido o su cabecera está dañada.").ToString();
            return false;
        }
        Out = std::move(Result);
        return true;
    }

    bool ImportOgg(std::span<const uint8> Data, FSoundData& Out, FString& OutError)
    {
        if (!HasTag(Data, 0, "OggS") || Data.size() > INT_MAX)
        {
            OutError = FARO_TEXT("Assets", "SonidoNoOgg", "no es un archivo OGG.").ToString();
            return false;
        }
        int Channels = 0;
        int SampleRate = 0;
        short* Decoded = nullptr;
        const int FrameCount =
            stb_vorbis_decode_memory(Data.data(), static_cast<int>(Data.size()), &Channels, &SampleRate, &Decoded);
        const std::unique_ptr<short, decltype(&std::free)> Owner(Decoded, &std::free);
        if (FrameCount <= 0 || Decoded == nullptr || Channels <= 0)
        {
            OutError = FARO_TEXT("Assets", "SonidoOggMal", "el OGG está dañado o no es Vorbis (Opus y otros códecs no se admiten).").ToString();
            return false;
        }
        FSoundData Result;
        Result.SampleRate = static_cast<uint32>(SampleRate);
        Result.ChannelCount = static_cast<uint16>(Channels);
        Result.Samples.assign(Decoded, Decoded + static_cast<size_t>(FrameCount) * static_cast<size_t>(Channels));
        if (!Result.IsValid())
        {
            OutError = FARO_TEXT("Assets", "SonidoOggFormato", "el OGG tiene una frecuencia o un número de canales no admitidos.").ToString();
            return false;
        }
        Out = std::move(Result);
        return true;
    }

    bool ImportSound(const std::filesystem::path& Path, FSoundData& Out, FString& OutError)
    {
        std::ifstream File(Path, std::ios::binary | std::ios::ate);
        const std::streamoff Size = File ? static_cast<std::streamoff>(File.tellg()) : -1;
        std::vector<uint8> Bytes(static_cast<size_t>(std::max<std::streamoff>(Size, 0)));
        if (Size <= 0 || !File.seekg(0) || !File.read(reinterpret_cast<char*>(Bytes.data()), Size))
        {
            OutError = FARO_TEXT("Assets", "SonidoIlegible", "el archivo de sonido está vacío o no se puede leer.").ToString();
            return false;
        }
        return HasTag(Bytes, 0, "OggS") ? ImportOgg(Bytes, Out, OutError) : ImportWav(Bytes, Out, OutError);
    }
}
