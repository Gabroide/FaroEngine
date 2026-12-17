// SceneComponent.cpp — USceneComponent: jerarquía y transformaciones (ver SceneComponent.h).
#include "Components/SceneComponent.h"

#include <algorithm>

#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(USceneComponent);
    FARO_IMPLEMENT_ENUM(EAttachmentRule);
    FARO_IMPLEMENT_ENUM(EDetachmentRule);

    FText GetAttachmentRuleDisplayName(EAttachmentRule Rule)
    {
        switch (Rule)
        {
        case EAttachmentRule::KeepRelative:
            return FARO_TEXT("Componente", "Attach.KeepRelative", "conservar la posición relativa");
        case EAttachmentRule::KeepWorld:
            return FARO_TEXT("Componente", "Attach.KeepWorld", "conservar la posición en el mundo");
        case EAttachmentRule::SnapToTarget:
            return FARO_TEXT("Componente", "Attach.SnapToTarget", "colocar en el punto de enganche");
        }
        return FText();
    }

    // --- Relativa ---------------------------------------------------------------------------------

    void USceneComponent::SetRelativeLocation(const FVector3& NewLocation)
    {
        RelativeLocation = NewLocation;
        UpdateComponentToWorld();
    }

    void USceneComponent::SetRelativeRotation(const FRotator& NewRotation)
    {
        RelativeRotation = NewRotation;
        UpdateComponentToWorld();
    }

    void USceneComponent::SetRelativeScale3D(const FVector3& NewScale)
    {
        RelativeScale3D = NewScale;
        UpdateComponentToWorld();
    }

    void USceneComponent::SetRelativeLocationAndRotation(const FVector3& NewLocation, const FRotator& NewRotation)
    {
        RelativeLocation = NewLocation;
        RelativeRotation = NewRotation;
        UpdateComponentToWorld();
    }

    void USceneComponent::SetRelativeTransform(const FTransform& NewTransform)
    {
        RelativeLocation = NewTransform.Translation;
        RelativeRotation = NewTransform.Rotation.Rotator();
        RelativeScale3D = NewTransform.Scale3D;
        UpdateComponentToWorld();
    }

    // --- Mundial ----------------------------------------------------------------------------------

    void USceneComponent::SetRelativeFromWorld(const FTransform& NewWorld)
    {
        if (AttachParent == nullptr)
        {
            SetRelativeTransform(NewWorld);
            return;
        }
        // Mundial = Relativa * Enganche  ⇒  Relativa = Mundial * Enganche⁻¹.
        SetRelativeTransform(NewWorld * AttachParent->GetSocketTransform().Inverse());
    }

    void USceneComponent::SetWorldLocation(const FVector3& NewLocation)
    {
        FTransform World = ComponentToWorld;
        World.Translation = NewLocation;
        SetRelativeFromWorld(World);
    }

    void USceneComponent::SetWorldRotation(const FRotator& NewRotation)
    {
        FTransform World = ComponentToWorld;
        World.Rotation = NewRotation.Quaternion();
        SetRelativeFromWorld(World);
    }

    void USceneComponent::SetWorldLocationAndRotation(const FVector3& NewLocation, const FRotator& NewRotation)
    {
        FTransform World = ComponentToWorld;
        World.Translation = NewLocation;
        World.Rotation = NewRotation.Quaternion();
        SetRelativeFromWorld(World);
    }

    void USceneComponent::SetWorldTransform(const FTransform& NewTransform)
    {
        SetRelativeFromWorld(NewTransform);
    }

    void USceneComponent::PostEditChangeProperty(FName PropertyName)
    {
        Super::PostEditChangeProperty(PropertyName);
        UpdateComponentToWorld();
    }

    void USceneComponent::UpdateComponentToWorld()
    {
        const FTransform Relative = GetRelativeTransform();
        ComponentToWorld = AttachParent != nullptr ? Relative * AttachParent->GetSocketTransform() : Relative;

        // La raíz de un actor es la transformación del actor: se copia a sus propiedades (las
        // que se guardan en el nivel y ve el editor).
        if (AActor* Owner = GetOwner(); Owner != nullptr && Owner->RootComponent == this)
        {
            Owner->SyncPropertiesFromRoot();
        }
        OnTransformUpdated.Broadcast(this);
        UpdateChildTransforms();
    }

    void USceneComponent::UpdateChildTransforms()
    {
        // Copia: un suscriptor de OnTransformUpdated podría enganchar o desenganchar algo.
        const TArray<USceneComponent*> Children = AttachChildren;
        for (USceneComponent* Child : Children)
        {
            if (Child != nullptr && Child->AttachParent == this)
            {
                Child->UpdateComponentToWorld();
            }
        }
    }

    // --- Jerarquía --------------------------------------------------------------------------------

    bool USceneComponent::AttachToComponent(USceneComponent* Parent, EAttachmentRule Rule)
    {
        if (Parent == nullptr || Parent == this || !IsValid(Parent) || Parent->IsBeingDestroyed() || IsBeingDestroyed())
        {
            FARO_LOG(LogWorld, Warning, "No se puede enganchar {}: el padre no es válido.", GetName());
            return false;
        }
        if (Parent->IsAttachedTo(this))
        {
            FARO_LOG(LogWorld, Warning, "No se puede enganchar {} a {}: {} ya cuelga de {} y se formaría un ciclo.", GetName(),
                     Parent->GetName(), Parent->GetName(), GetName());
            return false;
        }
        if (AttachParent == Parent)
        {
            return true;
        }

        const FTransform OldWorld = ComponentToWorld;
        if (AttachParent != nullptr)
        {
            std::erase(AttachParent->AttachChildren, this);
        }
        AttachParent = Parent;
        Parent->AttachChildren.push_back(this);

        switch (Rule)
        {
        case EAttachmentRule::KeepRelative:
            UpdateComponentToWorld();
            break;
        case EAttachmentRule::KeepWorld:
            SetRelativeFromWorld(OldWorld);
            break;
        case EAttachmentRule::SnapToTarget:
            SetRelativeLocationAndRotation(FVector3::Zero, FRotator::Zero);
            break;
        }
        return true;
    }

    void USceneComponent::DetachFromComponent(EDetachmentRule Rule)
    {
        if (AttachParent == nullptr)
        {
            return;
        }
        const FTransform OldWorld = ComponentToWorld;
        std::erase(AttachParent->AttachChildren, this);
        AttachParent = nullptr;
        if (Rule == EDetachmentRule::KeepWorld)
        {
            SetRelativeTransform(OldWorld);
        }
        else
        {
            UpdateComponentToWorld();
        }
    }

    TArray<USceneComponent*> USceneComponent::GetChildrenComponents(bool bIncludeAllDescendants) const
    {
        TArray<USceneComponent*> Result;
        for (USceneComponent* Child : AttachChildren)
        {
            if (Child == nullptr)
            {
                continue;
            }
            Result.push_back(Child);
            if (bIncludeAllDescendants)
            {
                const TArray<USceneComponent*> Descendants = Child->GetChildrenComponents(true);
                Result.insert(Result.end(), Descendants.begin(), Descendants.end());
            }
        }
        return Result;
    }

    bool USceneComponent::IsAttachedTo(const USceneComponent* Other) const noexcept
    {
        if (Other == nullptr)
        {
            return false;
        }
        for (const USceneComponent* Current = AttachParent; Current != nullptr; Current = Current->AttachParent)
        {
            if (Current == Other)
            {
                return true;
            }
        }
        return false;
    }

    bool USceneComponent::IsVisibleInHierarchy() const noexcept
    {
        for (const USceneComponent* Current = this; Current != nullptr; Current = Current->AttachParent)
        {
            if (!Current->bVisible)
            {
                return false;
            }
        }
        return true;
    }

    void USceneComponent::OnRegister()
    {
        Super::OnRegister();
        UpdateComponentToWorld();
    }

    void USceneComponent::OnComponentDestroyed()
    {
        Super::OnComponentDestroyed();
        const AActor* Owner = GetOwner();
        // Los hijos de OTROS actores (un actor enganchado a este) se quedan donde están en el
        // mundo; los del mismo actor se destruyen con él y no hace falta tocarlos.
        const TArray<USceneComponent*> Children = AttachChildren;
        for (USceneComponent* Child : Children)
        {
            if (Child != nullptr && (Owner == nullptr || Child->GetOwner() != Owner || !Owner->IsBeingDestroyed()))
            {
                Child->DetachFromComponent(EDetachmentRule::KeepWorld);
            }
        }
        if (AttachParent != nullptr)
        {
            std::erase(AttachParent->AttachChildren, this);
            AttachParent = nullptr;
        }
    }

    void USceneComponent::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(AttachParent);
        Collector.AddReferencedObjects(AttachChildren);
        std::erase(AttachChildren, nullptr);
    }
}
