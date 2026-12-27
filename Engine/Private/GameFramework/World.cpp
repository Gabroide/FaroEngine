// World.cpp — UWorld: niveles, actores y tick (ver World.h). Guardar/cargar en LevelSerialization.cpp.
#include "GameFramework/World.h"

#include "Profiler.h"
#include <algorithm>

#include "Assert.h"
#include "AudioEngine.h"
#include "Components/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "Object/GarbageCollector.h"

FARO_DEFINE_LOG_CATEGORY(LogWorld, Log);

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UWorld);

    namespace
    {
        constexpr ETickGroup TickGroupsInOrder[] = {ETickGroup::PrePhysics, ETickGroup::DuringPhysics,
                                                    ETickGroup::PostPhysics, ETickGroup::PostUpdateWork};
    }

    UWorld::UWorld() : PhysicsWorld(std::make_unique<Physics::FPhysicsWorld>()) {}
    UWorld::~UWorld() = default;

    UWorld* UWorld::CreateWorld(FName WorldName)
    {
        UWorld* World = NewObject<UWorld>(nullptr, WorldName);
        World->AddToRoot();
        World->PersistentLevel = NewObject<ULevel>(World, FName("Persistente"));
        World->PersistentLevel->bIsPersistent = true;
        FARO_LOG(LogWorld, Log, "Mundo {} creado.", World->GetName());
        return World;
    }

    void UWorld::DestroyWorld()
    {
        checkf(!bIsTicking, "No se puede destruir el mundo durante su tick.");
        const TArray<AActor*> Actors = GetAllActors();
        if (bHasBegunPlay)
        {
            for (AActor* Actor : Actors)
            {
                Actor->DispatchEndPlay(EEndPlayReason::EndPlayInWorld);
            }
            bHasBegunPlay = false;
        }
        for (AActor* Actor : Actors)
        {
            Actor->MarkActorAsGarbage();
        }
        if (PersistentLevel != nullptr)
        {
            PersistentLevel->MarkPendingKill();
        }
        for (ULevel* Level : SubLevels)
        {
            Level->MarkPendingKill();
        }
        TimerManager.ClearAllTimers();
        RemoveFromRoot();
        MarkPendingKill();
        FARO_LOG(LogWorld, Log, "Mundo {} destruido: {} actores se liberarán en la próxima recolección.", GetName(),
                 static_cast<int32>(Actors.size()));
    }

    // --- Juego -----------------------------------------------------------------------------------

    AGameStateBase* UWorld::GetGameState() const
    {
        return GameMode != nullptr ? GameMode->GetGameState() : nullptr;
    }

    APlayerController* UWorld::GetFirstPlayerController() const
    {
        if (GameMode == nullptr || GameMode->GetPlayers().empty())
        {
            return nullptr;
        }
        return GameMode->GetPlayers().front();
    }

    void UWorld::BeginPlay()
    {
        if (bHasBegunPlay)
        {
            return;
        }
        // El GameMode y lo que crea (estado, jugador, pawn) se crean ANTES de marcar el mundo
        // como jugando: así esperan, como el resto, y reciben su BeginPlay en el bucle de abajo.
        if (GameModeClass != nullptr && GameMode == nullptr)
        {
            if (!GameModeClass->IsChildOf(AGameModeBase::StaticClass()))
            {
                FARO_LOG(LogWorld, Error, "La clase de GameMode {} no deriva de AGameModeBase: el mundo juega sin GameMode.",
                         GameModeClass->GetName());
            }
            else
            {
                FActorSpawnParameters Parameters;
                Parameters.Name = "GameMode";
                GameMode = static_cast<AGameModeBase*>(SpawnActor(*GameModeClass, FVector3::Zero, FRotator::Zero, Parameters));
                if (GameMode != nullptr)
                {
                    GameMode->SetTransient(true);
                    GameMode->StartPlay();
                }
            }
        }
        bHasBegunPlay = true;
        // Copia: un BeginPlay puede crear actores (que reciben su BeginPlay al terminar de crearse).
        const TArray<AActor*> Actors = GetAllActors();
        for (AActor* Actor : Actors)
        {
            Actor->DispatchBeginPlay();
        }
        FARO_LOG(LogWorld, Log, "El mundo {} empieza a jugar con {} actores.", GetName(), static_cast<int32>(Actors.size()));
    }

    void UWorld::Tick(float DeltaSeconds)
    {
        if (!bHasBegunPlay)
        {
            return;
        }
        checkf(!bIsTicking, "UWorld::Tick reentrante.");
        checkf(!FGarbageCollector::IsCollecting(), "Tick del mundo durante una recolección.");
        FARO_PROFILE_SCOPE(EProfileTrack::Gameplay);
        bIsTicking = true;
        ++FrameNumber;

        // Los temporizadores van primero: lo que programan (o lo que desactivan) se ve ya en el
        // tick de los actores de este mismo fotograma.
        TimerManager.Tick(DeltaSeconds);

        // Instantánea del fotograma: los creados durante el tick empiezan en el siguiente. Se
        // copian también las listas de componentes por la misma razón.
        struct FTickEntry
        {
            AActor* Actor;
            TArray<UActorComponent*> Components;
        };
        TArray<FTickEntry> Snapshot;
        for (AActor* Actor : GetAllActors())
        {
            if (Actor->HasActorBegunPlay())
            {
                Snapshot.push_back({Actor, Actor->GetComponents()});
            }
        }

        for (const ETickGroup Group : TickGroupsInOrder)
        {
            if (Group == ETickGroup::PostUpdateWork)
            {
                // Con el personaje y la cámara ya movidos, y antes de que los sonidos calculen distancias.
                UpdateAudioListener();
            }
            for (const FTickEntry& Entry : Snapshot)
            {
                AActor* Actor = Entry.Actor;
                // Se vuelve a comprobar: un actor anterior del mismo fotograma pudo destruirlo,
                // pausarlo o cambiarlo de grupo. La memoria sigue siendo válida (el recolector no
                // corre durante el tick), solo cambia si le toca.
                if (Actor->IsPendingKill() || !Actor->HasActorBegunPlay())
                {
                    continue;
                }
                if (Actor->TickGroup == Group && Actor->IsActorTickEnabled())
                {
                    Actor->Tick(DeltaSeconds);
                }
                for (UActorComponent* Component : Entry.Components)
                {
                    if (Component != nullptr && Component->TickGroup == Group && !Component->IsPendingKill() &&
                        Component->HasBegunPlay() && Component->IsActive() && Component->IsComponentTickEnabled() &&
                        !Actor->IsPendingKill())
                    {
                        Component->DispatchTick(DeltaSeconds);
                    }
                }
            }
            FlushPendingActorRemovals();
            if (Group == ETickGroup::DuringPhysics)
            {
                // Las fuerzas de este fotograma ya están dadas; quien necesite el resultado va en PostPhysics.
                SimulatePhysics(DeltaSeconds);
                FlushPendingActorRemovals();
            }
        }

        bIsTicking = false;
        // Copia por si un EndPlay pidiera descargar otro subnivel (ya no se está en el tick).
        const TArray<ULevel*> Unloads = std::move(PendingLevelUnloads);
        PendingLevelUnloads.clear();
        for (ULevel* Level : Unloads)
        {
            DoUnloadSubLevel(Level);
        }
    }

    void UWorld::UpdateAudioListener() const
    {
        const APlayerController* const Player = GetFirstPlayerController();
        const UCameraComponent* const Camera = Player != nullptr ? Player->GetViewCamera() : nullptr;
        if (Camera != nullptr)
        {
            Audio::FAudioEngine::Get().SetListener({Camera->GetComponentLocation(), Camera->GetForwardVector(), Camera->GetUpVector()});
        }
    }

    void UWorld::SimulatePhysics(float DeltaSeconds)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Physics);
        PhysicsWorld->Simulate(DeltaSeconds);

        // Copias: mover un componente o atender un evento puede crear y destruir otros. La memoria de los
        // destruidos sigue siendo válida (el recolector no corre durante el tick), pero ya no tienen cuerpo.
        const TArray<UPrimitiveComponent*> Components = PhysicsComponents;
        for (UPrimitiveComponent* Component : Components)
        {
            if (Component->IsSimulatingPhysics())
            {
                Component->SyncFromPhysics();
            }
        }

        const auto Find = [this](Physics::FCollisionBodyId Id)
        {
            const Physics::FCollisionBodyDesc* Body = PhysicsWorld->GetCollisionWorld().FindBody(Id);
            return Body != nullptr ? static_cast<UPrimitiveComponent*>(Body->UserData) : nullptr;
        };
        const TArray<Physics::FHitEvent> Hits = PhysicsWorld->GetHitEvents();
        const TArray<Physics::FOverlapEvent> Overlaps = PhysicsWorld->GetOverlapEvents();
        for (const Physics::FOverlapEvent& Event : Overlaps)
        {
            UPrimitiveComponent* A = Find(Event.BodyA);
            UPrimitiveComponent* B = Find(Event.BodyB);
            if (A == nullptr || B == nullptr)
            {
                continue; // Un evento anterior quitó uno de los dos, y al quitarlo ya se avisó del final.
            }
            if (Event.bBegin)
            {
                UPrimitiveComponent::BeginOverlapBetween(*A, *B);
            }
            else
            {
                UPrimitiveComponent::EndOverlapBetween(*A, *B);
            }
        }
        for (const Physics::FHitEvent& Event : Hits)
        {
            if (UPrimitiveComponent *A = Find(Event.BodyA), *B = Find(Event.BodyB); A != nullptr && B != nullptr)
            {
                A->OnHit.Broadcast({A, B, Event.Position, -Event.Normal, Event.Impulse, Event.ApproachSpeed});
            }
            // Se vuelven a buscar: el primer aviso pudo destruir a cualquiera de los dos.
            if (UPrimitiveComponent *A = Find(Event.BodyA), *B = Find(Event.BodyB); A != nullptr && B != nullptr)
            {
                B->OnHit.Broadcast({B, A, Event.Position, Event.Normal, Event.Impulse, Event.ApproachSpeed});
            }
        }
    }

    // --- Actores ---------------------------------------------------------------------------------

    AActor* UWorld::SpawnActor(const UClass& Class, const FVector3& Location, const FRotator& Rotation,
                               const FActorSpawnParameters& Parameters)
    {
        AActor* Actor = SpawnActorDeferred(Class, Location, Rotation, Parameters);
        FinishSpawning(Actor);
        return Actor;
    }

    AActor* UWorld::SpawnActorDeferred(const UClass& Class, const FVector3& Location, const FRotator& Rotation,
                                       const FActorSpawnParameters& Parameters)
    {
        if (!Class.IsChildOf(AActor::StaticClass()))
        {
            FARO_LOG(LogWorld, Error, "No se puede crear un actor de la clase {}: no deriva de AActor.", Class.GetName());
            return nullptr;
        }
        ULevel* Level = Parameters.Level != nullptr ? Parameters.Level : PersistentLevel;
        if (Level == nullptr || Level->GetWorld() != this || Level->IsPendingKill())
        {
            FARO_LOG(LogWorld, Error, "No se puede crear un actor de la clase {}: el nivel no pertenece a este mundo.",
                     Class.GetName());
            return nullptr;
        }

        FName ActorName = Parameters.Name;
        if (!ActorName.IsNone() && Level->FindActor(ActorName) != nullptr)
        {
            // Nombres únicos dentro de un nivel: son lo que el usuario oye y lo que identifica al
            // actor en el archivo. Se cae al nombre generado en vez de fallar.
            FARO_LOG(LogWorld, Warning, "Ya hay un actor llamado {} en el nivel {}: se usará un nombre generado.", ActorName,
                     Level->GetName());
            ActorName = FName();
        }

        AActor* Actor = Cast<AActor>(NewObject(Class, Level, ActorName));
        if (Actor == nullptr)
        {
            return nullptr;
        }
        Actor->SetActorLocationAndRotation(Location, Rotation);
        Level->Actors.push_back(Actor);
        return Actor;
    }

    void UWorld::FinishSpawning(AActor* Actor)
    {
        if (Actor == nullptr || !Actor->IsSpawnDeferred())
        {
            return;
        }
        Actor->bFinishedSpawning = true;
        Actor->RegisterAllComponents();
        if (bHasBegunPlay)
        {
            Actor->DispatchBeginPlay();
        }
    }

    bool UWorld::DestroyActor(AActor* Actor)
    {
        if (Actor == nullptr || Actor->bBeingDestroyed)
        {
            return false;
        }
        // La bandera va primero: si EndPlay destruye a otros (o lo intenta consigo), no se repite.
        Actor->bBeingDestroyed = true;
        Actor->DispatchEndPlay(EEndPlayReason::Destroyed);
        Actor->MarkActorAsGarbage();
        if (bIsTicking)
        {
            PendingActorRemovals.push_back(Actor);
        }
        else if (ULevel* Level = Actor->GetLevel())
        {
            Level->RemoveActor(Actor);
        }
        return true;
    }

    void UWorld::FlushPendingActorRemovals()
    {
        for (AActor* Actor : PendingActorRemovals)
        {
            if (ULevel* Level = Actor->GetLevel())
            {
                Level->RemoveActor(Actor);
            }
        }
        PendingActorRemovals.clear();
    }

    TArray<AActor*> UWorld::GetAllActors() const
    {
        TArray<AActor*> Result;
        auto AddFrom = [&Result](const ULevel* Level)
        {
            if (Level == nullptr)
            {
                return;
            }
            for (AActor* Actor : Level->Actors)
            {
                if (Actor != nullptr && !Actor->IsPendingKill())
                {
                    Result.push_back(Actor);
                }
            }
        };
        AddFrom(PersistentLevel);
        for (const ULevel* Level : SubLevels)
        {
            AddFrom(Level);
        }
        return Result;
    }

    AActor* UWorld::FindActor(FName ActorName) const
    {
        if (PersistentLevel != nullptr)
        {
            if (AActor* Actor = PersistentLevel->FindActor(ActorName))
            {
                return Actor;
            }
        }
        for (const ULevel* Level : SubLevels)
        {
            if (AActor* Actor = Level->FindActor(ActorName))
            {
                return Actor;
            }
        }
        return nullptr;
    }

    // --- Niveles ---------------------------------------------------------------------------------

    ULevel* UWorld::FindLevel(FName LevelName) const
    {
        if (PersistentLevel != nullptr && PersistentLevel->GetName() == LevelName)
        {
            return PersistentLevel;
        }
        for (ULevel* Level : SubLevels)
        {
            if (Level->GetName() == LevelName && !Level->IsPendingKill())
            {
                return Level;
            }
        }
        return nullptr;
    }

    ULevel* UWorld::CreateSubLevel(FName LevelName)
    {
        if (LevelName.IsNone() || FindLevel(LevelName) != nullptr)
        {
            FARO_LOG(LogWorld, Warning, "No se puede crear el subnivel {}: falta el nombre o ya existe.", LevelName);
            return nullptr;
        }
        ULevel* Level = NewObject<ULevel>(this, LevelName);
        SubLevels.push_back(Level);
        return Level;
    }

    bool UWorld::UnloadSubLevel(FName LevelName)
    {
        ULevel* Level = FindLevel(LevelName);
        if (Level == nullptr || Level == PersistentLevel)
        {
            FARO_LOG(LogWorld, Warning, "No se puede descargar el subnivel {}: no está cargado o es el persistente.", LevelName);
            return false;
        }
        if (bIsTicking)
        {
            if (std::find(PendingLevelUnloads.begin(), PendingLevelUnloads.end(), Level) == PendingLevelUnloads.end())
            {
                PendingLevelUnloads.push_back(Level);
            }
            return true;
        }
        DoUnloadSubLevel(Level);
        return true;
    }

    void UWorld::DoUnloadSubLevel(ULevel* Level)
    {
        if (Level == nullptr || Level->IsPendingKill())
        {
            return;
        }
        const TArray<AActor*> Actors = Level->Actors;
        int32 NumUnloaded = 0;
        for (AActor* Actor : Actors)
        {
            if (Actor == nullptr || Actor->bBeingDestroyed)
            {
                continue;
            }
            Actor->bBeingDestroyed = true;
            Actor->DispatchEndPlay(EEndPlayReason::LevelUnloaded);
            Actor->MarkActorAsGarbage();
            ++NumUnloaded;
        }
        Level->Actors.clear();
        Level->MarkPendingKill();
        std::erase(SubLevels, Level);
        FARO_LOG(LogWorld, Log, "Subnivel {} descargado: {} actores.", Level->GetName(), NumUnloaded);
    }

    void UWorld::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(PersistentLevel);
        Collector.AddReferencedObjects(SubLevels);
        Collector.AddReferencedObject(GameMode);
        std::erase(SubLevels, nullptr);
    }
}
