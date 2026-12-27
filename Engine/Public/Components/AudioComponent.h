// AudioComponent.h — UAudioComponent (un sonido en un punto de la escena) y UAudioBeaconComponent (una
// baliza que suena cada cierto tiempo para orientarse de oído).
//
// OCLUSIÓN: unas diez veces por segundo se lanza un rayo desde quien escucha hasta el sonido. Si algo lo
// corta, el sonido se apaga y pierde agudos poco a poco; así se sabe que hay una pared en medio.
//
// ACCESIBILIDAD: quien no oye necesita lo mismo por escrito. DescribeLocation lo da: "Salida, delante a la
// derecha, a 5 metros".
//
// Los cambios de Volume, Pitch y la posición se oyen al momento; los demás, en el siguiente Play.
#pragma once

#include "Assets/SoundLibrary.h"
#include "AudioEngine.h"
#include "Components/SceneComponent.h"
#include "Delegate.h"
#include "PropertyUnits.h"
#include "SoundCue.h"

namespace Faro
{
    class UAudioComponent : public USceneComponent
    {
        FARO_CLASS(UAudioComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UAudioComponent", "sonido"),
                           FARO_TEXT("Tipos", "UAudioComponent.Description",
                                     "Reproduce un sonido o un Sound Cue desde el sitio donde está."))
    public:
        UAudioComponent();

        FARO_PROPERTY("Sonido", FString, SoundPath,
                      .AssetExtensions("fasset").AssetTypes("Sound;SoundCue")
                      .Tooltip(FARO_TEXT("Sonido", "SoundPath.Tooltip", "Sonido o Sound Cue importado, por ejemplo /Game/Lluvia.fasset.")));
        FARO_PROPERTY("Sonido", bool, bAutoPlay,
                      .Tooltip(FARO_TEXT("Sonido", "bAutoPlay.Tooltip", "Si es verdadero, suena al empezar a jugar."))) = true;
        FARO_PROPERTY("Sonido", bool, bLoop,
                      .Tooltip(FARO_TEXT("Sonido", "bLoop.Tooltip", "Al terminar, vuelve a empezar. Un cue vuelve a elegir."))) = false;
        FARO_PROPERTY("Sonido", float, Volume,
                      .Range(0, 1).Step(0.05)
                      .Tooltip(FARO_TEXT("Sonido", "Volume.Tooltip", "De 0, silencio, a 1, el volumen original."))) = 1.0f;
        FARO_PROPERTY("Sonido", float, Pitch,
                      .Range(0.25, 4).Step(0.05)
                      .Tooltip(FARO_TEXT("Sonido", "Pitch.Tooltip", "Velocidad y tono: 2 es una octava más agudo; 0,5, más grave."))) = 1.0f;
        FARO_PROPERTY("Sonido", Audio::EAudioGroup, Group,
                      .Tooltip(FARO_TEXT("Sonido", "Group.Tooltip", "Qué mando de volumen lo controla."))) = Audio::EAudioGroup::Effects;
        FARO_PROPERTY("Sonido", int32, Priority,
                      .Range(0, 100).Step(10)
                      .Tooltip(FARO_TEXT("Sonido", "Priority.Tooltip",
                                         "Si hay demasiados sonidos a la vez, se oyen los de número más alto."))) = 50;

        FARO_PROPERTY("Subtítulo", FText, SubtitleSpeaker,
                      .Tooltip(FARO_TEXT("Sonido", "SubtitleSpeaker.Tooltip", "Quién habla o qué suena, para los subtítulos.")));
        FARO_PROPERTY("Subtítulo", FText, SubtitleText,
                      .Tooltip(FARO_TEXT("Sonido", "SubtitleText.Tooltip",
                                         "Lo que se oye, por escrito. Vacío, el sonido no tiene subtítulo.")));
        FARO_PROPERTY("Subtítulo", bool, bSubtitleIsSound,
                      .Tooltip(FARO_TEXT("Sonido", "bSubtitleIsSound.Tooltip",
                                         "Es un ruido y no una voz: solo se escribe si el jugador pide subtítulos de los sonidos."))) = true;

        FARO_PROPERTY("Espacio", bool, bSpatial,
                      .Tooltip(FARO_TEXT("Sonido", "bSpatial.Tooltip",
                                         "Se oye desde su sitio. Si es falso, igual en todas partes, como la música."))) = true;
        FARO_PROPERTY("Espacio", float, InnerRadius,
                      .Units(PropertyUnits::Centimeters()).Min(0).Step(50)
                      .Tooltip(FARO_TEXT("Sonido", "InnerRadius.Tooltip", "Hasta esta distancia se oye a pleno volumen."))) = 100.0f;
        FARO_PROPERTY("Espacio", float, FalloffDistance,
                      .Units(PropertyUnits::Centimeters()).Min(1).Step(100)
                      .Tooltip(FARO_TEXT("Sonido", "FalloffDistance.Tooltip",
                                         "Distancia que tarda en apagarse, contada desde el radio interior."))) = 2000.0f;
        FARO_PROPERTY("Espacio", Audio::EAttenuationCurve, Attenuation,
                      .Tooltip(FARO_TEXT("Sonido", "Attenuation.Tooltip", "Cómo baja el volumen al alejarse."))) = Audio::EAttenuationCurve::Natural;
        FARO_PROPERTY("Espacio", float, OcclusionStrength,
                      .Range(0, 1).Step(0.1)
                      .Tooltip(FARO_TEXT("Sonido", "OcclusionStrength.Tooltip",
                                         "Cuánto lo apagan las paredes: 0, nada; 1, lo máximo."))) = 1.0f;

