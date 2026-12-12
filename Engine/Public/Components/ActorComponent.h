// ActorComponent.h — UActorComponent: una pieza de comportamiento que se añade a un actor.
//
// Por qué componentes: en vez de heredar "AFarolaConLuzQueParpadeaYSuena", el actor se COMPONE de
// piezas reutilizables (una malla, una luz, un sonido, un temporizador de parpadeo). Cada pieza
// sabe hacer una cosa y se puede combinar con cualquier otra. Es el modelo de Unreal.
//
// CICLO DE VIDA (lo gestiona su actor; el código de juego solo redefine los virtuales):
//
//   creación ──► OnRegister ──► BeginPlay ──► TickComponent... ──► EndPlay ──► OnUnregister ──► (GC)
//
//  - Se crea con AActor::CreateDefaultSubobject<T> (en el constructor del actor) o con
//    AActor::AddComponent (en cualquier momento). Su Outer es el actor.
//  - "Registrado" = su actor ya terminó de crearse (FinishSpawning). Es el momento de calcular
//    cosas que dependen del mundo (p. ej. la transformación mundial).
//  - BeginPlay llega ANTES que el BeginPlay del actor: cuando el actor empieza a jugar, sus
//    componentes ya están listos. EndPlay llega DESPUÉS del EndPlay del actor.
//  - TickComponent se llama en su propio grupo de tick (TickGroup), justo después del tick del
//    actor si comparten grupo. Por defecto un componente NO hace tick (bCanEverTick = false):
//    la mayoría (mallas, luces) solo guardan datos y no deben costar nada por fotograma.
//  - DestroyComponent lo quita del actor; destruir el actor destruye todos sus componentes.
#pragma once

#include "GameFramework/Actor.h"
#include "Object/Object.h"

namespace Faro
{
    class UWorld;

    class UActorComponent : public UObject
    {
        FARO_CLASS(UActorComponent, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UActorComponent", "componente"),
                           FARO_TEXT("Tipos", "UActorComponent.Description",
                                     "Pieza de comportamiento que se añade a un actor. No tiene posición."))
    public:
        FARO_PROPERTY("Tick", bool, bCanEverTick,
                      .Tooltip(FARO_TEXT("Componente", "bCanEverTick.Tooltip", "Si es falso, el componente nunca hace tick."))) = false;
        FARO_PROPERTY("Tick", ETickGroup, TickGroup,
                      .Tooltip(FARO_TEXT("Componente", "TickGroup.Tooltip", "Momento del fotograma en que hace tick."))) =
            ETickGroup::DuringPhysics;
        FARO_PROPERTY("Activación", bool, bAutoActivate,
                      .Tooltip(FARO_TEXT("Componente", "bAutoActivate.Tooltip", "Si es verdadero, empieza activo al jugar."))) = true;

        // El actor dueño (su Outer). nullptr si se creó suelto.
        [[nodiscard]] AActor* GetOwner() const;
        [[nodiscard]] UWorld* GetWorld() const;

        // Un componente inactivo no hace tick y los derivados pueden dejar de actuar (una luz
        // inactiva no ilumina, una cámara inactiva no se usa para dibujar).
        virtual void Activate();
        virtual void Deactivate();
        [[nodiscard]] bool IsActive() const noexcept { return bIsActive; }

        void SetComponentTickEnabled(bool bEnabled) noexcept { bTickEnabled = bEnabled; }
        [[nodiscard]] bool IsComponentTickEnabled() const noexcept { return bCanEverTick && bTickEnabled; }

        [[nodiscard]] bool IsRegistered() const noexcept { return bRegistered; }
        [[nodiscard]] bool HasBegunPlay() const noexcept { return bHasBegunPlay; }
        [[nodiscard]] bool IsBeingDestroyed() const noexcept { return bBeingDestroyed; }

        // EndPlay (si jugaba), OnUnregister, lo saca de su actor y lo marca para destruir. No se
        // puede destruir el componente raíz de un actor vivo (se registra un aviso y devuelve falso).
        bool DestroyComponent();

    protected:
        virtual void OnRegister() {}
        virtual void OnUnregister() {}
        virtual void BeginPlay() {}
        virtual void TickComponent(float DeltaSeconds) { static_cast<void>(DeltaSeconds); }
        virtual void EndPlay(EEndPlayReason Reason) { static_cast<void>(Reason); }
        // Al destruirse (componente o actor): los componentes de escena se desenganchan aquí.
        virtual void OnComponentDestroyed() {}

    private:
        friend class AActor;
        friend class UWorld;

        void RegisterComponent();
        void UnregisterComponent();
        void DispatchBeginPlay();
        void DispatchEndPlay(EEndPlayReason Reason);
        void DispatchTick(float DeltaSeconds) { TickComponent(DeltaSeconds); }
        // Destrucción sin pasar por el actor (lo llama AActor al destruirse entero).
        void MarkComponentAsGarbage();

        bool bIsActive = false;
        bool bTickEnabled = true;
        bool bRegistered = false;
        bool bHasBegunPlay = false;
        bool bBeingDestroyed = false;
    };
}
