// Collision.cpp — variedades de contacto, rayos y barridos (ver Collision.h).
#include "Collision.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "Gjk.h"

namespace Faro::Physics
{
    namespace
    {
        // Holgura (cm) al aceptar puntos secundarios: en una caja apoyada las cuatro esquinas deben
        // contar aunque el redondeo deje alguna una micra por encima.
        constexpr double ContactSlop = 0.01;

        const FConvexShape& AsConvex(const FCollisionShape& Shape) { return static_cast<const FConvexShape&>(Shape); }
        const FTriangleMeshShape& AsMesh(const FCollisionShape& Shape) { return static_cast<const FTriangleMeshShape&>(Shape); }

        // Pose relativa a un origen común. Restar en double conserva la precisión lejos del centro del mundo.
        FConvexProxy MakeProxy(const FConvexShape& Shape, const FPose& Pose, const FVector3& Origin)
        {
            return {&Shape, FPoseD(FVec3d(Pose.Position) - FVec3d(Origin), Pose.Rotation)};
        }

        // Pose de Inner vista desde el espacio local de Outer.
        FPose MakeRelative(const FPose& Inner, const FPose& Outer)
        {
            return {Outer.InverseTransformPoint(Inner.Position), (Outer.Rotation.Inverse() * Inner.Rotation).GetNormalized()};
        }

        FVector3 ToWorld(const FVec3d& P, const FVector3& Origin) { return (P + FVec3d(Origin)).ToFloat(); }

        // --- Puntos de contacto -----------------------------------------------------------------

        struct FCorePoint
        {
            FVec3d OnA;
            FVec3d OnB;
            double Separation = 0.0;
        };

        // Cara de una forma ya colocada en el espacio común.
        struct FPlacedFace
        {
            TArray<FVec3d> Points;
            FVec3d Normal;
        };

        FPlacedFace GetFace(const FConvexProxy& Proxy, const FVec3d& Direction)
        {
            FSupportFace Local;
            Proxy.Shape->GetSupportFace(Proxy.Pose.Unrotate(Direction).ToFloat(), Local);
            FPlacedFace Result;
            Result.Normal = Proxy.Pose.Rotate(FVec3d(Local.Normal));
            for (const FVector3& Point : Local.Points)
            {
                Result.Points.push_back(Proxy.Pose.TransformPoint(FVec3d(Point)));
            }
            return Result;
        }

        // Corta un polígono (o un segmento) y conserva lo que queda detrás del plano (Sutherland-Hodgman).
        void ClipByPlane(TArray<FVec3d>& Points, const FVec3d& Normal, const FVec3d& OnPlane)
        {
            TArray<FVec3d> Result;
            for (size_t Index = 0; Index < Points.size(); ++Index)
            {
                const FVec3d& From = Points[Index];
                const FVec3d& To = Points[(Index + 1) % Points.size()];
                const double FromDistance = Dot(Normal, From - OnPlane);
                const double ToDistance = Dot(Normal, To - OnPlane);
                if (FromDistance <= 0.0)
                {
                    Result.push_back(From);
                }
                if ((FromDistance < 0.0 && ToDistance > 0.0) || (FromDistance > 0.0 && ToDistance < 0.0))
                {
                    Result.push_back(From + (To - From) * (FromDistance / (FromDistance - ToDistance)));
                }
            }
            Points = std::move(Result);
        }

        // Recorta la cara incidente con el prisma que levanta la cara de referencia. El prisma sigue la normal
        // del CONTACTO, no la de la cara: así cada punto se proyecta sobre la cara dentro de ella, y ninguno
        // puede salir más hondo que la penetración calculada por EPA.
        void ClipToFace(TArray<FVec3d>& Incident, const FPlacedFace& Reference, const FVec3d& ContactNormal)
        {
            FVec3d Center;
            for (const FVec3d& Point : Reference.Points)
            {
                Center = Center + Point * (1.0 / static_cast<double>(Reference.Points.size()));
            }
            for (size_t Index = 0; Index < Reference.Points.size(); ++Index)
            {
                const FVec3d& From = Reference.Points[Index];
                const FVec3d& To = Reference.Points[(Index + 1) % Reference.Points.size()];
                FVec3d Side = Normalize(Cross(To - From, ContactNormal));
                if (Dot(Side, Center - From) > 0.0)
                {
                    Side = -Side;
                }
                ClipByPlane(Incident, Side, From);
            }
        }

