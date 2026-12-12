// Actor.h — AActor: un objeto que vive en un nivel, tiene posición y participa en el juego.
//
// CICLO DE VIDA (lo gestiona UWorld; el código de juego solo redefine los virtuales):
//
//   SpawnActorDeferred ──► (ajustar propiedades) ──► FinishSpawning ──► BeginPlay ──► Tick... ──► EndPlay ──► (GC)
//   SpawnActor = SpawnActorDeferred + FinishSpawning en una sola llamada.
//
//  - Un actor "diferido" ya existe y está en su nivel, pero no juega ni hace tick: sirve para
//    configurarlo ANTES de que su BeginPlay lo vea (al cargar un nivel, las propiedades del JSON
//    se aplican en ese hueco).
//  - BeginPlay se llama cuando el actor terminó de crearse Y el mundo está jugando. Si el mundo
//    aún no empezó, espera a UWorld::BeginPlay.
//  - Tick(dt) se llama una vez por fotograma, dentro de su grupo de tick (ETickGroup). Un actor
//    creado durante un tick empieza a hacer tick en el fotograma siguiente.
//  - Destroy() llama a EndPlay en el acto, saca al actor de su nivel (al final del grupo de tick
//    en curso si se está haciendo tick) y lo marca para destruir; la memoria la libera el
//    recolector y las referencias fuertes que quedaran hacia él se ponen a nulo.
#pragma once

#include "Math/Rotator.h"
#include "Math/Transform.h"
#include "Math/Vector3.h"
#include "Object/Object.h"

namespace Faro
{
    class ULevel;
    class UWorld;

    // Grupos de tick, en el orden en que se ejecutan dentro de un fotograma. Cuando llegue la
    // física, PrePhysics irá antes de simular y PostPhysics después (como en Unreal).
    FARO_ENUM(ETickGroup, uint8, PrePhysics, DuringPhysics, PostPhysics, PostUpdateWork);

    // Por qué terminó el juego de un actor (EndPlay recibe el motivo).
    FARO_ENUM(EEndPlayReason, uint8, Destroyed, LevelUnloaded, EndPlayInWorld);

    [[nodiscard]] FText GetTickGroupDisplayName(ETickGroup Group);
    [[nodiscard]] FText GetEndPlayReasonDisplayName(EEndPlayReason Reason);

    class AActor : public UObject
    {
        FARO_CLASS(AActor, UObject)
    public:
        // --- Propiedades reflejadas (se guardan en el nivel) -------------------------------
        FARO_PROPERTY("Transformación", FVector3, Location, .Tooltip(FARO_TEXT("Actor", "Location.Tooltip", "Posición en centímetros.")));
        FARO_PROPERTY("Transformación", FRotator, Rotation, .Tooltip(FARO_TEXT("Actor", "Rotation.Tooltip", "Orientación en grados.")));
        FARO_PROPERTY("Transformación", FVector3, Scale, .Tooltip(FARO_TEXT("Actor", "Scale.Tooltip", "Escala en cada eje."))) = FVector3::One;
        FARO_PROPERTY("Tick", bool, bCanEverTick, .Tooltip(FARO_TEXT("Actor", "bCanEverTick.Tooltip", "Si es falso, el actor nunca hace tick."))) = true;
        FARO_PROPERTY("Tick", ETickGroup, TickGroup, .Tooltip(FARO_TEXT("Actor", "TickGroup.Tooltip", "Momento del fotograma en que hace tick."))) =
            ETickGroup::DuringPhysics;

        [[nodiscard]] ULevel* GetLevel() const;
        [[nodiscard]] UWorld* GetWorld() const;

        [[nodiscard]] FTransform GetActorTransform() const { return FTransform(Rotation, Location, Scale); }
        void SetActorLocationAndRotation(const FVector3& NewLocation, const FRotator& NewRotation)
        {
            Location = NewLocation;
            Rotation = NewRotation;
        }

        // Activa o pausa el tick sin destruir (además de bCanEverTick).
        void SetActorTickEnabled(bool bEnabled) noexcept { bTickEnabled = bEnabled; }
        [[nodiscard]] bool IsActorTickEnabled() const noexcept { return bCanEverTick && bTickEnabled; }

        [[nodiscard]] bool IsSpawnDeferred() const noexcept { return !bFinishedSpawning; }
        [[nodiscard]] bool HasActorBegunPlay() const noexcept { return bHasBegunPlay; }
        [[nodiscard]] bool IsBeingDestroyed() const noexcept { return bBeingDestroyed; }

        // Ver la cabecera. Devuelve falso si ya estaba destruyéndose.
        bool Destroy();

    protected:
        virtual void BeginPlay() {}
        virtual void Tick(float DeltaSeconds) { static_cast<void>(DeltaSeconds); }
        virtual void EndPlay(EEndPlayReason Reason) { static_cast<void>(Reason); }

    private:
        friend class UWorld;
        friend class ULevel;

        void DispatchBeginPlay();
        void DispatchEndPlay(EEndPlayReason Reason);

        bool bTickEnabled = true;
        bool bFinishedSpawning = false;
        bool bHasBegunPlay = false;
        bool bBeingDestroyed = false;
    };
}
