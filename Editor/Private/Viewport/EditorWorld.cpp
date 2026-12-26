// EditorWorld.cpp — mundo del editor y selección (ver EditorWorld.h).
#include "Viewport/EditorWorld.h"

#include <algorithm>

#include "Components/SceneComponent.h"
#include "Assets/AssetRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "Sound/SoundEdit.h"
#include "Transactions/ActorSnapshot.h"
#include "Viewport/CollisionView.h"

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
        Groups.clear();
        Folders.clear();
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
        for (AActor* Actor : GetVisibleActors())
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

    TArray<AActor*> FEditorWorld::GetVisibleActors() const
    {
        TArray<AActor*> Actors = GetAllActors();
        std::erase_if(Actors, [](const AActor* Actor) { return Actor->IsHiddenInEditor(); });
        return Actors;
    }

    TArray<AActor*> FEditorWorld::GetTopmost(const TArray<AActor*>& Actors)
    {
        TArray<AActor*> Result;
        for (AActor* Actor : Actors)
        {
            const bool bParentListed =
                std::any_of(Actors.begin(), Actors.end(), [Actor](const AActor* Other) { return Actor->IsAttachedToActor(Other); });
            if (!bParentListed)
            {
                Result.push_back(Actor);
            }
        }
        return Result;
    }

    size_t FEditorWorld::GetActorCount() const
    {
        return GetAllActors().size();
    }

    FString FEditorWorld::GetMeshPath(const AActor& Actor)
    {
        const auto* const Mesh = Actor.FindComponentByClass<UStaticMeshComponent>();
        return Mesh != nullptr ? Mesh->MeshPath : FString();
    }

    AActor* FEditorWorld::SpawnMeshActor(const FVector3& Location, const FString& MeshPath, const FString& NamePrefix)
    {
        if (World == nullptr)
        {
            return nullptr;
        }
        FActorSpawnParameters Parameters;
        Parameters.Name = MakeFreeName(NamePrefix);
        AActor* Actor = World->SpawnActorDeferred(AActor::StaticClass(), Location, FRotator::Zero, Parameters);
        if (Actor == nullptr)
        {
            return nullptr;
        }
        auto* Mesh = Actor->CreateDefaultSubobject<UStaticMeshComponent>("Malla");
        Mesh->SetMeshPath(MeshPath);
        Actor->SetRootComponent(Mesh);
        World->FinishSpawning(Actor);
        return Actor;
    }

    AActor* FEditorWorld::SpawnClassActor(const UClass& Class, const FVector3& Location)
    {
        if (World == nullptr || !Class.CanConstruct() || !Class.IsChildOf(AActor::StaticClass()))
        {
            return nullptr;
        }
        // Sin la A de los actores: es un prefijo del código, no parte del nombre.
        const std::string_view ClassName = Class.GetName().ToString().View();
        const bool bPrefix = ClassName.size() > 1 && ClassName[0] == 'A' && ClassName[1] >= 'A' && ClassName[1] <= 'Z';
        FActorSpawnParameters Parameters;
        Parameters.Name = MakeFreeName(FString(bPrefix ? ClassName.substr(1) : ClassName));
        return World->SpawnActor(Class, Location, FRotator::Zero, Parameters);
    }

    int32 FEditorWorld::DestroyActors(const TArray<AActor*>& Actors)
    {
        int32 Count = 0;
        for (AActor* Actor : Actors)
        {
            Selection.Remove(Actor);
            RemoveFromGroups(Actor);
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

    // Nombre legible y estable para anunciarlo: el primer "Faro_N" libre.
    FName FEditorWorld::MakeFreeName(const FString& Prefix) const
    {
        const TArray<AActor*> Actors = GetAllActors();
        for (int32 Number = 1;; ++Number)
        {
            const FString Text = FString::Printf("{}_{}", Prefix, Number);
            const FName Candidate(Text);
            // Tampoco el de la etiqueta de otro: se leerían dos actores iguales.
            if (World->FindActor(Candidate) == nullptr &&
                std::none_of(Actors.begin(), Actors.end(), [&Text](const AActor* Actor) { return Actor->GetActorLabel() == Text; }))
            {
                return Candidate;
            }
        }
    }

    TArray<AActor*> FEditorWorld::DuplicateActors(const TArray<AActor*>& Actors, const FVector3& Offset)
    {
        TArray<AActor*> Copies;
        TArray<AActor*> Sources; // fuente de cada copia creada (mismo índice)
        for (AActor* Source : Actors)
        {
            if (Source == nullptr)
            {
                continue;
            }
            FTransform Transform = Source->GetActorTransform();
            Transform.Translation = Transform.Translation + Offset;
            // Una clase del juego se copia entera, con sus propiedades: solo ella sabe qué la compone (11A).
            if (&Source->GetClass() != &AActor::StaticClass())
            {
                if (AActor* Copy = SpawnClassActor(Source->GetClass(), Transform.Translation))
                {
                    FActorSnapshot::Capture(*Source).Restore(*Copy);
                    Copy->ActorLabel = FString(); // el nombre visible no se repite
                    Copy->SetActorTransform(Transform);
                    Copies.push_back(Copy);
                    Sources.push_back(Source);
                }
                continue;
            }
            const FString MeshPath = GetMeshPath(*Source);
            const bool bAsset = MeshPath.EndsWith(AssetExtension);
            AActor* Copy = SpawnMeshActor(Transform.Translation, MeshPath,
                                          bAsset ? GetPathName(StripAssetExtension(MeshPath.View())) : FString("Faro"));
            if (Copy == nullptr)
            {
                continue;
            }
            Copy->SetActorTransform(Transform); // rotación exacta, sin pasar por ángulos
            CopyCollision(*Source, *Copy);
            CopyAudio(*Source, *Copy);
            Copies.push_back(Copy);
            Sources.push_back(Source);
        }
        for (size_t Index = 0; Index < Copies.size(); ++Index)
        {
            Copies[Index]->FolderPath = Sources[Index]->FolderPath;
            if (AActor* Parent = Sources[Index]->GetAttachParentActor())
            {
                const auto Found = std::find(Sources.begin(), Sources.end(), Parent);
                Copies[Index]->AttachToActor(Found != Sources.end() ? Copies[static_cast<size_t>(Found - Sources.begin())] : Parent,
                                             EAttachmentRule::KeepWorld);
            }
        }
        // Grupos copiados enteros: las copias de sus miembros forman un grupo nuevo.
        const size_t GroupCountBefore = Groups.size();
        for (size_t Group = 0; Group < GroupCountBefore; ++Group)
        {
            TArray<AActor*> NewMembers;
            for (const AActor* Member : Groups[Group])
            {
                const auto Found = std::find(Sources.begin(), Sources.end(), Member);
                if (Found == Sources.end())
                {
                    NewMembers.clear();
                    break;
                }
                NewMembers.push_back(Copies[static_cast<size_t>(Found - Sources.begin())]);
            }
            if (NewMembers.size() >= 2)
            {
                Groups.push_back(std::move(NewMembers));
            }
        }
        return Copies;
    }

    void FEditorWorld::RemoveFromGroups(const AActor* Actor)
    {
        for (TArray<AActor*>& Members : Groups)
        {
            Members.erase(std::remove(Members.begin(), Members.end(), Actor), Members.end());
        }
        // Un grupo de uno ya no agrupa nada.
        Groups.erase(std::remove_if(Groups.begin(), Groups.end(), [](const TArray<AActor*>& Members) { return Members.size() < 2; }),
                     Groups.end());
    }

    int32 FEditorWorld::GroupActors(const TArray<AActor*>& Actors)
    {
        TArray<AActor*> Members;
        for (AActor* Actor : Actors)
        {
            if (Actor != nullptr && std::find(Members.begin(), Members.end(), Actor) == Members.end())
            {
                Members.push_back(Actor);
            }
        }
        if (Members.size() < 2)
        {
            return 0;
        }
        for (const AActor* Actor : Members)
        {
            RemoveFromGroups(Actor);
        }
        Groups.push_back(Members);
        return static_cast<int32>(Members.size());
    }

    int32 FEditorWorld::UngroupActors(const TArray<AActor*>& Actors)
    {
        int32 Count = 0;
        for (const AActor* Actor : Actors)
        {
            const int32 Group = FindGroup(Actor);
            if (Group != INDEX_NONE)
            {
                Groups.erase(Groups.begin() + Group);
                ++Count;
            }
        }
        return Count;
    }

    int32 FEditorWorld::FindGroup(const AActor* Actor) const
    {
        for (size_t Group = 0; Group < Groups.size(); ++Group)
        {
            if (std::find(Groups[Group].begin(), Groups[Group].end(), Actor) != Groups[Group].end())
            {
                return static_cast<int32>(Group);
            }
        }
        return INDEX_NONE;
    }

    TArray<AActor*> FEditorWorld::ExpandToGroups(const TArray<AActor*>& Actors) const
    {
        TArray<AActor*> Result;
        const auto AddUnique = [&Result](AActor* Actor) {
            if (std::find(Result.begin(), Result.end(), Actor) == Result.end())
            {
                Result.push_back(Actor);
            }
        };
        for (AActor* Actor : Actors)
        {
            if (Actor == nullptr)
            {
                continue;
            }
            const int32 Group = FindGroup(Actor);
            if (Group != INDEX_NONE)
            {
                for (AActor* Member : Groups[static_cast<size_t>(Group)])
                {
                    if (Member != Actor)
                    {
                        AddUnique(Member);
                    }
                }
            }
            // El propio actor, después de su grupo: si ya estaba, se lleva al final.
            Result.erase(std::remove(Result.begin(), Result.end(), Actor), Result.end());
            Result.push_back(Actor);
        }
        return Result;
    }

    void FEditorWorld::ApplyClickWithGroups(AActor* Hit, bool bToggle)
    {
        if (bToggle && Hit != nullptr && Selection.Contains(Hit))
        {
            for (AActor* Member : ExpandToGroups({Hit}))
            {
                Selection.Remove(Member);
            }
            return;
        }
        if (bToggle)
        {
            TArray<AActor*> Current = Selection.Get();
            for (AActor* Member : ExpandToGroups({Hit}))
            {
                Current.erase(std::remove(Current.begin(), Current.end(), Member), Current.end());
                Current.push_back(Member);
            }
            Selection.Set(Current);
            return;
        }
        Selection.Set(Hit != nullptr ? ExpandToGroups({Hit}) : TArray<AActor*>{});
    }

    void FEditorWorld::ApplyBoxWithGroups(const TArray<AActor*>& Hits, bool bAdd)
    {
        Selection.ApplyBox(ExpandToGroups(Hits), bAdd);
    }

    void FEditorWorld::SelectWithGroup(AActor* Actor)
    {
        Selection.Set(Actor != nullptr ? ExpandToGroups({Actor}) : TArray<AActor*>{});
    }
}
