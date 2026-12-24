// CollisionTests.cpp — formas, árbol de cajas, contactos entre todos los pares de formas y consultas.
#include <algorithm>
#include <random>
#include <string>

#include "Collision.h"
#include "CollisionWorld.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Physics;

namespace
{
    constexpr FVector3 CubeCorners[] = {{-50, -50, -50}, {50, -50, -50}, {50, 50, -50}, {-50, 50, -50},
                                        {-50, -50, 50},  {50, -50, 50},  {50, 50, 50},  {-50, 50, 50}};
    constexpr uint32 CubeIndices[] = {0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
                                      1, 2, 6, 1, 6, 5, 2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7};

    // Una forma de cada tipo. Todas llegan exactamente a 50 cm del centro en el eje X.
    struct FNamedShape
    {
        const char* Name;
        FShapePtr Shape;
    };
    TArray<FNamedShape> MakeAllShapes()
    {
        return {{"esfera", FSphereShape::Create(50.0f)},
                {"caja", FBoxShape::Create(FVector3(50.0f))},
                {"cápsula", FCapsuleShape::Create(50.0f, 90.0f)},
                {"convexa", FConvexHullShape::Create(CubeCorners)},
                {"malla", FTriangleMeshShape::Create(CubeCorners, CubeIndices)}};
    }

    void ExpectPair(bool bCondition, const FNamedShape& A, const FNamedShape& B, const char* What, int32 Line)
    {
        if (!bCondition)
        {
            Tests::ReportFailure(__FILE__, Line, std::string("Par ") + A.Name + " y " + B.Name + ": se esperaba que " + What + ".");
        }
    }

    const FContactManifold& Deepest(const TArray<FContactManifold>& Manifolds)
    {
        return *std::min_element(Manifolds.begin(), Manifolds.end(), [](const FContactManifold& L, const FContactManifold& R)
                                 { return L.GetDeepestSeparation() < R.GetDeepestSeparation(); });
    }

    // Semilla fija: si una prueba al azar falla, falla siempre igual.
    struct FRandom
    {
        std::mt19937 Engine{12345};
        float Range(float Low, float High) { return Low + (High - Low) * (static_cast<float>(Engine() % 100001u) / 100000.0f); }
        FVector3 Vector(float Size)
        {
            const float X = Range(-Size, Size);
            const float Y = Range(-Size, Size);
            return {X, Y, Range(-Size, Size)};
        }
        FQuat Rotation()
        {
            const FVector3 V = Vector(1.0f);
            return FQuat(V.X, V.Y, V.Z, Range(0.1f, 1.0f)).GetNormalized();
        }
    };
}

// --- Formas -------------------------------------------------------------------------------------

FARO_TEST(Collision, ShapeCreationRejectsInvalidData)
{
    FARO_EXPECT(!FSphereShape::Create(0.0f));
    FARO_EXPECT(!FBoxShape::Create({1.0f, -1.0f, 1.0f}));
    FARO_EXPECT(!FCapsuleShape::Create(-1.0f, 10.0f));
    const FVector3 Flat[] = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {10, 10, 0}, {5, 5, 0}};
    FARO_EXPECT(!FConvexHullShape::Create(Flat));
    const uint32 OutOfRange[] = {0, 1, 9};
    FARO_EXPECT(!FTriangleMeshShape::Create(Flat, OutOfRange));
    const uint32 NoArea[] = {0, 1, 1};
    FARO_EXPECT(!FTriangleMeshShape::Create(Flat, NoArea));
    // Una cápsula más baja que ancha queda como una esfera.
    FARO_EXPECT_NEAR(FCapsuleShape::Create(50.0f, 10.0f)->GetSegmentHalfLength(), 0.0f);
}