        // Se queda con cuatro puntos: el más profundo y los que abarcan más superficie.
        void ReducePoints(TArray<FCorePoint>& Points, const FVec3d& Normal)
        {
            TArray<FCorePoint> Unique;
            for (const FCorePoint& Point : Points)
            {
                const auto Same = std::find_if(Unique.begin(), Unique.end(),
                                               [&](const FCorePoint& Other) { return Length(Other.OnA - Point.OnA) < ContactSlop; });
                if (Same == Unique.end())
                {
                    Unique.push_back(Point);
                }
                else if (Point.Separation < Same->Separation)
                {
                    *Same = Point; // De dos puntos juntos vale el más hondo: es el que fija la profundidad.
                }
            }
            Points = std::move(Unique);
            if (Points.size() <= static_cast<size_t>(FContactManifold::MaxPoints))
            {
                return;
            }
            TArray<FCorePoint> Kept;
            const auto Take = [&](auto&& Measure)
            {
                const auto Best = std::max_element(Points.begin(), Points.end(),
                                                   [&](const FCorePoint& L, const FCorePoint& R) { return Measure(L) < Measure(R); });
                Kept.push_back(*Best);
                Points.erase(Best);
            };
            Take([](const FCorePoint& P) { return -P.Separation; });
            Take([&](const FCorePoint& P) { return LengthSquared(P.OnA - Kept[0].OnA); });
            const auto SignedArea = [&](const FCorePoint& P)
            { return Dot(Cross(Kept[1].OnA - Kept[0].OnA, P.OnA - Kept[0].OnA), Normal); };
            Take([&](const FCorePoint& P) { return std::abs(SignedArea(P)); });
            // El cuarto, el que más superficie añade por fuera de alguno de los lados del triángulo.
            const double Winding = SignedArea(Kept[2]) >= 0.0 ? 1.0 : -1.0;
            Take(
                [&](const FCorePoint& P)
                {
                    double Outside = -std::numeric_limits<double>::max();
                    for (size_t Index = 0; Index < 3; ++Index)
                    {
                        const FVec3d& From = Kept[Index].OnA;
                        const FVec3d& To = Kept[(Index + 1) % 3].OnA;
                        Outside = std::max(Outside, -Winding * Dot(Cross(To - From, P.OnA - From), Normal));
                    }
                    return Outside;
                });
            Points = std::move(Kept);
        }

        // Dos segmentos casi paralelos (cápsulas tumbadas una sobre otra): se apoyan a lo largo del tramo
        // común, y hacen falta sus dos extremos.
        void AddParallelSegments(const FPlacedFace& FaceA, TArray<FVec3d> SegmentB, const FVec3d& Normal, double Radii, double Limit,
                                 TArray<FCorePoint>& Points)
        {
            const FVec3d Axis = Normalize(FaceA.Points[1] - FaceA.Points[0]);
            if (std::abs(Dot(Axis, Normalize(SegmentB[1] - SegmentB[0]))) < 0.98)
            {
                return;
            }
            ClipByPlane(SegmentB, -Axis, FaceA.Points[0]);
            ClipByPlane(SegmentB, Axis, FaceA.Points[1]);
            for (const FVec3d& Point : SegmentB)
            {
                const FVec3d OnA = FaceA.Points[0] + Axis * Dot(Point - FaceA.Points[0], Axis);
                const double Separation = Dot(Point - OnA, Normal) - Radii;
                if (Separation <= Limit)
                {
                    Points.push_back({OnA, Point, Separation});
                }
            }
        }

