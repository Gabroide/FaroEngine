// CharacterPhysicsTests.cpp — etapa 09C: el personaje contra el mundo físico (paredes, escalones, rampas,
// techos, bordes, zonas de detección y cuerpos que se empujan).
#include "Components/CharacterMovementComponent.h"
#include "Components/ShapeComponents.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Physics;

namespace
{
    constexpr float Frame = 1.0f / 60.0f;

    // Un personaje sin suelo plano: solo lo sostiene lo que se construya.
    struct FCharacterWorld
    {
        UWorld* World = UWorld::CreateWorld("MundoPersonaje");
        ACharacter* Character = nullptr;
        UCharacterMovementComponent* Movement = nullptr;

        explicit FCharacterWorld(const FVector3& Start = FVector3::Zero, bool bFloor = true)
        {
            World->BeginPlay();
            if (bFloor)
            {
                AddBox({0, 0, -50}, {2000, 2000, 50});
            }
            Character = World->SpawnActorDeferred<ACharacter>(Start);
            Movement = Character->GetCharacterMovement();
            Movement->bUseGroundPlane = false;
            World->FinishSpawning(Character);
        }
        ~FCharacterWorld()
        {
            World->DestroyWorld();
            FGarbageCollector::Collect();
        }
        UBoxComponent* AddBox(const FVector3& Location, const FVector3& Extent, const FRotator& Rotation = FRotator::Zero,
                              EBodyType Type = EBodyType::Static, ECollisionProfile Profile = ECollisionProfile::BlockAll)
        {
            AActor* Actor = World->SpawnActorDeferred<AActor>(Location);
            UBoxComponent* Box = Actor->CreateDefaultSubobject<UBoxComponent>("Caja");
            Actor->SetActorLocationAndRotation(Location, Rotation);
            Box->BoxExtent = Extent;
            Box->BodyType = Type;
            Box->CollisionProfile = Profile;
            World->FinishSpawning(Actor);
            return Box;
        }
        void Walk(const FVector3& Direction, float Seconds)
        {
            for (int32 Index = 0; Index < static_cast<int32>(Seconds / Frame + 0.5f); ++Index)
            {
                Character->AddMovementInput(Direction);
                World->Tick(Frame);
            }
        }
        void Wait(float Seconds) { Walk(FVector3::Zero, Seconds); }
        [[nodiscard]] FVector3 Feet() const { return Character->GetActorLocation(); }
    };

    const FVector3 Forward(1.0f, 0.0f, 0.0f);
}

FARO_TEST(CharacterPhysics, StandsOnPhysicsFloorWithoutLandingEvent)
{
    FCharacterWorld Play;
    int32 Landings = 0;
    Play.Movement->OnLanded.Add([&Landings](float) { ++Landings; });
    Play.Wait(0.5f);
    FARO_EXPECT(Play.Movement->IsMovingOnGround() && Landings == 0);
    FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 0.05f);
    // Andar por un suelo liso alcanza la velocidad máxima y no cambia la altura.
    Play.Walk(Forward, 1.0f);
    FARO_EXPECT_NEAR(Play.Movement->GetHorizontalSpeed(), Play.Movement->MaxWalkSpeed, 1.0f);
    FARO_EXPECT(Play.Feet().X > 380.0f);
    FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 0.05f);
}

FARO_TEST(CharacterPhysics, WallStopsSlidesAndWarnsOnce)
{
    FCharacterWorld Play;
    UBoxComponent* Wall = Play.AddBox({200, 0, 150}, {10, 1000, 150});
    int32 Hits = 0;
    UPrimitiveComponent* Last = nullptr;
    Play.Movement->OnHitWall.Add([&](UPrimitiveComponent* Other) {
        ++Hits;
        Last = Other;
    });
    Play.Walk(Forward, 1.5f);
    // Cara de la pared (190) menos el radio (35).
    FARO_EXPECT_NEAR(Play.Feet().X, 155.0f, 0.5f);
    FARO_EXPECT(Hits == 1 && Last == Wall);
    // En diagonal resbala a lo largo de la pared.
    Play.Walk(FVector3(1.0f, 1.0f, 0.0f), 1.0f);
    FARO_EXPECT(Play.Feet().Y > 200.0f);
    FARO_EXPECT_NEAR(Play.Feet().X, 155.0f, 0.5f);
    FARO_EXPECT(Hits == 1);
}

