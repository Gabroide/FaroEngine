// PhysicsTests.cpp — cuerpos rígidos: masa, caída, rebote, fricción, pilas, reposo, canales y eventos.
#include <algorithm>
#include <chrono>
#include <cmath>

#include "Log.h"
#include "PhysicsWorld.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Physics;

namespace
{
    constexpr float Step = FPhysicsWorld::FixedStep;

    FCollisionBodyId AddBox(FPhysicsWorld& World, const FVector3& HalfExtent, const FVector3& Position,
                            EBodyType Type = EBodyType::Dynamic, ECollisionProfile Profile = ECollisionProfile::PhysicsActor)
    {
        FRigidBodyDesc Desc;
        Desc.Shape = FBoxShape::Create(HalfExtent);
        Desc.Pose.Position = Position;
        Desc.Type = Type;
        Desc.Filter = MakeFilter(GetProfileResponses(Profile));
        return World.AddBody(Desc);
    }

    // Suelo con la cara de arriba en Z = 0.
    FCollisionBodyId AddFloor(FPhysicsWorld& World)
    {
        return AddBox(World, {5000, 5000, 50}, {0, 0, -50}, EBodyType::Static, ECollisionProfile::BlockAll);
    }

    void Run(FPhysicsWorld& World, float Seconds)
    {
        const int32 Steps = static_cast<int32>(std::lround(Seconds / Step));
        for (int32 Index = 0; Index < Steps; ++Index)
        {
            World.Simulate(Step);
        }
    }

    // Suelo de triángulos en Z = 0, de Cells x Cells cuadros, con el origen en su centro.
    FShapePtr MakeGrid(int32 Cells, float CellSize)
    {
        TArray<FVector3> Vertices;
        TArray<uint32> Indices;
        const float Half = 0.5f * static_cast<float>(Cells) * CellSize;
        for (int32 Y = 0; Y <= Cells; ++Y)
        {
            for (int32 X = 0; X <= Cells; ++X)
            {
                Vertices.push_back({static_cast<float>(X) * CellSize - Half, static_cast<float>(Y) * CellSize - Half, 0.0f});
            }
        }
        const uint32 Row = static_cast<uint32>(Cells) + 1;
        for (uint32 Y = 0; Y + 1 < Row; ++Y)
        {
            for (uint32 X = 0; X + 1 < Row; ++X)
            {
                const uint32 Corner = Y * Row + X;
                for (const uint32 Offset : {0u, 1u, Row + 1u, 0u, Row + 1u, Row})
                {
                    Indices.push_back(Corner + Offset);
                }
            }
        }
        return FTriangleMeshShape::Create(Vertices, Indices);
    }
}

// --- Canales ------------------------------------------------------------------------------------

FARO_TEST(Physics, ProfilesUseLeastRestrictiveResponse)
{
    const FCollisionResponses Block = GetProfileResponses(ECollisionProfile::BlockAll);
    const FCollisionResponses Actor = GetProfileResponses(ECollisionProfile::PhysicsActor);
    const FCollisionResponses Trigger = GetProfileResponses(ECollisionProfile::Trigger);
    const FCollisionResponses None = GetProfileResponses(ECollisionProfile::NoCollision);
    FARO_EXPECT(GetCombinedResponse(Block, Actor) == ECollisionResponse::Block);
    FARO_EXPECT(GetCombinedResponse(Trigger, Actor) == ECollisionResponse::Overlap);
    FARO_EXPECT(GetCombinedResponse(Actor, Trigger) == ECollisionResponse::Overlap);
    FARO_EXPECT(GetCombinedResponse(None, Block) == ECollisionResponse::Ignore);

    // Los filtros por bits deben decir exactamente lo mismo que los perfiles, para todas las parejas.
    constexpr ECollisionProfile All[] = {ECollisionProfile::NoCollision, ECollisionProfile::BlockAll,     ECollisionProfile::BlockAllDynamic,
                                         ECollisionProfile::OverlapAll,  ECollisionProfile::PhysicsActor, ECollisionProfile::Pawn,
                                         ECollisionProfile::Trigger};
    for (const ECollisionProfile ProfileA : All)
    {
        for (const ECollisionProfile ProfileB : All)
        {
            const FCollisionResponses A = GetProfileResponses(ProfileA);
            const FCollisionResponses B = GetProfileResponses(ProfileB);
            const ECollisionResponse Expected = GetCombinedResponse(A, B);
            FARO_EXPECT(MakeFilter(A).Accepts(MakeFilter(B)) == (Expected != ECollisionResponse::Ignore));
            FARO_EXPECT(MakeFilter(A).Blocks(MakeFilter(B)) == (Expected == ECollisionResponse::Block));
        }
    }
}

