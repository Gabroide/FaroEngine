// AudioComponent.cpp — ver AudioComponent.h.
#include "Components/AudioComponent.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "Components/PrimitiveComponent.h"
#include "Components/SonarComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/World.h"
#include "PhysicsWorld.h"
#include "UI/Subtitles.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UAudioComponent);
    FARO_IMPLEMENT_CLASS(UAudioBeaconComponent);

    namespace
    {
        constexpr float OcclusionInterval = 0.1f;     // entre rayos: el oído no nota más detalle
        constexpr float OcclusionFadeSeconds = 0.15f; // al doblar una esquina no debe haber un salto

        [[nodiscard]] float DistanceToListener(const USceneComponent& Component)
        {
            const FVector3 Offset = Component.GetComponentLocation() - Audio::FAudioEngine::Get().GetListener().Location;
            return std::sqrt(FVector3::Dot(Offset, Offset));
        }
    }

    // --- UAudioComponent --------------------------------------------------------------------------

    UAudioComponent::UAudioComponent()
    {
        bCanEverTick = true;
        TickGroup = ETickGroup::PostUpdateWork; // con todo ya en su sitio
    }

    Audio::FPlayParams UAudioComponent::MakePlayParams() const
    {
        return {.Group = Group,
                .Volume = Volume,
                .Pitch = Pitch,
                .Priority = Priority,
                .bSpatial = bSpatial,
                .Location = GetComponentLocation(),
                .Attenuation = {Attenuation, InnerRadius, FalloffDistance},
                .Occlusion = Occlusion * OcclusionStrength};
    }

    bool UAudioComponent::StartSound()
    {
        Audio::FAudioEngine::Get().Stop(Handle);
        Handle = {};
        if (CueState.LastChoices.empty())
        {
            // Dos componentes con el mismo cue no deben sonar a la vez igual.
            CueState.Seed ^= static_cast<uint32>(std::hash<std::string>{}(GetPathName().ToStdString()));
        }
        FSoundPlayback Playback;
        FString Error;
        if (!FSoundLibrary::Get().MakePlayback(SoundPath.View(), CueState, Playback, Error))
        {
            FARO_LOG(LogWorld, Warning, "{} no puede sonar: {}", GetName(), Error);
            return false;
        }
        return StartPlayback(std::move(Playback));
    }

    bool UAudioComponent::StartPlayback(FSoundPlayback Playback)
    {
        Audio::FAudioEngine& Engine = Audio::FAudioEngine::Get();
        Engine.Stop(Handle);
        // Se empieza ya con la oclusión correcta: si no, un sonido corto tras una pared se oiría entero claro.
        OcclusionTarget = bSpatial && OcclusionStrength > 0.0f && TraceOcclusion() ? 1.0f : 0.0f;
        Occlusion = OcclusionTarget;
        OcclusionTimer = OcclusionInterval;
        Audio::FPlayParams Params = MakePlayParams();
        bEngineLoops = bLoop && !Playback.bIsCue;
        Params.bLoop = bEngineLoops;
        Handle = Engine.Play(std::move(Playback.Segments), Params);
        SendSubtitle(); // también si no hay salida de sonido: entonces es cuando más falta hace
        return Handle.IsValid();
    }

    void UAudioComponent::SendSubtitle() const
    {
        const UWorld* const World = GetWorld();
        // Al escucharlo en el editor no hay jugador, y lo que está fuera de alcance no se oye.
        if (SubtitleText.IsEmpty() || World == nullptr || !World->HasBegunPlay() ||
            (bSpatial && DistanceToListener(*this) > InnerRadius + FalloffDistance))
        {
            return;
        }
        ShowSubtitle({.Speaker = SubtitleSpeaker.ToString(),
                      .Text = SubtitleText.ToString(),
                      .Location = bSpatial ? std::optional<FVector3>(GetComponentLocation()) : std::nullopt,
                      .Duration = GetSubtitleDuration(),
                      .bSound = bSubtitleIsSound,
                      .Key = FName(GetPathName())});
    }

    bool UAudioComponent::Play()
    {
        bPlaying = StartSound();
        return bPlaying;
    }

    void UAudioComponent::Stop()
    {
        bPlaying = false;
        Audio::FAudioEngine::Get().Stop(Handle);
        Handle = {};
    }

    void UAudioComponent::SetPaused(bool bPaused)
    {
        Audio::FAudioEngine::Get().SetPaused(Handle, bPaused);
    }

    bool UAudioComponent::IsSoundRunning() const
    {
        return Audio::FAudioEngine::Get().IsPlaying(Handle);
    }

    void UAudioComponent::BeginPlay()
    {
        Super::BeginPlay();
        if (bAutoPlay && bAutoActivate)
        {
            Play();
        }
    }

    void UAudioComponent::EndPlay(EEndPlayReason Reason)
    {
        Stop();
        Super::EndPlay(Reason);
    }

    bool UAudioComponent::TraceOcclusion() const
    {
        const UWorld* const World = GetWorld();
        if (World == nullptr || !World->HasBegunPlay())
        {
            return false;
        }
        const APlayerController* const Player = World->GetFirstPlayerController();
        const AActor* const Listener = Player != nullptr ? Player->GetPawn() : nullptr;
        const Physics::FCollisionWorld& Collision = World->GetPhysicsWorld().GetCollisionWorld();
        TArray<Physics::FHitResult> Hits;
        Collision.RaycastAll(Audio::FAudioEngine::Get().GetListener().Location, GetComponentLocation(), Hits,
                             Physics::MakeTraceFilter(Physics::ECollisionChannel::Visibility));
        // Ni el objeto que suena ni el cuerpo de quien escucha se tapan a sí mismos.
        return std::any_of(Hits.begin(), Hits.end(),
                           [&](const Physics::FHitResult& Hit)
                           {
                               const Physics::FCollisionBodyDesc* const Body = Collision.FindBody(Hit.Body);
                               const auto* const Component = Body != nullptr ? static_cast<const UPrimitiveComponent*>(Body->UserData) : nullptr;
                               const AActor* const Actor = Component != nullptr ? Component->GetOwner() : nullptr;
                               return Actor == nullptr || (Actor != GetOwner() && Actor != Listener);
                           });
    }

    void UAudioComponent::UpdateSound(float DeltaSeconds)
    {
        if (bSpatial && OcclusionStrength > 0.0f)
        {
            OcclusionTimer -= DeltaSeconds;
            if (OcclusionTimer <= 0.0f)
            {
                OcclusionTimer = OcclusionInterval;
                // Fuera de alcance no se oye: no merece un rayo.
                OcclusionTarget = DistanceToListener(*this) < InnerRadius + FalloffDistance && TraceOcclusion() ? 1.0f : 0.0f;
            }
            Occlusion += (OcclusionTarget - Occlusion) * (1.0f - std::exp(-DeltaSeconds / OcclusionFadeSeconds));
        }
        Audio::FAudioEngine& Engine = Audio::FAudioEngine::Get();
        Engine.SetLocation(Handle, GetComponentLocation());
        Engine.SetOcclusion(Handle, Occlusion * OcclusionStrength);
        Engine.SetVolume(Handle, Volume);
        Engine.SetPitch(Handle, Pitch);
    }

    void UAudioComponent::TickComponent(float DeltaSeconds)
    {
        Super::TickComponent(DeltaSeconds);
        if (!bPlaying)
        {
            return;
        }
        if (!IsSoundRunning())
        {
            // Un sonido normal en bucle no acaba nunca; un cue sí, y se vuelve a sortear.
            if (bLoop && !bEngineLoops && StartSound())
            {
                return;
            }
            bPlaying = false;
            Handle = {};
            OnAudioFinished.Broadcast();
            return;
        }
        UpdateSound(DeltaSeconds);
    }

    // --- UAudioBeaconComponent --------------------------------------------------------------------

    UAudioBeaconComponent::UAudioBeaconComponent()
    {
        Group = Audio::EAudioGroup::Accessibility;
        Priority = 90;
        FalloffDistance = 3000.0f;
        // Tras una pared se oye apagada, que informa, pero no tanto como para perderla.
        OcclusionStrength = 0.6f;
    }

    float UAudioBeaconComponent::ComputeInterval(float Distance) const noexcept
    {
        const float Base = std::max(Interval, 0.2f);
        if (!bFasterWhenNear)
        {
            return Base;
        }
        const float Range = std::max(FalloffDistance, 1.0f);
        const float Nearness = 1.0f - std::clamp((Distance - InnerRadius) / Range, 0.0f, 1.0f);
        return std::max(Base * (1.0f - 0.75f * Nearness), 0.2f);
    }

    Audio::FSoundData UAudioBeaconComponent::MakeBeaconTone() const
    {
        // Dos notas seguidas con muchos armónicos: un tono puro es lo más difícil de localizar de oído.
        Audio::FSoundData Tone;
        for (const float Ratio : {1.0f, 1.5f})
        {
            const float Frequency = std::clamp(ToneFrequency, 100.0f, 4000.0f) * Ratio;
            const Audio::FSoundData Low = Audio::MakeTone({.FrequencyHz = Frequency, .DurationSeconds = 0.09f, .Gain = 0.4f});
            const Audio::FSoundData Mid = Audio::MakeTone({.FrequencyHz = Frequency * 2.0f, .DurationSeconds = 0.09f, .Gain = 0.2f});
            const Audio::FSoundData High = Audio::MakeTone({.FrequencyHz = std::min(Frequency * 5.0f, 12000.0f), .DurationSeconds = 0.09f, .Gain = 0.1f});
            Tone.SampleRate = Low.SampleRate;
            Tone.ChannelCount = 1;
            for (size_t Index = 0; Index < Low.Samples.size(); ++Index)
            {
                Tone.Samples.push_back(static_cast<int16>(Low.Samples[Index] + Mid.Samples[Index] + High.Samples[Index])); // suma ≤ 0,7
            }
        }
        return Tone;
    }

    bool UAudioBeaconComponent::Play()
    {
        bSounding = true;
        UntilNext = 0.0f; // el primer aviso, en el siguiente fotograma
        return true;
    }

    void UAudioBeaconComponent::Stop()
    {
        bSounding = false;
        Super::Stop();
    }

    void UAudioBeaconComponent::TickComponent(float DeltaSeconds)
    {
        // Sin pasar por UAudioComponent::TickComponent: que acabe un aviso no es que acabe la baliza.
        USceneComponent::TickComponent(DeltaSeconds);
        if (!bSounding)
        {
            return;
        }
        UntilNext -= DeltaSeconds;
        if (UntilNext > 0.0f || (IsSoundRunning() && !SoundPath.IsEmpty()))
        {
            UpdateSound(DeltaSeconds); // un sonido largo termina antes de repetirse
            return;
        }
        UntilNext = ComputeInterval(DistanceToListener(*this));
        if (SoundPath.IsEmpty())
        {
            FSoundPlayback Playback;
            Playback.Segments.push_back({.Sound = std::make_shared<const Audio::FSoundData>(MakeBeaconTone())});
            Playback.bIsCue = true; // con bLoop no debe repetirse sin pausa: el ritmo lo pone Interval
            StartPlayback(std::move(Playback));
        }
        else if (!StartSound())
        {
            bSounding = false; // ya está en el registro; no se repite cada dos segundos
        }
    }

    FString UAudioBeaconComponent::DescribeLocation() const
    {
        const Audio::FAudioListener& Listener = Audio::FAudioEngine::Get().GetListener();
        const FVector3 Offset = GetComponentLocation() - Listener.Location;
        const float Angle = FMath::RadiansToDegrees(std::atan2(Offset.Y, Offset.X) - std::atan2(Listener.Forward.Y, Listener.Forward.X));
        const FString Label = BeaconName.IsEmpty() ? FARO_TEXT("Sonido", "BalizaSinNombre", "Baliza").ToString() : BeaconName;
        return FormatText(FARO_TEXT("Sonido", "BalizaDonde", "{}, {}, a {}"), Label, DescribeRelativeAngle(Angle), DescribeMeters(DistanceToListener(*this)));
    }
}