FARO_TEST(CharacterPhysics, InnerCornerStops)
{
    FCharacterWorld Play;
    Play.AddBox({200, 0, 150}, {10, 1000, 150});
    Play.AddBox({0, 200, 150}, {1000, 10, 150});
    Play.Walk(FVector3(1.0f, 1.0f, 0.0f), 2.0f);
    FARO_EXPECT_NEAR(Play.Feet().X, 155.0f, 0.5f);
    FARO_EXPECT_NEAR(Play.Feet().Y, 155.0f, 0.5f);
}

FARO_TEST(CharacterPhysics, ClimbsAndDescendsStairs)
{
    FCharacterWorld Play;
    // Diez peldaños de 18 cm de alto y 30 de fondo, y un rellano.
    for (int32 Index = 0; Index < 10; ++Index)
    {
        const float Height = 18.0f * static_cast<float>(Index + 1);
        Play.AddBox({100.0f + 30.0f * static_cast<float>(Index) + 15.0f, 0, Height * 0.5f}, {15, 200, Height * 0.5f});
    }
    Play.AddBox({700, 0, 90}, {300, 200, 90});
    int32 Falls = 0;
    Play.Movement->OnMovementModeChanged.Add([&Falls](EMovementMode, EMovementMode New) { Falls += New == EMovementMode::Falling ? 1 : 0; });
    Play.Walk(Forward, 2.0f);
    FARO_EXPECT_NEAR(Play.Feet().Z, 180.0f, 0.1f);
    FARO_EXPECT(Play.Feet().X > 400.0f);
    // Bajar tampoco lo despega del suelo.
    Play.Walk(-Forward, 2.2f);
    FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 0.1f);
    FARO_EXPECT(Falls == 0);
}

FARO_TEST(CharacterPhysics, StepHeightIsTheLimit)
{
    {
        FCharacterWorld Play;
        Play.AddBox({300, 0, 22}, {200, 200, 22}); // 44 cm: sube.
        Play.Walk(Forward, 1.0f);
        FARO_EXPECT_NEAR(Play.Feet().Z, 44.0f, 0.1f);
    }
    {
        FCharacterWorld Play;
        Play.AddBox({300, 0, 25}, {200, 200, 25}); // 50 cm: no sube andando...
        Play.Walk(Forward, 1.0f);
        FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 0.1f);
        FARO_EXPECT_NEAR(Play.Feet().X, 65.0f, 0.5f);
        // ...pero sí saltando.
        Play.Character->Jump();
        Play.Walk(Forward, 1.2f);
        FARO_EXPECT_NEAR(Play.Feet().Z, 50.0f, 0.1f);
        FARO_EXPECT(Play.Movement->IsMovingOnGround());
    }
}

FARO_TEST(CharacterPhysics, SlopeLimit)
{
    {
        FCharacterWorld Play;
        Play.AddBox({500, 0, 0}, {500, 300, 10}, FRotator(30.0f, 0.0f, 0.0f));
        Play.Walk(Forward, 1.6f);
        FARO_EXPECT(Play.Feet().Z > 40.0f && Play.Movement->IsMovingOnGround());
        // Quieto en la rampa no resbala.
        Play.Wait(0.5f);
        const FVector3 Before = Play.Feet();
        Play.Wait(1.0f);
        FARO_EXPECT(Play.Feet().Equals(Before, 0.1f));
    }
    {
        FCharacterWorld Play;
        Play.AddBox({300, 0, 0}, {500, 300, 10}, FRotator(60.0f, 0.0f, 0.0f));
        Play.Walk(Forward, 3.0f);
        FARO_EXPECT(Play.Feet().Z < 1.0f && Play.Movement->IsMovingOnGround());
        // Soltado encima de la cuesta empinada, resbala hasta el suelo.
        Play.Character->SetActorLocation({380, 0, 260});
        Play.Wait(3.0f);
        FARO_EXPECT(Play.Movement->IsMovingOnGround());
        FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 1.0f);
    }
}

