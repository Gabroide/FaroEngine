// AnimationComponent.cpp — ver AnimationComponent.h.
#include "Components/AnimationComponent.h"

#include "Profiler.h"
#include <cmath>

#include "Components/AudioComponent.h"
#include "GameFramework/Character.h"
#include "Components/CharacterMovementComponent.h"
#include "GameFramework/World.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UAnimationComponent);

    namespace
    {
        UAnimationComponent::FMachineLoader& GetLoader()
        {
            static UAnimationComponent::FMachineLoader Loader;
            return Loader;
        }
    }

    UAnimationComponent::UAnimationComponent()
    {
        // Con el movimiento de este fotograma ya hecho.
        bCanEverTick = true;
        TickGroup = ETickGroup::PostPhysics;
    }

    void UAnimationComponent::SetLoader(FMachineLoader Loader) { GetLoader() = std::move(Loader); }

    void UAnimationComponent::SetStateMachine(std::shared_ptr<const FAnimStateMachine> InMachine)
    {
        Machine = std::move(InMachine);
        Instance.SetMachine(Machine);
        bStarted = false;
    }

    FString UAnimationComponent::GetStateName() const
    {
        const FAnimState* const State = Instance.GetState();
        return State != nullptr ? State->Name : FString();
    }

    bool UAnimationComponent::SetAnimNumber(FString Parameter, float Value) { return Instance.SetValue(FName(Parameter), Value); }
    bool UAnimationComponent::SetAnimFlag(FString Parameter, bool bValue) { return Instance.SetValue(FName(Parameter), bValue ? 1.0f : 0.0f); }

    void UAnimationComponent::BeginPlay()
    {
        Super::BeginPlay();
        if (Machine != nullptr || StateMachinePath.IsEmpty())
        {
            return;
        }
        FString Error;
        if (std::shared_ptr<const FAnimStateMachine> Loaded = GetLoader() ? GetLoader()(StateMachinePath, Error) : nullptr)
        {
            SetStateMachine(std::move(Loaded));
        }
        else
        {
            FARO_LOG(LogWorld, Warning, "{}: no se puede leer la máquina de estados {}. {}", GetPathName(), StateMachinePath, Error);
        }
    }

    void UAnimationComponent::EndPlay(EEndPlayReason Reason)
    {
        if (USkeletalMeshComponent* const Mesh = BoundMesh.Get())
        {
            Mesh->OnPhaseAdvanced.RemoveAll(this);
        }
        BoundMesh = nullptr;
        Super::EndPlay(Reason);
    }

    void UAnimationComponent::TickComponent(float DeltaSeconds)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Animation);
        Super::TickComponent(DeltaSeconds);
        UpdateAnimation(DeltaSeconds);
    }

    void UAnimationComponent::ReadMovement()
    {
        const auto* const Pawn = Cast<APawn>(GetOwner());
        if (Pawn == nullptr)
        {
            return;
        }
        const FVector3 Velocity = Pawn->GetVelocity();
        Instance.SetValue(AnimParameters::Speed, std::sqrt(Velocity.X * Velocity.X + Velocity.Y * Velocity.Y));
        Instance.SetValue(AnimParameters::VerticalSpeed, Velocity.Z);
        if (const auto* const Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
        {
            Instance.SetValue(AnimParameters::InAir, Movement->IsFalling() ? 1.0f : 0.0f);
            Instance.SetValue(AnimParameters::Crouched, Movement->IsCrouching() ? 1.0f : 0.0f);
        }
    }

    void UAnimationComponent::UpdateAnimation(float DeltaSeconds)
    {
        AActor* const Owner = GetOwner();
        USkeletalMeshComponent* const Mesh = Owner != nullptr ? Owner->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
        if (Mesh != BoundMesh.Get())
        {
            if (USkeletalMeshComponent* const Old = BoundMesh.Get())
            {
                Old->OnPhaseAdvanced.RemoveAll(this);
            }
            BoundMesh = Mesh;
            bStarted = false;
            if (Mesh != nullptr)
            {
                Mesh->OnPhaseAdvanced.AddRaw(this, &UAnimationComponent::HandlePhase);
            }
        }
        if (Mesh == nullptr || Machine == nullptr)
        {
            return;
        }
        ReadMovement();
        const FAnimState* const Before = bStarted ? Instance.GetState() : nullptr;
        // El primer fotograma solo entra en el estado inicial: de él se sale después, con su fundido.
        const FAnimTransition* const Transition =
            bStarted ? Instance.Update(DeltaSeconds, Mesh->IsFinished(), !USkeletalMeshComponent::ShouldReduceMotion()) : nullptr;
        const bool bNewState = !bStarted || Transition != nullptr;
        ApplyToMesh(*Mesh, Transition, bNewState);
        bStarted = true;
        if (bNewState)
        {
            OnStateChanged.Broadcast(Before, Instance.GetState());
        }
    }

    void UAnimationComponent::ApplyToMesh(USkeletalMeshComponent& Mesh, const FAnimTransition* Transition, bool bNewState)
    {
        const FAnimState* const State = Instance.GetState();
        if (State == nullptr)
        {
            return;
        }
        const FAnimBlend Blend = Instance.GetBlend();
        if (bNewState)
        {
            Mesh.StartBlend(Blend.A.View(), Blend.B.View(), Blend.Weight, Transition != nullptr ? Transition->Duration : 0.0f, State->bLoop,
                            Transition != nullptr && Transition->bKeepPhase);
        }
        else
        {
            Mesh.UpdateBlend(Blend.A.View(), Blend.B.View(), Blend.Weight);
        }
        Mesh.PlayRate = Blend.Rate;
        Mesh.SetPaused(State->bDecorative && USkeletalMeshComponent::ShouldReduceMotion());
    }

    void UAnimationComponent::HandlePhase(float Start, float End, bool bLoop)
    {
        const USkeletalMeshComponent* const Mesh = BoundMesh.Get();
        if (Mesh == nullptr || Machine == nullptr)
        {
            return;
        }
        // Quien atiende un aviso puede cambiar la máquina o destruir el actor: se reparte sobre una copia que
        // la mantiene viva.
        const std::shared_ptr<const FAnimStateMachine> Playing = Machine;
        const FString Clip = Mesh->GetClipName();
        for (const FAnimNotify& Notify : Playing->Notifies)
        {
            if (Notify.Clip == Clip && CrossesAnimPhase(Start, End, Notify.Phase, bLoop))
            {
                FireNotify(Notify);
                if (Machine != Playing || IsPendingKill())
                {
                    return;
                }
            }
        }
    }

    void UAnimationComponent::FireNotify(const FAnimNotify& Notify)
    {
        PlayNotifySound(Notify);
        AActor* const Owner = GetOwner();
        if (Owner != nullptr && Owner->MatchDynamicEvent(Notify.Name, {}) == EDynamicEventMatch::Ok)
        {
            Owner->InvokeDynamicEvent(Notify.Name, {});
        }
        OnNotify.Broadcast(Notify);
        OnAnimNotify.Broadcast(Notify.Name);
    }

    void UAnimationComponent::PlayNotifySound(const FAnimNotify& Notify)
    {
        AActor* const Owner = GetOwner();
        if (Notify.Sound.IsEmpty() || Owner == nullptr)
        {
            return;
        }
        // Uno por aviso: el pie derecho no corta el sonido del izquierdo.
        const FName ComponentName(FString::Printf("Notify_{}", Notify.Id));
        UAudioComponent* Audio = nullptr;
        for (UAudioComponent* const Candidate : Owner->GetComponentsByClass<UAudioComponent>())
        {
            Audio = Candidate->GetName() == ComponentName ? Candidate : Audio;
        }
        if (Audio == nullptr)
        {
            // Con bAutoPlay sonaría al añadirlo, antes de saber qué: sin sonido elegido no hace nada.
            Audio = Cast<UAudioComponent>(Owner->AddComponent(UAudioComponent::StaticClass(), ComponentName));
            if (Audio == nullptr)
            {
                return;
            }
            Audio->bAutoPlay = false;
            if (USceneComponent* const Root = Owner->GetRootComponent(); Root != nullptr && Root != Audio)
            {
                Audio->AttachToComponent(Root);
            }
        }
        Audio->SoundPath = Notify.Sound;
        Audio->Volume = Notify.Volume;
        Audio->SubtitleText = FText::AsCultureInvariant(Notify.Subtitle);
        Audio->bSubtitleIsSound = true;
        Audio->Play();
    }
}