FARO_TEST(Physics, TraceChannelIgnoresTriggers)
{
    FPhysicsWorld World;
    AddBox(World, FVector3(50), {200, 0, 0}, EBodyType::Static, ECollisionProfile::Trigger);
    const FCollisionBodyId Wall = AddBox(World, FVector3(50), {500, 0, 0}, EBodyType::Static, ECollisionProfile::BlockAll);
    FHitResult Hit;
    FARO_EXPECT(World.GetCollisionWorld().RaycastSingle({0, 0, 0}, {1000, 0, 0}, Hit, MakeTraceFilter(ECollisionChannel::Visibility)));
    FARO_EXPECT(Hit.Body == Wall);
    FARO_EXPECT(!World.GetCollisionWorld().RaycastSingle({0, 0, 0}, {1000, 0, 0}, Hit, MakeTraceFilter(ECollisionChannel::Visibility, Wall)));
}

// --- Dinámica -----------------------------------------------------------------------------------

FARO_TEST(Physics, MassFollowsVolumeUnlessGiven)
{
    FPhysicsWorld World;
    FRigidBodyDesc Desc;
    Desc.Shape = FBoxShape::Create(FVector3(50));
    FARO_EXPECT_NEAR(World.GetMass(World.AddBody(Desc)), 1000.0f, 0.1f); // Un metro cúbico de agua.
    Desc.Mass = 20.0f;
    FARO_EXPECT_NEAR(World.GetMass(World.AddBody(Desc)), 20.0f, 0.001f);
    Desc.Mass = 0.0f;
    // Una envolvente con forma de caja y descentrada pesa y gira como la caja.
    const FVector3 Corners[] = {{0, 0, 0},   {100, 0, 0},   {100, 60, 0},   {0, 60, 0},
                                {0, 0, 40}, {100, 0, 40}, {100, 60, 40}, {0, 60, 40}};
    Desc.Shape = FConvexHullShape::Create(Corners);
    const FCollisionBodyId Hull = World.AddBody(Desc);
    Desc.Shape = FBoxShape::Create({50, 30, 20});
    const FCollisionBodyId Box = World.AddBody(Desc);
    FARO_EXPECT_NEAR(World.GetMass(Hull), World.GetMass(Box), 0.01f);
    // El mismo golpe en el mismo punto relativo al centro debe dar el mismo giro.
    const FVector3 Impulse(1000, -2000, 3000);
    World.AddImpulseAtLocation(Hull, Impulse, FVector3(50, 30, 20) + FVector3(30, 20, 10));
    World.AddImpulseAtLocation(Box, Impulse, {30, 20, 10});
    FARO_EXPECT(World.GetAngularVelocity(Hull).Length() > 0.01f);
    FARO_EXPECT(World.GetAngularVelocity(Hull).Equals(World.GetAngularVelocity(Box), 1.0e-3f));

    Desc.Shape = MakeGrid(1, 100);
    FARO_EXPECT(!World.AddBody(Desc).IsValid()); // Una malla no tiene volumen: no puede ser dinámica.
}

