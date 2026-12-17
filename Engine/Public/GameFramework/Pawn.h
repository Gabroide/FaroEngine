// Pawn.h — APawn: un actor que se puede "poseer" (controlar) por un controlador.
//
// SEPARACIÓN CUERPO / VOLUNTAD (como en Unreal):
//  - El pawn es el CUERPO: tiene posición, malla, cámara y movimiento.
//  - El controlador (AController, Controller.h) es la VOLUNTAD: un jugador (APlayerController,
//    que lee la entrada) o, más adelante, una IA. Puede cambiar de cuerpo (Possess) sin que el
//    pawn sepa quién lo mueve: el pawn solo recibe peticiones (AddMovementInput, Jump...).
//  - La rotación de CONTROL (hacia dónde mira el jugador) vive en el controlador y sobrevive al
//    cambio de pawn; la rotación del ACTOR es hacia dónde mira el cuerpo. En tercera persona son
//    distintas: la cámara gira con el ratón y el personaje se orienta hacia donde anda.
//
// ENTRADA DE MOVIMIENTO: AddMovementInput acumula una dirección (en ejes del mundo) durante el
// fotograma; el componente de movimiento la consume (ConsumeMovementInputVector) en su tick. Así
// varias fuentes (teclado y mando a la vez) se suman y se limitan a la longitud 1 en un solo sitio.
#pragma once

#include "GameFramework/Actor.h"
#include "PropertyUnits.h"

namespace Faro
{
    class AController;
    class APlayerController;
    class APlayerState;

    class APawn : public AActor
    {
        FARO_CLASS(APawn, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "APawn", "pawn"),
                           FARO_TEXT("Tipos", "APawn.Description",
                                     "Actor que puede controlar un jugador o una inteligencia artificial."))
    public:
        FARO_PROPERTY("Pawn", bool, bUseControllerRotationYaw,
                      .Tooltip(FARO_TEXT("Pawn", "bUseControllerRotationYaw.Tooltip",
                                         "Si es verdadero, el cuerpo gira siempre hacia donde mira el controlador."))) = false;
        FARO_PROPERTY("Pawn", float, BaseEyeHeight,
                      .Units(PropertyUnits::Centimeters())
                      .Min(0).Tooltip(FARO_TEXT("Pawn", "BaseEyeHeight.Tooltip", "Altura de los ojos sobre los pies, en centímetros."))) = 160.0f;

        [[nodiscard]] AController* GetController() const noexcept { return Controller; }
        // nullptr si no lo controla un jugador.
        [[nodiscard]] APlayerController* GetPlayerController() const;
        [[nodiscard]] bool IsPlayerControlled() const { return GetPlayerController() != nullptr; }
        [[nodiscard]] APlayerState* GetPlayerState() const;

        // La del controlador; sin controlador, la del propio actor.
        [[nodiscard]] FRotator GetControlRotation() const;

        // Dirección en ejes del mundo (no hace falta que sea unitaria) por una escala. Se acumula
        // hasta que el movimiento la consume.
        void AddMovementInput(const FVector3& WorldDirection, float ScaleValue = 1.0f);
        [[nodiscard]] FVector3 GetPendingMovementInputVector() const noexcept { return PendingMovementInput; }
        FVector3 ConsumeMovementInputVector();

        // Atajos que reenvían al controlador (no hacen nada sin él). Grados.
        void AddControllerYawInput(float Degrees);
        void AddControllerPitchInput(float Degrees);

        // Velocidad actual en cm/s (la del componente de movimiento si lo hay).
        [[nodiscard]] virtual FVector3 GetVelocity() const { return FVector3::Zero; }

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    protected:
        // Avisos al cambiar de controlador (los llama AController::Possess / UnPossess).
        virtual void PossessedBy(AController* NewController);
        virtual void UnPossessed();

        void Tick(float DeltaSeconds) override;
        void EndPlay(EEndPlayReason Reason) override;

    private:
        friend class AController;

        AController* Controller = nullptr;
        FVector3 PendingMovementInput;
    };
}