FARO_TEST(CharacterPhysics, JumpLandsOnPlatformAndCeilingStopsIt)
{
    FCharacterWorld Play;
    Play.Wait(0.1f);
    Play.AddBox({0, 0, 230}, {100, 100, 20}); // Techo a 210: sobran 30 cm.
    float Highest = 0.0f;
    Play.Character->Jump();
    for (int32 Index = 0; Index < 60; ++Index)
    {
        Play.Wait(Frame);
        Highest = FMath::Max(Highest, Play.Feet().Z);
    }
    FARO_EXPECT_NEAR(Highest, 30.0f, 0.5f);
    FARO_EXPECT(Play.Movement->IsMovingOnGround());
    FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 0.1f);
}

FARO_TEST(CharacterPhysics, FallsOffLedge)
{
    FCharacterWorld Play({0, 0, 300});
    Play.AddBox({0, 0, 290}, {100, 100, 10});
    int32 Landings = 0;
    float Impact = 0.0f;
    Play.Movement->OnLanded.Add([&](float Speed) {
        ++Landings;
        Impact = Speed;
    });
    Play.Wait(0.2f);
    FARO_EXPECT(Play.Movement->IsMovingOnGround() && Landings == 0);
    Play.Walk(Forward, 0.6f);
    FARO_EXPECT(Play.Movement->IsFalling());
    Play.Wait(1.5f);
    FARO_EXPECT(Landings == 1 && Play.Movement->IsMovingOnGround());
    // Caída de unos 3 m: raíz de 2·980·300.
    FARO_EXPECT_NEAR(Impact, 767.0f, 40.0f);
    FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 0.1f);
}

FARO_TEST(CharacterPhysics, CannotStandUpUnderLowCeiling)
{
    FCharacterWorld Play;
    Play.AddBox({300, 0, 150}, {150, 200, 20}); // Hueco de 130 cm: solo se pasa agachado.
    int32 Blocked = 0;
    Play.Movement->OnStandUpBlocked.Add([&Blocked] { ++Blocked; });
    Play.Walk(Forward, 1.0f);
    FARO_EXPECT_NEAR(Play.Feet().X, 115.0f, 1.0f);
    Play.Character->Crouch();
    Play.Walk(Forward, 1.0f);
    FARO_EXPECT(Play.Feet().X > 250.0f);
    Play.Character->UnCrouch();
    Play.Wait(0.3f);
    Play.Character->Jump();
    Play.Wait(0.2f);
    FARO_EXPECT(Play.Character->IsCrouched() && Play.Movement->IsMovingOnGround() && Blocked == 1);
    // Al salir se levanta solo.
    Play.Walk(Forward, 1.5f);
    FARO_EXPECT(!Play.Character->IsCrouched());
}

FARO_TEST(CharacterPhysics, ActivatesTriggers)
{
    FCharacterWorld Play;
    UBoxComponent* Trigger =
        Play.AddBox({300, 0, 100}, {50, 100, 100}, FRotator::Zero, EBodyType::Static, ECollisionProfile::Trigger);
    int32 Begins = 0;
    int32 Ends = 0;
    Trigger->OnBeginOverlap.Add([&](UPrimitiveComponent*, UPrimitiveComponent* Other) {
        ++Begins;
        FARO_EXPECT(Other == Play.Character->GetCapsule());
    });
    Trigger->OnEndOverlap.Add([&](UPrimitiveComponent*, UPrimitiveComponent*) { ++Ends; });
    Play.Walk(Forward, 0.8f);
    FARO_EXPECT(Begins == 1 && Ends == 0);
    // Agacharse y levantarse dentro no es salir y volver a entrar.
    Play.Character->Crouch();
    Play.Wait(0.2f);
    Play.Character->UnCrouch();
    Play.Wait(0.2f);
    FARO_EXPECT(Begins == 1 && Ends == 0);
    Play.Walk(Forward, 1.0f);
    FARO_EXPECT(Begins == 1 && Ends == 1);
    FARO_EXPECT(Play.Feet().X > 400.0f);
}

