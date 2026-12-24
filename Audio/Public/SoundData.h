// SoundData.h — sonidos en la CPU e importadores WAV y OGG Vorbis.
//
// Todo se convierte a PCM de 16 bits con signo y canales intercalados (izquierda, derecha,
// izquierda...): es lo que XAudio2 reproduce directamente, y ocupa la mitad que en coma flotante sin
// diferencia audible en un juego. WAV se lee con un analizador propio (es una lista de trozos con
// nombre y tamaño); OGG, con stb_vorbis.
#pragma once

#include <filesystem>
#include <span>
#include <vector>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::Audio
{
    struct FSoundData
    {
        uint32 SampleRate = 0;
        uint16 ChannelCount = 0;
        std::vector<int16> Samples;

        // Los límites son los de XAudio2.
        [[nodiscard]] bool IsValid() const noexcept
        {
            return SampleRate >= 1000 && SampleRate <= 200000 && ChannelCount >= 1 && ChannelCount <= 64 && !Samples.empty() &&
                   Samples.size() % ChannelCount == 0;
        }
        // Muestras por canal.
        [[nodiscard]] size_t GetFrameCount() const noexcept { return ChannelCount > 0 ? Samples.size() / ChannelCount : 0; }
        [[nodiscard]] double GetDuration() const noexcept
        {
            return SampleRate > 0 ? static_cast<double>(GetFrameCount()) / SampleRate : 0.0;
        }
        // Media de los canales. X3DAudio solo sitúa bien en el espacio los sonidos de un canal.
        void ConvertToMono();
    };

    // WAV: PCM de 8, 16, 24 o 32 bits y coma flotante de 32 o 64. OGG: Vorbis.
    bool ImportWav(std::span<const uint8> Data, FSoundData& Out, FString& OutError);
    bool ImportOgg(std::span<const uint8> Data, FSoundData& Out, FString& OutError);
    // Elige el importador por el contenido, no por la extensión.
    bool ImportSound(const std::filesystem::path& Path, FSoundData& Out, FString& OutError);
}
