// Narrator.h — narrador integrado: lee en voz alta los anuncios y el foco a quien juega sin lector de pantalla.
//
// No sustituye a NVDA, JAWS o Narrador: con ellos calla (modo Automático), porque dos voces a la vez no se entienden.
//
// Tres piezas, para poder probar todo menos el sonido:
//   FNarrationQueue — qué se dice, en qué orden y qué corta a qué. Lógica pura.
//   ISpeechVoice    — la voz. La de verdad es SAPI (MakeSapiVoice), que habla sin detener el juego.
//   FNarrator       — une las dos y aplica el modo elegido.
#pragma once

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "CoreTypes.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"

namespace Faro::AccessibilityKit
{
    // Automatic: habla solo si no hay lector de pantalla.
    FARO_ENUM(ENarratorMode, uint8, Automatic, Always, Off);

    [[nodiscard]] bool ShouldNarrate(ENarratorMode Mode, bool bScreenReaderRunning) noexcept;
    // Por el aviso de Windows, que activan NVDA y JAWS, o por el proceso del Narrador de Windows, que no lo activa.
    [[nodiscard]] bool IsScreenReaderRunning();

    enum class ENarrationPriority : uint8
    {
        Queue,     // espera su turno
        Replace,   // quita lo anterior de su misma actividad (un volumen que cambia deprisa)
        Interrupt, // lo dice ya: el foco se ha movido, y lo de antes ya no interesa
    };

    struct FNarration
    {
        FString Text;
        std::string Activity;
        ENarrationPriority Priority = ENarrationPriority::Queue;
        bool bEssential = false; // no se pierde con una interrupción (se repite después) ni con la cola llena
    };

    class FNarrationQueue
    {
    public:
        static constexpr size_t MaxPending = 8; // más atrás ya no se entendería a qué viene

        // Verdadero si hay que callar lo que suena ahora.
        bool Add(FNarration Item);
        // Lo siguiente que decir; pasa a ser lo que suena.
        std::optional<FNarration> Next();
        void FinishCurrent() { Current.reset(); }
        void Clear();
        // Olvida todo menos lo esencial; si algo esencial estaba sonando, se dirá entero otra vez.
        void KeepEssential();
        [[nodiscard]] size_t GetPendingCount() const noexcept { return Pending.size(); }

    private:
        std::deque<FNarration> Pending;
        std::optional<FNarration> Current;
    };

    class ISpeechVoice
    {
    public:
        virtual ~ISpeechVoice() = default;
        virtual void Speak(const FString& Text) = 0; // vuelve enseguida
        virtual void Stop() = 0;
        [[nodiscard]] virtual bool IsSpeaking() = 0;
        virtual void SetRate(int32 Percent) = 0;   // de 0 a 100; 50 = la normal de la voz
        virtual void SetVolume(int32 Percent) = 0; // de 0 a 100
    };

    // Voz de Windows en el idioma pedido ("es"), o la predeterminada si no hay ninguna. Nulo si Windows no tiene voces
    // o no hay salida de sonido. El hilo debe tener COM iniciado.
    [[nodiscard]] std::unique_ptr<ISpeechVoice> MakeSapiVoice(const FString& Language);

    class FNarrator
    {
    public:
        using FVoiceFactory = std::function<std::unique_ptr<ISpeechVoice>()>;

        static constexpr int32 DefaultRate = 50;
        static constexpr int32 DefaultVolume = 100;

        // La voz se crea la primera vez que hace falta: con un lector abierto no se gasta nada.
        explicit FNarrator(FVoiceFactory InMakeVoice) : MakeVoice(std::move(InMakeVoice)) {}

        void SetMode(ENarratorMode NewMode);
        [[nodiscard]] ENarratorMode GetMode() const noexcept { return Mode; }
        void SetScreenReaderRunning(bool bRunning);
        [[nodiscard]] bool IsScreenReaderDetected() const noexcept { return bScreenReader; }
        [[nodiscard]] bool IsActive() const noexcept { return ShouldNarrate(Mode, bScreenReader); }
        // Falso si ya se intentó y Windows no ha dado ninguna voz.
        [[nodiscard]] bool IsVoiceAvailable() const noexcept { return !bVoiceFailed; }

        void SetRate(int32 Percent);
        void SetVolume(int32 Percent);
        [[nodiscard]] int32 GetRate() const noexcept { return Rate; }
        [[nodiscard]] int32 GetVolume() const noexcept { return Volume; }

        // bEvenIfOff: para confirmar que se acaba de apagar.
        void Say(FNarration Item, bool bEvenIfOff = false);
        // Crea ya la voz si le toca hablar, para saber si la hay. Falso si Windows no da ninguna.
        bool PrepareVoice() { return !IsActive() || EnsureVoice(); }
        // La ventana ha perdido el foco: calla, y al volver solo dice lo esencial que faltara. Verdadero si ha cambiado.
        bool SetPaused(bool bNewPaused);
        // Callar ya y olvidar lo pendiente.
        void Silence();
        // Una vez por fotograma: pasa a lo siguiente cuando acaba lo que suena.
        void Tick();

    private:
        bool EnsureVoice();

        bool bPaused = false;

        FVoiceFactory MakeVoice;
        std::unique_ptr<ISpeechVoice> Voice;
        FNarrationQueue Queue;
        ENarratorMode Mode = ENarratorMode::Automatic;
        bool bScreenReader = false;
        bool bVoiceFailed = false;
        int32 Rate = DefaultRate;
        int32 Volume = DefaultVolume;
    };
}
