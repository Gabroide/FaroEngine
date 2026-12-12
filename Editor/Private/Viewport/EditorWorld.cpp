// EditorWorld.cpp — mundo del editor y selección (ver EditorWorld.h).
#include "Viewport/EditorWorld.h"

#include <algorithm>

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"

namespace Faro::Editor
{
    // --- Selección -------------------------------------------------------------------------------
    bool FEditorSelection::Contains(const AActor* Actor) const noexcept
    {
        return std::find(Actors.begin(), Actors.end(), Actor) != Actors.end();
    }

    void FEditorSelection::Set(const TArray<AActor*>& NewActors)
    {
        Actors.clear();
        for (AActor* Actor : NewActors)
        {
            if (Actor != nullptr && !Contains(Actor))
            {
                Actors.push_back(Actor);
            }
        }
    }

    void FEditorSelection::Toggle(AActor* Actor)
    {
        if (Actor == nullptr)
        {
            return;
        }
        if (Contains(Actor))
        {
            Remove(Actor);
        }
        else
        {
            Actors.push_back(Actor);
        }
    }

    void FEditorSelection::Remove(const AActor* Actor)
    {
        Actors.erase(std::remove(Actors.begin(), Actors.end(), Actor), Actors.end());
    }

    void FEditorSelection::ApplyClick(AActor* Hit, bool bToggle)
    {
        if (bToggle)
        {
            Toggle(Hit);
        }
        else if (Hit == nullptr)
        {
            Clear();
        }
        else
        {
            Set({Hit});
        }
    }

    void FEditorSelection::ApplyBox(const TArray<AActor*>& Hits, bool bAdd)
    {
        if (!bAdd)
        {
            Set(Hits);
            return;
        }
        for (AActor* Actor : Hits)
        {
            if (Actor != nullptr && !Contains(Actor))
            {
                Actors.push_back(Actor);
            }
        }
    }

    // --- Mundo -----------------------------------------------------------------------------------
    bool FEditorWorld::Initialize(float Spacing, int32 SampleCount)
    {
        Shutdown();
        World = UWorld::CreateWorld("MundoDelEditor");
        if (World == nullptr)
        {
            return false;
        }
        const float First = -0.5f * Spacing * static_cast<float>(SampleCount - 1);
        for (int32 Index = 0; Index < SampleCount; ++Index)
        {
            SpawnMeshActor({0.0f, First + Spacing * static_cast<float>(Index), 0.0f});
        }
        return true;
    }

    void FEditorWorld::Shutdown()
    {
        Selection.Clear();
        if (World != nullptr)
        {
            World->DestroyWorld();
            World = nullptr;
            FGarbageCollector::Collect();
        }
    }

    void FEditorWorld::GatherMeshes(TArray<AActor*>& OutActors, TArray<FMatrix44>& OutWorlds) const
    {
        OutActors.clear();
        OutWorlds.clear();
        if (World == nullptr)
        {
            return;
        }
        for (AActor* Actor : World->GetAllActors())
        {
            if (const auto* Mesh = Actor->FindComponentByClass<UStaticMeshComponent>())
            {
                OutActors.push_back(Actor);
                OutWorlds.push_back(Mesh->GetComponentTransform().ToMatrixWithScale());
            }
        }
    }

    TArray<AActor*> FEditorWorld::GetAllActors() const
    {
        return World != nullptr ? World->GetAllActors() : TArray<AActor*>{};
    }

    size_t FEditorWorld::GetActorCount() const
    {
        return GetAllActors().size();
    }

    AActor* FEditorWorld::SpawnMeshActor(const FVector3& Location)
    {
        if (World == nullptr)
        {
            return nullptr;
        }
        // Nombre legible y estable para anunciarlo: el primer "Faro_N" libre.
        FActorSpawnParameters Parameters;
        for (int32 Number = 1;; ++Number)
        {
            const FName Candidate(FString::Printf("Faro_{}", Number));
            if (World->FindActor(Candidate) == nullptr)
            {
                Parameters.Name = Candidate;
                break;
            }
        }
        AActor* Actor = World->SpawnActorDeferred(AActor::StaticClass(), Location, FRotator::Zero, Parameters);
        if (Actor == nullptr)
        {
            return nullptr;
        }
        auto* Mesh = Actor->CreateDefaultSubobject<UStaticMeshComponent>("Malla");
        Mesh->SetMeshPath(SampleMeshPath);
        Actor->SetRootComponent(Mesh);
        World->FinishSpawning(Actor);
        return Actor;
    }

    int32 FEditorWorld::DestroyActors(const TArray<AActor*>& Actors)
    {
        int32 Count = 0;
        for (AActor* Actor : Actors)
        {
            Selection.Remove(Actor);
            if (Actor != nullptr && Actor->Destroy())
            {
                ++Count;
            }
        }
        if (Count > 0)
        {
            FGarbageCollector::Collect();
        }
        return Count;
    }
}