FARO_TEST(Collision, ConvexHullMergesFacesAndDropsInnerPoints)
{
    TArray<FVector3> Points(std::begin(CubeCorners), std::end(CubeCorners));
    Points.push_back({0, 0, 0});
    Points.push_back({50, 0, 0});   // En el centro de una cara.
    Points.push_back({50, 50, 10}); // En mitad de una arista.
    Points.push_back({50, 50, 50}); // Repetido.
    const auto Hull = FConvexHullShape::Create(Points, {1.0f, 2.0f, 1.0f});
    FARO_EXPECT(Hull != nullptr);
    if (Hull)
    {
        FARO_EXPECT(Hull->GetVertices().size() == 8);
        FARO_EXPECT(Hull->GetFaces().size() == 6);
        FARO_EXPECT(std::all_of(Hull->GetFaces().begin(), Hull->GetFaces().end(),
                                [](const FConvexFace& Face) { return Face.Vertices.size() == 4; }));
        FARO_EXPECT_NEAR(Hull->ComputeBounds({}).Max, FVector3(50.0f, 100.0f, 50.0f), 0.001f);
    }
}

FARO_TEST(Collision, ConvexHullContainsRandomPoints)
{
    FRandom Random;
    for (int32 Round = 0; Round < 20; ++Round)
    {
        TArray<FVector3> Points;
        for (int32 Index = 0; Index < 150; ++Index)
        {
            const FVector3 Point = Random.Vector(100.0f);
            // La mitad de las veces, sobre una esfera: ahí todos los puntos son vértices.
            Points.push_back(Round % 2 == 0 ? Point : Point.GetSafeNormal() * 100.0f);
        }
        const auto Hull = FConvexHullShape::Create(Points);
        FARO_EXPECT(Hull != nullptr);
        if (!Hull)
        {
            continue;
        }
        float Worst = 0.0f;
        size_t Corners = 0;
        for (const FConvexFace& Face : Hull->GetFaces())
        {
            Corners += Face.Vertices.size();
            for (const FVector3& Point : Points)
            {
                Worst = FMath::Max(Worst, FVector3::Dot(Face.Normal, Point) - Face.Offset);
            }
        }
        FARO_EXPECT_NEAR(Worst, 0.0f, 0.001f);
        // Fórmula de Euler: vértices - aristas + caras = 2. Se cumple solo si no hay huecos.
        FARO_EXPECT(Hull->GetVertices().size() + Hull->GetFaces().size() == Corners / 2 + 2);
    }
}

// --- Árbol de cajas -----------------------------------------------------------------------------

FARO_TEST(Collision, DynamicBvhMatchesBruteForce)
{
    FRandom Random;
    FDynamicBvh Tree(2.0f);
    TArray<FAabb> Boxes;
    TArray<int32> Proxies;
    const auto RandomBox = [&] { return FAabb::FromCenter(Random.Vector(500.0f), FVector3(Random.Range(5.0f, 40.0f))); };
    for (int32 Index = 0; Index < 300; ++Index)
    {
        Boxes.push_back(RandomBox());
        Proxies.push_back(Tree.Insert(Boxes.back(), Index));
    }
    for (size_t Index = 0; Index < Boxes.size(); Index += 3)
    {
        Boxes[Index] = RandomBox();
        Tree.Move(Proxies[Index], Boxes[Index]);
    }
    for (int32 Count = 0; Count < 100; ++Count)
    {
        Tree.Remove(Proxies.back());
        Proxies.pop_back();
        Boxes.pop_back();
    }
    FARO_EXPECT(Tree.Validate());
    FARO_EXPECT(Tree.GetProxyCount() == 200);

    for (int32 Round = 0; Round < 50; ++Round)
    {
        const FAabb Area = RandomBox();
        const FVector3 Start = Random.Vector(600.0f);
        const FVector3 Delta = Random.Vector(900.0f);
        TArray<uint8> InArea(Boxes.size(), 0);
        TArray<uint8> OnRay(Boxes.size(), 0);
        Tree.Query(Area, [&](int32 Proxy) { InArea[static_cast<size_t>(Tree.GetUserData(Proxy))] = 1; return true; });
        Tree.Cast(Start, Delta, FVector3::Zero, [&](int32 Proxy) { OnRay[static_cast<size_t>(Tree.GetUserData(Proxy))] = 1; return 1.0f; });
        for (size_t Index = 0; Index < Boxes.size(); ++Index)
        {
            // El árbol puede dar candidatos de más, por el margen, pero nunca de menos.
            const FAabb& Fat = Tree.GetFatBounds(Proxies[Index]);
            FARO_EXPECT((InArea[Index] != 0) == Fat.Overlaps(Area));
            FARO_EXPECT((OnRay[Index] != 0) == Fat.IntersectsSegment(Start, Delta, 1.0f));
            FARO_EXPECT(Fat.Contains(Boxes[Index]));
        }
    }

    size_t Expected = 0;
    for (size_t A = 0; A < Proxies.size(); ++A)
    {
        for (size_t B = A + 1; B < Proxies.size(); ++B)
        {
            Expected += Tree.GetFatBounds(Proxies[A]).Overlaps(Tree.GetFatBounds(Proxies[B])) ? 1u : 0u;
        }
    }
    TArray<FProxyPair> Pairs;
    Tree.FindPairs(Pairs);
    FARO_EXPECT(Pairs.size() == Expected && Expected > 0);
    FARO_EXPECT(std::adjacent_find(Pairs.begin(), Pairs.end()) == Pairs.end());
}

