// TransactionHistory.cpp — ver TransactionHistory.h.
#include "Transactions/TransactionHistory.h"

#include <algorithm>

#include "Components/SceneComponent.h"
#include "EditorContext.h"
#include "GameFramework/Level.h"
#include "GameFramework/World.h"
#include "Viewport/EditorWorld.h"

namespace Faro::Editor
{
    FString MakeChangeLabel(const FText& Pattern, const TArray<AActor*>& Actors)
    {
        const FString Subject = Actors.size() == 1 ? Actors.front()->GetActorLabel()
                                                   : FormatText(FARO_TEXT("Editor", "HistVariosActores", "{} actores"), Actors.size());
        return FormatText(Pattern, Subject);
    }

    // --- Registrar -------------------------------------------------------------------------------

    void FTransactionHistory::Begin(FString Label, const TArray<AActor*>& Touched, FString MergeKey, bool bMerge)
    {
        if (Depth++ == 0)
        {
            PrepareAccess();
            Open = FTransaction{};
            Open.Label = std::move(Label);
            Open.MergeKey = std::move(MergeKey);
            Open.Before = CaptureScene();
            bMergeOpen = bMerge;
        }
        AddTouched(Touched);
    }

    void FTransactionHistory::AddTouched(const TArray<AActor*>& Touched)
    {
        for (const AActor* Actor : Touched)
        {
            if (Actor == nullptr)
            {
                continue;
            }
            const FName Name = Actor->GetName();
            const bool bKnown = std::any_of(Open.Changes.begin(), Open.Changes.end(),
                                            [Name](const FActorChange& Change) { return Change.Before->Name == Name; });
            // Creado dentro de esta misma transacción: lo detectará Finish como nuevo.
            const bool bExisted = std::find(Open.Before.Order.begin(), Open.Before.Order.end(), Name) != Open.Before.Order.end();
            if (!bKnown && bExisted)
            {
                Open.Changes.push_back({FActorSnapshot::Capture(*Actor), std::nullopt});
            }
            if (!bKnown)
            {
                AddTouched(Actor->GetAttachedActors());
            }
        }
    }

    void FTransactionHistory::SetLabel(FString Label)
    {
        if (Depth == 1)
        {
            Open.Label = std::move(Label);
        }
    }

    bool FTransactionHistory::Finish(FTransaction& Transaction) const
    {
        Transaction.After = CaptureScene();
        for (FActorChange& Change : Transaction.Changes)
        {
            const AActor* Actor = Find(Change.Before->Name);
            Change.After = Actor != nullptr ? std::optional(FActorSnapshot::Capture(*Actor)) : std::nullopt;
        }
        for (const FName Name : Transaction.After.Order)
        {
            if (std::find(Transaction.Before.Order.begin(), Transaction.Before.Order.end(), Name) == Transaction.Before.Order.end())
            {
                Transaction.Changes.push_back({std::nullopt, FActorSnapshot::Capture(*Find(Name))});
            }
        }
        std::erase_if(Transaction.Changes, [](const FActorChange& Change) { return Change.Before == Change.After; });
        return !Transaction.Changes.empty() || Transaction.Before.Order != Transaction.After.Order ||
               Transaction.Before.Groups != Transaction.After.Groups || Transaction.Before.Folders != Transaction.After.Folders;
    }

    bool FTransactionHistory::End()
    {
        if (Depth == 0 || --Depth > 0)
        {
            return false;
        }
        FTransaction Done = std::move(Open);
        Open = FTransaction{};
        if (!Finish(Done))
        {
            return false;
        }
        // Un cambio nuevo hace imposible rehacer los deshechos: partían de otro estado.
        const bool bHadRedo = Position < Num();
        Transactions.resize(static_cast<size_t>(Position));
        ++Revision;
        // Solo se amplía si el último es del mismo gesto Y sobre la misma selección.
        if (bMergeOpen && !bHadRedo && !Done.MergeKey.IsEmpty() && Position > 0 && Transactions.back().MergeKey == Done.MergeKey &&
            Transactions.back().After.Selection == Done.Before.Selection)
        {
            MergeIntoLast(std::move(Done));
            return true;
        }
        Transactions.push_back(std::move(Done));
        if (Transactions.size() > MaxTransactions)
        {
            Transactions.erase(Transactions.begin());
            bTruncated = true;
        }
        Position = Num();
        return true;
    }

    void FTransactionHistory::MergeIntoLast(FTransaction&& Newer)
    {
        FTransaction& Last = Transactions.back();
        for (FActorChange& Change : Newer.Changes)
        {
            const FName Name = Change.Before ? Change.Before->Name : Change.After->Name;
            const auto Found = std::find_if(Last.Changes.begin(), Last.Changes.end(), [Name](const FActorChange& Old) {
                return (Old.Before ? Old.Before->Name : Old.After->Name) == Name;
            });
            if (Found == Last.Changes.end())
            {
                Last.Changes.push_back(std::move(Change));
            }
            else
            {
                Found->After = std::move(Change.After);
            }
        }
        Last.After = std::move(Newer.After);
    }

