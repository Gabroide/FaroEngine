// SonarTests.cpp — etapa 09C: qué ve el sonar en cada dirección y cómo lo cuenta.
#include "Components/CharacterMovementComponent.h"
#include "Components/ShapeComponents.h"
#include "Components/SonarComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Physics;

namespace
{
    struct FSonarWorld
    {
        UWorld* World = UWorld::CreateWorld("MundoSonar");
        ACharacter* Character = nullptr;
        USonarComponent* Sonar = nullptr;

        FSonarWorld()
        {
            World->BeginPlay();
            Character = World->SpawnActor<ACharacter>(FVector3::Zero);
            Character->GetCharacterMovement()->bUseGroundPlane = false;
            Sonar = Cast<USonarComponent>(Character->AddComponent(USonarComponent::StaticClass(), "Sonar"));
        }
        ~FSonarWorld()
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
        void AddFloor() { AddBox({0, 0, -50}, {3000, 3000, 50}); }
    };
}

FARO_TEST(Sonar, ClassifiesObstacles)
{
    FSonarWorld Play;
    Play.AddFloor();
    FARO_EXPECT(Play.Sonar->Ping().Type == ESonarObstacle::Clear);
    FARO_EXPECT_NEAR(Play.Sonar->Ping().Distance, 1000.0f, 0.1f);

    UBoxComponent* Wall = Play.AddBox({310, 0, 150}, {10, 100, 150});
    FSonarHit Hit = Play.Sonar->Ping(0.0f);
    FARO_EXPECT(Hit.Type == ESonarObstacle::Wall && Hit.Component == Wall);
    FARO_EXPECT_NEAR(Hit.Distance, 300.0f, 0.1f);

    Play.AddBox({0, 220, 9}, {100, 20, 9}); // Escalón a la derecha (+Y).
    Hit = Play.Sonar->Ping(90.0f);
    FARO_EXPECT(Hit.Type == ESonarObstacle::Step);
    FARO_EXPECT_NEAR(Hit.Height, 18.0f, 0.1f);
    FARO_EXPECT_NEAR(Hit.Distance, 200.0f, 0.1f);

    // Un tablero a la altura del pecho también corta el paso, aunque por debajo quede libre.
    Play.AddBox({0, -300, 110}, {100, 50, 10});
    Hit = Play.Sonar->Ping(-90.0f);
    FARO_EXPECT(Hit.Type == ESonarObstacle::Wall);
    FARO_EXPECT_NEAR(Hit.Distance, 250.0f, 0.1f);

    Play.AddBox({-400, 0, 50}, {30, 30, 50}, FRotator::Zero, EBodyType::Dynamic, ECollisionProfile::PhysicsActor);
    FARO_EXPECT(Play.Sonar->Ping(180.0f).Type == ESonarObstacle::Movable);
    Play.World->SpawnActor<ACharacter>(FVector3(-200, 0, 0));
    FARO_EXPECT(Play.Sonar->Ping(180.0f).Type == ESonarObstacle::Character);
}

FARO_TEST(Sonar, RampsAndTriggers)
{
    FSonarWorld Play;
    Play.AddFloor();
    Play.AddBox({500, 0, 0}, {300, 100, 10}, FRotator(25.0f, 0.0f, 0.0f));
    FARO_EXPECT(Play.Sonar->Ping(0.0f).Type == ESonarObstacle::Ramp);
    // Demasiado inclinada para andar: es una pared.
    Play.Sonar->WalkableSlope = 20.0f;
    FARO_EXPECT(Play.Sonar->Ping(0.0f).Type == ESonarObstacle::Wall);
    // Una zona de detección no cierra el paso.
    Play.AddBox({0, 200, 100}, {100, 50, 100}, FRotator::Zero, EBodyType::Static, ECollisionProfile::Trigger);
    FARO_EXPECT(Play.Sonar->Ping(90.0f).Type == ESonarObstacle::Clear);
}

FARO_TEST(Sonar, DropsAndStairsDown)
{
    FSonarWorld Play;
    Play.AddBox({0, 0, -50}, {325, 1000, 50}); // El suelo acaba en X = 325.
    FSonarHit Hit = Play.Sonar->Ping(0.0f);
    FARO_EXPECT(Hit.Type == ESonarObstacle::Drop && Hit.Component == nullptr);
    FARO_EXPECT_NEAR(Hit.Distance, 325.0f, 3.0f);
    // Con una escalera de bajada en ese borde ya no es un desnivel.
    for (int32 Index = 0; Index < 30; ++Index)
    {
        Play.AddBox({340.0f + 30.0f * static_cast<float>(Index), 0, -18.0f * static_cast<float>(Index + 1) - 50.0f}, {15, 1000, 50});
    }
    FARO_EXPECT(Play.Sonar->Ping(0.0f).Type == ESonarObstacle::Clear);
    // El suelo plano del movimiento, que no tiene cuerpo físico, también cuenta como suelo.
    Play.Character->GetCharacterMovement()->bUseGroundPlane = true;
    FARO_EXPECT(Play.Sonar->Ping(180.0f).Type == ESonarObstacle::Clear);
}

FARO_TEST(Sonar, ScanOrderAndDescription)
{
    FSonarWorld Play;
    Play.AddFloor();
    Play.AddBox({260, 0, 150}, {10, 50, 150});
    Play.AddBox({0, 120, 9}, {50, 20, 9});
    const TArray<FSonarHit> Hits = Play.Sonar->Scan();
    FARO_EXPECT(Hits.size() == 5);
    FARO_EXPECT_NEAR(Hits[0].Angle, -90.0f, 0.01f);
    FARO_EXPECT_NEAR(Hits[4].Angle, 90.0f, 0.01f);
    FARO_EXPECT(USonarComponent::DescribeScan(Hits) ==
                "Delante, pared a 2,5 metros. A la derecha, escalón de 18 centímetros a 1 metro. "
                "Libre: delante a la izquierda, delante a la derecha, a la izquierda.");
    // "Delante" puede ser otra dirección: la de la cámara.
    FARO_EXPECT(Play.Sonar->Scan(90.0f)[2].Type == ESonarObstacle::Step);
    // En una vuelta entera no se repite ninguna dirección.
    Play.Sonar->FanAngle = 360.0f;
    Play.Sonar->DirectionCount = 8;
    const TArray<FSonarHit> Around = Play.Sonar->Scan();
    FARO_EXPECT_NEAR(Around.front().Angle, -180.0f, 0.01f);
    FARO_EXPECT_NEAR(Around.back().Angle, 135.0f, 0.01f);
    FARO_EXPECT(USonarComponent::DescribeScan({}) == "Camino libre.");
}
