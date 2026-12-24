// SoundData.h — sonidos en la CPU e importadores WAV y OGG Vorbis.
//
// Todo se convierte a PCM de 16 bits con signo y canales intercalados (izquierda, derecha,
// izquierda...): es lo que XAudio2 reproduce directamente, y ocupa la mitad que en coma flotante sin
// diferencia audible en un juego. WAV se lee con un analizador propio (es una lista de trozos con
// nombre y tamaño); OGG, con stb_vorbis.
//
// La música es la excepción: tres minutos en PCM ocupan 30 MB, y en OGG unos 3. Por eso un sonido puede
// guardar el OGG tal cual (Compressed) y decodificarse a trozos mientras suena (ver SoundReader.h).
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
        std::vector<int16> Samples; // vacío si va comprimido
        // OGG completo, para decodificarlo mientras suena. Con él van los datos que costaría recalcular.
        std::vector<uint8> Compressed;
        uint64 CompressedFrames = 0;
        float CompressedPeak = 0.0f; // 0 … 1

        [[nodiscard]] bool IsStreamed() const noexcept { return !Compressed.empty(); }
        // Los límites son los de XAudio2.
        [[nodiscard]] bool IsValid() const noexcept
        {
            const bool bFormat = SampleRate >= 1000 && SampleRate <= 200000 && ChannelCount >= 1 && ChannelCount <= 64;
            return bFormat && (IsStreamed() ? Samples.empty() && CompressedFrames > 0 && ChannelCount <= 2
                                            : !Samples.empty() && Samples.size() % ChannelCount == 0);
        }
        // Muestras por canal.
        [[nodiscard]] size_t GetFrameCount() const noexcept
        {
            return IsStreamed() ? static_cast<size_t>(CompressedFrames) : (ChannelCount > 0 ? Samples.size() / ChannelCount : 0);
        }
        [[nodiscard]] double GetDuration() const noexcept
        {
            return SampleRate > 0 ? static_cast<double>(GetFrameCount()) / SampleRate : 0.0;
        }
        // La muestra más alta, de 0 a 1.
        [[nodiscard]] float GetPeak() const noexcept;
        // Media de los canales: la mitad de memoria para un sonido que se va a situar en el espacio (el
        // motor mezcla los estéreo al situarlos, así que no es obligatorio). No toca los comprimidos.
        void ConvertToMono();
    };

    // WAV: PCM de 8, 16, 24 o 32 bits y coma flotante de 32 o 64. OGG: Vorbis.
    bool ImportWav(std::span<const uint8> Data, FSoundData& Out, FString& OutError);
    bool ImportOgg(std::span<const uint8> Data, FSoundData& Out, FString& OutError);
    // Comprueba el OGG entero, pero lo deja comprimido. Solo mono o estéreo, que es lo que tiene la música.
    bool ImportOggStreamed(std::span<const uint8> Data, FSoundData& Out, FString& OutError);
    // Descomprime todo. Sin comprimir, lo copia.
    bool DecodeSound(const FSoundData& In, FSoundData& Out, FString& OutError);
    // Elige el importador por el contenido, no por la extensión.
    // bStreamOgg: los OGG se quedan comprimidos.
    bool ImportSound(const std::filesystem::path& Path, FSoundData& Out, FString& OutError, bool bStreamOgg = false);

    // "Duración: 2,5 segundos. Estéreo. 44100 hercios. Pico: 3,1 decibelios por debajo del máximo."
    [[nodiscard]] FString DescribeSound(const FSoundData& Sound);
    // "1 minuto y 5 segundos", "2,5 segundos".
    [[nodiscard]] FString DescribeDuration(double Seconds);
}
