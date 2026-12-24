// ActorSnapshot.cpp — ver ActorSnapshot.h.
#include "Transactions/ActorSnapshot.h"

#include <algorithm>

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Serialization/BinarySerializer.h"

namespace Faro::Editor
{
    namespace
    {
        // dynamic_cast<void*>: dirección del objeto completo, la que espera la reflexión cuando se
        // le pasa la clase real.
        TArray<uint8> SaveProperties(const UObject& Object)
        {
            return FBinarySerializer::Save(Object.GetClass(), dynamic_cast<const void*>(&Object));
        }

        void LoadProperties(const TArray<uint8>& Data, UObject& Object)
        {
            FString Error;
            if (!FBinarySerializer::Load(Data, Object.GetClass(), dynamic_cast<void*>(&Object), nullptr, &Error))
            {
                FARO_LOG(LogObject, Error, "No se pudieron restaurar las propiedades de {}: {}", Object.GetName(), Error);
            }
        }

        // La reflexión escribe las variables a secas: quien tenga estado derivado lo rehace aquí.
        void NotifyProperties(UObject& Object, bool bSkipTransform)
        {
            for (const FProperty* Property : Object.GetClass().GetProperties())
            {
                const FName Name = Property->GetName();
                if (bSkipTransform && (Name == FName("Location") || Name == FName("Rotation") || Name == FName("Scale")))
                {
                    continue;
                }
                Object.PostEditChangeProperty(Name);
            }
        }

        USceneComponent* FindScene(const AActor& Actor, FName Name)
        {
            return Name.IsNone() ? nullptr : Cast<USceneComponent>(Actor.FindComponentByName(Name));
        }
    }

    FActorSnapshot FActorSnapshot::Capture(const AActor& Actor)
    {
        FActorSnapshot Result;
        Result.Class = &Actor.GetClass();
        Result.Name = Actor.GetName();
        Result.RootComponent = Actor.GetRootComponent() != nullptr ? Actor.GetRootComponent()->GetName() : FName();
        if (const AActor* Parent = Actor.GetAttachParentActor())
        {
            Result.ParentActor = Parent->GetName();
            Result.ParentComponent = Actor.GetRootComponent()->GetAttachParent()->GetName();
        }
        Result.Properties = SaveProperties(Actor);
        for (const UActorComponent* Component : Actor.GetComponents())
        {
            if (Component == nullptr || Component->IsBeingDestroyed())
            {
                continue;
            }
            FComponentSnapshot& Saved = Result.Components.emplace_back();
            Saved.Class = &Component->GetClass();
            Saved.Name = Component->GetName();
            Saved.Properties = SaveProperties(*Component);
            if (const auto* Scene = Cast<const USceneComponent>(Component))
            {
                const USceneComponent* Parent = Scene->GetAttachParent();
                Saved.AttachParent = Parent != nullptr && Parent->GetOwner() == &Actor ? Parent->GetName() : FName();
            }
        }
        return Result;
    }

    void FActorSnapshot::Restore(AActor& Actor) const
    {
        check(&Actor.GetClass() == Class);

        // 1. Que existan todos los componentes.
        for (const FComponentSnapshot& Saved : Components)
        {
            UActorComponent* Existing = Actor.FindComponentByName(Saved.Name);
            if (Existing == nullptr)
            {
                Actor.AddComponent(*Saved.Class, Saved.Name);
            }
        }
        // 2. La jerarquía. Primero la raíz: uno que sobre no se puede destruir mientras lo sea.
        Actor.SetRootComponent(FindScene(Actor, RootComponent));
        for (const FComponentSnapshot& Saved : Components)
        {
            USceneComponent* Scene = FindScene(Actor, Saved.Name);
            if (Scene == nullptr)
            {
                continue;
            }
            USceneComponent* Wanted = FindScene(Actor, Saved.AttachParent);
            USceneComponent* Current = Scene->GetAttachParent();
            if (Wanted != nullptr && Wanted != Current)
            {
                Scene->AttachToComponent(Wanted, EAttachmentRule::KeepRelative);
            }
            else if (Wanted == nullptr && Current != nullptr && Current->GetOwner() == &Actor)
            {
                Scene->DetachFromComponent(EDetachmentRule::KeepRelative);
            }
        }
        const TArray<UActorComponent*> Owned = Actor.GetComponents(); // copia: DestroyComponent cambia la lista
        for (UActorComponent* Component : Owned)
        {
            const bool bKeep = std::any_of(Components.begin(), Components.end(), [Component](const FComponentSnapshot& Saved) {
                return Saved.Name == Component->GetName();
            });
            if (!bKeep)
            {
                Component->DestroyComponent();
            }
        }
        // 3. Los valores. La transformación del actor es la de su raíz: la ponen los componentes.
        LoadProperties(Properties, Actor);
        NotifyProperties(Actor, true);
        for (const FComponentSnapshot& Saved : Components)
        {
            if (UActorComponent* Component = Actor.FindComponentByName(Saved.Name); Component != nullptr && &Component->GetClass() == Saved.Class)
            {
                LoadProperties(Saved.Properties, *Component);
                NotifyProperties(*Component, false);
            }
        }
        // 4. Mover la raíz recalculó Location, Rotation y Scale (la rotación, pasando por un
        // cuaternión): se vuelven a escribir para que queden idénticas y no solo muy parecidas.
        RestoreActorProperties(Actor);
    }

    void FActorSnapshot::RestoreActorProperties(AActor& Actor) const { LoadProperties(Properties, Actor); }
}