FARO_TEST(Physics, FreeFallMatchesFormula)
{
    FPhysicsWorld World;
    FRigidBodyDesc Desc;
    Desc.Shape = FSphereShape::Create(20.0f);
    Desc.LinearDamping = 0.0f;
    const FCollisionBodyId Falling = World.AddBody(Desc);
    Desc.bEnableGravity = false;
    Desc.Pose.Position = {500, 0, 0};
    const FCollisionBodyId Floating = World.AddBody(Desc);
    Run(World, 1.0f);
    FARO_EXPECT_NEAR(World.GetPose(Falling).Position.Z, -490.0f, 3.0f);
    FARO_EXPECT_NEAR(World.GetLinearVelocity(Falling).Z, -980.0f, 0.5f);
    FARO_EXPECT(World.GetPose(Floating).Position.Equals({500, 0, 0}));
}

FARO_TEST(Physics, FixedStepDoesNotDependOnFrameRate)
{
    const auto DropFor = [](float FrameSeconds, int32 Frames)
    {
        FPhysicsWorld World;
        AddFloor(World);
        const FCollisionBodyId Box = AddBox(World, FVector3(20), {0, 0, 300});
        for (int32 Index = 0; Index < Frames; ++Index)
        {
            World.Simulate(FrameSeconds);
        }
        return World.GetPose(Box).Position.Z;
    };
    const float At60 = DropFor(1.0f / 60.0f, 60);
    FARO_EXPECT(DropFor(1.0f / 30.0f, 30) == At60);
    FARO_EXPECT(DropFor(1.0f / 240.0f, 240) == At60);

    FPhysicsWorld World;
    FARO_EXPECT(World.Simulate(10.0f) == FPhysicsWorld::MaxStepsPerFrame);
    FARO_EXPECT(World.Simulate(0.0f) == 0);
}

FARO_TEST(Physics, RestitutionControlsBounce)
{
    const auto BounceHeight = [](float Restitution)
    {
        FPhysicsWorld World;
        AddFloor(World);
        FRigidBodyDesc Desc;
        Desc.Shape = FSphereShape::Create(20.0f);
        Desc.Pose.Position = {0, 0, 220};
        Desc.LinearDamping = 0.0f;
        Desc.Restitution = Restitution;
        const FCollisionBodyId Ball = World.AddBody(Desc);
        float Highest = 0.0f;
        bool bBounced = false;
        for (int32 Index = 0; Index < 120; ++Index)
        {
            World.Simulate(Step);
            bBounced = bBounced || !World.GetHitEvents().empty();
            if (bBounced)
            {
                Highest = FMath::Max(Highest, World.GetPose(Ball).Position.Z - 20.0f);
            }
        }
        return Highest;
    };
    FARO_EXPECT(BounceHeight(0.0f) < 2.0f);
    FARO_EXPECT_NEAR(BounceHeight(0.5f), 50.0f, 8.0f); // La altura va con el cuadrado del coeficiente.
    FARO_EXPECT_NEAR(BounceHeight(1.0f), 200.0f, 15.0f);
}

FARO_TEST(Physics, FrictionHoldsOnGentleSlopes)
{
    // Rampa de 20°: la tangente es 0,36, así que con 0,6 se queda y con 0,1 resbala.
    const auto SlideDistance = [](float Friction)
    {
        FPhysicsWorld World;
        const FQuat Tilt = FRotator(20.0f, 0.0f, 0.0f).Quaternion();
        FRigidBodyDesc Desc;
        Desc.Friction = Friction;
        Desc.Shape = FBoxShape::Create({2000, 500, 50});
        Desc.Pose = {FVector3::Zero, Tilt};
        Desc.Type = EBodyType::Static;
        World.AddBody(Desc);
        Desc.Shape = FBoxShape::Create(FVector3(25));
        Desc.Pose.Position = Tilt.RotateVector({0, 0, 75});
        Desc.Type = EBodyType::Dynamic;
        const FCollisionBodyId Box = World.AddBody(Desc);
        Run(World, 2.0f);
        return FVector3::Distance(World.GetPose(Box).Position, Desc.Pose.Position);
    };
    FARO_EXPECT(SlideDistance(0.6f) < 1.0f);
    // a = g (sen 20° - 0,1 cos 20°) = 243 cm/s²; en 2 s, 486 cm.
    FARO_EXPECT_NEAR(SlideDistance(0.1f), 486.0f, 30.0f);
}