FARO_TEST(Collision, DynamicBvhStaysBalancedAndIgnoresSmallMoves)
{
    FDynamicBvh Tree(5.0f);
    TArray<int32> Proxies;
    // Insertar en fila es el peor caso: sin equilibrar, la altura sería de mil niveles.
    for (int32 Index = 0; Index < 1000; ++Index)
    {
        Proxies.push_back(Tree.Insert(FAabb::FromCenter({100.0f * static_cast<float>(Index), 0, 0}, FVector3(50.0f)), Index));
    }
    FARO_EXPECT(Tree.Validate());
    FARO_EXPECT(Tree.GetHeight() <= 20);
    FARO_EXPECT(!Tree.Move(Proxies[0], FAabb::FromCenter({3, 0, 0}, FVector3(50.0f))));
    FARO_EXPECT(Tree.Move(Proxies[0], FAabb::FromCenter({30, 0, 0}, FVector3(50.0f))));
    for (const int32 Proxy : Proxies)
    {
        Tree.Remove(Proxy);
    }
    FARO_EXPECT(Tree.GetProxyCount() == 0 && Tree.GetHeight() == 0 && Tree.Validate());
}

// --- Todos los pares ----------------------------------------------------------------------------

FARO_TEST(Collision, AllShapePairs)
{
    // Se prueban los 25 pares ordenados (15 distintos, y los inversos), junto al origen y a 1 km con giro.
    const TArray<FNamedShape> Shapes = MakeAllShapes();
    const FPose Frames[] = {{}, {{100000.0f, -50000.0f, 20000.0f}, FQuat(FVector3::Up, 0.7f) * FQuat(FVector3::Right, 0.4f)}};
    TArray<FContactManifold> Manifolds;
    for (const FPose& Frame : Frames)
    {
        const float Tolerance = Frame.Position.IsNearlyZero() ? 0.001f : 0.05f; // A 1 km, un float salta de 0,008 en 0,008 cm.
        const FVector3 Axis = Frame.Rotation.GetAxisX();
        for (const FNamedShape& A : Shapes)
        {
            for (const FNamedShape& B : Shapes)
            {
                const auto At = [&](float X) { return FPose{Frame.TransformPoint({X, 0, 0}), Frame.Rotation}; };

                // Separadas 10 cm: no se tocan, pero sí aparecen si se piden contactos cercanos.
                ExpectPair(!Overlap(*A.Shape, Frame, *B.Shape, At(110.0f)), A, B, "separadas no se solapen", __LINE__);
                ExpectPair(!Collide(*A.Shape, Frame, *B.Shape, At(110.0f), Manifolds), A, B, "separadas no den contacto", __LINE__);
                ExpectPair(Collide(*A.Shape, Frame, *B.Shape, At(110.0f), Manifolds, 15.0f), A, B, "den un contacto cercano", __LINE__);
                if (!Manifolds.empty())
                {
                    ExpectPair(FMath::IsNearlyEqual(Deepest(Manifolds).GetDeepestSeparation(), 10.0f, Tolerance), A, B,
                               "la separación sea de 10 cm", __LINE__);
                    ExpectPair(Deepest(Manifolds).Normal.Equals(Axis, 0.001f), A, B, "la normal vaya de A hacia B", __LINE__);
                }

                // Penetrando 5 cm.
                ExpectPair(Overlap(*A.Shape, Frame, *B.Shape, At(95.0f)), A, B, "penetrando se solapen", __LINE__);
                ExpectPair(Collide(*A.Shape, Frame, *B.Shape, At(95.0f), Manifolds), A, B, "penetrando den contacto", __LINE__);
                // Dos superficies huecas se cruzan, pero no tienen interior ni, por tanto, profundidad.
                const bool bBothMeshes = !A.Shape->IsConvex() && !B.Shape->IsConvex();
                if (!Manifolds.empty() && !bBothMeshes)
                {
                    const FContactManifold& Contact = Deepest(Manifolds);
                    ExpectPair(FMath::IsNearlyEqual(Contact.GetDeepestSeparation(), -5.0f, Tolerance), A, B, "la profundidad sea de 5 cm",
                               __LINE__);
                    ExpectPair(Contact.Normal.Equals(Axis, 0.001f), A, B, "la normal de salida vaya de A hacia B", __LINE__);
                }
                for (const FContactManifold& Manifold : Manifolds)
                {
                    ExpectPair(Manifold.PointCount >= 1 && Manifold.PointCount <= FContactManifold::MaxPoints, A, B,
                               "haya de uno a cuatro puntos", __LINE__);
                    ExpectPair((Manifold.TriangleA >= 0) == !A.Shape->IsConvex() && (Manifold.TriangleB >= 0) == !B.Shape->IsConvex(), A, B,
                               "se indique el triángulo solo en las mallas", __LINE__);
                    for (const FContactPoint& Point : Manifold.GetPoints())
                    {
                        ExpectPair((Point.PointOnB - Point.PointOnA).Equals(Manifold.Normal * Point.Separation, Tolerance), A, B,
                                   "los puntos y la separación concuerden", __LINE__);
                    }
                }
            }
        }
    }
}