    void FTransactionHistory::Cancel()
    {
        if (Depth == 0)
        {
            return;
        }
        Depth = 0;
        FTransaction Abandoned = std::move(Open);
        Open = FTransaction{};
        if (Finish(Abandoned))
        {
            Apply(Abandoned, false);
        }
    }

    // --- Recorrer --------------------------------------------------------------------------------

    bool FTransactionHistory::GoTo(int32 NewPosition)
    {
        if (IsOpen() || NewPosition < 0 || NewPosition > Num() || NewPosition == Position)
        {
            return false;
        }
        PrepareAccess();
        while (Position > NewPosition)
        {
            --Position;
            Apply(Transactions[static_cast<size_t>(Position)], false);
        }
        while (Position < NewPosition)
        {
            Apply(Transactions[static_cast<size_t>(Position)], true);
            ++Position;
        }
        ++Revision;
        return true;
    }

    void FTransactionHistory::Clear()
    {
        Transactions.clear();
        Open = FTransaction{};
        Position = 0;
        Depth = 0;
        bTruncated = false;
        ++Revision;
    }

    // --- Recargar el código del juego --------------------------------------------------------------

    bool FTransactionHistory::RemapClasses(FTransaction& Transaction, const FClassRemap& Remap)
    {
        bool bComplete = true;
        const auto Replace = [&](const UClass*& Class) {
            if (const auto Found = Remap.find(Class); Found != Remap.end())
            {
                Class = Found->second;
                bComplete = bComplete && Class != nullptr;
            }
        };
        for (FActorChange& Change : Transaction.Changes)
        {
            for (std::optional<FActorSnapshot>* Snapshot : {&Change.Before, &Change.After})
            {
                if (*Snapshot)
                {
                    Replace((*Snapshot)->Class);
                    for (FComponentSnapshot& Component : (*Snapshot)->Components)
                    {
                        Replace(Component.Class);
                    }
                }
            }
        }
        return bComplete;
    }

    int32 FTransactionHistory::RecreateAround(const TArray<AActor*>& Actors,
                                              const std::function<FClassRemap(const TArray<const UClass*>& Needed)>& Swap, bool& bOutCleared)
    {
        check(!IsOpen());
        PrepareAccess();
        // La misma fotografía que haría una transacción que los borrara, y para rehacerlos, deshacerla.
        Open = FTransaction{};
        Open.Before = CaptureScene();
        AddTouched(Actors);
        FTransaction Saved = std::move(Open);
        Open = FTransaction{};

        TArray<const UClass*> Needed;
        for (const FActorChange& Change : Saved.Changes)
        {
            Needed.push_back(Change.Before->Class);
            for (const FComponentSnapshot& Component : Change.Before->Components)
            {
                Needed.push_back(Component.Class);
            }
        }
        std::sort(Needed.begin(), Needed.end());
        Needed.erase(std::unique(Needed.begin(), Needed.end()), Needed.end());

        World.DestroyActors(Actors);
        const FClassRemap Remap = Swap(Needed);

        bOutCleared = false;
        for (FTransaction& Transaction : Transactions)
        {
            bOutCleared = !RemapClasses(Transaction, Remap) || bOutCleared;
        }
        if (bOutCleared)
        {
            Clear();
        }
        RemapClasses(Saved, Remap);
        const size_t Lost = std::erase_if(Saved.Changes, [](const FActorChange& Change) { return Change.Before->Class == nullptr; });
        for (FActorChange& Change : Saved.Changes)
        {
            std::erase_if(Change.Before->Components, [](const FComponentSnapshot& Component) { return Component.Class == nullptr; });
        }
        Apply(Saved, false);
        return static_cast<int32>(Lost);
    }

    AActor* FTransactionHistory::Find(FName Name) const
    {
        const UWorld* Level = World.GetWorld();
        return Level != nullptr ? Level->FindActor(Name) : nullptr;
    }

    FTransactionHistory::FSceneState FTransactionHistory::CaptureScene() const
    {
        const auto NamesOf = [](const TArray<AActor*>& Actors) {
            TArray<FName> Names;
            Names.reserve(Actors.size());
            for (const AActor* Actor : Actors)
            {
                Names.push_back(Actor->GetName());
            }
            return Names;
        };
        FSceneState State;
        State.Order = NamesOf(World.GetAllActors());
        State.Selection = NamesOf(World.GetSelection().Get());
        State.Folders = World.GetFolders();
        for (size_t Group = 0; Group < World.GetGroupCount(); ++Group)
        {
            State.Groups.push_back(NamesOf(World.GetGroupMembers(static_cast<int32>(Group))));
        }
        return State;
    }

