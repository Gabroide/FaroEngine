// CharacterMovementComponent.cpp — movimiento con barridos de la cápsula (ver la cabecera para el modelo).
#include "Components/CharacterMovementComponent.h"

#include "Profiler.h"
#include <cmath>

#include "Components/ShapeComponents.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UCharacterMovementComponent);
    FARO_IMPLEMENT_ENUM(EMovementMode);

    namespace
    {
        // Pasos más largos se dividen: con 0,5 s de golpe (una pausa del depurador) el personaje
        // atravesaría el suelo o el borde en un solo paso.
        constexpr float MaxStepSeconds = 0.1f;
        constexpr float GroundTolerance = 0.1f; // cm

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

        // Separación (cm) que se deja tras cada choque. Sin ella, el siguiente barrido volvería a dar con la
        // misma superficie a distancia cero y no se avanzaría.
        constexpr float ContactGap = 0.01f;
        // Penetración que se tolera: la simulación deja siempre un poco.
        constexpr float AllowedPenetration = 0.05f;
        // Al caer solo se aterriza sobre un borde si los pies quedan casi a su altura; si no, se resbala.
        constexpr float MaxLandingPerch = 12.0f;

        struct FFloor
        {
            bool bFound = false;
            float FeetZ = 0.0f; // Donde quedan los pies.
            float SurfaceZ = 0.0f; // Donde se apoya: más alto que FeetZ si la cápsula descansa en un borde.
            FVector3 Normal = FVector3(0.0f, 0.0f, 1.0f);
        };

        struct FSlideResult
        {
            FVector3 WallNormal;
            UPrimitiveComponent* Other = nullptr;
            bool bHitWall = false;
        };

        // La cápsula del personaje y lo que hace falta para barrerla. Feet es siempre la posición de los pies.
        // Sin cápsula o sin cuerpo (Shape nulo) nada choca y solo queda el suelo plano.
        struct FCapsuleMover
        {
            const Physics::FCollisionWorld* World = nullptr;
            Physics::FShapePtr Shape;
            const AActor* Owner = nullptr;
            FVector3 Offset; // De los pies al centro.
            Physics::FQueryFilter Filter;
            float MinFloorNormalZ = 0.7f;
            float MaxStepHeight = 0.0f;
            bool bPlane = false;
            float PlaneZ = 0.0f;

            [[nodiscard]] const Physics::FConvexShape& Convex() const { return static_cast<const Physics::FConvexShape&>(*Shape); }
            [[nodiscard]] Physics::FPose PoseAt(const FVector3& Feet) const { return {Feet + Offset, FQuat::Identity}; }
            [[nodiscard]] UPrimitiveComponent* ComponentOf(Physics::FCollisionBodyId Id) const
            {
                const Physics::FCollisionBodyDesc* Body = World->FindBody(Id);
                return Body != nullptr ? static_cast<UPrimitiveComponent*>(Body->UserData) : nullptr;
            }

            // Impactos en orden, sin los del propio personaje (un arma enganchada con su propia forma).
            [[nodiscard]] TArray<Physics::FHitResult> SweepAll(const FVector3& Feet, const FVector3& Delta) const
            {
                TArray<Physics::FHitResult> Hits;
                if (Shape != nullptr)
                {
                    World->SweepAll(Convex(), PoseAt(Feet), Feet + Offset + Delta, Hits, Filter);
                    std::erase_if(Hits, [this](const Physics::FHitResult& Hit) {
                        const UPrimitiveComponent* Component = ComponentOf(Hit.Body);
                        return Component != nullptr && Component->GetOwner() == Owner;
                    });
                }
                return Hits;
            }

            // Saca la cápsula de lo que se le ha metido dentro (una puerta que se cierra). Los dinámicos no
            // cuentan: a esos los aparta la simulación.
            void Depenetrate(FVector3& Feet) const
            {
                TArray<Physics::FCollisionBodyId> Bodies;
                TArray<Physics::FContactManifold> Manifolds;
                if (Shape == nullptr || !World->OverlapAll(*Shape, PoseAt(Feet), Bodies, Filter))
                {
                    return;
                }
                for (const Physics::FCollisionBodyId Id : Bodies)
                {
                    const UPrimitiveComponent* Component = ComponentOf(Id);
                    if (Component != nullptr && (Component->GetOwner() == Owner || Component->BodyType == Physics::EBodyType::Dynamic))
                    {
                        continue;
                    }
                    const Physics::FCollisionBodyDesc& Body = *World->FindBody(Id);
                    Physics::Collide(*Shape, PoseAt(Feet), *Body.Shape, Body.Pose, Manifolds);
                    const Physics::FContactManifold* Deepest = nullptr;
                    for (const Physics::FContactManifold& Manifold : Manifolds)
                    {
                        if (Deepest == nullptr || Manifold.GetDeepestSeparation() < Deepest->GetDeepestSeparation())
                        {
                            Deepest = &Manifold;
                        }
                    }
                    if (Deepest != nullptr && Deepest->GetDeepestSeparation() < -AllowedPenetration)
                    {
                        Feet = Feet + Deepest->Normal * (Deepest->GetDeepestSeparation() - ContactGap);
                    }
                }
            }

            // La parte redonda de la cápsula, apoyada en el canto de un peldaño, da una normal inclinada aunque
            // el peldaño sea plano. Un rayo justo detrás del canto dice cómo es la superficie de verdad.
            [[nodiscard]] bool FindSurfaceBehindEdge(const FVector3& Feet, const Physics::FHitResult& Hit, FVector3& OutNormal) const
            {
                FVector3 Outward = Hit.Position - Feet;
                Outward.Z = 0.0f;
                Outward = Outward.GetSafeNormal() * 0.5f;
                const FVector3 Point = Hit.Position + Outward;
                Physics::FHitResult Surface;
                if (!World->RaycastSingle(Point + FVector3(0, 0, 2), Point - FVector3(0, 0, 2), Surface, Filter) || Surface.bStartPenetrating ||
                    Surface.Normal.Z < MinFloorNormalZ)
                {
                    return false;
                }
                OutNormal = Surface.Normal;
                return true;
            }

            // Suelo bajo los pies, bajando como mucho MaxDrop.
            [[nodiscard]] FFloor FindFloor(const FVector3& Feet, float MaxDrop, float MaxPerch) const
            {
                FFloor Floor;
                float FirstDrop = 0.0f;
                bool bFirst = true;
                for (const Physics::FHitResult& Hit : SweepAll(Feet, FVector3(0.0f, 0.0f, -MaxDrop)))
                {
                    const float Drop = MaxDrop * Hit.Time;
                    if (bFirst)
                    {
                        FirstDrop = Drop;
                        bFirst = false;
                    }
                    // Al pie de una cuesta empinada se toca antes la cuesta que el suelo: se mira un poco más.
                    if (Drop > FirstDrop + 1.0f)
                    {
                        break;
                    }
                    FVector3 Normal = Hit.Normal;
                    float FeetZ = Feet.Z - FirstDrop;
                    if (Normal.Z >= MinFloorNormalZ)
                    {
                        FeetZ += Hit.bStartPenetrating ? Hit.PenetrationDepth / Normal.Z : 0.0f; // Un ascensor que sube.
                    }
                    else if (Hit.Position.Z - FeetZ > MaxPerch || !FindSurfaceBehindEdge(Feet, Hit, Normal))
                    {
                        continue;
                    }
                    Floor = {true, FeetZ, Hit.Position.Z, Normal};
                    break;
                }
                if (bPlane && Feet.Z - MaxDrop <= PlaneZ && (!Floor.bFound || Floor.FeetZ <= PlaneZ))
                {
                    Floor = {true, PlaneZ, PlaneZ, FVector3(0.0f, 0.0f, 1.0f)};
                }
                return Floor;
            }

            // Desplaza los pies resbalando por lo que encuentre y quita de Velocity lo que choca.
            void Slide(FVector3& Feet, FVector3 Delta, FVector3& Velocity, bool bWalking, bool bAllowStep, FSlideResult& Result) const
            {
                FVector3 PreviousWall;
                bool bHasPrevious = false;
                for (int32 Iteration = 0; Iteration < 5 && Delta.LengthSquared() > 1.0e-8f; ++Iteration)
                {
                    const TArray<Physics::FHitResult> Hits = SweepAll(Feet, Delta);
                    if (Hits.empty())
                    {
                        Feet = Feet + Delta;
                        return;
                    }
                    const Physics::FHitResult& Hit = Hits.front();
                    FVector3 Normal = Hit.Normal;
                    if (Hit.bStartPenetrating)
                    {
                        Feet = Feet + Normal * (Hit.PenetrationDepth + ContactGap);
                    }
                    else
                    {
                        Feet = Feet + Delta * Hit.Time;
                        Delta = Delta * (1.0f - Hit.Time);
                    }
                    if (bWalking)
                    {
                        if (Normal.Z >= MinFloorNormalZ)
                        {
                            // Rampa: se sigue subiendo sin perder velocidad horizontal.
                            Feet.Z += ContactGap;
                            Delta.Z = -(Normal.X * Delta.X + Normal.Y * Delta.Y) / Normal.Z;
                            continue;
                        }
                        // Para quien anda, una cuesta empinada es una pared vertical: no se trepa por ella.
                        Normal.Z = 0.0f;
                        Normal = Normal.GetSafeNormal();
                        if (Normal.IsNearlyZero())
                        {
                            return; // Un techo que baja hasta el suelo.
                        }
                        if (bAllowStep && !Hit.bStartPenetrating && TryStepUp(Feet, Delta, Normal))
                        {
                            return;
                        }
                    }
                    if (std::abs(Normal.Z) < 0.5f)
                    {
                        Result = {Normal, ComponentOf(Hit.Body), true};
                    }
                    Feet = Feet + Normal * ContactGap;
                    const auto RemoveInto = [&Normal](FVector3& Vector) {
                        Vector = Vector - Normal * FMath::Min(FVector3::Dot(Vector, Normal), 0.0f);
                    };
                    RemoveInto(Delta);
                    RemoveInto(Velocity);
                    if (bHasPrevious && FVector3::Dot(Delta, PreviousWall) < 0.0f)
                    {
                        // Rincón: solo se puede seguir por la arista donde se juntan las dos superficies.
                        const FVector3 Crease = FVector3::Cross(PreviousWall, Normal).GetSafeNormal();
                        Delta = Crease * FVector3::Dot(Delta, Crease);
                        Velocity = Crease * FVector3::Dot(Velocity, Crease);
                    }
                    PreviousWall = Normal;
                    bHasPrevious = true;
                }
            }

            // Arriba, adelante y abajo. Solo cambia Feet si acaba sobre un suelo que no es más alto que un escalón.
            [[nodiscard]] bool TryStepUp(FVector3& Feet, const FVector3& Delta, const FVector3& WallNormal) const
            {
                if (MaxStepHeight <= 0.0f)
                {
                    return false;
                }
                float Raise = MaxStepHeight;
                if (const TArray<Physics::FHitResult> Up = SweepAll(Feet, FVector3(0.0f, 0.0f, MaxStepHeight)); !Up.empty())
                {
                    Raise *= Up.front().Time;
                }
                FVector3 Target = Feet + FVector3(0.0f, 0.0f, Raise);
                FVector3 Unused;
                FSlideResult UnusedResult;
                Slide(Target, FVector3(Delta.X, Delta.Y, 0.0f), Unused, true, false, UnusedResult);
                // Resbalar en paralelo al escalón no es subirlo.
                if (FVector3::Dot(Target - Feet, WallNormal) > -1.0e-3f)
                {
                    return false;
                }
                const FFloor Floor = FindFloor(Target, Target.Z - Feet.Z + ContactGap, MaxStepHeight);
                if (!Floor.bFound || Floor.SurfaceZ > Feet.Z + MaxStepHeight + ContactGap)
                {
                    return false;
                }
                Target.Z = Floor.FeetZ;
                Feet = Target;
                return true;
            }
        };

        FCapsuleMover MakeMover(const UCharacterMovementComponent& Movement, const APawn& Pawn)
        {
            FCapsuleMover Mover;
            Mover.MinFloorNormalZ = std::cos(FMath::DegreesToRadians(Movement.MaxWalkableSlope)) - 1.0e-3f;
            Mover.MaxStepHeight = Movement.MaxStepHeight;
            Mover.bPlane = Movement.bUseGroundPlane;
            Mover.PlaneZ = Movement.GroundZ;
            const auto* Capsule = Pawn.FindComponentByClass<UCapsuleComponent>();
            if (UWorld* World = Pawn.GetWorld(); World != nullptr && Capsule != nullptr && Capsule->HasPhysicsBody())
            {
                Mover.World = &World->GetPhysicsWorld().GetCollisionWorld();
                Mover.Shape = Capsule->BuildCollisionShape();
                Mover.Owner = &Pawn;
                Mover.Offset = Capsule->GetComponentLocation() - Pawn.GetActorLocation();
                // Solo lo que la cápsula bloquea y a la vez la bloquea a ella.
                const Physics::FCollisionFilter Own = Physics::MakeFilter(Capsule->GetCollisionResponses());
                Mover.Filter.Mask = Own.BlockMask;
                Mover.Filter.BlockedCategory = Own.Category;
                Mover.Filter.Ignored = Capsule->GetBodyId();
            }
            return Mover;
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
        // Aún no se puede mirar qué hay debajo (los demás cuerpos pueden no existir): lo hace el primer paso.
        bFirstStep = true;
        if (const AActor* Owner = GetOwner())
        {
            MovementMode = !bUseGroundPlane || Owner->GetActorLocation().Z > GroundZ + GroundTolerance ? EMovementMode::Falling
                                                                                                       : EMovementMode::Walking;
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

    bool UCharacterMovementComponent::TryStandUp(APawn& Pawn)
    {
        const auto* Character = Cast<ACharacter>(&Pawn);
        const float Rise = Character != nullptr ? Character->StandingHeight - Character->CrouchedHeight : 0.0f;
        if (Rise > 0.0f && !MakeMover(*this, Pawn).SweepAll(Pawn.GetActorLocation(), FVector3(0.0f, 0.0f, Rise)).empty())
        {
            if (!bStandUpBlocked)
            {
                bStandUpBlocked = true;
                OnStandUpBlocked.Broadcast();
            }
            return false;
        }
        bStandUpBlocked = false;
        SetCrouched(false);
        return true;
    }

    void UCharacterMovementComponent::TickComponent(float DeltaSeconds)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Physics);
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
        if (bFirstStep)
        {
            bFirstStep = false;
            const FFloor Floor = MakeMover(*this, Pawn).FindFloor(Pawn.GetActorLocation(), 2.0f, MaxLandingPerch);
            MovementMode = Floor.bFound ? EMovementMode::Walking : MovementMode;
        }

        // 1. Agacharse / levantarse (solo en el suelo; en el aire se conserva el estado).
        if (IsMovingOnGround() && bWantsToCrouch != bCrouched)
        {
            if (bWantsToCrouch)
            {
                SetCrouched(true);
            }
            else
            {
                static_cast<void>(TryStandUp(Pawn));
            }
        }

        // 2. Salto: si estaba agachado, primero se levanta (y deja de querer agacharse: si no, al
        //    aterrizar volvería a agacharse sin que el jugador lo pida de nuevo).
        if (bJumpRequested)
        {
            bJumpRequested = false;
            if (IsMovingOnGround() && (!bCrouched || TryStandUp(Pawn)))
            {
                bWantsToCrouch = false;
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

        // 5. Posición: barrido con choques y, después, bordes del área.
        const FCapsuleMover Mover = MakeMover(*this, Pawn);
        FVector3 Location = Pawn.GetActorLocation();
        Mover.Depenetrate(Location);
        const float ImpactSpeed = -Velocity.Z;
        FVector3 Move = Velocity * DeltaSeconds;
        if (bOnGround)
        {
            // Se sigue la inclinación del suelo: cuesta arriba no se choca con él a cada paso.
            Move.Z = -(FloorNormal.X * Move.X + FloorNormal.Y * Move.Y) / FloorNormal.Z;
        }
        FSlideResult Slide;
        Mover.Slide(Location, Move, Velocity, bOnGround, bOnGround, Slide);
        const bool bPushing = Slide.bHitWall && bHasInput && FVector3::Dot(Input.GetSafeNormal(), Slide.WallNormal) < -0.5f;
        const bool bMovable = Slide.Other != nullptr && Slide.Other->IsSimulatingPhysics();
        if (bPushing && bMovable)
        {
            // De newtons a kg·cm/s². Dura hasta la próxima simulación.
            Slide.Other->AddForce(FVector3(Slide.WallNormal.X, Slide.WallNormal.Y, 0.0f).GetSafeNormal() * (-100.0f * PushForce));
        }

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

        // Andando se busca suelo hasta un escalón más abajo, para bajar escaleras sin dar saltitos. En el aire,
        // solo el que ya se toca, y nunca mientras se sube.
        bool bLanded = false;
        if (bOnGround || Velocity.Z <= 0.0f)
        {
            const FFloor Floor = Mover.FindFloor(Location, bOnGround ? MaxStepHeight + GroundTolerance : GroundTolerance,
                                                 bOnGround ? MaxStepHeight : MaxLandingPerch);
            if (Floor.bFound)
            {
                Location.Z = Floor.FeetZ;
                FloorNormal = Floor.Normal;
                bLanded = !bOnGround;
            }
            else if (bOnGround)
            {
                SetMovementMode(EMovementMode::Falling);
            }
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

        // Los avisos, con el personaje ya en su sitio: quien los atiende puede moverlo o preguntar dónde está.
        if (bPushing && !bMovable && !bTouchingWall)
        {
            OnHitWall.Broadcast(Slide.Other);
        }
        bTouchingWall = bPushing && !bMovable;
        if (bLanded)
        {
            Velocity.Z = 0.0f;
            SetMovementMode(EMovementMode::Walking);
            OnLanded.Broadcast(FMath::Max(ImpactSpeed, 0.0f));
            // Si quería agacharse durante el salto, se agacha al tocar el suelo.
            if (bWantsToCrouch && !bCrouched)
            {
                SetCrouched(true);
            }
        }
    }
}
