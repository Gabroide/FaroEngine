// CollisionViewTests.cpp — etapa 09C: contornos, descripciones y órdenes de colisión del editor.
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "Transactions/ActorSnapshot.h"
#include "Viewport/CollisionView.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    // Caja de malla de 100 x 100 x 50 apoyada en el origen del actor.
    void MakeCorners(const AActor& Actor, FVector3 OutCorners[8])
    {
        for (int32 Index = 0; Index < 8; ++Index)
        {
            OutCorners[Index] = Actor.GetActorTransform().TransformPosition(
                {(Index & 1) ? 50.0f : -50.0f, (Index & 2) ? 50.0f : -50.0f, (Index & 4) ? 50.0f : 0.0f});
        }
    }

    struct FCollisionScene
    {
        FEditorWorld World;
        AActor* Actor = nullptr;
        FCollisionScene()
        {
            World.Initialize(300.0f);
            Actor = World.SpawnMeshActor({100, 0, 0}, "Meshes/Muestra.gltf", "Faro");
        }
        ~FCollisionScene() { World.Shutdown(); }
        UPrimitiveComponent* Add(ECollisionShapeKind Kind)
        {
            FVector3 Corners[8];
            MakeCorners(*Actor, Corners);
            return AddCollision(*Actor, Kind, Corners);
        }
    };
}

FARO_TEST(CollisionView, DescribesShapes)
{
    FCollisionScene Scene;
    UPrimitiveComponent* Box = Scene.Add(ECollisionShapeKind::Box);
    FARO_EXPECT(DescribeCollision(*Box) == "Caja de colisión, 100 por 100 por 50 centímetros, bloquea al jugador");
    FARO_EXPECT(Box->GetComponentLocation().Equals(FVector3(100, 0, 25), 0.01f));
    Box->SetCollisionProfile(Physics::ECollisionProfile::Trigger);
    FARO_EXPECT(DescribeCollision(*Box).EndsWith("detecta al jugador sin bloquearlo"));
    Box->SetCollisionProfile(Physics::ECollisionProfile::NoCollision);
    FARO_EXPECT(DescribeCollision(*Box).EndsWith("no afecta al jugador"));
    Cast<UBoxComponent>(Box)->SetBoxExtent({0, 0, 0});
    FARO_EXPECT(DescribeCollision(*Box).Contains("no válidas") && BuildCollisionOutline(*Box).empty());

    FARO_EXPECT(DescribeCollision(*Scene.Add(ECollisionShapeKind::Sphere)) ==
                "Esfera de colisión, 50 centímetros de radio, bloquea al jugador");
    // Más ancha que alta: la cápsula crece hasta ser una bola.
    FARO_EXPECT(DescribeCollision(*Scene.Add(ECollisionShapeKind::Capsule)) ==
                "Cápsula de colisión, 50 centímetros de radio y 100 de alto, bloquea al jugador");
}

FARO_TEST(CollisionView, FitsScaledActor)
{
    FCollisionScene Scene;
    Scene.Actor->SetActorTransform(FTransform(FRotator(0, 90, 0).Quaternion(), {0, 0, 0}, {2, 1, 3}));
    // Las medidas dichas son las del mundo; el giro no las cambia.
    FARO_EXPECT(DescribeCollision(*Scene.Add(ECollisionShapeKind::Box)).Contains("200 por 100 por 150"));
    FARO_EXPECT(DescribeCollision(*Scene.Add(ECollisionShapeKind::Sphere)).Contains(", 100 centímetros de radio"));
    FARO_EXPECT(DescribeCollision(*Scene.Add(ECollisionShapeKind::Capsule)).Contains("100 centímetros de radio y 200 de alto"));
}

FARO_TEST(CollisionView, OutlineShowsResponseWithoutColor)
{
    FCollisionScene Scene;
    UPrimitiveComponent* Box = Scene.Add(ECollisionShapeKind::Box);
    const auto TotalLength = [Box] {
        float Length = 0.0f;
        for (const FCollisionSegment& Segment : BuildCollisionOutline(*Box))
        {
            Length += (Segment.B - Segment.A).Length();
        }
        return Length;
    };
    FARO_EXPECT(BuildCollisionOutline(*Box).size() == 12);
    FARO_EXPECT_NEAR(TotalLength(), 1000.0f, 0.1f); // 8 aristas de 100 y 4 de 50.
    Box->SetCollisionProfile(Physics::ECollisionProfile::Trigger);
    FARO_EXPECT_NEAR(TotalLength(), 1000.0f * 5.0f / 9.0f, 0.1f);
    Box->SetCollisionProfile(Physics::ECollisionProfile::NoCollision);
    FARO_EXPECT_NEAR(TotalLength(), 1000.0f * 5.0f / 17.0f, 0.1f);
    // Todos los puntos de la cápsula están sobre su superficie.
    const UPrimitiveComponent* Capsule = Scene.Add(ECollisionShapeKind::Capsule);
    for (const FCollisionSegment& Segment : BuildCollisionOutline(*Capsule))
    {
        FARO_EXPECT_NEAR((Segment.A - Capsule->GetComponentLocation()).Length(), 50.0f, 0.1f);
    }
}

FARO_TEST(CollisionView, RemoveCopyAndSnapshot)
{
    FCollisionScene Scene;
    FARO_EXPECT(!HasRemovableCollision(*Scene.Actor));
    const FActorSnapshot Empty = FActorSnapshot::Capture(*Scene.Actor);
    Scene.Add(ECollisionShapeKind::Box)->SetCollisionProfile(Physics::ECollisionProfile::Trigger);
    Scene.Add(ECollisionShapeKind::Sphere);
    const FActorSnapshot Full = FActorSnapshot::Capture(*Scene.Actor);
    const FString Before = DescribeCollision(*Scene.Actor->FindComponentByClass<UBoxComponent>());

    // Duplicar se lleva las formas, con sus valores.
    const TArray<AActor*> Copies = Scene.World.DuplicateActors({Scene.Actor}, {500, 0, 0});
    FARO_EXPECT(Copies.size() == 1);
    const auto* Copied = Copies[0]->FindComponentByClass<UBoxComponent>();
    FARO_EXPECT(Copied != nullptr && DescribeCollision(*Copied) == Before);
    FARO_EXPECT(Copied->GetComponentLocation().Equals(FVector3(600, 0, 25), 0.01f));
    FARO_EXPECT(Copies[0]->FindComponentByClass<USphereComponent>() != nullptr);

    // Deshacer y rehacer.
    Empty.Restore(*Scene.Actor);
    FARO_EXPECT(!HasRemovableCollision(*Scene.Actor));
    Full.Restore(*Scene.Actor);
    const auto* Restored = Scene.Actor->FindComponentByClass<UBoxComponent>();
    FARO_EXPECT(Restored != nullptr && DescribeCollision(*Restored) == Before);
    FARO_EXPECT(Restored->GetComponentLocation().Equals(FVector3(100, 0, 25), 0.01f));

    FARO_EXPECT(RemoveCollision(*Scene.Actor) == 2 && !HasRemovableCollision(*Scene.Actor));
    FARO_EXPECT(Scene.Actor->GetRootComponent() != nullptr);
}
