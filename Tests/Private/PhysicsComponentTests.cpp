// PhysicsComponentTests.cpp — componentes físicos dentro de un mundo: posición, eventos y destrucción.
#include "Components/ShapeComponents.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Physics;

namespace PhysicsComponentTestTypes
{
    // El nivel guarda las propiedades de los componentes que crea el constructor del actor.
    class ACapsuleTestActor : public AActor
    {
        FARO_CLASS(ACapsuleTestActor, AActor)
    public:
        ACapsuleTestActor() { Capsule = CreateDefaultSubobject<UCapsuleComponent>("Capsula"); }
        UCapsuleComponent* Capsule = nullptr;
    };
    FARO_IMPLEMENT_CLASS(ACapsuleTestActor);
}

namespace
{
    constexpr float Frame = 1.0f / 60.0f;

    // Mundo que se destruye y recoge al terminar la prueba.
    struct FPlayWorld
    {
        UWorld* World = UWorld::CreateWorld("MundoFisica");
        FPlayWorld() { World->BeginPlay(); }
        ~FPlayWorld()
        {
            World->DestroyWorld();
            FGarbageCollector::Collect();
        }
        void Run(int32 Frames)
        {
            for (int32 Index = 0; Index < Frames; ++Index)
            {
                World->Tick(Frame);
            }
        }
        // Actor cuya raíz es una caja (de medio metro de lado si no se dice otra cosa).
        UBoxComponent* AddBox(const FVector3& Location, EBodyType Type, ECollisionProfile Profile, const FVector3& Extent = FVector3(25))
        {
            AActor* Actor = World->SpawnActorDeferred<AActor>(Location);
            UBoxComponent* Box = Actor->CreateDefaultSubobject<UBoxComponent>("Caja");
            Actor->SetActorLocation(Location);
            Box->BoxExtent = Extent;
            Box->BodyType = Type;
            Box->CollisionProfile = Profile;
            World->FinishSpawning(Actor);
            return Box;
        }
        UBoxComponent* AddFloor() { return AddBox({0, 0, -50}, EBodyType::Static, ECollisionProfile::BlockAll, {2000, 2000, 50}); }
    };
}

FARO_TEST(PhysicsComponents, DynamicRootMovesActorAndChildren)
{
    FPlayWorld Play;
    Play.AddFloor();
    UBoxComponent* Box = Play.AddBox({0, 0, 200}, EBodyType::Dynamic, ECollisionProfile::PhysicsActor);
    auto* Mesh = Cast<UStaticMeshComponent>(Box->GetOwner()->AddComponent(UStaticMeshComponent::StaticClass(), "Malla"));
    Mesh->SetRelativeLocation({0, 0, 10});
    FARO_EXPECT(Box->IsSimulatingPhysics() && Box->GetMass() > 0.0f);
    Play.Run(180);
    FARO_EXPECT_NEAR(Box->GetOwner()->GetActorLocation().Z, 25.0f, 1.0f);
    FARO_EXPECT_NEAR(Mesh->GetComponentLocation().Z, 35.0f, 1.0f);
    FARO_EXPECT(!Box->IsPhysicsAwake());
    // Recolocarlo a mano lo despierta.
    Box->GetOwner()->SetActorLocation({300, 0, 100});
    Play.Run(2);
    FARO_EXPECT(Box->IsPhysicsAwake());
    FARO_EXPECT_NEAR(Box->GetComponentLocation().X, 300.0f, 0.1f);
}

FARO_TEST(PhysicsComponents, BodiesExistOnlyWhilePlaying)
{
    UWorld* World = UWorld::CreateWorld("MundoEditor");
    AActor* Actor = World->SpawnActor<AActor>();
    auto* Sphere = Cast<USphereComponent>(Actor->AddComponent(USphereComponent::StaticClass()));
    FARO_EXPECT(!Sphere->HasPhysicsBody());
    World->BeginPlay();
    FARO_EXPECT(Sphere->HasPhysicsBody());
    FARO_EXPECT(World->GetPhysicsWorld().GetCollisionWorld().GetBodyCount() == 1);
    Actor->Destroy();
    FARO_EXPECT(World->GetPhysicsWorld().GetCollisionWorld().GetBodyCount() == 0);
    World->DestroyWorld();
    FGarbageCollector::Collect();
}

