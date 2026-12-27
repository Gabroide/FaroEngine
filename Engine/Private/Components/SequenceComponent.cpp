// SequenceComponent.cpp — ver SequenceComponent.h.
#include "Components/SequenceComponent.h"

#include <algorithm>
#include <utility>

#include "Accessibility/GameAnnouncer.h"
#include "Components/AudioComponent.h"
#include "Components/CameraComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/World.h"
#include "Input/InputMapping.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(USequenceComponent);

    namespace
    {
        bool bReduceSequenceMotion = false;
        constexpr const char* SkipAction = "Saltar";

        USequenceComponent::FSequenceLoader& GetLoader()
        {
            static USequenceComponent::FSequenceLoader Loader;
            return Loader;
        }
    }

    USequenceComponent::USequenceComponent()
    {
        // Antes de la física: lo que se mueve aquí empuja en este mismo fotograma.
        bCanEverTick = true;
        TickGroup = ETickGroup::PrePhysics;
    }

    void USequenceComponent::SetLoader(FSequenceLoader Loader) { GetLoader() = std::move(Loader); }
    void USequenceComponent::SetReduceMotion(bool bReduce) noexcept { bReduceSequenceMotion = bReduce; }

    void USequenceComponent::SetSequence(std::shared_ptr<const FLevelSequence> InSequence)
    {
        StopSequence();
        Sequence = std::move(InSequence);
        Frame = 0.0f;
    }

    void USequenceComponent::BeginPlay()
    {
        Super::BeginPlay();
        if (Sequence == nullptr && !SequencePath.IsEmpty())
        {
            FString Error;
            if (std::shared_ptr<const FLevelSequence> Loaded = GetLoader() ? GetLoader()(SequencePath, Error) : nullptr)
            {
                SetSequence(std::move(Loaded));
            }
            else
            {
                FARO_LOG(LogWorld, Warning, "{}: no se puede leer la cinemática {}. {}", GetPathName(), SequencePath, Error);
            }
        }
        if (bAutoPlay && bAutoActivate)
        {
            PlaySequence();
        }
    }

    void USequenceComponent::EndPlay(EEndPlayReason Reason)
    {
        StopSequence();
        Super::EndPlay(Reason);
    }

    void USequenceComponent::PlaySequence()
    {
        const UWorld* const World = GetWorld();
        if (Sequence == nullptr || World == nullptr)
        {
            return;
        }
        StopSequence();
        ++PlayCount;
        bPlaying = true;
        bSkipReady = false;
        Before.clear();
        for (const FSequenceTrack& Track : Sequence->Tracks)
        {
            AActor* const Actor = Track.Type == ESequenceTrackType::Transform && Track.bEnabled ? World->FindActor(FName(Track.Actor)) : nullptr;
            if (Actor != nullptr)
            {
                Before.emplace_back(Actor, Actor->GetActorTransform());
            }
        }
        bTookView = false;
        bTellStart = false;
        Frame = 0.0f;
        Advance(-1.0f, 0.0f, false);
    }

    void USequenceComponent::StopSequence()
    {
        if (bPlaying)
        {
            bPlaying = false;
            ++PlayCount;
            Release();
        }
    }

    void USequenceComponent::SkipSequence()
    {
        if (!bPlaying)
        {
            return;
        }
        const float From = Frame;
        Frame = static_cast<float>(Sequence->Duration);
        if (Advance(From, Frame, true))
        {
            Finish(false);
        }
    }

    void USequenceComponent::Finish(bool bTell)
    {
        StopSequence();
        if (bTell && bTookView)
        {
            // Quien no ve no tiene otra forma de saber que vuelve a mandar en su personaje.
            AnnounceToPlayer(FARO_TEXT("Cinematica", "Terminada", "Fin de la cinemática.").ToString(), {.Importance = EGameAnnounceImportance::Essential});
        }
        if (bRestoreActors)
        {
            for (const auto& [Actor, Transform] : Before)
            {
                if (AActor* const Found = Actor.Get())
                {
                    Found->SetActorTransform(Transform);
                }
            }
        }
        OnSequenceFinished.Broadcast();
    }

    void USequenceComponent::Release()
    {
        SetCamera(nullptr);
        for (const TWeakObjectPtr<UAudioComponent>& Sound : Sounds)
        {
            if (UAudioComponent* const Audio = Sound.Get())
            {
                Audio->Stop();
            }
        }
        Sounds.clear();
    }

    void USequenceComponent::TickComponent(float DeltaSeconds)
    {
        Super::TickComponent(DeltaSeconds);
        if (!bPlaying)
        {
            return;
        }
        CheckSkipInput();
        if (!bPlaying)
        {
            return;
        }
        const float End = static_cast<float>(Sequence->Duration);
        const float From = Frame;
        Frame = FMath::Min(Frame + DeltaSeconds * static_cast<float>(SequenceFramesPerSecond), End);
        if (!Advance(From, Frame, false) || Frame < End)
        {
            return;
        }
        if (bLoop)
        {
            Frame = 0.0f;
            Advance(-1.0f, 0.0f, false);
        }
        else
        {
            Finish(true);
        }
    }

    void USequenceComponent::CheckSkipInput()
    {
        // Solo si ha tomado la vista: durante una que no, Saltar hace saltar.
        const APlayerController* const Player = GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr;
        if (!bSkippable || Camera.Get() == nullptr || Player == nullptr || !Player->IsInputEnabled() || Player->GetInputMapper() == nullptr)
        {
            return;
        }
        const FInputAction* const Action = Player->GetInputMapper()->FindAction(SkipAction);
        const bool bPressed = Action != nullptr && Action->IsActive();
        if (bPressed && bSkipReady)
        {
            AnnounceToPlayer(FARO_TEXT("Cinematica", "JuegoOmitida", "Cinemática omitida.").ToString());
            SkipSequence();
        }
        // Quien ya la tenía pulsada al empezar no quería omitir nada.
        bSkipReady = bSkipReady || !bPressed;
    }

    bool USequenceComponent::Advance(float From, float To, bool bOnlyEvents)
    {
        const UWorld* const World = GetWorld();
        if (World == nullptr)
        {
            return false;
        }
        // Un evento puede detenerla, cambiarla o destruir este componente: se trabaja sobre una copia que la mantiene viva.
        const std::shared_ptr<const FLevelSequence> Playing = Sequence;
        const uint32 Count = PlayCount;
        ApplySequenceTransforms(*Playing, *World, To, bReduceSequenceMotion);
        UpdateCamera(To);
        for (const FSequenceTrack& Track : Playing->Tracks)
        {
            if (!Track.bEnabled || Track.Type == ESequenceTrackType::Transform)
            {
                continue;
            }
            for (const FSequenceKey& Key : FindSequenceKeysBetween(Track, From, To))
            {
                if (Track.Type == ESequenceTrackType::Event)
                {
                    FireEvent(Track, Key);
                }
                else if (Track.Type == ESequenceTrackType::Audio && !bOnlyEvents)
                {
                    PlaySound(Track, Key);
                }
                else if (Track.Type == ESequenceTrackType::Camera && !bOnlyEvents && &Track == FindSequenceCameraTrack(*Playing))
                {
                    // Es la audiodescripción: se dice con cualquier verbosidad. El aviso del principio va delante, en la misma
                    // frase: por separado, en pantalla solo se vería lo último.
                    const FString Start = TakeStartText();
                    AnnounceToPlayer(Start.IsEmpty() || Key.Description.IsEmpty() ? Start + Key.Description : FString::Printf("{} {}", Start, Key.Description),
                                     {.Importance = EGameAnnounceImportance::Essential});
                }
                if (PlayCount != Count || IsPendingKill())
                {
                    return false;
                }
            }
        }
        AnnounceToPlayer(TakeStartText(), {.Importance = EGameAnnounceImportance::Essential});
        return true;
    }

    // Al tomar la vista por primera vez, que es cuando deja de mandar quien juega y cuando se puede omitir.
    FString USequenceComponent::TakeStartText()
    {
        if (!std::exchange(bTellStart, false))
        {
            return {};
        }
        return bSkippable ? FARO_TEXT("Cinematica", "JuegoEmpieza", "Cinemática. Se omite con Saltar.").ToString() : FARO_TEXT("Cinematica", "JuegoFija", "Cinemática.").ToString();
    }

    void USequenceComponent::UpdateCamera(float At)
    {
        const FSequenceTrack* const Track = FindSequenceCameraTrack(*Sequence);
        const FSequenceKey* const Shot = Track != nullptr ? FindSequenceShot(*Track, At) : nullptr;
        const AActor* const Actor = Shot != nullptr && !Shot->Camera.IsEmpty() ? GetWorld()->FindActor(FName(Shot->Camera)) : nullptr;
        SetCamera(Actor != nullptr ? Actor->FindComponentByClass<UCameraComponent>() : nullptr);
        if (UCameraComponent* const Current = Camera.Get())
        {
            const float FieldOfView = EvaluateSequenceFieldOfView(*Track, At, bReduceSequenceMotion);
            Current->FieldOfView = FieldOfView > 0.0f ? FieldOfView : CameraFieldOfView;
        }
    }

    void USequenceComponent::SetCamera(UCameraComponent* NewCamera)
    {
        UCameraComponent* const Old = Camera.Get();
        if (Old == NewCamera)
        {
            return;
        }
        if (Old != nullptr)
        {
            Old->FieldOfView = CameraFieldOfView;
        }
        APlayerController* const Player = GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr;
        // Otra cinemática puede haber tomado la vista después: solo se devuelve la propia.
        if (Player != nullptr && (NewCamera != nullptr || Player->GetCinematicCamera() == Old))
        {
            Player->SetCinematicCamera(NewCamera);
        }
        if (NewCamera != nullptr && !std::exchange(bTookView, true))
        {
            bTellStart = true;
        }
        Camera = NewCamera;
        CameraFieldOfView = NewCamera != nullptr ? NewCamera->FieldOfView : 0.0f;
    }

    void USequenceComponent::PlaySound(const FSequenceTrack& Track, const FSequenceKey& Key)
    {
        AActor* const Emitter = Track.Actor.IsEmpty() ? GetOwner() : GetWorld()->FindActor(FName(Track.Actor));
        if (Key.Sound.IsEmpty() || Emitter == nullptr)
        {
            return;
        }
        // Uno por pista: en una pista, el sonido siguiente corta al anterior; para oír dos a la vez, dos pistas.
        const FName ComponentName(FString::Printf("Sequence_{}_{}", GetName(), Track.Id));
        auto* Audio = Cast<UAudioComponent>(Emitter->FindComponentByName(ComponentName));
        if (Audio == nullptr)
        {
            // Sin sonido elegido, el bAutoPlay de serie no hace nada al añadirlo.
            Audio = Cast<UAudioComponent>(Emitter->AddComponent(UAudioComponent::StaticClass(), ComponentName));
            if (Audio == nullptr)
            {
                return;
            }
            Audio->bAutoPlay = false;
            if (USceneComponent* const Root = Emitter->GetRootComponent(); Root != nullptr && Root != Audio)
            {
                Audio->AttachToComponent(Root);
            }
        }
        Audio->SoundPath = Key.Sound;
        Audio->Volume = Key.Volume;
        Audio->bSpatial = !Track.Actor.IsEmpty();
        Audio->SubtitleText = FText::AsCultureInvariant(Key.Subtitle);
        Audio->bSubtitleIsSound = !Key.bVoice;
        Audio->Play();
        if (std::ranges::none_of(Sounds, [Audio](const TWeakObjectPtr<UAudioComponent>& Sound) { return Sound.Get() == Audio; }))
        {
            Sounds.emplace_back(Audio);
        }
    }

    void USequenceComponent::FireEvent(const FSequenceTrack& Track, const FSequenceKey& Key)
    {
        AActor* const Actor = GetWorld()->FindActor(FName(Track.Actor));
        if (Actor == nullptr || Key.Event.IsEmpty())
        {
            return;
        }
        const FName Event(Key.Event);
        TArray<UObject*> Targets{Actor};
        Targets.insert(Targets.end(), Actor->GetComponents().begin(), Actor->GetComponents().end());
        for (UObject* const Target : Targets)
        {
            if (Target != nullptr && (Target->GetClass().FindFunction(Event) != nullptr || Target->MatchDynamicEvent(Event, {}) == EDynamicEventMatch::Ok))
            {
                TDynamicDelegate<> Call;
                if (Call.BindUFunction(Target, Event)) // comprueba los parámetros y, si no encajan, lo registra
                {
                    Call.ExecuteIfBound();
                }
                return;
            }
        }
        FARO_LOG(LogWorld, Warning, "{}: el actor {} no tiene ningún evento {}.", GetPathName(), Track.Actor, Key.Event);
    }
}
