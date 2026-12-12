// CharacterMovementComponent.cpp — movimiento provisional (ver la cabecera para el modelo).
#include "Components/CharacterMovementComponent.h"

#include <cmath>

#include "Object/GarbageCollector.h"
#include "GameFramework/Pawn.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UCharacterMovementComponent);
    FARO_IMPLEMENT_ENUM(EMovementMode);

    namespace
    {
        // Pasos más largos se dividen: con 0,5 s de golpe (una pausa del depurador) el personaje
        // atravesaría el suelo o el borde en un solo paso.
        constexpr float MaxStepSeconds = 0.1f;
        constexpr float GroundTolerance = 0.01f; // cm

        // Acerca Current a Target como mucho MaxDelta (en longitud del vector).
        FVector3 MoveTowards(const FVector3& Current, const FVector3& Target, float MaxDelta)
        {
            const FVector3 Delta = Target - Current;
            const float Length = Delta.Length();
            if (Length <= MaxDelta || Length <= FMath::SmallNumber)
            {
                return Target;
            }
            return Current + Delta * (MaxDelta / Length);
        }
    }

    FText GetMovementModeDisplayName(EMovementMode Mode)
    {
        switch (Mode)
        {
        case EMovementMode::None:
            return FARO_TEXT("Movimiento", "Mode.None", "sin movimiento");
        case EMovementMode::Walking:
            return FARO_TEXT("Movimiento", "Mode.Walking", "en el suelo");
        case EMovementMode::Falling:
            return FARO_TEXT("Movimiento", "Mode.Falling", "en el aire");
        }
        return FText();
    }

    UCharacterMovementComponent::UCharacterMovementComponent()
    {
        bCanEverTick = true;
        // Tras el controlador (PrePhysics) y antes del personaje y su brazo (PostPhysics).
        TickGroup = ETickGroup::DuringPhysics;
    }

    float UCharacterMovementComponent::GetHorizontalSpeed() const noexcept
    {
        return std::sqrt(Velocity.X * Velocity.X + Velocity.Y * Velocity.Y);
    }

    void UCharacterMovementComponent::BeginPlay()
    {
        Super::BeginPlay();
        // Empieza en el suelo si está a su altura o por debajo; si no, cayendo.
        if (const AActor* Owner = GetOwner())
        {
            MovementMode = Owner->GetActorLocation().Z > GroundZ + GroundTolerance ? EMovementMode::Falling : EMovementMode::Walking;
        }
    }

    void UCharacterMovementComponent::SetMovementMode(EMovementMode NewMode)
    {
        if (NewMode == MovementMode)
        {
            return;
        }
        const EMovementMode Previous = MovementMode;
        MovementMode = NewMode;
        OnMovementModeChanged.Broadcast(Previous, NewMode);
    }

    void UCharacterMovementComponent::SetCrouched(bool bNewCrouched)
    {
        if (bNewCrouched == bCrouched)
        {
            return;
        }
        bCrouched = bNewCrouched;
        OnCrouchChanged.Broadcast(bCrouched);
    }

    void UCharacterMovementComponent::TickComponent(float DeltaSeconds)
    {
        Super::TickComponent(DeltaSeconds);
        auto* Pawn = Cast<APawn>(GetOwner());
        if (Pawn == nullptr || MovementMode == EMovementMode::None || DeltaSeconds <= 0.0f)
        {
            if (Pawn != nullptr)
            {
                static_cast<void>(Pawn->ConsumeMovementInputVector());
            }
            return;
        }
        // Entrada horizontal limitada a longitud 1 (teclado en diagonal no corre más que recto).
        FVector3 Input = Pawn->ConsumeMovementInputVector();
        Input.Z = 0.0f;
        if (Input.LengthSquared() > 1.0f)
        {
            Input = Input.GetSafeNormal();
        }

        float Remaining = DeltaSeconds;
        while (Remaining > 0.0f)
        {
            const float Step = FMath::Min(Remaining, MaxStepSeconds);
            this->Step(*Pawn, Input, Step);
            Remaining -= Step;
        }
    }

    void UCharacterMovementComponent::Step(APawn& Pawn, const FVector3& Input, float DeltaSeconds)
    {
        // 1. Agacharse / levantarse (solo en el suelo; en el aire se conserva el estado).
        if (IsMovingOnGround() && bWantsToCrouch != bCrouched)
        {
            SetCrouched(bWantsToCrouch);
        }

        // 2. Salto: si estaba agachado, primero se levanta (y deja de querer agacharse: si no, al
        //    aterrizar volvería a agacharse sin que el jugador lo pida de nuevo).
        if (bJumpRequested)
        {
            bJumpRequested = false;
            if (IsMovingOnGround())
            {
                if (bCrouched)
                {
                    bWantsToCrouch = false;
                    SetCrouched(false);
                }
                Velocity.Z = JumpZVelocity;
                SetMovementMode(EMovementMode::Falling);
                OnJumped.Broadcast();
            }
        }

        // 3. Velocidad horizontal.
        const bool bOnGround = IsMovingOnGround();
        const FVector3 Horizontal(Velocity.X, Velocity.Y, 0.0f);
        const FVector3 Target = Input * GetMaxSpeed();
        const bool bHasInput = !Input.IsNearlyZero();
        float Rate = bHasInput ? MaxAcceleration : BrakingDeceleration;
        if (!bOnGround)
        {
            // En el aire: menos control y casi sin frenada (se conserva el impulso del salto).
            Rate = bHasInput ? MaxAcceleration * AirControl : 0.0f;
        }
        const FVector3 NewHorizontal = MoveTowards(Horizontal, bOnGround || bHasInput ? Target : Horizontal, Rate * DeltaSeconds);
        Velocity.X = NewHorizontal.X;
        Velocity.Y = NewHorizontal.Y;

        // 4. Gravedad.
        if (!bOnGround)
        {
            Velocity.Z += GravityZ * DeltaSeconds;
        }
        else
        {
            Velocity.Z = 0.0f;
        }

        // 5. Posición, suelo y bordes.
        FVector3 Location = Pawn.GetActorLocation() + Velocity * DeltaSeconds;
        bool bHitBoundary = false;
        if (WalkableHalfExtent > 0.0f)
        {
            const float MinX = WalkableCenter.X - WalkableHalfExtent;
            const float MaxX = WalkableCenter.X + WalkableHalfExtent;
            const float MinY = WalkableCenter.Y - WalkableHalfExtent;
            const float MaxY = WalkableCenter.Y + WalkableHalfExtent;
            if (Location.X < MinX || Location.X > MaxX)
            {
                Location.X = FMath::Clamp(Location.X, MinX, MaxX);
                Velocity.X = 0.0f;
                bHitBoundary = true;
            }
            if (Location.Y < MinY || Location.Y > MaxY)
            {
                Location.Y = FMath::Clamp(Location.Y, MinY, MaxY);
                Velocity.Y = 0.0f;
                bHitBoundary = true;
            }
        }
        if (bHitBoundary && !bTouchingBoundary)
        {
            OnHitBoundary.Broadcast();
        }
        // Se "despega" del borde al dejar de empujarlo: el próximo choque vuelve a avisar.
        bTouchingBoundary = bHitBoundary;

        bool bLanded = false;
        float ImpactSpeed = 0.0f;
        if (Location.Z <= GroundZ + GroundTolerance)
        {
            if (IsFalling() && Velocity.Z <= 0.0f)
            {
                bLanded = true;
                ImpactSpeed = -Velocity.Z;
            }
            if (!IsFalling() || Velocity.Z <= 0.0f)
            {
                Location.Z = GroundZ;
            }
        }
        else if (IsMovingOnGround())
        {
            // El suelo bajó (o lo movieron): empieza a caer.
            SetMovementMode(EMovementMode::Falling);
        }

        // 6. Orientación hacia la dirección de la entrada.
        FRotator Rotation = Pawn.GetActorRotation();
        if (bOrientRotationToMovement && bHasInput)
        {
            const float DesiredYaw = FMath::RadiansToDegrees(std::atan2(Input.Y, Input.X));
            const float Delta = FMath::UnwindDegrees(DesiredYaw - Rotation.Yaw);
            const float MaxTurn = RotationRate * DeltaSeconds;
            Rotation.Yaw = FMath::UnwindDegrees(Rotation.Yaw + FMath::Clamp(Delta, -MaxTurn, MaxTurn));
        }
        Pawn.SetActorLocationAndRotation(Location, Rotation);

        if (bLanded)
        {
            Velocity.Z = 0.0f;
            SetMovementMode(EMovementMode::Walking);
            OnLanded.Broadcast(ImpactSpeed);
            // Si quería agacharse durante el salto, se agacha al tocar el suelo.
            if (bWantsToCrouch != bCrouched)
            {
                SetCrouched(bWantsToCrouch);
            }
        }
    }
}