        // Un objeto que se desliza por un suelo de triángulos toca también el canto de los que tiene
        // delante, y ese contacto lo frenaría como un escalón invisible. Si la arista tocada no sobresale
        // (IsEdgeActive), la única normal posible es la de la cara: es la que se devuelve, de A hacia la malla.
        std::optional<FVec3d> GetFaceNormalIfSmooth(const FConvexProxy& A, const FConvexProxy& TriangleProxy,
                                                    const FTriangleMeshShape& Mesh, int32 Triangle, const FClosestPoints& Closest)
        {
            FVec3d Corners[3];
            for (int32 Corner = 0; Corner < 3; ++Corner)
            {
                Corners[Corner] = TriangleProxy.Pose.TransformPoint(FVec3d(Mesh.GetTriangleVertex(Triangle, Corner)));
            }
            const FVec3d Normal = Normalize(Cross(Corners[1] - Corners[0], Corners[2] - Corners[0]));
            const FVec3d Center = (A.GetSupport(Normal) + A.GetSupport(-Normal)) * 0.5;
            const bool bFront = Dot(Center - Corners[0], Normal) >= 0.0;
            const FVec3d TowardsMesh = bFront ? -Normal : Normal;
            if (Dot(TowardsMesh, Closest.Normal) > 0.9999)
            {
                return std::nullopt; // Ya es la normal de la cara.
            }
            for (int32 Corner = 0; Corner < 3; ++Corner)
            {
                const FVec3d Edge = Corners[(Corner + 1) % 3] - Corners[Corner];
                const double EdgeLength = Length(Edge);
                const double Distance = Length(Cross(Closest.PointB - Corners[Corner], Edge)) / EdgeLength;
                if (Distance <= ContactSlop + 1.0e-4 * EdgeLength && Mesh.IsEdgeActive(Triangle, Corner, bFront))
                {
                    return std::nullopt; // Un canto de verdad.
                }
            }
            return TowardsMesh;
        }

        // Mesh y Triangle: de dónde sale B si es un triángulo cuyas aristas internas hay que tratar.
        std::optional<FContactManifold> CollideConvex(const FConvexProxy& A, const FConvexProxy& B, const FVector3& Origin,
                                                      double MaxDistance, const FTriangleMeshShape* Mesh = nullptr, int32 Triangle = -1)
        {
            const FClosestPoints Closest = ComputeClosestPoints(A, B, MaxDistance);
            if (!Closest.bWithinRange)
            {
                return std::nullopt;
            }
            const std::optional<FVec3d> FaceNormal =
                Mesh != nullptr ? GetFaceNormalIfSmooth(A, B, *Mesh, Triangle, Closest) : std::nullopt;
            const FVec3d Normal = FaceNormal.value_or(Closest.Normal);
            const double RadiusA = A.Shape->GetRadius();
            const double RadiusB = B.Shape->GetRadius();
            const double Radii = RadiusA + RadiusB;
            const double Limit = std::max(MaxDistance, Closest.Separation) + ContactSlop;

            // Puntos de los núcleos; los radios se suman al final.
            TArray<FCorePoint> Points;
            FPlacedFace FaceA = GetFace(A, Normal);
            FPlacedFace FaceB = GetFace(B, -Normal);
            if (FaceA.Points.size() > 1 && FaceB.Points.size() > 1)
            {
                // La referencia es la cara mejor alineada con la normal. Si ninguna lo está, se tocan por
                // aristas o vértices y el punto más cercano ya lo dice todo.
                const double AlignA = Dot(FaceA.Normal, Normal);
                const double AlignB = -Dot(FaceB.Normal, Normal);
                if (std::max(AlignA, AlignB) > 0.98)
                {
                    const bool bReferenceIsA = AlignA >= AlignB;
                    const FPlacedFace& Reference = bReferenceIsA ? FaceA : FaceB;
                    TArray<FVec3d> Incident = bReferenceIsA ? FaceB.Points : FaceA.Points;
                    ClipToFace(Incident, Reference, Normal);
                    for (const FVec3d& Point : Incident)
                    {
                        // Distancia con signo del punto a la cara de referencia, medida a lo largo de Normal.
                        const double Gap = Dot(Reference.Normal, Point - Reference.Points[0]) /
                                           (bReferenceIsA ? AlignA : AlignB);
                        if (Gap - Radii <= Limit)
                        {
                            Points.push_back(bReferenceIsA ? FCorePoint{Point - Normal * Gap, Point, Gap - Radii}
                                                           : FCorePoint{Point, Point + Normal * Gap, Gap - Radii});
                        }
                    }
                }
                else if (FaceA.Points.size() == 2 && FaceB.Points.size() == 2)
                {
                    AddParallelSegments(FaceA, FaceB.Points, Normal, Radii, Limit, Points);
                }
            }

            if (FaceNormal)
            {
                // Con otra normal, la profundidad de GJK/EPA ya no vale: mandan los puntos recortados.
                if (Points.empty())
                {
                    const double Alignment = Dot(Normal, Closest.Normal);
                    if (Alignment <= 0.0 || (Closest.Separation > 0.0 && Alignment < 0.985))
                    {
                        return std::nullopt; // Está fuera de este triángulo: del contacto se ocupa el vecino.
                    }
                    const double Separation = Closest.Separation * Alignment;
                    Points.push_back({Closest.PointB - Normal * (Separation + RadiusA), Closest.PointB + Normal * RadiusB, Separation});
                }
            }
            // El punto de GJK/EPA no puede faltar: es el que fija la profundidad.
            const bool bHasDeepest = FaceNormal || std::any_of(Points.begin(), Points.end(), [&](const FCorePoint& P)
                                                 { return P.Separation <= Closest.Separation + ContactSlop; });
            if (!bHasDeepest)
            {
                Points.push_back({Closest.PointA - Normal * RadiusA, Closest.PointB + Normal * RadiusB, Closest.Separation});
            }
            ReducePoints(Points, Normal);

            FContactManifold Manifold;
            Manifold.Normal = Normal.ToFloat();
            for (const FCorePoint& Point : Points)
            {
                Manifold.Points[static_cast<size_t>(Manifold.PointCount++)] = {
                    ToWorld(Point.OnA + Normal * RadiusA, Origin), ToWorld(Point.OnB - Normal * RadiusB, Origin),
                    static_cast<float>(Point.Separation)};
            }
            return Manifold;
        }