FARO_TEST(Physics, FastBodiesDoNotTunnel)
{
    FPhysicsWorld World;
    AddBox(World, {2, 500, 500}, {1000, 0, 0}, EBodyType::Static, ECollisionProfile::BlockAll);
    FRigidBodyDesc Desc;
    Desc.Shape = FSphereShape::Create(5.0f);
    Desc.bEnableGravity = false;
    Desc.LinearVelocity = {30000, 0, 0};
    const FCollisionBodyId Bullet = World.AddBody(Desc);
    Run(World, 1.0f);
    FARO_EXPECT(World.GetPose(Bullet).Position.X < 1000.0f);
}

FARO_TEST(Physics, StackStandsAndSleeps)
{
    FPhysicsWorld World;
    AddFloor(World);
    TArray<FCollisionBodyId> Boxes;
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Boxes.push_back(AddBox(World, FVector3(25), {0, 0, 25.0f + 50.0f * static_cast<float>(Index)}));
    }
    Run(World, 5.0f);
    for (size_t Index = 0; Index < Boxes.size(); ++Index)
    {
        const FVector3 Position = World.GetPose(Boxes[Index]).Position;
        FARO_EXPECT(std::abs(Position.X) < 1.0f && std::abs(Position.Y) < 1.0f);
        // Los contactos son blandos: cada junta cede un poco, y los huecos se suman hacia arriba.
        FARO_EXPECT_NEAR(Position.Z, 25.0f + 50.0f * static_cast<float>(Index), 0.5f + 0.35f * static_cast<float>(Index));
    }
    FARO_EXPECT(World.GetAwakeBodyCount() == 0);

    // Un empujón a la de arriba despierta toda la pila; quitar la de abajo la hace caer.
    World.AddImpulse(Boxes.back(), {10, 0, 0});
    World.Simulate(Step);
    FARO_EXPECT(World.GetAwakeBodyCount() == 10);
    Run(World, 3.0f);
    FARO_EXPECT(World.GetAwakeBodyCount() == 0);
    World.RemoveBody(Boxes.front());
    Run(World, 3.0f);
    FARO_EXPECT_NEAR(World.GetPose(Boxes.back()).Position.Z, 425.0f, 3.0f);
}

FARO_TEST(Physics, BodiesSlideSmoothlyOverMeshes)
{
    // Las aristas entre triángulos no deben notarse: igual que sobre un suelo de una pieza.
    for (const FShapePtr& Shape : {FShapePtr(FBoxShape::Create(FVector3(20))), FShapePtr(FSphereShape::Create(20.0f)),
                                   FShapePtr(FCapsuleShape::Create(20.0f, 40.0f))})
    {
        float Travelled[2] = {};
        for (int32 Kind = 0; Kind < 2; ++Kind)
        {
            FPhysicsWorld World;
            FRigidBodyDesc Desc;
            Desc.Friction = 0.0f;
            Desc.Type = EBodyType::Static;
            Desc.Shape = Kind == 0 ? FShapePtr(FBoxShape::Create({1500, 1500, 50})) : MakeGrid(60, 50.0f);
            Desc.Pose.Position = {0, 0, Kind == 0 ? -50.0f : 0.0f};
            World.AddBody(Desc);
            Desc.Type = EBodyType::Dynamic;
            Desc.Shape = Shape;
            Desc.Pose.Position = {-600, 13, Shape->GetType() == EShapeType::Capsule ? 40.0f : 20.0f};
            Desc.LinearDamping = 0.0f;
            Desc.LinearVelocity = {500, 70, 0};
            const FCollisionBodyId Body = World.AddBody(Desc);
            float Highest = 0.0f;
            for (int32 Index = 0; Index < 120; ++Index)
            {
                World.Simulate(Step);
                Highest = FMath::Max(Highest, World.GetPose(Body).Position.Z);
            }
            FARO_EXPECT(Highest < Desc.Pose.Position.Z + 0.5f);
            Travelled[Kind] = World.GetPose(Body).Position.X + 600.0f;
        }
        FARO_EXPECT_NEAR(Travelled[1], Travelled[0], 5.0f);
        FARO_EXPECT_NEAR(Travelled[1], 1000.0f, 10.0f);
    }
}