FARO_TEST(Collision, RandomConvexPairsSeparateAlongNormal)
{
    // Propiedad que define una buena penetración: moviendo B por la normal justo la profundidad, las formas
    // quedan tocándose. Se comprueba con giros al azar, sin conocer el resultado de antemano.
    FRandom Random;
    TArray<FNamedShape> Shapes = MakeAllShapes();
    Shapes.pop_back(); // Sin la malla.
    TArray<FVector3> Cloud;
    for (int32 Index = 0; Index < 40; ++Index)
    {
        Cloud.push_back(Random.Vector(60.0f));
    }
    Shapes.push_back({"nube convexa", FConvexHullShape::Create(Cloud)});

    TArray<FContactManifold> Manifolds;
    TArray<FContactManifold> Reversed;
    int32 Penetrating = 0;
    for (const FNamedShape& A : Shapes)
    {
        for (const FNamedShape& B : Shapes)
        {
            for (int32 Round = 0; Round < 100; ++Round)
            {
                const FPose PoseA{Random.Vector(20.0f), Random.Rotation()};
                FPose PoseB{Random.Vector(100.0f), Random.Rotation()};
                const bool bHit = Collide(*A.Shape, PoseA, *B.Shape, PoseB, Manifolds);
                ExpectPair(bHit == Overlap(*A.Shape, PoseA, *B.Shape, PoseB), A, B, "contacto y solape coincidan", __LINE__);
                if (!bHit)
                {
                    continue;
                }
                ++Penetrating;
                const float Depth = -Manifolds[0].GetDeepestSeparation();
                ExpectPair(Collide(*B.Shape, PoseB, *A.Shape, PoseA, Reversed) &&
                               FMath::IsNearlyEqual(-Reversed[0].GetDeepestSeparation(), Depth, 0.02f),
                           A, B, "el orden inverso dé la misma profundidad", __LINE__);
                PoseB.Position += Manifolds[0].Normal * Depth;
                ExpectPair(Collide(*A.Shape, PoseA, *B.Shape, PoseB, Manifolds, 1.0f) &&
                               FMath::IsNearlyZero(Manifolds[0].GetDeepestSeparation(), 0.02f),
                           A, B, "al salir por la normal queden tocándose", __LINE__);
            }
        }
    }
    FARO_EXPECT(Penetrating > 500);
}