        void Flip(FContactManifold& Manifold)
        {
            Manifold.Normal = -Manifold.Normal;
            std::swap(Manifold.TriangleA, Manifold.TriangleB);
            for (FContactPoint& Point : Manifold.Points)
            {
                std::swap(Point.PointOnA, Point.PointOnB);
            }
        }

        // Llama a Callback(triángulo, forma) por cada triángulo de la malla cuya caja toca a Shape.
        // Callback devuelve false para terminar.
        template <typename TCallback>
        void ForEachNearTriangle(const FTriangleMeshShape& Mesh, const FPose& MeshPose, const FCollisionShape& Shape,
                                 const FPose& ShapePose, float Margin, TCallback&& Callback)
        {
            const FAabb Bounds = Shape.ComputeBounds(MakeRelative(ShapePose, MeshPose)).Expand(Margin);
            Mesh.GetTree().Query(Bounds,
                                 [&](int32 Proxy)
                                 {
                                     const int32 Triangle = Mesh.GetTree().GetUserData(Proxy);
                                     return Callback(Triangle, FTriangleShape(Mesh, Triangle));
                                 });
        }

        // --- Rayos ------------------------------------------------------------------------------

        // Impacto en el espacio local de la forma.
        struct FLocalHit
        {
            double Time = 0.0;
            FVec3d Normal;
            bool bInside = false;
        };

        std::optional<FLocalHit> RaySphere(const FVec3d& Start, const FVec3d& Delta, const FVec3d& Center, double Radius)
        {
            const FVec3d Offset = Start - Center;
            const double A = LengthSquared(Delta);
            const double B = Dot(Offset, Delta);
            const double C = LengthSquared(Offset) - Radius * Radius;
            const double Discriminant = B * B - A * C;
            if (B >= 0.0 || Discriminant < 0.0)
            {
                return std::nullopt; // Se aleja, no se mueve o pasa de largo.
            }
            const double Time = (-B - std::sqrt(Discriminant)) / A;
            return FLocalHit{Time, Normalize(Offset + Delta * Time)};
        }

