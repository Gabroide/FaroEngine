// Actor.cpp — AActor y ULevel (ver Actor.h y Level.h).
#include "GameFramework/Actor.h"

#include <algorithm>

#include "Accessibility/GameAnnouncer.h"
#include "UI/Subtitles.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Level.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(AActor);
    FARO_IMPLEMENT_CLASS(ULevel);
    FARO_IMPLEMENT_ENUM(ETickGroup);
    FARO_IMPLEMENT_ENUM(EEndPlayReason);

    FText GetTickGroupDisplayName(ETickGroup Group)
    {
        switch (Group)
        {
        case ETickGroup::PrePhysics:
            return FARO_TEXT("Actor", "TickGroup.PrePhysics", "antes de la física");
        case ETickGroup::DuringPhysics:
            return FARO_TEXT("Actor", "TickGroup.DuringPhysics", "durante la física");
        case ETickGroup::PostPhysics:
            return FARO_TEXT("Actor", "TickGroup.PostPhysics", "después de la física");
        case ETickGroup::PostUpdateWork:
            return FARO_TEXT("Actor", "TickGroup.PostUpdateWork", "al final del fotograma");
        }
        return FText();
    }

    FText GetEndPlayReasonDisplayName(EEndPlayReason Reason)
    {
        switch (Reason)
        {
        case EEndPlayReason::Destroyed:
            return FARO_TEXT("Actor", "EndPlay.Destroyed", "destruido");
        case EEndPlayReason::LevelUnloaded:
            return FARO_TEXT("Actor", "EndPlay.LevelUnloaded", "su nivel se descargó");
        case EEndPlayReason::EndPlayInWorld:
            return FARO_TEXT("Actor", "EndPlay.EndPlayInWorld", "el mundo dejó de jugar");
        }
        return FText();
    }

    // --- AActor -----------------------------------------------------------------------------------

    ULevel* AActor::GetLevel() const
    {
        return dynamic_cast<ULevel*>(GetOuter());
    }

    UWorld* AActor::GetWorld() const
    {
        const ULevel* Level = GetLevel();
        return Level != nullptr ? Level->GetWorld() : nullptr;
    }

    // --- Transformación ---------------------------------------------------------------------------

    FTransform AActor::GetActorTransform() const
    {
        return RootComponent != nullptr ? RootComponent->GetComponentTransform() : FTransform(Rotation, Location, Scale);
    }

    FVector3 AActor::GetActorLocation() const
    {
        return RootComponent != nullptr ? RootComponent->GetComponentLocation() : Location;
    }

    FRotator AActor::GetActorRotation() const
    {
        return RootComponent != nullptr ? RootComponent->GetComponentRotation() : Rotation;
    }

    FVector3 AActor::GetActorScale3D() const
    {
        return RootComponent != nullptr ? RootComponent->GetComponentScale() : Scale;
    }

    FVector3 AActor::GetActorForwardVector() const
    {
        return GetActorTransform().Rotation.GetAxisX();
    }

    void AActor::SetActorLocation(const FVector3& NewLocation)
    {
        Location = NewLocation;
        if (RootComponent != nullptr)
        {
            RootComponent->SetWorldLocation(NewLocation);
        }
    }

    void AActor::SetActorRotation(const FRotator& NewRotation)
    {
        Rotation = NewRotation;
        if (RootComponent != nullptr)
        {
            RootComponent->SetWorldRotation(NewRotation);
        }
    }

    void AActor::SetActorScale3D(const FVector3& NewScale)
    {
        Scale = NewScale;
        if (RootComponent != nullptr)
        {
            FTransform World = RootComponent->GetComponentTransform();
            World.Scale3D = NewScale;
            RootComponent->SetWorldTransform(World);
        }
    }

    void AActor::SetActorLocationAndRotation(const FVector3& NewLocation, const FRotator& NewRotation)
    {
        Location = NewLocation;
        Rotation = NewRotation;
        if (RootComponent != nullptr)
        {
            RootComponent->SetWorldLocationAndRotation(NewLocation, NewRotation);
        }
    }

    void AActor::SetActorTransform(const FTransform& NewTransform)
    {
        Location = NewTransform.Translation;
        Rotation = NewTransform.Rotation.Rotator();
        Scale = NewTransform.Scale3D;
        if (RootComponent != nullptr)
        {
            RootComponent->SetWorldTransform(NewTransform);
        }
    }

    void AActor::PostEditChangeProperty(FName PropertyName)
    {
        Super::PostEditChangeProperty(PropertyName);
        // Copias: los Set... sincronizan estas mismas variables mientras se ejecutan.
        if (PropertyName == FName("Location"))
        {
            const FVector3 NewLocation = Location;
            SetActorLocation(NewLocation);
        }
        else if (PropertyName == FName("Rotation"))
        {
            const FRotator NewRotation = Rotation;
            SetActorRotation(NewRotation);
        }
        else if (PropertyName == FName("Scale"))
        {
            const FVector3 NewScale = Scale;
            SetActorScale3D(NewScale);
        }
    }

    void AActor::SyncPropertiesFromRoot()
    {
        const FTransform& World = RootComponent->GetComponentTransform();
        Location = World.Translation;
        Rotation = World.Rotation.Rotator();
        Scale = World.Scale3D;
    }

    // --- Componentes -----------------------------------------------------------------------------

    void AActor::AddOwnedComponent(UActorComponent* Component)
    {
        check(Component != nullptr && Component->GetOuter() == this);
        OwnedComponents.push_back(Component);
        // El primer componente de escena se convierte en la raíz si aún no hay ninguna: es lo
        // que se espera casi siempre y evita actores "sin posición" por olvido.
        if (RootComponent == nullptr)
        {
            if (USceneComponent* Scene = Cast<USceneComponent>(Component))
            {
                SetRootComponent(Scene);
            }
        }
        if (bFinishedSpawning && !bBeingDestroyed)
        {
            if (USceneComponent* Scene = Cast<USceneComponent>(Component); Scene != nullptr && Scene != RootComponent &&
                                                                         Scene->GetAttachParent() == nullptr)
            {
                // Añadido en juego sin padre: se engancha a la raíz para moverse con el actor.
                Scene->AttachToComponent(RootComponent, EAttachmentRule::KeepRelative);
            }
            Component->RegisterComponent();
            if (bHasBegunPlay)
            {
                Component->DispatchBeginPlay();
            }
        }
    }

    UActorComponent* AActor::AddComponent(const UClass& ComponentClass, FName ComponentName)
    {
        if (!ComponentClass.IsChildOf(UActorComponent::StaticClass()))
        {
            FARO_LOG(LogWorld, Error, "No se puede añadir un componente de la clase {} a {}: no deriva de UActorComponent.",
                     ComponentClass.GetName(), GetName());
            return nullptr;
        }
        if (!ComponentName.IsNone() && FindComponentByName(ComponentName) != nullptr)
        {
            FARO_LOG(LogWorld, Warning, "{} ya tiene un componente llamado {}: se usará un nombre generado.", GetName(), ComponentName);
            ComponentName = FName();
        }
        UActorComponent* Component = Cast<UActorComponent>(NewObject(ComponentClass, this, ComponentName));
        if (Component != nullptr)
        {
            AddOwnedComponent(Component);
        }
        return Component;
    }

    void AActor::RemoveOwnedComponent(UActorComponent* Component)
    {
        std::erase(OwnedComponents, Component);
        if (static_cast<UActorComponent*>(RootComponent) == Component)
        {
            RootComponent = nullptr;
        }
    }

    bool AActor::SetRootComponent(USceneComponent* NewRoot)
    {
        if (NewRoot != nullptr && NewRoot->GetOwner() != this)
        {
            FARO_LOG(LogWorld, Warning, "{} no puede usar {} como raíz: el componente es de otro actor.", GetName(), NewRoot->GetName());
            return false;
        }
        if (NewRoot == RootComponent)
        {
            return true;
        }
        USceneComponent* OldRoot = RootComponent;
        RootComponent = NewRoot;
        if (NewRoot != nullptr)
        {
            // La nueva raíz no cuelga de nadie del propio actor y ocupa el sitio del actor; la
            // antigua pasa a colgar de ella para no quedarse suelta.
            if (NewRoot->GetAttachParent() != nullptr && NewRoot->GetAttachParent()->GetOwner() == this)
            {
                NewRoot->DetachFromComponent(EDetachmentRule::KeepRelative);
            }
            NewRoot->SetWorldTransform(FTransform(Rotation, Location, Scale));
            if (OldRoot != nullptr && !OldRoot->IsBeingDestroyed() && !OldRoot->IsAttachedTo(NewRoot))
            {
                OldRoot->AttachToComponent(NewRoot, EAttachmentRule::KeepWorld);
            }
        }
        return true;
    }

    UActorComponent* AActor::FindComponentByClass(const UClass& ComponentClass) const
    {
        for (UActorComponent* Component : OwnedComponents)
        {
            if (Component != nullptr && !Component->IsBeingDestroyed() && Component->IsA(ComponentClass))
            {
                return Component;
            }
        }
        return nullptr;
    }

    UActorComponent* AActor::FindComponentByName(FName ComponentName) const
    {
        for (UActorComponent* Component : OwnedComponents)
        {
            if (Component != nullptr && !Component->IsBeingDestroyed() && Component->GetName() == ComponentName)
            {
                return Component;
            }
        }
        return nullptr;
    }

    bool AActor::AttachToComponent(USceneComponent* Parent, EAttachmentRule Rule)
    {
        if (RootComponent == nullptr || Parent == nullptr)
        {
            FARO_LOG(LogWorld, Warning, "No se puede enganchar {}: le falta componente raíz o el padre no existe.", GetName());
            return false;
        }
        if (Parent->GetOwner() == this)
        {
            FARO_LOG(LogWorld, Warning, "No se puede enganchar {} a uno de sus propios componentes.", GetName());
            return false;
        }
        return RootComponent->AttachToComponent(Parent, Rule);
    }

    bool AActor::AttachToActor(AActor* ParentActor, EAttachmentRule Rule)
    {
        return ParentActor != nullptr && AttachToComponent(ParentActor->GetRootComponent(), Rule);
    }

    void AActor::DetachFromActor()
    {
        if (RootComponent != nullptr)
        {
            RootComponent->DetachFromComponent(EDetachmentRule::KeepWorld);
        }
    }

    AActor* AActor::GetAttachParentActor() const
    {
        const USceneComponent* Parent = RootComponent != nullptr ? RootComponent->GetAttachParent() : nullptr;
        AActor* Owner = Parent != nullptr ? Parent->GetOwner() : nullptr;
        return Owner != this ? Owner : nullptr;
    }

    TArray<AActor*> AActor::GetAttachedActors() const
    {
        TArray<AActor*> Result;
        for (const UActorComponent* Component : OwnedComponents)
        {
            const USceneComponent* Scene = Cast<const USceneComponent>(Component);
            if (Scene == nullptr)
            {
                continue;
            }
            for (const USceneComponent* Child : Scene->GetChildrenComponents(false))
            {
                AActor* Owner = Child->GetOwner();
                if (Owner != nullptr && Owner != this && Owner->RootComponent == Child && !Owner->IsBeingDestroyed())
                {
                    Result.push_back(Owner);
                }
            }
        }
        return Result;
    }

    bool AActor::IsAttachedToActor(const AActor* Other) const
    {
        for (const AActor* Parent = GetAttachParentActor(); Parent != nullptr; Parent = Parent->GetAttachParentActor())
        {
            if (Parent == Other)
            {
                return true;
            }
        }
        return false;
    }

    // --- Organización en el editor -----------------------------------------------------------------

    FString AActor::GetActorLabel() const
    {
        return ActorLabel.IsEmpty() ? GetName().ToString() : ActorLabel;
    }

    bool AActor::IsHiddenInEditor() const
    {
        for (const AActor* Actor = this; Actor != nullptr; Actor = Actor->GetAttachParentActor())
        {
            if (Actor->bHiddenInEditor)
            {
                return true;
            }
        }
        return false;
    }

    void AActor::RegisterAllComponents()
    {
        // 1. La raíz recibe la transformación del actor (pudo cambiar en el hueco del spawn diferido).
        if (RootComponent != nullptr && RootComponent->GetAttachParent() == nullptr)
        {
            RootComponent->SetRelativeTransform(FTransform(Rotation, Location, Scale));
        }
        // 2. Recalcular cada subárbol desde su cima (las relativas pudieron cargarse del JSON).
        const TArray<UActorComponent*> Components = OwnedComponents;
        for (UActorComponent* Component : Components)
        {
            USceneComponent* Scene = Cast<USceneComponent>(Component);
            if (Scene != nullptr && (Scene->GetAttachParent() == nullptr || Scene->GetAttachParent()->GetOwner() != this))
            {
                Scene->UpdateComponentToWorld();
            }
        }
        // 3. Registrar.
        for (UActorComponent* Component : Components)
        {
            if (Component != nullptr)
            {
                Component->RegisterComponent();
            }
        }
    }

    void AActor::MarkActorAsGarbage()
    {
        bBeingDestroyed = true;
        const TArray<UActorComponent*> Components = OwnedComponents;
        for (UActorComponent* Component : Components)
        {
            if (Component != nullptr)
            {
                Component->MarkComponentAsGarbage();
            }
        }
        MarkPendingKill();
    }

    void AActor::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObjects(OwnedComponents);
        std::erase(OwnedComponents, nullptr);
        Collector.AddReferencedObject(RootComponent);
    }

    // --- Vida ------------------------------------------------------------------------------------

    EDynamicEventMatch AActor::MatchDynamicEvent(FName EventName, std::span<const EPropertyType> ParameterTypes) const
    {
        for (const UActorComponent* Component : OwnedComponents)
        {
            const EDynamicEventMatch Match =
                Component != nullptr ? Component->MatchDynamicEvent(EventName, ParameterTypes) : EDynamicEventMatch::NotFound;
            if (Match != EDynamicEventMatch::NotFound)
            {
                return Match;
            }
        }
        return EDynamicEventMatch::NotFound;
    }

    bool AActor::InvokeDynamicEvent(FName EventName, std::span<const FValue> Arguments)
    {
        const TArray<UActorComponent*> Components = OwnedComponents; // El evento puede añadir o quitar componentes.
        for (UActorComponent* Component : Components)
        {
            if (Component != nullptr && Component->InvokeDynamicEvent(EventName, Arguments))
            {
                return true;
            }
        }
        return false;
    }

    void AActor::AnnounceToPlayer(const FString& Message, bool bInterrupt)
    {
        Faro::AnnounceToPlayer(Message, {.bInterrupt = bInterrupt});
    }

    void AActor::ShowSubtitle(const FString& Speaker, const FString& Text, bool bSound)
    {
        Faro::ShowSubtitle({.Speaker = Speaker, .Text = Text, .Location = GetActorLocation(), .bSound = bSound});
    }

    bool AActor::Destroy()
    {
        if (UWorld* World = GetWorld())
        {
            return World->DestroyActor(this);
        }
        // Actor suelto (sin mundo): no hay EndPlay que llamar, solo marcarlo.
        if (bBeingDestroyed)
        {
            return false;
        }
        MarkActorAsGarbage();
        return true;
    }

    void AActor::DispatchBeginPlay()
    {
        if (bHasBegunPlay || !bFinishedSpawning || bBeingDestroyed)
        {
            return;
        }
        bHasBegunPlay = true;
        // Los componentes primero: el BeginPlay del actor los encuentra ya jugando.
        const TArray<UActorComponent*> Components = OwnedComponents;
        for (UActorComponent* Component : Components)
        {
            if (Component != nullptr)
            {
                Component->DispatchBeginPlay();
            }
        }
        if (!bBeingDestroyed)
        {
            BeginPlay();
        }
    }

    void AActor::DispatchEndPlay(EEndPlayReason Reason)
    {
        if (!bHasBegunPlay)
        {
            return; // EndPlay solo empareja con un BeginPlay que sí ocurrió.
        }
        bHasBegunPlay = false;
        EndPlay(Reason);
        // Los componentes después: el EndPlay del actor aún puede usarlos.
        const TArray<UActorComponent*> Components = OwnedComponents;
        for (UActorComponent* Component : Components)
        {
            if (Component != nullptr)
            {
                Component->DispatchEndPlay(Reason);
            }
        }
    }

    // --- ULevel -----------------------------------------------------------------------------------

    UWorld* ULevel::GetWorld() const
    {
        return dynamic_cast<UWorld*>(GetOuter());
    }

    AActor* ULevel::FindActor(FName ActorName) const
    {
        for (AActor* Actor : Actors)
        {
            if (Actor != nullptr && !Actor->IsPendingKill() && Actor->GetName() == ActorName)
            {
                return Actor;
            }
        }
        return nullptr;
    }

    void ULevel::SortActors(const TArray<FName>& Names)
    {
        std::unordered_map<FName, size_t> Ranks;
        for (size_t Index = 0; Index < Names.size(); ++Index)
        {
            Ranks.emplace(Names[Index], Index);
        }
        const auto RankOf = [&Ranks](const AActor* Actor) {
            const auto Found = Actor != nullptr ? Ranks.find(Actor->GetName()) : Ranks.end();
            return Found != Ranks.end() ? Found->second : Ranks.size();
        };
        std::stable_sort(Actors.begin(), Actors.end(), [&RankOf](const AActor* A, const AActor* B) { return RankOf(A) < RankOf(B); });
    }

    void ULevel::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObjects(Actors);
        // Los actores destruidos que aún estuvieran en la lista quedan a nulo: se compacta.
        std::erase(Actors, nullptr);
    }

    void ULevel::RemoveActor(AActor* Actor)
    {
        std::erase(Actors, Actor);
    }
}
