// Character.h — ACharacter: un pawn con cuerpo, cámara en tercera persona y movimiento de
// personaje (andar, saltar, caer, agacharse).
//
// COMPONENTES que crea el constructor (los nombres son estables: se usan al guardar el nivel):
//   Raiz (USceneComponent, en los pies)
//    ├─ Capsula (UCapsuleComponent)       lo que choca; su base coincide con los pies
//    ├─ Malla (UStaticMeshComponent)      escalada para medir StandingHeight (o CrouchedHeight)
//    └─ BrazoCamara (USpringArmComponent) a la altura de los hombros; gira con la vista
//         └─ Camara (UCameraComponent)    en el extremo del brazo
//   Movimiento (UCharacterMovementComponent)
//
// La rotación del brazo es la de CONTROL (la del jugador), no la del cuerpo: el ratón o la palanca
// mueven la cámara alrededor del personaje y el personaje se orienta hacia donde anda. Se aplica
// en el tick del personaje (grupo PostPhysics), después de moverlo y justo antes del tick del
// brazo, que añade su retardo opcional (desactivado si el sistema pide reducir animaciones).
#pragma once

#include "GameFramework/Pawn.h"
#include "PropertyUnits.h"

namespace Faro
{
    class USceneComponent;
    class UStaticMeshComponent;
    class USpringArmComponent;
    class UCameraComponent;
    class UCharacterMovementComponent;
    class UCapsuleComponent;

    class ACharacter : public APawn
    {
        FARO_CLASS(ACharacter, APawn)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "ACharacter", "personaje"),
                           FARO_TEXT("Tipos", "ACharacter.Description",
                                     "Pawn que anda, salta, cae y se agacha, con cámara en tercera persona."))
    public:
        ACharacter();

        FARO_PROPERTY("Personaje", float, StandingHeight,
                      .Units(PropertyUnits::Centimeters())
                      .Min(1).Tooltip(FARO_TEXT("Character", "StandingHeight.Tooltip", "Altura de pie, en centímetros."))) = 180.0f;
        FARO_PROPERTY("Personaje", float, CrouchedHeight,
                      .Units(PropertyUnits::Centimeters())
                      .Min(1).Tooltip(FARO_TEXT("Character", "CrouchedHeight.Tooltip", "Altura agachado, en centímetros."))) = 110.0f;
        FARO_PROPERTY("Personaje", float, BodyRadius,
                      .Units(PropertyUnits::Centimeters())
                      .Min(1).Tooltip(FARO_TEXT("Character", "BodyRadius.Tooltip", "Radio del cuerpo al chocar, en centímetros."))) = 35.0f;
        // Altura de la malla sin escalar (la de Content/Meshes/Muestra.gltf mide 275 cm): con ella
        // se calcula la escala para que la malla mida StandingHeight.
        FARO_PROPERTY("Personaje", float, MeshNativeHeight,
                      .Units(PropertyUnits::Centimeters())
                      .Min(1).Tooltip(FARO_TEXT("Character", "MeshNativeHeight.Tooltip", "Altura de la malla sin escalar, en centímetros."))) = 275.0f;

        // Órdenes del jugador (o de una IA). Jump pide un salto; si está agachado, primero se levanta.
        void Jump();
        void StopJumping() noexcept {}
        void Crouch();
        void UnCrouch();
        [[nodiscard]] bool CanJump() const;
        [[nodiscard]] bool IsCrouched() const;
        [[nodiscard]] bool IsFalling() const;
        [[nodiscard]] float GetCurrentHeight() const noexcept;

        [[nodiscard]] UCapsuleComponent* GetCapsule() const noexcept { return Capsule; }
        [[nodiscard]] UStaticMeshComponent* GetMesh() const noexcept { return Mesh; }
        [[nodiscard]] USpringArmComponent* GetCameraBoom() const noexcept { return CameraBoom; }
        [[nodiscard]] UCameraComponent* GetFollowCamera() const noexcept { return FollowCamera; }
        [[nodiscard]] UCharacterMovementComponent* GetCharacterMovement() const noexcept { return CharacterMovement; }

        [[nodiscard]] FVector3 GetVelocity() const override;

        // Recoloca cápsula, malla y brazo según la altura actual (la llaman el constructor, FinishSpawning
        // a través de BeginPlay y el cambio de agachado). Pública por si se cambian las alturas.
        void UpdateBodyHeight();

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    protected:
        void BeginPlay() override;
        void Tick(float DeltaSeconds) override;

    private:
        USceneComponent* Root = nullptr;
        UCapsuleComponent* Capsule = nullptr;
        UStaticMeshComponent* Mesh = nullptr;
        USpringArmComponent* CameraBoom = nullptr;
        UCameraComponent* FollowCamera = nullptr;
        UCharacterMovementComponent* CharacterMovement = nullptr;
    };
}
