// Actor.cpp — AActor y ULevel (ver Actor.h y Level.h).
#include "GameFramework/Actor.h"

#include <algorithm>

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
        bBeingDestroyed = true;
        MarkPendingKill();
        return true;
    }

    void AActor::DispatchBeginPlay()
    {
        if (bHasBegunPlay || !bFinishedSpawning || bBeingDestroyed)
        {
            return;
        }
        bHasBegunPlay = true;
        BeginPlay();
    }

    void AActor::DispatchEndPlay(EEndPlayReason Reason)
    {
        if (!bHasBegunPlay)
        {
            return; // EndPlay solo empareja con un BeginPlay que sí ocurrió.
        }
        bHasBegunPlay = false;
        EndPlay(Reason);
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