FARO_TEST(PhysicsComponents, HitReachesBothSides)
{
    FPlayWorld Play;
    UBoxComponent* Floor = Play.AddFloor();
    UBoxComponent* Box = Play.AddBox({0, 0, 100}, EBodyType::Dynamic, ECollisionProfile::PhysicsActor);
    TArray<FComponentHit> Hits;
    Floor->OnHit.Add([&](const FComponentHit& Hit) { Hits.push_back(Hit); });
    Box->OnHit.Add([&](const FComponentHit& Hit) { Hits.push_back(Hit); });
    Play.Run(120);
    FARO_EXPECT(Hits.size() == 2);
    for (const FComponentHit& Hit : Hits)
    {
        FARO_EXPECT(Hit.Component == Floor ? Hit.Other == Box : (Hit.Component == Box && Hit.Other == Floor));
        FARO_EXPECT(Hit.Normal.Equals(Hit.Component == Box ? FVector3::Up : -FVector3::Up, 0.01f));
        FARO_EXPECT(Hit.ApproachSpeed > 300.0f && Hit.Impulse > 0.0f);
    }
}

FARO_TEST(PhysicsComponents, OverlapDelegatesAndChannelChange)
{
    FPlayWorld Play;
    UBoxComponent* Trigger = Play.AddBox(FVector3::Zero, EBodyType::Static, ECollisionProfile::Trigger, FVector3(100));
    UBoxComponent* Walker = Play.AddBox({500, 0, 0}, EBodyType::Kinematic, ECollisionProfile::Pawn);
    int32 Begins = 0;
    int32 Ends = 0;
    Trigger->OnBeginOverlap.Add([&](UPrimitiveComponent* Self, UPrimitiveComponent* Other)
                                { Begins += Self == Trigger && Other == Walker ? 1 : 100; });
    Trigger->OnEndOverlap.Add([&](UPrimitiveComponent* Self, UPrimitiveComponent* Other)
                              { Ends += Self == Trigger && Other == Walker ? 1 : 100; });
    Play.Run(5);
    FARO_EXPECT(Begins == 0);
    Walker->SetWorldLocation({50, 0, 0});
    Play.Run(5);
    FARO_EXPECT(Begins == 1 && Ends == 0 && Walker->IsOverlapping(Trigger) && Trigger->IsOverlapping(Walker));
    Walker->SetCollisionResponse(ECollisionChannel::WorldDynamic, ECollisionResponse::Ignore);
    Play.Run(2);
    FARO_EXPECT(Begins == 1 && Ends == 1 && Trigger->GetOverlappingComponents().empty());
    Walker->SetCollisionProfile(ECollisionProfile::Pawn);
    Play.Run(2);
    FARO_EXPECT(Begins == 2 && Ends == 1);
    Walker->SetWorldLocation({500, 0, 0});
    Play.Run(2);
    FARO_EXPECT(Begins == 2 && Ends == 2);
}

FARO_TEST(PhysicsComponents, DestroyingInsideEventsIsSafe)
{
    FPlayWorld Play;
    // Una moneda que se destruye al tocarla. Quien la toca debe quedarse sin solapes pendientes.
    UBoxComponent* Coin = Play.AddBox(FVector3::Zero, EBodyType::Static, ECollisionProfile::Trigger);
    UBoxComponent* Player = Play.AddBox({10, 0, 0}, EBodyType::Kinematic, ECollisionProfile::Pawn);
    int32 Collected = 0;
    int32 PlayerBegins = 0;
    int32 PlayerEnds = 0;
    Coin->OnBeginOverlap.Add(
        [&](UPrimitiveComponent* Self, UPrimitiveComponent*)
        {
            ++Collected;
            Self->GetOwner()->Destroy();
        });
    Player->OnBeginOverlap.Add([&](UPrimitiveComponent*, UPrimitiveComponent*) { ++PlayerBegins; });
    Player->OnEndOverlap.Add([&](UPrimitiveComponent*, UPrimitiveComponent*) { ++PlayerEnds; });
    // Y dos cajas que se destruyen al chocar con el suelo.
    UBoxComponent* Floor = Play.AddBox({1000, 0, -50}, EBodyType::Static, ECollisionProfile::BlockAll, {500, 500, 50});
    int32 Broken = 0;
    for (const float X : {900.0f, 1100.0f})
    {
        Play.AddBox({X, 0, 60}, EBodyType::Dynamic, ECollisionProfile::PhysicsActor)
            ->OnHit.Add(
                [&](const FComponentHit& Hit)
                {
                    ++Broken;
                    Hit.Component->GetOwner()->Destroy();
                });
    }
    Play.Run(60);
    FGarbageCollector::Collect();
    Play.Run(10);
    FARO_EXPECT(Collected == 1 && Broken == 2);
    FARO_EXPECT(Player->GetOverlappingComponents().empty());
    FARO_EXPECT(PlayerBegins == PlayerEnds);
    FARO_EXPECT(Floor->HasPhysicsBody());
    FARO_EXPECT(Play.World->GetPhysicsWorld().GetCollisionWorld().GetBodyCount() == 2);
}