FARO_TEST(Physics, KinematicBodiesPushAndCarry)
{
    FPhysicsWorld World;
    const FCollisionBodyId Lift = AddBox(World, {100, 100, 10}, {0, 0, -10}, EBodyType::Kinematic, ECollisionProfile::BlockAllDynamic);
    const FCollisionBodyId Box = AddBox(World, FVector3(25), {0, 0, 25});
    Run(World, 2.0f);
    FARO_EXPECT(!World.IsAwake(Box));
    // Sube 100 cm en un segundo con la caja dormida encima: debe despertarla y llevársela.
    for (int32 Index = 1; Index <= 60; ++Index)
    {
        World.SetKinematicTarget(Lift, {{0, 0, -10.0f + 100.0f * static_cast<float>(Index) / 60.0f}, FQuat::Identity});
        World.Simulate(Step);
    }
    FARO_EXPECT_NEAR(World.GetPose(Lift).Position.Z, 90.0f, 0.001f);
    Run(World, 2.0f);
    FARO_EXPECT_NEAR(World.GetPose(Box).Position.Z, 125.0f, 2.0f);
    FARO_EXPECT(!World.IsAwake(Box));
    // Se aparta de golpe: la caja dormida tiene que caer.
    World.SetPose(Lift, {{1000, 0, 0}, FQuat::Identity});
    Run(World, 0.5f);
    FARO_EXPECT(World.GetPose(Box).Position.Z < 50.0f);
}

// --- Eventos ------------------------------------------------------------------------------------

FARO_TEST(Physics, HitIsReportedOncePerContact)
{
    FPhysicsWorld World;
    const FCollisionBodyId Floor = AddFloor(World);
    const FCollisionBodyId Box = AddBox(World, FVector3(25), {0, 0, 225});
    TArray<FHitEvent> Hits;
    for (int32 Index = 0; Index < 180; ++Index)
    {
        World.Simulate(Step);
        Hits.insert(Hits.end(), World.GetHitEvents().begin(), World.GetHitEvents().end());
    }
    FARO_EXPECT(Hits.size() == 1);
    if (!Hits.empty())
    {
        FARO_EXPECT(Hits[0].BodyA == Floor && Hits[0].BodyB == Box);
        FARO_EXPECT(Hits[0].Normal.Equals(FVector3::Up, 0.01f));
        FARO_EXPECT_NEAR(Hits[0].ApproachSpeed, 626.0f, 25.0f); // √(2 · 980 · 200)
        FARO_EXPECT(Hits[0].Impulse > 0.0f);
        FARO_EXPECT_NEAR(Hits[0].Position.Z, 0.0f, 12.0f);
    }
}

FARO_TEST(Physics, OverlapBeginsAndEnds)
{
    FPhysicsWorld World;
    const FCollisionBodyId Trigger = AddBox(World, FVector3(50), {0, 0, 0}, EBodyType::Static, ECollisionProfile::Trigger);
    const FCollisionBodyId Box = AddBox(World, FVector3(10), {0, 0, 200});
    int32 Begins = 0;
    int32 Ends = 0;
    for (int32 Index = 0; Index < 90; ++Index)
    {
        World.Simulate(Step);
        for (const FOverlapEvent& Event : World.GetOverlapEvents())
        {
            FARO_EXPECT(Event.BodyA == Trigger && Event.BodyB == Box);
            FARO_EXPECT(Event.bBegin == (Begins == 0));
            ++(Event.bBegin ? Begins : Ends);
        }
        FARO_EXPECT(World.GetHitEvents().empty());
    }
    FARO_EXPECT(Begins == 1 && Ends == 1);
    FARO_EXPECT(World.GetPose(Box).Position.Z < -500.0f); // No lo ha frenado.

    // Cambiar el perfil con un cuerpo dentro también termina el solape.
    World.SetPose(Box, {FVector3::Zero, FQuat::Identity});
    World.Simulate(Step);
    FARO_EXPECT(World.GetOverlapEvents().size() == 1);
    World.SetFilter(Trigger, MakeFilter(GetProfileResponses(ECollisionProfile::NoCollision)));
    World.Simulate(Step);
    FARO_EXPECT(World.GetOverlapEvents().size() == 1 && !World.GetOverlapEvents()[0].bBegin);
}

