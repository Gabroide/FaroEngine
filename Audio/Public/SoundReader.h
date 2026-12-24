// SoundReader.h — lee un sonido por trozos, esté o no comprimido.
//
// Es la base del streaming: el hilo de audio pide unas décimas de segundo cada vez, así que una canción
// larga ocupa en memoria su OGG y poco más. No es segura entre hilos: cada voz tiene la suya.
#pragma once

#include <memory>
#include <span>

#include "SoundData.h"

namespace Faro::Audio
{
    class FSoundReader
    {
    public:
        // nullptr si los datos no son válidos. Comparte la propiedad de los datos: pueden soltarse antes.
        [[nodiscard]] static std::unique_ptr<FSoundReader> Open(std::shared_ptr<const FSoundData> Data);
        ~FSoundReader();
        FSoundReader(const FSoundReader&) = delete;
        FSoundReader& operator=(const FSoundReader&) = delete;

        // Rellena Out (muestras intercaladas) y devuelve cuántas muestras por canal ha escrito. Menos de
        // las pedidas = se ha acabado. Con bLoop vuelve al principio sin hueco.
        size_t Read(std::span<int16> Out, bool bLoop);
        // Muestra por canal desde la que seguir leyendo.
        void Seek(size_t Frame);

    private:
        FSoundReader() = default;
        size_t ReadOnce(int16* Out, size_t FrameCount);

        struct FDecoder;
        std::shared_ptr<const FSoundData> Data;
        std::unique_ptr<FDecoder> Decoder; // solo si va comprimido
        size_t Position = 0;
    };
}
