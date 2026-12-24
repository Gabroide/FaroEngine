// CharacterMovementComponent.h — movimiento de un personaje: andar, subir escalones y rampas, saltar,
// caer y agacharse, chocando con el mundo físico.
//
// NO es un cuerpo dinámico: un jugador que rebota, vuelca o resbala es difícil de manejar. La cápsula del
// personaje (la primera UCapsuleComponent del pawn) se BARRE por el mundo y este código decide qué hacer
// con cada choque:
//  - Suelo: superficie con inclinación de hasta MaxWalkableSlope grados. Más inclinada, se resbala.
//  - Escalón: obstáculo cuya parte de arriba queda como mucho a MaxStepHeight. Se prueba a subir, avanzar y
//    bajar; si al final hay suelo, se ha subido. Al bajar una escalera se sigue pegado al suelo.
//  - Pared: el resto. Se resbala a lo largo de ella y OnHitWall avisa una vez.
//  - Cuerpo dinámico: se empuja con PushForce.
//
// La posición del actor son sus PIES (en Unreal es el centro de la cápsula).
//
// SUELO PLANO: además, con bUseGroundPlane hay un suelo infinito a la altura GroundZ. Permite probar un
// personaje sin construir un nivel; en un nivel con fosos hay que desactivarlo. Un pawn sin cápsula solo
// tiene ese suelo. Opcionalmente el área caminable es un cuadrado de lado 2·WalkableHalfExtent: al llegar
// al borde el personaje se detiene y se emite OnHitBoundary, para avisar a quien no ve el borde.
//
// Andando, la velocidad se acerca a (entrada · velocidad máxima) con MaxAcceleration, o frena con
// BrakingDeceleration. En el aire actúa GravityZ y el control se reduce a AirControl. Saltar estando
// agachado primero levanta al personaje. Bajo un techo bajo no se levanta hasta que hay sitio.
//
// Integración por Euler semiimplícito (primero velocidad, luego posición); los pasos de más de 0,1 s se dividen.
#pragma once

#include "Components/ActorComponent.h"
#include "PropertyUnits.h"
#include "Delegate.h"
#include "Math/Vector3.h"

namespace Faro
{
    class APawn;
    class UPrimitiveComponent;

    FARO_ENUM(EMovementMode, uint8, None, Walking, Falling);

    [[nodiscard]] FText GetMovementModeDisplayName(EMovementMode Mode);

    class UCharacterMovementComponent : public UActorComponent
    {
        FARO_CLASS(UCharacterMovementComponent, UActorComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UCharacterMovementComponent", "movimiento de personaje"),
                           FARO_TEXT("Tipos", "UCharacterMovementComponent.Description",
                                     "Hace andar, saltar, caer y agacharse a un personaje, con escalones, rampas y paredes."))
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
        FARO_PROPERTY("Suelo", float, MaxWalkableSlope,
                      .Units(PropertyUnits::Degrees()).Step(5)
                      .Range(0, 89).Tooltip(FARO_TEXT("Movimiento", "MaxWalkableSlope.Tooltip",
                                                      "Inclinación máxima por la que se puede andar. En una mayor se resbala."))) = 45.0f;
        FARO_PROPERTY("Suelo", float, MaxStepHeight,
                      .Units(PropertyUnits::Centimeters()).Step(5)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "MaxStepHeight.Tooltip", "Altura máxima de escalón que se sube andando, en cm."))) = 45.0f;
        FARO_PROPERTY("Suelo", float, PushForce,
                      .Step(50)
                      .Min(0).Tooltip(FARO_TEXT("Movimiento", "PushForce.Tooltip", "Fuerza con la que empuja los objetos físicos, en newtons."))) = 500.0f;
        FARO_PROPERTY("Suelo", bool, bUseGroundPlane,
                      .Tooltip(FARO_TEXT("Movimiento", "bUseGroundPlane.Tooltip",
                                         "Añade un suelo plano infinito a la altura GroundZ. Desactívalo si el nivel tiene fosos."))) = true;
        FARO_PROPERTY("Suelo", float, GroundZ,
                      .Units(PropertyUnits::Centimeters())
                      .Tooltip(FARO_TEXT("Movimiento", "GroundZ.Tooltip", "Altura del suelo plano infinito, en cm."))) = 0.0f;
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
        // Una vez al empujar contra algo que no se puede subir ni mover. El argumento puede ser nullptr.
        TMulticastDelegate<UPrimitiveComponent*> OnHitWall;
        // Quiso levantarse o saltar bajo un techo demasiado bajo. Una vez hasta que lo consigue.
        TMulticastDelegate<> OnStandUpBlocked;

    protected:
        void BeginPlay() override;
        void TickComponent(float DeltaSeconds) override;

    private:
        void Step(APawn& Pawn, const FVector3& Input, float DeltaSeconds);
        // Falso si no cabe de pie. Avisa la primera vez.
        [[nodiscard]] bool TryStandUp(APawn& Pawn);
        void SetMovementMode(EMovementMode NewMode);
        void SetCrouched(bool bNewCrouched);

        FVector3 Velocity;
        FVector3 FloorNormal = FVector3(0.0f, 0.0f, 1.0f);
        EMovementMode MovementMode = EMovementMode::Walking;
        bool bJumpRequested = false;
        bool bWantsToCrouch = false;
        bool bCrouched = false;
        bool bTouchingBoundary = false;
        bool bTouchingWall = false;
        bool bStandUpBlocked = false;
        // Quien aparece sobre una plataforma empieza de pie en ella, sin anunciar un aterrizaje.
        bool bFirstStep = true;
    };
}