        std::optional<FLocalHit> RayCapsule(const FVec3d& Start, const FVec3d& Delta, double Radius, double HalfLength)
        {
            const auto OnAxis = [&](const FVec3d& P) { return FVec3d{0.0, 0.0, std::clamp(P.Z, -HalfLength, HalfLength)}; };
            if (LengthSquared(Start - OnAxis(Start)) <= Radius * Radius)
            {
                return FLocalHit{0.0, {}, true};
            }
            // La cápsula es la unión de un cilindro y dos esferas: se entra por la que antes se alcance.
            std::optional<FLocalHit> Best;
            const auto Consider = [&Best](const std::optional<FLocalHit>& Hit)
            {
                if (Hit && (!Best || Hit->Time < Best->Time))
                {
                    Best = Hit;
                }
            };
            Consider(RaySphere(Start, Delta, {0.0, 0.0, HalfLength}, Radius));
            Consider(RaySphere(Start, Delta, {0.0, 0.0, -HalfLength}, Radius));
            // El costado del cilindro, visto desde arriba, es un círculo.
            const std::optional<FLocalHit> Side = RaySphere({Start.X, Start.Y, 0.0}, {Delta.X, Delta.Y, 0.0}, {}, Radius);
            if (Side && std::abs(Start.Z + Delta.Z * Side->Time) <= HalfLength)
            {
                Consider(Side);
            }
            return Best;
        }

        // Rayo contra un sólido definido por planos: se entra al cruzar el último de los que miran al rayo
        // y se sale por el primero de los demás.
        class FPlaneClipper
        {
        public:
            FPlaneClipper(const FVec3d& InStart, const FVec3d& InDelta) : Start(InStart), Delta(InDelta) {}

            void Add(const FVec3d& Normal, double Offset)
            {
                const double Distance = Dot(Normal, Start) - Offset;
                const double Speed = Dot(Normal, Delta);
                bInside = bInside && Distance <= 0.0;
                if (Speed < 0.0)
                {
                    if (const double Time = -Distance / Speed; Time > Enter)
                    {
                        Enter = Time;
                        EnterNormal = Normal;
                    }
                }
                else if (Speed > 0.0)
                {
                    Exit = std::min(Exit, -Distance / Speed);
                }
                else if (Distance > 0.0)
                {
                    bMissed = true; // Paralelo al plano y por fuera.
                }
            }

            [[nodiscard]] std::optional<FLocalHit> GetHit() const
            {
                if (bInside)
                {
                    return FLocalHit{0.0, {}, true};
                }
                if (bMissed || Enter > Exit || Enter < 0.0)
                {
                    return std::nullopt;
                }
                return FLocalHit{Enter, EnterNormal};
            }

        private:
            FVec3d Start;
            FVec3d Delta;
            FVec3d EnterNormal;
            double Enter = -std::numeric_limits<double>::max();
            double Exit = std::numeric_limits<double>::max();
            bool bInside = true;
            bool bMissed = false;
        };

        // Möller-Trumbore por las dos caras.
        std::optional<FLocalHit> RayTriangle(const FVec3d& Start, const FVec3d& Delta, const FVec3d& A, const FVec3d& B, const FVec3d& C)
        {
            const FVec3d AB = B - A;
            const FVec3d AC = C - A;
            const FVec3d Normal = Cross(AB, AC);
            const double Determinant = -Dot(Delta, Normal);
            if (std::abs(Determinant) <= 1.0e-12 * Length(Delta) * Length(Normal))
            {
                return std::nullopt; // Paralelo al triángulo.
            }
            const FVec3d Offset = Start - A;
            const FVec3d Turn = Cross(Offset, Delta);
            const double U = Dot(AC, Turn) / Determinant;
            const double V = -Dot(AB, Turn) / Determinant;
            const double Time = Dot(Offset, Normal) / Determinant;
            // La tolerancia cierra las costuras: un rayo justo en la arista común de dos triángulos no
            // debe colarse entre ellos.
            constexpr double Seam = 1.0e-7;
            if (U < -Seam || V < -Seam || U + V > 1.0 + Seam || Time < 0.0)
            {
                return std::nullopt;
            }
            return FLocalHit{Time, Normalize(Determinant > 0.0 ? Normal : -Normal)};
        }

