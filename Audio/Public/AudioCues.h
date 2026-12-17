// AudioCues.h — señales sonoras sintetizadas con XAudio2 (etapa 06C, adelanto mínimo de la 10).
//
// El editor necesita algunos sonidos que NO son los del esquema de Windows (MessageBeep): un
// tono corto al ajustar a la rejilla, un aviso grave de solape y un tono situado en el espacio
// (paneo izquierda/derecha y altura) que indica dónde está el actor seleccionado. Los sonidos
// de Windows no se pueden panear ni afinar; estos se generan aquí como ondas senoidales.
//
// Es deliberadamente pequeño: sin archivos, sin mezclador propio ni X3DAudio (eso llega con el
// sistema de audio de la etapa 10, que sustituirá esta clase por voces reales). Si no hay
// dispositivo de audio, todas las llamadas son mudas: el editor nunca depende de oírlas, cada
// sonido acompaña a un texto anunciado (principio "nunca solo color... ni solo sonido").
#pragma once

#include "CoreTypes.h"

namespace Faro::Audio
{
    struct FToneDesc
    {
        float FrequencyHz = 880.0f;
        float DurationSeconds = 0.06f;
        float Pan = 0.0f;  // -1 izquierda … 1 derecha (paneo de igual potencia)
        float Gain = 0.5f; // 0 … 1
    };

    class FAudioCues
    {
    public:
        // Instancia del proceso (el hilo de la UI; no es segura entre hilos).
        static FAudioCues& Get();

        // Arranca XAudio2 la primera vez que suena algo. false si no hay audio disponible.
        bool EnsureStarted();
        void Shutdown();
        [[nodiscard]] bool IsAvailable() const noexcept { return bAvailable; }

        // Encola un tono y vuelve enseguida (asíncrono). Mudo si no hay audio.
        void PlayTone(const FToneDesc& Tone);

        FAudioCues(const FAudioCues&) = delete;
        FAudioCues& operator=(const FAudioCues&) = delete;

    private:
        FAudioCues() = default;
        ~FAudioCues();

        void ReleaseFinishedVoices();

        struct FImpl;
        FImpl* Impl = nullptr;
        bool bTriedStart = false;
        bool bAvailable = false;
    };

    // Ganancias izquierda y derecha de un paneo de igual potencia: el volumen percibido no
    // cambia al mover el sonido de un lado a otro. Pura (se prueba sin dispositivo).
    void ComputePanGains(float Pan, float& OutLeft, float& OutRight) noexcept;
}
