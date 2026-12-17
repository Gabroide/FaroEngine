// CharacterMovementComponent.h — movimiento PROVISIONAL de un personaje: andar, saltar, caer y
// agacharse, sin física real (llegará en la etapa 09 con colisiones de verdad).
//
// MODELO (deliberadamente sencillo y determinista, para que las pruebas den siempre lo mismo):
//  - La posición del actor son sus PIES (en Unreal es el centro de la cápsula): así el suelo es
//    una comparación directa con GroundZ.
//  - El suelo es un plano horizontal infinito a la altura GroundZ. Opcionalmente, el área
//    caminable es un cuadrado de lado 2·WalkableHalfExtent centrado en WalkableCenter: al llegar al
//    borde el personaje se detiene (es una pared invisible) y se emite OnHitBoundary, para poder
//    avisar con sonido o voz a quien no ve el borde.
//  - Andando: la velocidad horizontal se acerca a (entrada · velocidad máxima) con aceleración
//    MaxAcceleration si hay entrada, o frena con BrakingDeceleration si no la hay.
//  - En el aire: la gravedad GravityZ (negativa) actúa sobre la velocidad vertical y el control
//    horizontal se reduce a AirControl (0 = ninguno, 1 = como en el suelo).
//  - Agacharse: solo en el suelo; reduce la velocidad máxima y la altura. Saltar estando agachado
//    primero levanta al personaje (es lo que espera casi todo el mundo).
//  - Orientación: si bOrientRotationToMovement, el actor gira hacia la dirección de la entrada a
//    RotationRate grados por segundo (por el camino más corto).
//
// Integración por Euler semiimplícito (primero velocidad, luego posición): estable y suficiente
// con el paso de 1/60 s; pasos muy largos (más de 0,1 s, por ejemplo tras un parón) se dividen.
#pragma once

#include "Components/ActorComponent.h"
#include "PropertyUnits.h"
#include "Delegate.h"
#include "Math/Vector3.h"

namespace Faro
{
    class APawn;

    FARO_ENUM(EMovementMode, uint8, None, Walking, Falling);

    [[nodiscard]] FText GetMovementModeDisplayName(EMovementMode Mode);

    class UCharacterMovementComponent : public UActorComponent
    {
        FARO_CLASS(UCharacterMovementComponent, UActorComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UCharacterMovementComponent", "movimiento de personaje"),
                           FARO_TEXT("Tipos", "UCharacterMovementComponent.Description",
                                     "Hace andar, saltar, caer y agacharse a un personaje sobre un suelo plano (provisional, sin física)."))
    public:
        UCharacterMovementComponent();