FARO_TEST(CharacterPhysics, PushesDynamicBoxAndRidesElevator)
{
    FCharacterWorld Play;
    UBoxComponent* Box = Play.AddBox({150, 0, 30}, {30, 30, 30}, FRotator::Zero, EBodyType::Dynamic, ECollisionProfile::PhysicsActor);
    Box->MassInKg = 20.0f;
    Box->SetBodyType(EBodyType::Kinematic);
    Box->SetBodyType(EBodyType::Dynamic); // Rehace el cuerpo con la masa nueva.
    Play.Walk(Forward, 2.0f);
    FARO_EXPECT(Box->GetComponentLocation().X > 250.0f);
    FARO_EXPECT(Play.Feet().X < Box->GetComponentLocation().X);

    UBoxComponent* Lift = Play.AddBox({-500, 0, 10}, {100, 100, 10}, FRotator::Zero, EBodyType::Kinematic, ECollisionProfile::BlockAllDynamic);
    Play.Character->SetActorLocation({-500, 0, 21});
    Play.Wait(0.3f);
    for (int32 Index = 0; Index < 120; ++Index)
    {
        Lift->GetOwner()->SetActorLocation(Lift->GetOwner()->GetActorLocation() + FVector3(0, 0, 1));
        Play.Wait(Frame);
    }
    Play.Wait(0.2f);
    FARO_EXPECT_NEAR(Play.Feet().Z, 140.0f, 1.0f);
    FARO_EXPECT(Play.Movement->IsMovingOnGround());
}

// El recorrido del nivel de prueba del Runtime: escalera, plataforma y rampa de bajada, sobre el suelo plano.
FARO_TEST(CharacterPhysics, StairsPlatformAndRampDown)
{
    FCharacterWorld Play(FVector3::Zero, false);
    Play.Movement->bUseGroundPlane = true;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const float HalfHeight = 10.0f * static_cast<float>(Index + 1);
        Play.AddBox({345.0f + 30.0f * static_cast<float>(Index), 0, HalfHeight}, {15, 100, HalfHeight});
    }
    Play.AddBox({600, 0, 50}, {150, 100, 50});
    Play.AddBox({885.7f, 0, 45.3f}, {146.2f, 100, 5}, FRotator(-20.0f, 0.0f, 0.0f));
    int32 Falls = 0;
    int32 Walls = 0;
    Play.Movement->OnMovementModeChanged.Add([&Falls](EMovementMode, EMovementMode New) { Falls += New == EMovementMode::Falling ? 1 : 0; });
    Play.Movement->OnHitWall.Add([&Walls](UPrimitiveComponent*) { ++Walls; });
    float Highest = 0.0f;
    for (int32 Index = 0; Index < 180; ++Index)
    {
        Play.Walk(Forward, Frame);
        Highest = FMath::Max(Highest, Play.Feet().Z);
    }
    FARO_EXPECT_NEAR(Highest, 100.0f, 0.5f);
    FARO_EXPECT(Play.Feet().X > 1100.0f && Falls == 0 && Walls == 0);
    FARO_EXPECT_NEAR(Play.Feet().Z, 0.0f, 0.1f);
    // Y de vuelta: sube la rampa y baja la escalera.
    Play.Walk(-Forward, 3.0f);
    FARO_EXPECT(Play.Feet().X < 250.0f && Falls == 0 && Walls == 0);
}
