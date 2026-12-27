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
//
// COMPONENTES (Components/ActorComponent.h): un actor se compone de piezas. Se crean en el
// constructor con CreateDefaultSubobject<T>("Nombre") o más tarde con AddComponent. Si el actor tiene
// componente raíz (RootComponent), SU transformación es la del actor: GetActorLocation la lee de la
// raíz y SetActorLocation la mueve (con todo lo enganchado). Las propiedades Location/Rotation/Scale
// se mantienen sincronizadas con la raíz (son las que se guardan en el nivel); si se escriben a mano
// en un actor diferido, FinishSpawning las aplica a la raíz.
#pragma once

#include <concepts>

#include "Containers/Array.h"

#include "Math/Rotator.h"
#include "Math/Transform.h"
#include "Math/Vector3.h"
#include "Object/Object.h"
#include "PropertyUnits.h"

namespace Faro
{
    class ULevel;
    class UWorld;
    class UActorComponent;
    class USceneComponent;
    enum class EAttachmentRule : uint8;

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
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AActor", "actor"),
                           FARO_TEXT("Tipos", "AActor.Description",
                                     "Objeto que vive en un nivel, tiene posición y se compone de componentes."))
    public:
        // --- Propiedades reflejadas (se guardan en el nivel) -------------------------------
        FARO_PROPERTY("Transformación", FVector3, Location, .Units(PropertyUnits::Centimeters()).Step(10)
                      .Tooltip(FARO_TEXT("Actor", "Location.Tooltip", "Posición en centímetros.")));
        FARO_PROPERTY("Transformación", FRotator, Rotation, .Units(PropertyUnits::Degrees()).Step(5)
                      .Tooltip(FARO_TEXT("Actor", "Rotation.Tooltip", "Orientación en grados.")));
        FARO_PROPERTY("Transformación", FVector3, Scale, .Min(0.01).Step(0.1)
                      .Tooltip(FARO_TEXT("Actor", "Scale.Tooltip", "Escala en cada eje."))) = FVector3::One;
        FARO_PROPERTY("Tick", bool, bCanEverTick, .Tooltip(FARO_TEXT("Actor", "bCanEverTick.Tooltip", "Si es falso, el actor nunca hace tick."))) = true;
        FARO_PROPERTY("Tick", ETickGroup, TickGroup, .Tooltip(FARO_TEXT("Actor", "TickGroup.Tooltip", "Momento del fotograma en que hace tick."))) =
            ETickGroup::DuringPhysics;

        // --- Organización en el editor (07C) ----------------------------------------------------
        // Solo las usa el editor (World Outliner); al jugar no tienen efecto. Se guardan con el nivel.
        //
        // La etiqueta es el nombre que ve y oye la persona. GetName() es la identidad interna (la usan
        // el historial y las búsquedas) y no cambia al renombrar: si lo hiciera, los pasos anteriores
        // del historial dejarían de encontrar al actor.
        FARO_PROPERTY("Organización", FString, ActorLabel, .HideInDetails());
        // "Puerto/Muelle"; vacía = fuera de carpetas. No se usa si el actor cuelga de otro.
        FARO_PROPERTY("Organización", FString, FolderPath, .HideInDetails());
        FARO_PROPERTY("Organización", bool, bHiddenInEditor, .HideInDetails()) = false;
        FARO_PROPERTY("Organización", bool, bLockedInEditor, .HideInDetails()) = false;

        // La etiqueta o, si no tiene, el nombre interno.
        [[nodiscard]] FString GetActorLabel() const;
        // Oculto por sí mismo o porque lo está un actor del que cuelga.
        [[nodiscard]] bool IsHiddenInEditor() const;

        [[nodiscard]] ULevel* GetLevel() const;
        [[nodiscard]] UWorld* GetWorld() const;

        // --- Transformación (la de la raíz si la hay; ver la cabecera) -------------------------
        [[nodiscard]] FTransform GetActorTransform() const;
        // Las FARO_FUNCTION son las que puede llamar un grafo (11B).
        FARO_FUNCTION("Transformación", GetActorLocation)
        [[nodiscard]] FVector3 GetActorLocation() const;
        FARO_FUNCTION("Transformación", GetActorRotation)
        [[nodiscard]] FRotator GetActorRotation() const;
        [[nodiscard]] FVector3 GetActorScale3D() const;
        [[nodiscard]] FVector3 GetActorForwardVector() const;
        FARO_FUNCTION("Transformación", SetActorLocation, .Params({"NewLocation"}))
        void SetActorLocation(const FVector3& NewLocation);
        FARO_FUNCTION("Transformación", SetActorRotation, .Params({"NewRotation"}))
        void SetActorRotation(const FRotator& NewRotation);
        void SetActorScale3D(const FVector3& NewScale);
        void SetActorLocationAndRotation(const FVector3& NewLocation, const FRotator& NewRotation);
        void SetActorTransform(const FTransform& NewTransform);

        // --- Componentes ------------------------------------------------------------------------
        // Para el constructor del actor (también vale después: equivale a AddComponent).
        template <typename T>
            requires std::derived_from<T, UActorComponent>
        T* CreateDefaultSubobject(FName ComponentName)
        {
            T* Component = NewObject<T>(this, ComponentName);
            AddOwnedComponent(Component);
            return Component;
        }
        // Crea un componente de la clase indicada. Si el actor ya terminó de crearse se registra
        // en el acto, y si ya juega recibe BeginPlay. nullptr si la clase no es un componente.
        UActorComponent* AddComponent(const UClass& ComponentClass, FName ComponentName = FName());

        [[nodiscard]] USceneComponent* GetRootComponent() const noexcept { return RootComponent; }
        // El nuevo raíz debe ser de este actor. Toma la transformación actual del actor.
        bool SetRootComponent(USceneComponent* NewRoot);

        [[nodiscard]] const TArray<UActorComponent*>& GetComponents() const noexcept { return OwnedComponents; }
        [[nodiscard]] UActorComponent* FindComponentByClass(const UClass& ComponentClass) const;
        [[nodiscard]] UActorComponent* FindComponentByName(FName ComponentName) const;
        template <typename T>
            requires std::derived_from<T, UActorComponent>
        [[nodiscard]] T* FindComponentByClass() const
        {
            return static_cast<T*>(FindComponentByClass(T::StaticClass()));
        }
        template <typename T>
            requires std::derived_from<T, UActorComponent>
        [[nodiscard]] TArray<T*> GetComponentsByClass() const
        {
            TArray<T*> Result;
            for (UActorComponent* Component : OwnedComponents)
            {
                if (T* Typed = Cast<T>(Component))
                {
                    Result.push_back(Typed);
                }
            }
            return Result;
        }

        // Engancha la raíz de este actor a un componente de otro (falso si no hay raíz o crearía
        // un ciclo). Mover al padre mueve a este actor.
        bool AttachToComponent(USceneComponent* Parent, EAttachmentRule Rule);
        bool AttachToActor(AActor* ParentActor, EAttachmentRule Rule);
        void DetachFromActor();
        // El actor del que cuelga este (nulo si de ninguno) y los que cuelgan directamente de él.
        [[nodiscard]] AActor* GetAttachParentActor() const;
        [[nodiscard]] TArray<AActor*> GetAttachedActors() const;
        // true si cuelga de Other, directamente o a través de otros.
        [[nodiscard]] bool IsAttachedToActor(const AActor* Other) const;

        void AddReferencedObjects(FReferenceCollector& Collector) override;
        // Location, Rotation y Scale se aplican a la raíz (si no, la siguiente sincronización los pisaría).
        void PostEditChangeProperty(FName PropertyName) override;
        // Los atiende el primer componente que los tenga: así se enlaza un delegado al actor sin saber
        // que su comportamiento es un grafo.
        [[nodiscard]] EDynamicEventMatch MatchDynamicEvent(FName EventName, std::span<const EPropertyType> ParameterTypes) const override;
        bool InvokeDynamicEvent(FName EventName, std::span<const FValue> Arguments) override;

        // Activa o pausa el tick sin destruir (además de bCanEverTick).
        void SetActorTickEnabled(bool bEnabled) noexcept { bTickEnabled = bEnabled; }
        [[nodiscard]] bool IsActorTickEnabled() const noexcept { return bCanEverTick && bTickEnabled; }

        // Actor transitorio: existe solo durante la partida y no se guarda en el nivel. Lo son las
        // clases de juego que crea el GameMode (controladores, estados, HUD) y el pawn del jugador:
        // si se guardaran, al cargar el nivel habría un segundo jugador "fantasma".
        [[nodiscard]] bool IsTransient() const noexcept { return bTransient; }
        void SetTransient(bool bNewTransient) noexcept { bTransient = bNewTransient; }

        [[nodiscard]] bool IsSpawnDeferred() const noexcept { return !bFinishedSpawning; }
        [[nodiscard]] bool HasActorBegunPlay() const noexcept { return bHasBegunPlay; }
        [[nodiscard]] bool IsBeingDestroyed() const noexcept { return bBeingDestroyed; }

        // Contar algo a quien juega, por su lector de pantalla o el narrador integrado (Accessibility/GameAnnouncer.h).
        FARO_FUNCTION("Accesibilidad", AnnounceToPlayer, .Params({"Message", "bInterrupt"}))
        void AnnounceToPlayer(const FString& Message, bool bInterrupt);
        // Escribir lo que se oye desde este actor (UI/Subtitles.h). Si no suena, usar además AnnounceToPlayer.
        FARO_FUNCTION("Accesibilidad", ShowSubtitle, .Params({"Speaker", "Text", "bSound"}))
        void ShowSubtitle(const FString& Speaker, const FString& Text, bool bSound);

        // Ver la cabecera. Devuelve falso si ya estaba destruyéndose.
        FARO_FUNCTION("General", Destroy)
        bool Destroy();

    protected:
        virtual void BeginPlay() {}
        virtual void Tick(float DeltaSeconds) { static_cast<void>(DeltaSeconds); }
        virtual void EndPlay(EEndPlayReason Reason) { static_cast<void>(Reason); }

    private:
        friend class UWorld;
        friend class ULevel;
        friend class UActorComponent;
        friend class USceneComponent;

        void AddOwnedComponent(UActorComponent* Component);
        void RemoveOwnedComponent(UActorComponent* Component);
        // FinishSpawning: aplica Location/Rotation/Scale a la raíz, recalcula el árbol y registra.
        void RegisterAllComponents();
        void DispatchBeginPlay();
        void DispatchEndPlay(EEndPlayReason Reason);
        // Marca actor y componentes para destruir (sin EndPlay: quien llama ya lo hizo).
        void MarkActorAsGarbage();
        // Lo llama la raíz cada vez que cambia su transformación mundial.
        void SyncPropertiesFromRoot();

        TArray<UActorComponent*> OwnedComponents;
        USceneComponent* RootComponent = nullptr;

        bool bTickEnabled = true;
        bool bTransient = false;
        bool bFinishedSpawning = false;
        bool bHasBegunPlay = false;
        bool bBeingDestroyed = false;
    };
}