        std::optional<FLocalHit> RayConvex(const FCollisionShape& Shape, const FVec3d& Start, const FVec3d& Delta)
        {
            if (Shape.GetType() == EShapeType::Box)
            {
                const FVec3d Half(static_cast<const FBoxShape&>(Shape).GetHalfExtent());
                FPlaneClipper Clipper(Start, Delta);
                Clipper.Add({1.0, 0.0, 0.0}, Half.X);
                Clipper.Add({-1.0, 0.0, 0.0}, Half.X);
                Clipper.Add({0.0, 1.0, 0.0}, Half.Y);
                Clipper.Add({0.0, -1.0, 0.0}, Half.Y);
                Clipper.Add({0.0, 0.0, 1.0}, Half.Z);
                Clipper.Add({0.0, 0.0, -1.0}, Half.Z);
                return Clipper.GetHit();
            }
            if (Shape.GetType() == EShapeType::Convex)
            {
                FPlaneClipper Clipper(Start, Delta);
                for (const FConvexFace& Face : static_cast<const FConvexHullShape&>(Shape).GetFaces())
                {
                    Clipper.Add(FVec3d(Face.Normal), Face.Offset);
                }
                return Clipper.GetHit();
            }
            // Una esfera es una cápsula sin segmento.
            const double HalfLength =
                Shape.GetType() == EShapeType::Capsule ? static_cast<const FCapsuleShape&>(Shape).GetSegmentHalfLength() : 0.0;
            return RayCapsule(Start, Delta, AsConvex(Shape).GetRadius(), HalfLength);
        }

        // --- Barridos ---------------------------------------------------------------------------

        // Avance conservador: se mide la distancia y la velocidad de acercamiento, y se avanza lo que con
        // seguridad no provoca choque. Entre convexas nunca atraviesa nada, por fino que sea.
        bool SweepConvex(FConvexProxy Moving, const FVec3d& Delta, const FConvexProxy& Target, const FVector3& Origin, FShapeHit& OutHit,
                         double MaxTime)
        {
            constexpr int32 MaxIterations = 128;
            constexpr double Skin = SweepSkin;
            const FVec3d Start = Moving.Pose.Position;
            const double Distance = Length(Delta);
            double Time = 0.0;
            FClosestPoints Closest;
            for (int32 Iteration = 0; Iteration < MaxIterations; ++Iteration)
            {
                Moving.Pose.Position = Start + Delta * Time;
                Closest = ComputeClosestPoints(Moving, Target, Distance * (MaxTime - Time) + Skin);
                if (!Closest.bWithinRange)
                {
                    return false; // Lo que queda de recorrido no da para llegar.
                }
                if (Iteration == 0 && Closest.Separation < -Skin)
                {
                    OutHit.bStartPenetrating = true;
                    OutHit.PenetrationDepth = static_cast<float>(-Closest.Separation);
                    break;
                }
                const double Speed = Dot(Delta, Closest.Normal);
                const bool bTouching = Closest.Separation <= Skin;
                if (Speed <= 0.0 || (bTouching && Speed <= 1.0e-4 * Distance))
                {
                    return false; // Hay un plano entre ambas y no se acercan a él, o solo resbalan.
                }
                if (bTouching)
                {
                    break;
                }
                Time += (Closest.Separation - 0.5 * Skin) / Speed;
                if (Time > MaxTime)
                {
                    return false;
                }
            }
            OutHit.Time = static_cast<float>(Time);
            OutHit.Normal = (-Closest.Normal).ToFloat();
            OutHit.Position = ToWorld(Closest.PointB, Origin);
            return true;
        }

        // ¿Es Candidate mejor resultado que Best? Antes es mejor; si los dos empiezan dentro, el más hondo.
        bool IsBetterHit(const FShapeHit& Candidate, const FShapeHit& Best)
        {
            if (Candidate.bStartPenetrating != Best.bStartPenetrating)
            {
                return Candidate.bStartPenetrating;
            }
            if (Candidate.bStartPenetrating)
            {
                return Candidate.PenetrationDepth > Best.PenetrationDepth;
            }
            // El desempate por número hace que el resultado no dependa de la forma del árbol.
            return Candidate.Time < Best.Time || (Candidate.Time == Best.Time && Candidate.Triangle < Best.Triangle);
        }
    }