    void FTransactionHistory::Apply(const FTransaction& Transaction, bool bAfter)
    {
        UWorld* Level = World.GetWorld();
        if (Level == nullptr)
        {
            return;
        }
        // 1. Primero se quita lo que sobra: así un nombre que cambió de dueño queda libre.
        TArray<AActor*> Doomed;
        for (const FActorChange& Change : Transaction.Changes)
        {
            const std::optional<FActorSnapshot>& Target = bAfter ? Change.After : Change.Before;
            const std::optional<FActorSnapshot>& Source = bAfter ? Change.Before : Change.After;
            if (Source && (!Target || Target->Class != Source->Class))
            {
                Doomed.push_back(Find(Source->Name));
            }
        }
        World.DestroyActors(Doomed);

        // 2. Crear los que faltan y dejar cada uno con sus valores.
        for (const FActorChange& Change : Transaction.Changes)
        {
            const std::optional<FActorSnapshot>& Target = bAfter ? Change.After : Change.Before;
            if (!Target)
            {
                continue;
            }
            AActor* Actor = Find(Target->Name);
            if (Actor == nullptr)
            {
                FActorSpawnParameters Parameters;
                Parameters.Name = Target->Name;
                Actor = Level->SpawnActorDeferred(*Target->Class, FVector3::Zero, FRotator::Zero, Parameters);
                if (Actor == nullptr)
                {
                    FARO_LOG(LogWorld, Error, "No se pudo volver a crear {} al recorrer el historial.", Target->Name);
                    continue;
                }
                // Antes de registrarse, para que sus componentes se activen ya con sus valores.
                Target->Restore(*Actor);
                Level->FinishSpawning(Actor);
            }
            Target->Restore(*Actor);
        }

        RestoreAttachments(Transaction, bAfter);

        // 3. Orden del nivel (un actor recreado estaría el último), grupos y selección.
        const FSceneState& State = bAfter ? Transaction.After : Transaction.Before;
        Level->GetPersistentLevel()->SortActors(State.Order);
        const auto ActorsOf = [this](const TArray<FName>& Names) {
            TArray<AActor*> Actors;
            for (const FName Name : Names)
            {
                if (AActor* Actor = Find(Name))
                {
                    Actors.push_back(Actor);
                }
            }
            return Actors;
        };
        TArray<TArray<AActor*>> Groups;
        for (const TArray<FName>& Names : State.Groups)
        {
            Groups.push_back(ActorsOf(Names));
        }
        World.SetGroups(std::move(Groups));
        World.SetFolders(State.Folders);
        World.GetSelection().Set(ActorsOf(State.Selection));
    }

    void FTransactionHistory::RestoreAttachments(const FTransaction& Transaction, bool bAfter) const
    {
        struct FWanted
        {
            const FActorSnapshot* Snapshot;
            AActor* Actor;
        };
        TArray<FWanted> Targets;
        for (const FActorChange& Change : Transaction.Changes)
        {
            const std::optional<FActorSnapshot>& Target = bAfter ? Change.After : Change.Before;
            if (AActor* Actor = Target ? Find(Target->Name) : nullptr; Actor != nullptr && Actor->GetRootComponent() != nullptr)
            {
                Targets.push_back({&*Target, Actor});
            }
        }
        // Primero se sueltan todos los que cambian de padre y después se enganchan: si A colgaba de B
        // y ahora B cuelga de A, hacerlo de uno en uno pasaría por un ciclo. KeepRelative siempre,
        // porque la transformación relativa ya es la de la instantánea.
        for (const FWanted& Target : Targets)
        {
            const AActor* Parent = Target.Actor->GetAttachParentActor();
            const bool bSame = Parent != nullptr && Parent->GetName() == Target.Snapshot->ParentActor &&
                               Target.Actor->GetRootComponent()->GetAttachParent()->GetName() == Target.Snapshot->ParentComponent;
            if (Parent != nullptr && !bSame)
            {
                Target.Actor->GetRootComponent()->DetachFromComponent(EDetachmentRule::KeepRelative);
            }
        }
        for (const FWanted& Target : Targets)
        {
            if (Target.Snapshot->ParentActor.IsNone() || Target.Actor->GetAttachParentActor() != nullptr)
            {
                continue;
            }
            const AActor* Parent = Find(Target.Snapshot->ParentActor);
            auto* Component = Parent != nullptr ? Cast<USceneComponent>(Parent->FindComponentByName(Target.Snapshot->ParentComponent)) : nullptr;
            if (Component == nullptr || !Target.Actor->AttachToComponent(Component, EAttachmentRule::KeepRelative))
            {
                FARO_LOG(LogWorld, Error, "No se pudo volver a enganchar {} a {} al recorrer el historial.", Target.Actor->GetName(),
                         Target.Snapshot->ParentActor);
            }
        }
        for (const FWanted& Target : Targets)
        {
            Target.Snapshot->RestoreActorProperties(*Target.Actor);
        }
    }
}
