// AudioEngine.h — el motor de audio: reproduce, sitúa en el espacio y mezcla, con XAudio2.
//
// VOCES VIRTUALES. Un sonido pedido con Play existe hasta que acaba, se oiga o no. En cada Update se
// eligen los más importantes (prioridad y volumen) y solo esos tienen una voz de XAudio2; los demás
// siguen avanzando "en silencio" con el reloj. Con ese único mecanismo se resuelve todo esto:
//   - Hay más sonidos que voces: el que pierde la suya la recupera más tarde por donde iría.
//   - No hay dispositivo de audio (un servidor, las pruebas): nadie tiene voz, y todo termina a su hora.
//   - Se desenchufan los auriculares: se pierden las voces y se vuelven a crear al recuperar el audio.
//
// ACCESIBILIDAD: un sonido nunca es la única forma de enterarse de algo; quien llama da también el texto.
//
// Todo se llama desde un mismo hilo. La música comprimida se decodifica aparte, en un hilo propio, para que
// un fotograma lento no la corte.
#pragma once

#include <memory>
#include <vector>

#include "AudioMixer.h"
#include "AudioSpatial.h"
#include "SoundData.h"

namespace Faro::Audio
{
    // Identifica un sonido en marcha. Sigue siendo seguro cuando ya ha acabado: no hace nada.
    struct FSoundHandle
    {
        uint64 Id = 0;
        [[nodiscard]] bool IsValid() const noexcept { return Id != 0; }
        bool operator==(const FSoundHandle&) const = default;
    };

    // Un sonido puede ser una secuencia (los cues). Los pasos se encadenan en Update: puede quedar un
    // hueco de hasta un fotograma entre dos.
    struct FSoundSegment
    {
        std::shared_ptr<const FSoundData> Sound;
        float Pitch = 1.0f;
        float Volume = 1.0f;
    };

    struct FPlayParams
    {
        EAudioGroup Group = EAudioGroup::Effects;
        float Volume = 1.0f;
        float Pitch = 1.0f; // 0,25 … 4
        int32 Priority = 50; // 0 … 100
        bool bLoop = false;  // con un solo paso, sin hueco
        // Situado en el espacio. Si no, suena igual en todas partes y vale Pan (-1 … 1).
        bool bSpatial = false;
        FVector3 Location;
        FAttenuation Attenuation;
        float Occlusion = 0.0f; // 0 … 1
        float Pan = 0.0f;
    };

    // Tono sintetizado, para avisos sin archivo de sonido.
    struct FToneDesc
    {
        float FrequencyHz = 880.0f;
        float DurationSeconds = 0.06f;
        float Pan = 0.0f;
        float Gain = 0.5f; // 0 … 1
    };
    // Mono y con entrada y salida suaves, para que no chasquee.
    [[nodiscard]] FSoundData MakeTone(const FToneDesc& Tone);

    class FAudioEngine
    {
    public:
        // Instancia del proceso. Arranca el dispositivo con el primer sonido.
        static FAudioEngine& Get();

        // bUseDevice = false: todo funciona, pero mudo (pruebas).
        explicit FAudioEngine(bool bUseDevice = true);
        ~FAudioEngine();
        FAudioEngine(const FAudioEngine&) = delete;
        FAudioEngine& operator=(const FAudioEngine&) = delete;

        void Shutdown();
        // Para que las pruebas y las herramientas que usan Get() no hagan ruido. Antes del primer sonido.
        void DisableDevice() noexcept { bUseDevice = false; }
        [[nodiscard]] bool IsAvailable() const noexcept; // ¿hay dispositivo en marcha?

        FSoundHandle Play(std::shared_ptr<const FSoundData> Sound, const FPlayParams& Params = {});
        FSoundHandle Play(std::vector<FSoundSegment> Segments, const FPlayParams& Params = {});
        // Por el grupo Accesibilidad: los tonos del motor informan de algo.
        FSoundHandle PlayTone(const FToneDesc& Tone, EAudioGroup Group = EAudioGroup::Accessibility);
        void Stop(FSoundHandle Handle);
        void StopAll();
        [[nodiscard]] bool IsPlaying(FSoundHandle Handle) const;

        void SetPaused(FSoundHandle Handle, bool bPaused);
        void SetVolume(FSoundHandle Handle, float Volume);
        void SetPitch(FSoundHandle Handle, float Pitch);
        void SetLocation(FSoundHandle Handle, const FVector3& Location);
        void SetOcclusion(FSoundHandle Handle, float Occlusion);

        void SetListener(const FAudioListener& NewListener) { Listener = NewListener; }
        [[nodiscard]] const FAudioListener& GetListener() const noexcept { return Listener; }

        void SetMix(const FAudioMixSettings& NewMix);
        [[nodiscard]] const FAudioMixSettings& GetMix() const noexcept { return Mix; }
        // Pausa del juego: la interfaz y los avisos deben seguir sonando.
        void SetGroupPaused(EAudioGroup Group, bool bPaused);

        // Una vez por fotograma, con el tiempo real transcurrido.
        void Update(float DeltaSeconds);
        [[nodiscard]] bool HasSounds() const noexcept { return !Voices.empty(); }
        [[nodiscard]] int32 GetSoundCount() const noexcept { return static_cast<int32>(Voices.size()); }
        [[nodiscard]] int32 GetRealVoiceCount() const noexcept;

        static constexpr size_t MaxRealVoices = 32;

    private:
        struct FVoice;
        struct FDevice;

        [[nodiscard]] FVoice* Find(FSoundHandle Handle) const;
        [[nodiscard]] float ComputeAudibility(const FVoice& Voice) const;
        [[nodiscard]] bool IsVoicePaused(const FVoice& Voice) const;
        void StartDevice();
        void StopDevice();
        void Realize(FVoice& Voice);
        void Virtualize(FVoice& Voice);
        void ApplyParams(FVoice& Voice);
        void ApplyMix();
        // Avanza el sonido; false cuando ha terminado del todo.
        bool Advance(FVoice& Voice, float DeltaSeconds);

        std::vector<std::unique_ptr<FVoice>> Voices;
        std::unique_ptr<FDevice> Device;
        FAudioListener Listener;
        FAudioMixSettings Mix;
        bool GroupPaused[AudioGroupCount] = {};
        uint64 NextId = 1;
        float RetrySeconds = 0.0f; // hasta volver a buscar un dispositivo
        bool bUseDevice = true;
    };
}