    bool Collide(const FCollisionShape& A, const FPose& PoseA, const FCollisionShape& B, const FPose& PoseB,
                 TArray<FContactManifold>& OutManifolds, float MaxDistance)
    {
        OutManifolds.clear();
        const auto Add = [&](const FConvexProxy& ProxyA, const FConvexProxy& ProxyB, const FVector3& Origin, int32 TriangleA, int32 TriangleB)
        {
            const FTriangleMeshShape* Mesh = A.IsConvex() && !B.IsConvex() ? &AsMesh(B) : nullptr;
            if (std::optional<FContactManifold> Manifold = CollideConvex(ProxyA, ProxyB, Origin, MaxDistance, Mesh, TriangleB))
            {
                Manifold->TriangleA = TriangleA;
                Manifold->TriangleB = TriangleB;
                OutManifolds.push_back(*Manifold);
            }
        };

        if (A.IsConvex() && B.IsConvex())
        {
            const FVector3 Origin = PoseA.Position;
            Add(MakeProxy(AsConvex(A), PoseA, Origin), MakeProxy(AsConvex(B), PoseB, Origin), Origin, -1, -1);
        }
        else if (A.IsConvex())
        {
            const FVector3 Origin = PoseA.Position;
            const FConvexProxy ProxyA = MakeProxy(AsConvex(A), PoseA, Origin);
            ForEachNearTriangle(AsMesh(B), PoseB, A, PoseA, MaxDistance,
                                [&](int32 Triangle, const FTriangleShape& Shape)
                                {
                                    Add(ProxyA, MakeProxy(Shape, PoseB, Origin), Origin, -1, Triangle);
                                    return true;
                                });
        }
        else if (B.IsConvex())
        {
            Collide(B, PoseB, A, PoseA, OutManifolds, MaxDistance);
            for (FContactManifold& Manifold : OutManifolds)
            {
                Flip(Manifold);
            }
        }
        else
        {
            // Malla contra malla: cada triángulo de A busca los suyos en el árbol de B.
            const FTriangleMeshShape& MeshA = AsMesh(A);
            const FVector3 Origin = PoseA.Position;
            ForEachNearTriangle(MeshA, PoseA, B, PoseB, MaxDistance,
                                [&](int32 TriangleA, const FTriangleShape& ShapeA)
                                {
                                    const FConvexProxy ProxyA = MakeProxy(ShapeA, PoseA, Origin);
                                    ForEachNearTriangle(AsMesh(B), PoseB, ShapeA, PoseA, MaxDistance,
                                                        [&](int32 TriangleB, const FTriangleShape& ShapeB)
                                                        {
                                                            Add(ProxyA, MakeProxy(ShapeB, PoseB, Origin), Origin, TriangleA, TriangleB);
                                                            return true;
                                                        });
                                    return true;
                                });
        }
        return !OutManifolds.empty();
    }

    bool Overlap(const FCollisionShape& A, const FPose& PoseA, const FCollisionShape& B, const FPose& PoseB)
    {
        if (!A.IsConvex() && B.IsConvex())
        {
            return Overlap(B, PoseB, A, PoseA);
        }
        const FVector3 Origin = PoseA.Position;
        bool bFound = false;
        if (A.IsConvex() && B.IsConvex())
        {
            bFound = TestOverlap(MakeProxy(AsConvex(A), PoseA, Origin), MakeProxy(AsConvex(B), PoseB, Origin));
        }
        else if (A.IsConvex())
        {
            const FConvexProxy ProxyA = MakeProxy(AsConvex(A), PoseA, Origin);
            ForEachNearTriangle(AsMesh(B), PoseB, A, PoseA, 0.0f,
                                [&](int32, const FTriangleShape& Shape)
                                {
                                    bFound = TestOverlap(ProxyA, MakeProxy(Shape, PoseB, Origin));
                                    return !bFound;
                                });
        }
        else
        {
            ForEachNearTriangle(AsMesh(A), PoseA, B, PoseB, 0.0f,
                                [&](int32, const FTriangleShape& Shape)
                                {
                                    bFound = Overlap(Shape, PoseA, B, PoseB);
                                    return !bFound;
                                });
        }
        return bFound;
    }

