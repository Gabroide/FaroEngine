// SoundReader.cpp — ver SoundReader.h.
#include "SoundReader.h"

#include <algorithm>
#include <climits>
#include <cstring>

#define STB_VORBIS_HEADER_ONLY
#include <stb/stb_vorbis.c>

namespace Faro::Audio
{
    struct FSoundReader::FDecoder
    {
        stb_vorbis* Handle = nullptr;

        FDecoder() = default;
        FDecoder(const FDecoder&) = delete;
        FDecoder& operator=(const FDecoder&) = delete;
        ~FDecoder()
        {
            if (Handle != nullptr)
            {
                stb_vorbis_close(Handle);
            }
        }
    };

    FSoundReader::~FSoundReader() = default;

    std::unique_ptr<FSoundReader> FSoundReader::Open(std::shared_ptr<const FSoundData> Data)
    {
        if (Data == nullptr || !Data->IsValid() || Data->Compressed.size() > INT_MAX)
        {
            return nullptr;
        }
        std::unique_ptr<FSoundReader> Reader(new FSoundReader);
        if (Data->IsStreamed())
        {
            Reader->Decoder = std::make_unique<FDecoder>();
            int Error = 0;
            Reader->Decoder->Handle =
                stb_vorbis_open_memory(Data->Compressed.data(), static_cast<int>(Data->Compressed.size()), &Error, nullptr);
            // La cabecera del asset y el OGG podrían no coincidir si alguien edita el archivo.
            if (Reader->Decoder->Handle == nullptr || stb_vorbis_get_info(Reader->Decoder->Handle).channels != Data->ChannelCount)
            {
                return nullptr;
            }
        }
        Reader->Data = std::move(Data);
        return Reader;
    }

    size_t FSoundReader::ReadOnce(int16* Out, size_t FrameCount)
    {
        const size_t Total = Data->GetFrameCount();
        const size_t Wanted = std::min(FrameCount, Total - std::min(Position, Total));
        const size_t Channels = Data->ChannelCount;
        size_t Done = 0;
        if (Decoder == nullptr)
        {
            std::memcpy(Out, Data->Samples.data() + Position * Channels, Wanted * Channels * sizeof(int16));
            Done = Wanted;
        }
        while (Decoder != nullptr && Done < Wanted)
        {
            const int Limit = static_cast<int>(std::min<size_t>((Wanted - Done) * Channels, INT_MAX));
            const int Got = stb_vorbis_get_samples_short_interleaved(Decoder->Handle, static_cast<int>(Channels), Out + Done * Channels, Limit);
            if (Got <= 0)
            {
                break;
            }
            Done += static_cast<size_t>(Got);
        }
        Position += Done;
        return Done;
    }

    size_t FSoundReader::Read(std::span<int16> Out, bool bLoop)
    {
        const size_t FrameCount = Out.size() / Data->ChannelCount;
        size_t Done = 0;
        bool bRestarted = false;
        while (Done < FrameCount)
        {
            const size_t Got = ReadOnce(Out.data() + Done * Data->ChannelCount, FrameCount - Done);
            Done += Got;
            if (Done == FrameCount || !bLoop || (Got == 0 && bRestarted))
            {
                break; // la última condición evita girar sin fin si el archivo no da nada
            }
            Seek(0);
            bRestarted = true;
        }
        return Done;
    }

    void FSoundReader::Seek(size_t Frame)
    {
        Position = std::min(Frame, Data->GetFrameCount());
        if (Decoder == nullptr)
        {
            return;
        }
        if (Position == 0)
        {
            stb_vorbis_seek_start(Decoder->Handle);
        }
        else
        {
            stb_vorbis_seek(Decoder->Handle, static_cast<unsigned int>(Position));
        }
    }
}