        FARO_PROPERTY("Andar", float, MaxWalkSpeed,
                      .Units(PropertyUnits::CentimetersPerSecond()).Step(10)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "MaxWalkSpeed.Tooltip", "Velocidad máxima andando, en cm/s."))) = 450.0f;
        FARO_PROPERTY("Andar", float, MaxWalkSpeedCrouched,
                      .Units(PropertyUnits::CentimetersPerSecond()).Step(10)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "MaxWalkSpeedCrouched.Tooltip", "Velocidad máxima agachado, en cm/s."))) = 200.0f;
        FARO_PROPERTY("Andar", float, MaxAcceleration,
                      .Units(PropertyUnits::CentimetersPerSecondSquared()).Step(50)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "MaxAcceleration.Tooltip", "Aceleración al empezar a moverse, en cm/s²."))) = 2000.0f;
        FARO_PROPERTY("Andar", float, BrakingDeceleration,
                      .Units(PropertyUnits::CentimetersPerSecondSquared()).Step(50)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "BrakingDeceleration.Tooltip", "Frenada al soltar la dirección, en cm/s²."))) = 2400.0f;
        FARO_PROPERTY("Saltar", float, JumpZVelocity,
                      .Units(PropertyUnits::CentimetersPerSecond()).Step(10)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "JumpZVelocity.Tooltip", "Velocidad vertical al saltar, en cm/s."))) = 450.0f;
        FARO_PROPERTY("Saltar", float, GravityZ,
                      .Units(PropertyUnits::CentimetersPerSecondSquared()).Step(10)
                      .Tooltip(FARO_TEXT("Movimiento", "GravityZ.Tooltip", "Gravedad, en cm/s² (negativa hacia abajo)."))) = -980.0f;
        FARO_PROPERTY("Saltar", float, AirControl,
                      .Step(0.05)
                      .Range(0.0, 1.0).Tooltip(FARO_TEXT("Movimiento", "AirControl.Tooltip", "Control de la dirección en el aire, de 0 a 1."))) = 0.35f;
        FARO_PROPERTY("Suelo", float, GroundZ,
                      .Units(PropertyUnits::Centimeters())
                      .Tooltip(FARO_TEXT("Movimiento", "GroundZ.Tooltip", "Altura del suelo plano provisional, en cm."))) = 0.0f;
        FARO_PROPERTY("Suelo", FVector3, WalkableCenter,
                      .Units(PropertyUnits::Centimeters()).Step(10)
                      .Tooltip(FARO_TEXT("Movimiento", "WalkableCenter.Tooltip", "Centro del área caminable (solo X e Y).")));
        FARO_PROPERTY("Suelo", float, WalkableHalfExtent,
                      .Units(PropertyUnits::Centimeters()).Step(10)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "WalkableHalfExtent.Tooltip",
                                                "Mitad del lado del área caminable, en cm. 0 = sin límite."))) = 0.0f;
        FARO_PROPERTY("Rotación", bool, bOrientRotationToMovement,
                      .Tooltip(FARO_TEXT("Movimiento", "bOrientRotationToMovement.Tooltip", "Si es verdadero, el personaje gira hacia donde anda."))) = true;
        FARO_PROPERTY("Rotación", float, RotationRate,
                      .Units(PropertyUnits::DegreesPerSecond()).Step(10)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "RotationRate.Tooltip", "Velocidad de giro hacia la dirección de marcha, en grados/s."))) =
            540.0f;

        // --- Órdenes (las da ACharacter; se aplican en el siguiente tick) -------------------------
        void RequestJump() noexcept { bJumpRequested = true; }
        void SetWantsToCrouch(bool bWants) noexcept { bWantsToCrouch = bWants; }
        [[nodiscard]] bool WantsToCrouch() const noexcept { return bWantsToCrouch; }

        // --- Estado ------------------------------------------------------------------------------
        [[nodiscard]] EMovementMode GetMovementMode() const noexcept { return MovementMode; }
        [[nodiscard]] bool IsMovingOnGround() const noexcept { return MovementMode == EMovementMode::Walking; }
        [[nodiscard]] bool IsFalling() const noexcept { return MovementMode == EMovementMode::Falling; }
        [[nodiscard]] bool IsCrouching() const noexcept { return bCrouched; }
        [[nodiscard]] const FVector3& GetVelocity() const noexcept { return Velocity; }
        [[nodiscard]] float GetHorizontalSpeed() const noexcept;
        [[nodiscard]] float GetMaxSpeed() const noexcept { return bCrouched ? MaxWalkSpeedCrouched : MaxWalkSpeed; }
        [[nodiscard]] bool CanJump() const noexcept { return IsMovingOnGround(); }
        void SetVelocity(const FVector3& NewVelocity) noexcept { Velocity = NewVelocity; }
        // Para colocar al personaje a mano (teletransporte): sin velocidad y en el modo que toque.
        void StopMovementImmediately() noexcept { Velocity = FVector3::Zero; }

        // --- Eventos (para animar, sonar o anunciar) ----------------------------------------------
        TMulticastDelegate<> OnJumped;
        // Velocidad vertical en el impacto (cm/s, positiva).
        TMulticastDelegate<float> OnLanded;
        TMulticastDelegate<bool> OnCrouchChanged; // true = se agachó
        TMulticastDelegate<EMovementMode, EMovementMode> OnMovementModeChanged; // anterior, nuevo
        // Se emite una vez al chocar con el borde (no en cada fotograma mientras se empuja).
        TMulticastDelegate<> OnHitBoundary;

    protected:
        void BeginPlay() override;
        void TickComponent(float DeltaSeconds) override;

    private:
        void Step(APawn& Pawn, const FVector3& Input, float DeltaSeconds);
        void SetMovementMode(EMovementMode NewMode);
        void SetCrouched(bool bNewCrouched);

        FVector3 Velocity;
        EMovementMode MovementMode = EMovementMode::Walking;
        bool bJumpRequested = false;
        bool bWantsToCrouch = false;
        bool bCrouched = false;
        bool bTouchingBoundary = false;
    };
}