FARO_TEST(Collision, NearlyParallelCapsulesKeepDeepestPoint)
{
    // Caso raro hallado al azar: dos puntos de contacto coincidían en una cápsula y se descartaba el más hondo.
    const auto Capsule = FCapsuleShape::Create(50.0f, 90.0f);
    const auto LookAlong = [](const FVector3& Axis)
    { return FQuat(FVector3::Cross(FVector3::Up, Axis).GetSafeNormal(), FMath::Acos(Axis.Z)); };
    const FPose PoseA{{}, LookAlong({0.811616f, -0.499953f, -0.302201f})};
    FPose PoseB{{37.3408f, 35.8212f, 28.3964f}, LookAlong({0.706874f, -0.604264f, -0.367687f})};
    TArray<FContactManifold> Manifolds;
    FARO_EXPECT(Collide(*Capsule, PoseA, *Capsule, PoseB, Manifolds));
    PoseB.Position += Manifolds[0].Normal * -Manifolds[0].GetDeepestSeparation();
    FARO_EXPECT(Collide(*Capsule, PoseA, *Capsule, PoseB, Manifolds, 1.0f));
    FARO_EXPECT_NEAR(Manifolds[0].GetDeepestSeparation(), 0.0f, 0.02f);
}

FARO_TEST(Collision, DegenerateContactsGiveUsableNormals)
{
    TArray<FContactManifold> Manifolds;
    const TArray<FNamedShape> Shapes = MakeAllShapes();
    // Centros coincidentes: no hay dirección natural de salida, pero la normal debe ser unitaria.
    for (const FNamedShape& A : Shapes)
    {
        for (const FNamedShape& B : Shapes)
        {
            Collide(*A.Shape, {}, *B.Shape, {}, Manifolds);
            for (const FContactManifold& Manifold : Manifolds)
            {
                ExpectPair(Manifold.Normal.IsNormalized(), A, B, "la normal sea unitaria con los centros juntos", __LINE__);
                ExpectPair(std::isfinite(Manifold.GetDeepestSeparation()), A, B, "la profundidad sea un número", __LINE__);
            }
        }
    }
    // Cápsulas cruzadas en aspa: los segmentos se cortan y la salida es perpendicular a los dos.
    const auto Capsule = FCapsuleShape::Create(10.0f, 60.0f);
    FARO_EXPECT(Collide(*Capsule, {}, *Capsule, {{}, FQuat(FVector3::Forward, FMath::HalfPi)}, Manifolds));
    FARO_EXPECT_NEAR(FMath::Abs(Manifolds[0].Normal.X), 1.0f, 0.001f);
    FARO_EXPECT_NEAR(Manifolds[0].GetDeepestSeparation(), -20.0f, 0.001f);
}