FARO_TEST(PhysicsComponents, DestroyedNeighbourEndsOverlap)
{
    FPlayWorld Play;
    UBoxComponent* Trigger = Play.AddBox(FVector3::Zero, EBodyType::Static, ECollisionProfile::Trigger);
    UBoxComponent* Guest = Play.AddBox({10, 0, 0}, EBodyType::Kinematic, ECollisionProfile::Pawn);
    int32 Ends = 0;
    Trigger->OnEndOverlap.Add([&](UPrimitiveComponent*, UPrimitiveComponent* Other) { Ends += Other == Guest ? 1 : 100; });
    Play.Run(2);
    FARO_EXPECT(Trigger->IsOverlapping(Guest));
    Guest->GetOwner()->Destroy();
    FARO_EXPECT(Ends == 1 && Trigger->GetOverlappingComponents().empty());
}

FARO_TEST(PhysicsComponents, ScaleAndSizeChangeTheBody)
{
    FPlayWorld Play;
    Play.AddFloor();
    UBoxComponent* Box = Play.AddBox({0, 0, 30}, EBodyType::Dynamic, ECollisionProfile::PhysicsActor);
    const float Mass = Box->GetMass();
    Box->SetRelativeScale3D(FVector3(2));
    FARO_EXPECT_NEAR(Box->GetMass(), Mass * 8.0f, Mass * 0.01f);
    FARO_EXPECT(Play.World->GetPhysicsWorld().GetCollisionWorld().GetBodyCount() == 2);
    Play.Run(120);
    FARO_EXPECT_NEAR(Box->GetComponentLocation().Z, 50.0f, 1.0f);
    // Como en Detalles: se escribe la propiedad y se avisa.
    Box->BoxExtent = FVector3(10);
    Box->PostEditChangeProperty("BoxExtent");
    FARO_EXPECT_NEAR(Box->GetMass(), 64.0f, 0.1f);
}

FARO_TEST(PhysicsComponents, DynamicChildDetachesAndSiblingsIgnoreEachOther)
{
    FPlayWorld Play;
    AActor* Parent = Play.World->SpawnActorDeferred<AActor>();
    auto* Root = Parent->CreateDefaultSubobject<UBoxComponent>("Base");
    auto* Child = Parent->CreateDefaultSubobject<USphereComponent>("Bola");
    Child->BodyType = EBodyType::Dynamic;
    Child->AttachToComponent(Root, EAttachmentRule::KeepRelative);
    Child->SetRelativeLocation({0, 0, 20});
    Play.World->FinishSpawning(Parent);
    FARO_EXPECT(Child->GetAttachParent() == nullptr);
    Play.Run(60);
    FARO_EXPECT(Child->GetComponentLocation().Z < -300.0f); // Ha atravesado la base de su propio actor.
    FARO_EXPECT(Root->GetComponentLocation().Equals(FVector3::Zero));
}

FARO_TEST(PhysicsComponents, PropertiesSurviveSaving)
{
    UWorld* World = UWorld::CreateWorld("MundoGuardar");
    UCapsuleComponent* Capsule = World->SpawnActor<PhysicsComponentTestTypes::ACapsuleTestActor>()->Capsule;
    Capsule->BodyType = EBodyType::Dynamic;
    Capsule->CollisionProfile = ECollisionProfile::Pawn;
    Capsule->CapsuleHalfHeight = 70.0f;
    const FJsonValue Json = UWorld::SaveLevelToJson(*World->GetPersistentLevel());
    UWorld* Loaded = UWorld::CreateWorld("MundoCargar");
    FARO_EXPECT(Loaded->LoadLevelFromJson(*Loaded->GetPersistentLevel(), Json));
    const TArray<AActor*> Actors = Loaded->GetAllActors();
    const UCapsuleComponent* Copy = Actors.empty() ? nullptr : Actors[0]->FindComponentByClass<UCapsuleComponent>();
    FARO_EXPECT(Copy != nullptr && Copy->BodyType == EBodyType::Dynamic && Copy->CollisionProfile == ECollisionProfile::Pawn &&
                Copy->CapsuleHalfHeight == 70.0f);
    World->DestroyWorld();
    Loaded->DestroyWorld();
    FGarbageCollector::Collect();
}
