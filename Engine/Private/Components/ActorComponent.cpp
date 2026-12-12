// ActorComponent.cpp — UActorComponent (ver ActorComponent.h).
#include "Components/ActorComponent.h"

#include "Components/SceneComponent.h"
#include "GameFramework/World.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UActorComponent);

    AActor* UActorComponent::GetOwner() const
    {
        return dynamic_cast<AActor*>(GetOuter());
    }

    UWorld* UActorComponent::GetWorld() const
    {
        const AActor* Owner = GetOwner();
        return Owner != nullptr ? Owner->GetWorld() : nullptr;
    }

    void UActorComponent::Activate()
    {
        bIsActive = true;
    }

    void UActorComponent::Deactivate()
    {
        bIsActive = false;
    }

    bool UActorComponent::DestroyComponent()
    {
        if (bBeingDestroyed)
        {
            return false;
        }
        AActor* Owner = GetOwner();
        if (Owner != nullptr && !Owner->IsBeingDestroyed() && static_cast<UActorComponent*>(Owner->GetRootComponent()) == this)
        {
            FARO_LOG(LogWorld, Warning, "No se puede destruir {}: es el componente raíz de {}. Cambia antes la raíz.", GetName(),
                     Owner->GetName());
            return false;
        }
        bBeingDestroyed = true;
        DispatchEndPlay(EEndPlayReason::Destroyed);
        UnregisterComponent();
        OnComponentDestroyed();
        if (Owner != nullptr)
        {
            Owner->RemoveOwnedComponent(this);
        }
        MarkPendingKill();
        return true;
    }

    void UActorComponent::MarkComponentAsGarbage()
    {
        if (bBeingDestroyed)
        {
            return;
        }
        bBeingDestroyed = true;
        UnregisterComponent();
        OnComponentDestroyed();
        MarkPendingKill();
    }

    void UActorComponent::RegisterComponent()
    {
        if (bRegistered || bBeingDestroyed)
        {
            return;
        }
        bRegistered = true;
        // Como en Unreal, la activación automática ocurre al registrar (no al jugar): así una luz
        // o una cámara ya cuentan en el viewport del editor, donde el mundo no juega.
        if (bAutoActivate && !bIsActive)
        {
            Activate();
        }
        OnRegister();
    }

    void UActorComponent::UnregisterComponent()
    {
        if (!bRegistered)
        {
            return;
        }
        OnUnregister();
        bRegistered = false;
    }

    void UActorComponent::DispatchBeginPlay()
    {
        if (bHasBegunPlay || !bRegistered || bBeingDestroyed)
        {
            return;
        }
        bHasBegunPlay = true;
        BeginPlay();
    }

    void UActorComponent::DispatchEndPlay(EEndPlayReason Reason)
    {
        if (!bHasBegunPlay)
        {
            return;
        }
        bHasBegunPlay = false;
        EndPlay(Reason);
    }
}