FARO_TEST(Collision, ManifoldsSupportRestingShapes)
{
    TArray<FContactManifold> Manifolds;
    const auto Floor = FBoxShape::Create({500.0f, 500.0f, 10.0f});
    const auto Box = FBoxShape::Create(FVector3(50.0f));
    // Caja apoyada: cuatro esquinas, en su sitio.
    FARO_EXPECT(Collide(*Floor, {}, *Box, {{0, 0, 59.0f}, FQuat(FVector3::Up, 0.3f)}, Manifolds));
    FARO_EXPECT(Manifolds[0].PointCount == 4);
    FARO_EXPECT_NEAR(Manifolds[0].Normal, FVector3::Up, 0.001f);
    for (const FContactPoint& Point : Manifolds[0].GetPoints())
    {
        FARO_EXPECT_NEAR(Point.Separation, -1.0f, 0.001f);
        FARO_EXPECT_NEAR(FVector2(Point.PointOnB.X, Point.PointOnB.Y).Length(), 70.7107f, 0.01f);
    }
    // Cápsula tumbada sobre una caja y sobre otra cápsula paralela: dos puntos.
    const auto Capsule = FCapsuleShape::Create(20.0f, 80.0f);
    const FQuat Lying(FVector3::Right, FMath::HalfPi);
    FARO_EXPECT(Collide(*Floor, {}, *Capsule, {{0, 0, 29.0f}, Lying}, Manifolds));
    FARO_EXPECT(Manifolds[0].PointCount == 2);
    FARO_EXPECT(Collide(*Capsule, {{0, 0, 0}, Lying}, *Capsule, {{30.0f, 0, 39.0f}, Lying}, Manifolds));
    FARO_EXPECT(Manifolds[0].PointCount == 2);
    FARO_EXPECT_NEAR(Manifolds[0].GetDeepestSeparation(), -1.0f, 0.001f);
    // Caja sobre un vértice: un solo punto.
    const FQuat OnCorner = FQuat(FVector3::Right, FMath::Atan2(1.0f, FMath::Sqrt(2.0f))) * FQuat(FVector3::Up, FMath::Pi / 4.0f);
    const float Lowest = -Box->ComputeBounds({{}, OnCorner}).Min.Z;
    FARO_EXPECT(Collide(*Floor, {}, *Box, {{0, 0, 9.0f + Lowest}, OnCorner}, Manifolds));
    FARO_EXPECT(Manifolds[0].PointCount == 1);
    FARO_EXPECT_NEAR(Manifolds[0].GetDeepestSeparation(), -1.0f, 0.01f);
}

// --- Consultas ----------------------------------------------------------------------------------

FARO_TEST(Collision, RaycastEveryShape)
{
    const FPose Pose{{1000.0f, 200.0f, -300.0f}, FQuat(FVector3::Up, 0.7f)};
    const FVector3 Axis = Pose.Rotation.GetAxisX();
    for (const FNamedShape& Named : MakeAllShapes())
    {
        FShapeHit Hit;
        const FVector3 Start = Pose.Position - Axis * 150.0f;
        const bool bHit = Raycast(*Named.Shape, Pose, Start, Axis * 200.0f, Hit);
        ExpectPair(bHit && FMath::IsNearlyEqual(Hit.Time, 0.5f, 0.0001f), Named, Named, "el rayo acierte a mitad de camino", __LINE__);
        ExpectPair(Hit.Normal.Equals(-Axis, 0.001f), Named, Named, "la normal mire hacia el rayo", __LINE__);
        ExpectPair(Hit.Position.Equals(Pose.Position - Axis * 50.0f, 0.01f), Named, Named, "el punto esté en la superficie", __LINE__);
        ExpectPair(!Raycast(*Named.Shape, Pose, Start, Axis * 99.0f, Hit), Named, Named, "un rayo corto no llegue", __LINE__);
        ExpectPair(!Raycast(*Named.Shape, Pose, Start, -Axis * 200.0f, Hit), Named, Named, "un rayo opuesto no acierte", __LINE__);
        ExpectPair(!Raycast(*Named.Shape, Pose, Start + FVector3(0, 0, 200.0f), Axis * 300.0f, Hit), Named, Named,
                   "un rayo por encima pase de largo", __LINE__);
        // Desde dentro: un sólido lo indica; una malla, que es hueca, se golpea por el otro lado.
        const bool bInside = Raycast(*Named.Shape, Pose, Pose.Position, Axis * 100.0f, Hit);
        ExpectPair(bInside && Hit.bStartPenetrating == Named.Shape->IsConvex(), Named, Named, "se distinga empezar dentro", __LINE__);
    }
    // Punta de la cápsula.
    FShapeHit Hit;
    FARO_EXPECT(Raycast(*FCapsuleShape::Create(50.0f, 90.0f), {}, {0, 0, 190.0f}, {0, 0, -200.0f}, Hit));
    FARO_EXPECT_NEAR(Hit.Time, 0.5f, 0.0001f);
}