        // Desde el principio. false si no hay sonido que tocar (el motivo va al registro).
        virtual bool Play();
        virtual void Stop();
        void SetPaused(bool bPaused);
        [[nodiscard]] virtual bool IsPlaying() const noexcept { return bPlaying; }
        // 0 = nada en medio.
        [[nodiscard]] float GetOcclusion() const noexcept { return Occlusion; }

        // Lo que se pasaría al motor de audio ahora mismo; el editor lo usa para escuchar sin jugar.
        [[nodiscard]] virtual Audio::FPlayParams MakePlayParams() const;

        // Terminó por sí solo, no por Stop.
        TMulticastDelegate<> OnAudioFinished;

    protected:
        void BeginPlay() override;
        void TickComponent(float DeltaSeconds) override;
        void EndPlay(EEndPlayReason Reason) override;

        bool StartSound();
        bool StartPlayback(FSoundPlayback Playback);
        void UpdateSound(float DeltaSeconds);
        [[nodiscard]] bool IsSoundRunning() const;

    private:
        [[nodiscard]] bool TraceOcclusion() const;
        void SendSubtitle() const;
        // Segundos; 0 = lo que se tarda en leerlo.
        [[nodiscard]] virtual float GetSubtitleDuration() const { return 0.0f; }

        Audio::FSoundHandle Handle;
        Audio::FSoundCueState CueState;
        float Occlusion = 0.0f;
        float OcclusionTarget = 0.0f;
        float OcclusionTimer = 0.0f;
        bool bPlaying = false;
        bool bEngineLoops = false;
    };

    class UAudioBeaconComponent : public UAudioComponent
    {
        FARO_CLASS(UAudioBeaconComponent, UAudioComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UAudioBeaconComponent", "baliza sonora"),
                           FARO_TEXT("Tipos", "UAudioBeaconComponent.Description",
                                     "Suena cada cierto tiempo para poder ir hacia ella de oído. Sin sonido elegido, da un pitido."))
    public:
        // Por el grupo Accesibilidad y con prioridad sobre casi todo.
        UAudioBeaconComponent();

        FARO_PROPERTY("Baliza", FString, BeaconName,
                      .Tooltip(FARO_TEXT("Sonido", "BeaconName.Tooltip", "Qué señala, para decirlo con palabras: «Salida».")));
        FARO_PROPERTY("Baliza", float, Interval,
                      .Units(PropertyUnits::Seconds()).Range(0.2, 60).Step(0.5)
                      .Tooltip(FARO_TEXT("Sonido", "Interval.Tooltip", "Tiempo entre un aviso y el siguiente."))) = 2.0f;
        FARO_PROPERTY("Baliza", bool, bFasterWhenNear,
                      .Tooltip(FARO_TEXT("Sonido", "bFasterWhenNear.Tooltip",
                                         "Suena más a menudo cuanto más cerca, hasta cuatro veces."))) = true;
        FARO_PROPERTY("Baliza", float, ToneFrequency,
                      .Units(PropertyUnits::Hertz()).Range(100, 4000).Step(50)
                      .Tooltip(FARO_TEXT("Sonido", "ToneFrequency.Tooltip",
                                         "Tono del pitido si no hay sonido elegido. Distinto en cada baliza, para reconocerlas."))) = 880.0f;

        bool Play() override;
        void Stop() override;
        [[nodiscard]] bool IsPlaying() const noexcept override { return bSounding; }

        // Tiempo entre avisos a esa distancia.
        [[nodiscard]] float ComputeInterval(float Distance) const noexcept;
        // El pitido que da sin sonido elegido.
        [[nodiscard]] Audio::FSoundData MakeBeaconTone() const;
        // Respecto a quien escucha: "Salida, delante a la derecha, a 5 metros".
        [[nodiscard]] FString DescribeLocation() const;

    protected:
        void TickComponent(float DeltaSeconds) override;

    private:
        // Hasta el aviso siguiente y algo más: si no, su línea parpadearía entre pitido y pitido.
        [[nodiscard]] float GetSubtitleDuration() const override { return UntilNext + 0.5f; }

        float UntilNext = 0.0f;
        bool bSounding = false;
    };
}
