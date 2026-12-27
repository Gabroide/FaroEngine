// AnimationComponent.h — UAnimationComponent: mueve la malla con esqueleto del actor según una máquina de
// estados (Animation/AnimStateMachine.h) y reparte sus avisos (etapa 13B).
//
// Cada fotograma: lee el movimiento del personaje → actualiza la máquina → dice a la malla qué mezclar.
//
// Un AVISO (notify) llega a tres sitios:
//  - Suena, si tiene sonido, desde donde está el actor. Lleva su subtítulo.
//  - Ejecuta el evento del grafo del actor que se llame igual, si existe y no tiene parámetros: con llamar
//    «Paso» al aviso y al evento ya están conectados.
//  - OnNotify (C++) y OnAnimNotify (dinámico: cualquier objeto, por nombre de función).
// En una mezcla solo avisa el clip de más peso: si no, andar y correr darían dos pasos a la vez.
#pragma once

#include <memory>

#include "Animation/AnimStateMachine.h"
#include "Components/SkeletalMeshComponent.h"
#include "Delegates/DynamicDelegate.h"

namespace Faro
{
    class UAudioComponent;

    class UAnimationComponent : public UActorComponent
    {
        FARO_CLASS(UAnimationComponent, UActorComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UAnimationComponent", "animación por estados"),
                           FARO_TEXT("Tipos", "UAnimationComponent.Description",
                                     "Elige qué animación se ve según el movimiento, con una máquina de estados."))
    public:
        UAnimationComponent();

        FARO_PROPERTY("Animación", FString, StateMachinePath,
                      .AssetExtensions("fasset").AssetTypes("AnimStateMachine")
                      .Tooltip(FARO_TEXT("Componente", "StateMachinePath.Tooltip", "Máquina de estados hecha en el panel Animación.")));

        // La que se pone a mano manda sobre StateMachinePath. Empieza por el estado inicial.
        void SetStateMachine(std::shared_ptr<const FAnimStateMachine> Machine);
        [[nodiscard]] const FAnimStateMachineInstance& GetInstance() const noexcept { return Instance; }
        // Vacío sin máquina.
        [[nodiscard]] FString GetStateName() const;

        // Parámetros propios del juego. Falso si la máquina no tiene ese nombre.
        FARO_FUNCTION("Animación", SetAnimNumber, .Params({"Parameter", "Value"}))
        bool SetAnimNumber(FString Parameter, float Value);
        FARO_FUNCTION("Animación", SetAnimFlag, .Params({"Parameter", "bValue"}))
        bool SetAnimFlag(FString Parameter, bool bValue);

        // Lee el movimiento, cambia de estado si toca y se lo dice a la malla. La llama el tick.
        void UpdateAnimation(float DeltaSeconds);

        TMulticastDelegate<const FAnimNotify&> OnNotify;
        TDynamicMulticastDelegate<FName> OnAnimNotify;
        TMulticastDelegate<const FAnimState*, const FAnimState*> OnStateChanged; // anterior (puede ser nullptr), nuevo

        // De dónde se leen los assets: el registro en el editor, lo cocinado en el Runtime.
        using FMachineLoader = std::function<std::shared_ptr<const FAnimStateMachine>(const FString& Path, FString& OutError)>;
        static void SetLoader(FMachineLoader Loader);

    protected:
        void BeginPlay() override;
        void TickComponent(float DeltaSeconds) override;
        void EndPlay(EEndPlayReason Reason) override;

    private:
        void ReadMovement();
        void ApplyToMesh(USkeletalMeshComponent& Mesh, const FAnimTransition* Transition, bool bNewState);
        void HandlePhase(float Start, float End, bool bLoop);
        void FireNotify(const FAnimNotify& Notify);
        void PlayNotifySound(const FAnimNotify& Notify);

        std::shared_ptr<const FAnimStateMachine> Machine;
        FAnimStateMachineInstance Instance;
        TWeakObjectPtr<USkeletalMeshComponent> BoundMesh;
        bool bStarted = false; // la malla ya reproduce el estado actual
    };
}