FARO_TEST(Collision, SweepEveryPair)
{
    const TArray<FNamedShape> Shapes = MakeAllShapes();
    for (const FNamedShape& A : Shapes)
    {
        if (!A.Shape->IsConvex())
        {
            continue; // Solo se barren formas convexas.
        }
        const FConvexShape& Moving = static_cast<const FConvexShape&>(*A.Shape);
        for (const FNamedShape& B : Shapes)
        {
            FShapeHit Hit;
            const FPose Start{{-300.0f, 0, 0}, {}};
            ExpectPair(Sweep(Moving, Start, {400.0f, 0, 0}, *B.Shape, {}, Hit) && FMath::IsNearlyEqual(Hit.Time, 0.5f, 0.0001f), A, B,
                       "el barrido choque a mitad de camino", __LINE__);
            ExpectPair(Hit.Normal.Equals(-FVector3::Forward, 0.001f) && !Hit.bStartPenetrating, A, B, "la normal mire a quien llega",
                       __LINE__);
            const FPose AtHit{Start.Position + FVector3(400.0f, 0, 0) * Hit.Time, {}};
            ExpectPair(!Overlap(Moving, AtHit, *B.Shape, {}), A, B, "la forma se detenga sin penetrar", __LINE__);
            ExpectPair(!Sweep(Moving, Start, {195.0f, 0, 0}, *B.Shape, {}, Hit), A, B, "un barrido corto no llegue", __LINE__);
            ExpectPair(!Sweep(Moving, {{-300.0f, 0, 200.0f}, {}}, {600.0f, 0, 0}, *B.Shape, {}, Hit), A, B, "por encima pase de largo",
                       __LINE__);
            ExpectPair(Sweep(Moving, {{-95.0f, 0, 0}, {}}, {-50.0f, 0, 0}, *B.Shape, {}, Hit) && Hit.bStartPenetrating && Hit.Time == 0.0f,
                       A, B, "avise de que empieza penetrando", __LINE__);
            ExpectPair(FMath::IsNearlyEqual(Hit.PenetrationDepth, 5.0f, 0.001f), A, B, "la penetración inicial sea de 5 cm", __LINE__);
        }
    }
}

FARO_TEST(Collision, SweepSlidesAndNeverTunnels)
{
    const auto Capsule = FCapsuleShape::Create(35.0f, 90.0f);
    // Una lámina de 0,2 cm cruzada a 10 km por paso.
    const auto Sheet = FBoxShape::Create({0.1f, 500.0f, 500.0f});
    FShapeHit Hit;
    FARO_EXPECT(Sweep(*Capsule, {{-500000.0f, 0, 0}, {}}, {1000000.0f, 0, 0}, *Sheet, {}, Hit));
    FARO_EXPECT_NEAR(Hit.Time, 0.5f, 0.0001f);

    // Apoyada en el suelo: puede deslizarse y despegar, pero no bajar.
    const FVector3 Corners[] = {{-500, -500, 0}, {500, -500, 0}, {500, 500, 0}, {-500, 500, 0}};
    const uint32 Indices[] = {0, 1, 2, 0, 2, 3};
    const auto Floor = FTriangleMeshShape::Create(Corners, Indices);
    const FPose Standing{{0, 0, 90.0f}, {}};
    FARO_EXPECT(!Sweep(*Capsule, Standing, {200.0f, 30.0f, 0}, *Floor, {}, Hit));
    FARO_EXPECT(!Sweep(*Capsule, Standing, {0, 0, 50.0f}, *Floor, {}, Hit));
    FARO_EXPECT(Sweep(*Capsule, Standing, {0, 0, -50.0f}, *Floor, {}, Hit));
    FARO_EXPECT_NEAR(Hit.Time, 0.0f, 0.0001f);
    FARO_EXPECT_NEAR(Hit.Normal, FVector3::Up, 0.001f);
}