    bool Raycast(const FCollisionShape& Shape, const FPose& Pose, const FVector3& Start, const FVector3& Delta, FShapeHit& OutHit,
                 float MaxTime)
    {
        // Se lleva el rayo al espacio de la forma en lugar de mover la forma.
        const FPoseD Frame({}, Pose.Rotation);
        const FVec3d LocalStart = Frame.Unrotate(FVec3d(Start) - FVec3d(Pose.Position));
        const FVec3d LocalDelta = Frame.Unrotate(FVec3d(Delta));
        std::optional<FLocalHit> Best;
        int32 BestTriangle = -1;
        if (Shape.IsConvex())
        {
            Best = RayConvex(Shape, LocalStart, LocalDelta);
        }
        else
        {
            const FTriangleMeshShape& Mesh = AsMesh(Shape);
            // El árbol trabaja con tiempos de 0 a 1: se le da el recorrido ya acortado a MaxTime.
            Mesh.GetTree().Cast(LocalStart.ToFloat(), (LocalDelta * MaxTime).ToFloat(), FVector3::Zero,
                                [&](int32 Proxy)
                                {
                                    const int32 Triangle = Mesh.GetTree().GetUserData(Proxy);
                                    const std::optional<FLocalHit> Hit =
                                        RayTriangle(LocalStart, LocalDelta, FVec3d(Mesh.GetTriangleVertex(Triangle, 0)),
                                                    FVec3d(Mesh.GetTriangleVertex(Triangle, 1)), FVec3d(Mesh.GetTriangleVertex(Triangle, 2)));
                                    if (Hit && (!Best || Hit->Time < Best->Time || (Hit->Time == Best->Time && Triangle < BestTriangle)))
                                    {
                                        Best = Hit;
                                        BestTriangle = Triangle;
                                    }
                                    return Best && MaxTime > 0.0f ? FMath::Min(1.0f, static_cast<float>(Best->Time) / MaxTime) : 1.0f;
                                });
        }
        if (!Best || Best->Time > MaxTime)
        {
            return false;
        }
        OutHit = {};
        OutHit.Time = static_cast<float>(Best->Time);
        OutHit.Position = (FVec3d(Start) + FVec3d(Delta) * Best->Time).ToFloat();
        // Desde dentro no hay superficie golpeada: la normal apunta de vuelta al origen del rayo.
        OutHit.Normal = (Best->bInside ? -Normalize(FVec3d(Delta)) : Frame.Rotate(Best->Normal)).ToFloat();
        OutHit.bStartPenetrating = Best->bInside;
        OutHit.Triangle = BestTriangle;
        return true;
    }

    bool Sweep(const FConvexShape& Moving, const FPose& MovingPose, const FVector3& Delta, const FCollisionShape& Target,
               const FPose& TargetPose, FShapeHit& OutHit, float MaxTime)
    {
        const FVector3 Origin = MovingPose.Position;
        const FConvexProxy MovingProxy = MakeProxy(Moving, MovingPose, Origin);
        if (Target.IsConvex())
        {
            FShapeHit Hit;
            if (!SweepConvex(MovingProxy, FVec3d(Delta), MakeProxy(AsConvex(Target), TargetPose, Origin), Origin, Hit, MaxTime))
            {
                return false;
            }
            OutHit = Hit;
            return true;
        }

        const FTriangleMeshShape& Mesh = AsMesh(Target);
        const FAabb Bounds = Moving.ComputeBounds(MakeRelative(MovingPose, TargetPose)).Expand(SweepSkin);
        const FVector3 LocalDelta = TargetPose.Rotation.UnrotateVector(Delta) * MaxTime;
        std::optional<FShapeHit> Best;
        Mesh.GetTree().Cast(Bounds.GetCenter(), LocalDelta, Bounds.GetHalfExtent(),
                            [&](int32 Proxy)
                            {
                                const int32 Triangle = Mesh.GetTree().GetUserData(Proxy);
                                const FTriangleShape Shape(Mesh, Triangle);
                                const float Limit = Best ? Best->Time : MaxTime;
                                FShapeHit Hit;
                                Hit.Triangle = Triangle;
                                if (SweepConvex(MovingProxy, FVec3d(Delta), MakeProxy(Shape, TargetPose, Origin), Origin, Hit, Limit) &&
                                    (!Best || IsBetterHit(Hit, *Best)))
                                {
                                    Best = Hit;
                                }
                                return Best && MaxTime > 0.0f ? FMath::Min(1.0f, Best->Time / MaxTime) : 1.0f;
                            });
        if (!Best)
        {
            return false;
        }
        OutHit = *Best;
        return true;
    }
}
