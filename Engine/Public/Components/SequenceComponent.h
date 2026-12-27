// SequenceComponent.h — USequenceComponent: reproduce una cinemática en el juego (etapa 13D).
//
// Cada fotograma: avanza el tiempo → coloca los actores → elige la cámara → lanza los sonidos y eventos que toquen.
// Mientras hay un corte de cámara, el jugador ve desde ella y su entrada no mueve al personaje.
//
// Un EVENTO busca en su actor, y después en sus componentes, una FARO_FUNCTION sin parámetros con ese nombre o un evento
// de grafo que se llame así.
//
// ACCESIBILIDAD:
//  - Se puede OMITIR: con Saltar, o llamando a SkipSequence. Los eventos que falten se ejecutan igual: si uno abría una
//    puerta, la puerta queda abierta.
//  - Al cortar a una cámara se dice su descripción, y los sonidos llevan su subtítulo.
//  - Con «reducir animaciones» la cámara va de clave en clave sin viajar.
#pragma once

#include <functional>
#include <memory>

#include "Cinematics/LevelSequence.h"
#include "Components/AudioComponent.h"
#include "Components/CameraComponent.h"
#include "Delegates/DynamicDelegate.h"
#include "GameFramework/Actor.h"

namespace Faro
{
    class USequenceComponent : public UActorComponent
    {
        FARO_CLASS(USequenceComponent, UActorComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USequenceComponent", "cinemática"),
                           FARO_TEXT("Tipos", "USequenceComponent.Description", "Reproduce una cinemática hecha en el panel Secuenciador."))
    public:
        USequenceComponent();

        FARO_PROPERTY("Cinemática", FString, SequencePath,
                      .AssetExtensions("fasset").AssetTypes("LevelSequence")
                      .Tooltip(FARO_TEXT("Componente", "SequencePath.Tooltip", "Cinemática hecha en el panel Secuenciador.")));
        FARO_PROPERTY("Cinemática", bool, bAutoPlay,
                      .Tooltip(FARO_TEXT("Componente", "SequenceAutoPlay.Tooltip", "Si es verdadero, empieza al empezar a jugar."))) = false;
        FARO_PROPERTY("Cinemática", bool, bLoop,
                      .Tooltip(FARO_TEXT("Componente", "SequenceLoop.Tooltip", "Al terminar, vuelve a empezar."))) = false;
        FARO_PROPERTY("Cinemática", bool, bSkippable,
                      .Tooltip(FARO_TEXT("Componente", "SequenceSkippable.Tooltip", "Quien juega puede omitirla con Saltar."))) = true;
        FARO_PROPERTY("Cinemática", bool, bRestoreActors,
                      .Tooltip(FARO_TEXT("Componente", "SequenceRestore.Tooltip", "Al terminar, los actores vuelven a donde estaban antes de empezar."))) = false;

        // La que se pone a mano manda sobre SequencePath. Detiene la que hubiera.
        void SetSequence(std::shared_ptr<const FLevelSequence> InSequence);
        [[nodiscard]] const FLevelSequence* GetSequence() const noexcept { return Sequence.get(); }

        // Desde el principio.
        FARO_FUNCTION("Cinemática", PlaySequence)
        void PlaySequence();
        // La corta donde esté: lo que falte no ocurre.
        FARO_FUNCTION("Cinemática", StopSequence)
        void StopSequence();
        // Va al final y ejecuta los eventos que falten.
        FARO_FUNCTION("Cinemática", SkipSequence)
        void SkipSequence();
        FARO_FUNCTION("Cinemática", IsSequencePlaying)
        [[nodiscard]] bool IsSequencePlaying() const { return bPlaying; }

        [[nodiscard]] float GetFrame() const noexcept { return Frame; }
        // Desde la que se ve ahora; nullptr si la vista es la del juego.
        [[nodiscard]] UCameraComponent* GetCamera() const { return Camera.Get(); }

        // Al llegar al final, por sí sola u omitida; no con StopSequence.
        TDynamicMulticastDelegate<> OnSequenceFinished;

        using FSequenceLoader = std::function<std::shared_ptr<const FLevelSequence>(const FString& Path, FString& OutError)>;
        static void SetLoader(FSequenceLoader Loader);
        // Lo indica el anfitrión según las preferencias de movimiento (global para todas).
        static void SetReduceMotion(bool bReduce) noexcept;

    protected:
        void BeginPlay() override;
        void TickComponent(float DeltaSeconds) override;
        void EndPlay(EEndPlayReason Reason) override;

    private:
        // Coloca todo para el instante To y lanza lo que haya entre From (sin incluir) y To. Falso si un evento la ha detenido.
        bool Advance(float From, float To, bool bOnlyEvents);
        void UpdateCamera(float At);
        void SetCamera(UCameraComponent* NewCamera);
        void PlaySound(const FSequenceTrack& Track, const FSequenceKey& Key);
        void FireEvent(const FSequenceTrack& Track, const FSequenceKey& Key);
        void CheckSkipInput();
        void Finish(bool bTell);
        [[nodiscard]] FString TakeStartText();
        void Release(); // devuelve la cámara y calla los sonidos

        std::shared_ptr<const FLevelSequence> Sequence;
        float Frame = 0.0f;
        bool bPlaying = false;
        uint32 PlayCount = 0; // para saber si un evento la ha reiniciado o detenido
        TWeakObjectPtr<UCameraComponent> Camera;
        float CameraFieldOfView = 0.0f; // el suyo, para devolvérselo
        TArray<TWeakObjectPtr<UAudioComponent>> Sounds;
        TArray<std::pair<TWeakObjectPtr<AActor>, FTransform>> Before;
        bool bTookView = false;  // en esta reproducción, alguna vez
        bool bTellStart = false; // falta avisar de que ha empezado
        bool bSkipReady = false; // la acción se ha soltado desde que empezó
    };
}