// --- Criterio de la etapa -----------------------------------------------------------------------

FARO_TEST(Physics, TwoHundredBodiesStayStableAt60Fps)
{
    FPhysicsWorld World;
    AddFloor(World);
    // Un foso de 3 m de lado: sin paredes, las cápsulas se irían rodando y no habría montón que sostener.
    for (const float Side : {-1.0f, 1.0f})
    {
        AddBox(World, {10, 170, 300}, {90 + Side * 160, 90, 300}, EBodyType::Static, ECollisionProfile::BlockAll);
        AddBox(World, {170, 10, 300}, {90, 90 + Side * 160, 300}, EBodyType::Static, ECollisionProfile::BlockAll);
    }
    // Ocho capas de 5 x 5 mezclando formas y orientaciones: caen, chocan y se amontonan.
    TArray<FCollisionBodyId> Bodies;
    const FShapePtr Shapes[] = {FBoxShape::Create(FVector3(20)), FBoxShape::Create({30, 15, 10}), FCapsuleShape::Create(12.0f, 25.0f),
                                FBoxShape::Create(FVector3(15))};
    for (int32 Index = 0; Index < 200; ++Index)
    {
        FRigidBodyDesc Desc;
        Desc.Shape = Shapes[Index % 4];
        Desc.Filter = MakeFilter(GetProfileResponses(ECollisionProfile::PhysicsActor));
        Desc.Pose.Position = {static_cast<float>(Index % 5) * 45.0f, static_cast<float>(Index / 5 % 5) * 45.0f,
                              40.0f + static_cast<float>(Index / 25) * 60.0f};
        Desc.Pose.Rotation = FRotator(static_cast<float>(Index * 7 % 40), static_cast<float>(Index * 37 % 360), 0.0f).Quaternion();
        Bodies.push_back(World.AddBody(Desc));
    }
    double Total = 0.0;
    double Worst = 0.0;
    int32 SlowFrames = 0;
    constexpr int32 Frames = 1200;
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        const auto Start = std::chrono::steady_clock::now();
        World.Simulate(Step);
        const double Milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
        Total += Milliseconds;
        Worst = std::max(Worst, Milliseconds);
        SlowFrames += Milliseconds > 1000.0 / 60.0 ? 1 : 0;
    }
    float Lowest = 1000.0f;
    float Highest = 0.0f;
    float Fastest = 0.0f;
    for (const FCollisionBodyId Id : Bodies)
    {
        Lowest = FMath::Min(Lowest, World.GetPose(Id).Position.Z);
        Highest = FMath::Max(Highest, World.GetPose(Id).Position.Z);
        Fastest = FMath::Max(Fastest, World.GetLinearVelocity(Id).Length());
    }
    FARO_LOG(LogCore, Log, "200 cuerpos: media {:.2f} ms, peor {:.2f} ms, {} despiertos, el más bajo a {:.1f} cm, el más rápido a {:.1f} cm/s.",
             Total / Frames, Worst, World.GetAwakeBodyCount(), Lowest, Fastest);
    FARO_EXPECT(Lowest > 8.0f);      // Ninguno ha atravesado el suelo.
    FARO_EXPECT(Highest < 600.0f);   // Ni ha salido disparado del foso.
    FARO_EXPECT(Fastest < 30.0f);    // El montón se ha calmado.
    FARO_EXPECT(World.GetAwakeBodyCount() == 0);
#if !FARO_DEBUG
    // Se tolera algún fotograma suelto: Windows puede quitarle el procesador a la prueba.
    FARO_EXPECT(SlowFrames <= Frames / 100);
#endif
}