FARO_TEST(Collision, WorldQueriesAndFilters)
{
    FCollisionWorld World;
    const auto Box = FBoxShape::Create(FVector3(50.0f));
    FCollisionBodyDesc Desc;
    Desc.Shape = Box;
    TArray<FCollisionBodyId> Ids;
    for (int32 Index = 0; Index < 5; ++Index)
    {
        Desc.Pose.Position = {300.0f * static_cast<float>(Index + 1), 0, 0};
        Desc.Filter.Category = Index == 0 ? 2u : 1u;
        Ids.push_back(World.AddBody(Desc));
    }
    FARO_EXPECT(!World.AddBody({}).IsValid());

    FHitResult Hit;
    TArray<FHitResult> Hits;
    const FVector3 End{2000.0f, 0, 0};
    FARO_EXPECT(World.RaycastSingle(FVector3::Zero, End, Hit) && Hit.Body == Ids[0]);
    FARO_EXPECT_NEAR(Hit.Distance, 250.0f, 0.01f);
    FQueryFilter Filter;
    Filter.Mask = 1;
    FARO_EXPECT(World.RaycastSingle(FVector3::Zero, End, Hit, Filter) && Hit.Body == Ids[1]);
    Filter.Ignored = Ids[1];
    FARO_EXPECT(World.RaycastSingle(FVector3::Zero, End, Hit, Filter) && Hit.Body == Ids[2]);
    FARO_EXPECT(World.RaycastAll(FVector3::Zero, End, Hits) && Hits.size() == 5);
    FARO_EXPECT(std::is_sorted(Hits.begin(), Hits.end(), [](const FHitResult& L, const FHitResult& R) { return L.Time < R.Time; }));

    const auto Sphere = FSphereShape::Create(20.0f);
    FARO_EXPECT(World.SweepSingle(*Sphere, {}, End, Hit) && Hit.Body == Ids[0]);
    FARO_EXPECT_NEAR(Hit.Distance, 230.0f, 0.01f);
    FARO_EXPECT(World.SweepAll(*Sphere, {}, End, Hits) && Hits.size() == 5);

    TArray<FCollisionBodyId> Found;
    FARO_EXPECT(World.OverlapAll(*FSphereShape::Create(120.0f), {{450.0f, 0, 0}, {}}, Found) && Found.size() == 2);

    // Mover y quitar se notan en las consultas, y un identificador viejo deja de valer.
    FARO_EXPECT(World.SetPose(Ids[0], {{300.0f, 500.0f, 0}, {}}));
    FARO_EXPECT(World.RemoveBody(Ids[1]) && !World.RemoveBody(Ids[1]) && World.FindBody(Ids[1]) == nullptr);
    FARO_EXPECT(World.RaycastSingle(FVector3::Zero, End, Hit) && Hit.Body == Ids[2]);
    const FCollisionBodyId Reused = World.AddBody(Desc);
    FARO_EXPECT(Reused.Index == Ids[1].Index && !(Reused == Ids[1]) && !World.SetPose(Ids[1], {}));
}

FARO_TEST(Collision, WorldContactsRespectStaticAndMasks)
{
    FCollisionWorld World;
    FCollisionBodyDesc Desc;
    Desc.Shape = FBoxShape::Create(FVector3(50.0f));
    Desc.bStatic = true;
    const FCollisionBodyId Floor = World.AddBody(Desc);
    Desc.Pose.Position = {90.0f, 0, 0};
    World.AddBody(Desc); // Se solapa con el anterior, pero los dos son estáticos.
    Desc.bStatic = false;
    Desc.Pose.Position = {0, 0, 99.0f};
    const FCollisionBodyId Mover = World.AddBody(Desc);

    TArray<FBodyContact> Contacts;
    World.ComputeContacts(Contacts);
    FARO_EXPECT(Contacts.size() == 2);
    FARO_EXPECT(!Contacts.empty() && Contacts[0].BodyA == Floor && Contacts[0].BodyB == Mover);

    // Basta con que uno de los dos no acepte al otro.
    FARO_EXPECT(World.RemoveBody(Mover));
    Desc.Filter = {4u, 0u};
    World.AddBody(Desc);
    World.ComputeContacts(Contacts);
    FARO_EXPECT(Contacts.empty());
}
