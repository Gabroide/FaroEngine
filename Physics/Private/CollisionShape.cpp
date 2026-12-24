// CollisionShape.cpp — creación de formas, puntos de soporte y caras (ver CollisionShape.h).
#include "CollisionShape.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <tuple>
#include <utility>

#include "ConvexHull.h"
#include "PhysicsMath.h"

namespace Faro::Physics
{
    namespace
    {
        bool IsPositive(float Value) { return std::isfinite(Value) && Value > 0.0f; }
        bool IsFinite(const FVector3& V) { return std::isfinite(V.X) && std::isfinite(V.Y) && std::isfinite(V.Z); }

        FAabb BoundsOf(std::span<const FVector3> Points)
        {
            FAabb Bounds{Points[0], Points[0]};
            for (const FVector3& Point : Points)
            {
                Bounds = Bounds.Union({Point, Point});
            }
            return Bounds;
        }

        FVector3 FarthestPoint(std::span<const FVector3> Points, const FVector3& Direction)
        {
            size_t Best = 0;
            float BestDot = FVector3::Dot(Points[0], Direction);
            for (size_t Index = 1; Index < Points.size(); ++Index)
            {
                const float Value = FVector3::Dot(Points[Index], Direction);
                if (Value > BestDot)
                {
                    BestDot = Value;
                    Best = Index;
                }
            }
            return Points[Best];
        }
    }

    FAabb FConvexShape::ComputeBounds(const FPose& Pose) const
    {
        // Los seis puntos extremos en los ejes del mundo dan la caja más ajustada posible.
        const auto Extreme = [&](const FVector3& Axis)
        { return FVector3::Dot(Pose.Rotation.RotateVector(GetSupport(Pose.Rotation.UnrotateVector(Axis))), Axis); };
        const FVector3 High{Extreme(FVector3::Forward), Extreme(FVector3::Right), Extreme(FVector3::Up)};
        const FVector3 Low{-Extreme(-FVector3::Forward), -Extreme(-FVector3::Right), -Extreme(-FVector3::Up)};
        return FAabb{Pose.Position + Low, Pose.Position + High}.Expand(GetRadius());
    }

    // --- Esfera ---------------------------------------------------------------------------------

    std::shared_ptr<const FSphereShape> FSphereShape::Create(float Radius)
    {
        return IsPositive(Radius) ? std::shared_ptr<const FSphereShape>(new FSphereShape(Radius)) : nullptr;
    }

    FVector3 FSphereShape::GetSupport(const FVector3&) const
    {
        return FVector3::Zero;
    }

    void FSphereShape::GetSupportFace(const FVector3&, FSupportFace& OutFace) const
    {
        OutFace.Points.assign(1, FVector3::Zero);
        OutFace.Normal = FVector3::Zero;
    }

    // --- Caja -----------------------------------------------------------------------------------

    std::shared_ptr<const FBoxShape> FBoxShape::Create(const FVector3& HalfExtent)
    {
        const bool bValid = IsPositive(HalfExtent.X) && IsPositive(HalfExtent.Y) && IsPositive(HalfExtent.Z);
        return bValid ? std::shared_ptr<const FBoxShape>(new FBoxShape(HalfExtent)) : nullptr;
    }

    FVector3 FBoxShape::GetSupport(const FVector3& D) const
    {
        return {D.X >= 0.0f ? HalfExtent.X : -HalfExtent.X, D.Y >= 0.0f ? HalfExtent.Y : -HalfExtent.Y,
                D.Z >= 0.0f ? HalfExtent.Z : -HalfExtent.Z};
    }

    void FBoxShape::GetSupportFace(const FVector3& D, FSupportFace& OutFace) const
    {
        const FVector3 Size{FMath::Abs(D.X), FMath::Abs(D.Y), FMath::Abs(D.Z)};
        FVector3 AxisU;
        FVector3 AxisV;
        if (Size.X >= Size.Y && Size.X >= Size.Z)
        {
            OutFace.Normal = {D.X >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f};
            AxisU = FVector3::Right;
            AxisV = FVector3::Up;
        }
        else if (Size.Y >= Size.Z)
        {
            OutFace.Normal = {0.0f, D.Y >= 0.0f ? 1.0f : -1.0f, 0.0f};
            AxisU = FVector3::Up;
            AxisV = FVector3::Forward;
        }
        else
        {
            OutFace.Normal = {0.0f, 0.0f, D.Z >= 0.0f ? 1.0f : -1.0f};
            AxisU = FVector3::Forward;
            AxisV = FVector3::Right;
        }
        OutFace.Points.clear();
        OutFace.Points.push_back((OutFace.Normal + AxisU + AxisV) * HalfExtent);
        OutFace.Points.push_back((OutFace.Normal - AxisU + AxisV) * HalfExtent);
        OutFace.Points.push_back((OutFace.Normal - AxisU - AxisV) * HalfExtent);
        OutFace.Points.push_back((OutFace.Normal + AxisU - AxisV) * HalfExtent);
    }

    // --- Cápsula --------------------------------------------------------------------------------

    std::shared_ptr<const FCapsuleShape> FCapsuleShape::Create(float Radius, float HalfHeight)
    {
        if (!IsPositive(Radius) || !IsPositive(HalfHeight))
        {
            return nullptr;
        }
        return std::shared_ptr<const FCapsuleShape>(new FCapsuleShape(Radius, FMath::Max(HalfHeight - Radius, 0.0f)));
    }

    FVector3 FCapsuleShape::GetSupport(const FVector3& D) const
    {
        return {0.0f, 0.0f, D.Z >= 0.0f ? SegmentHalfLength : -SegmentHalfLength};
    }

    void FCapsuleShape::GetSupportFace(const FVector3& D, FSupportFace& OutFace) const
    {
        OutFace.Normal = FVector3::Zero;
        OutFace.Points.assign(1, GetSupport(D));
        // Vista de lado apoya toda la línea; vista de punta, solo un extremo.
        if (FMath::Abs(D.Z) < 0.5f * D.Length() && SegmentHalfLength > 0.0f)
        {
            OutFace.Points.push_back(-OutFace.Points[0]);
        }
    }

    // --- Convexa --------------------------------------------------------------------------------

    std::shared_ptr<const FConvexHullShape> FConvexHullShape::Create(std::span<const FVector3> Points, const FVector3& Scale)
    {
        TArray<FVector3> Scaled;
        Scaled.reserve(Points.size());
        for (const FVector3& Point : Points)
        {
            Scaled.push_back(Point * Scale);
        }
        TArray<FVector3> Vertices;
        TArray<FConvexFace> Faces;
        if (!BuildConvexHull(Scaled, Vertices, Faces))
        {
            return nullptr;
        }
        return std::shared_ptr<const FConvexHullShape>(new FConvexHullShape(std::move(Vertices), std::move(Faces)));
    }

    FVector3 FConvexHullShape::GetSupport(const FVector3& LocalDirection) const
    {
        return FarthestPoint(Vertices, LocalDirection);
    }

    void FConvexHullShape::GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const
    {
        const FConvexFace* Best = &Faces[0];
        for (const FConvexFace& Face : Faces)
        {
            if (FVector3::Dot(Face.Normal, LocalDirection) > FVector3::Dot(Best->Normal, LocalDirection))
            {
                Best = &Face;
            }
        }
        OutFace.Normal = Best->Normal;
        OutFace.Points.clear();
        for (const int32 Index : Best->Vertices)
        {
            OutFace.Points.push_back(Vertices[static_cast<size_t>(Index)]);
        }
    }

    // --- Triángulo suelto -----------------------------------------------------------------------

    FVector3 FTriangleShape::GetSupport(const FVector3& LocalDirection) const
    {
        return FarthestPoint(Corners, LocalDirection);
    }

    void FTriangleShape::GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const
    {
        const FVec3d A(Corners[0]);
        const FVec3d Normal = Normalize(Cross(FVec3d(Corners[1]) - A, FVec3d(Corners[2]) - A));
        // Se detecta por las dos caras: la normal es la que mira hacia la dirección pedida.
        OutFace.Normal = (Dot(Normal, FVec3d(LocalDirection)) >= 0.0 ? Normal : -Normal).ToFloat();
        OutFace.Points.assign(std::begin(Corners), std::end(Corners));
    }

    // --- Malla ----------------------------------------------------------------------------------

    std::shared_ptr<const FTriangleMeshShape> FTriangleMeshShape::Create(std::span<const FVector3> Vertices,
                                                                       std::span<const uint32> Indices, const FVector3& Scale)
    {
        if (Vertices.empty() || Indices.empty() || Indices.size() % 3 != 0)
        {
            return nullptr;
        }
        TArray<FVector3> Scaled;
        Scaled.reserve(Vertices.size());
        for (const FVector3& Vertex : Vertices)
        {
            Scaled.push_back(Vertex * Scale);
            if (!IsFinite(Scaled.back()))
            {
                return nullptr;
            }
        }
        for (const uint32 Index : Indices)
        {
            if (Index >= Vertices.size())
            {
                return nullptr;
            }
        }
        const FAabb Bounds = BoundsOf(Scaled);
        std::shared_ptr<const FTriangleMeshShape> Mesh(new FTriangleMeshShape(std::move(Scaled), Indices, Bounds));
        return Mesh->Tree.GetProxyCount() > 0 ? Mesh : nullptr;
    }

    FTriangleMeshShape::FTriangleMeshShape(TArray<FVector3> InVertices, std::span<const uint32> InIndices, const FAabb& InBounds)
        : FCollisionShape(EShapeType::TriangleMesh), Vertices(std::move(InVertices)), Indices(InIndices.begin(), InIndices.end()),
          LocalBounds(InBounds),
          // Un margen mínimo: la caja de un triángulo horizontal no tiene grosor y el redondeo de un
          // rayo podría saltársela.
          Tree(FMath::Max(0.01f, 1.0e-5f * (InBounds.Max - InBounds.Min).Length()))
    {
        for (int32 Triangle = 0; Triangle < GetTriangleCount(); ++Triangle)
        {
            const FVector3 Corners[3] = {GetTriangleVertex(Triangle, 0), GetTriangleVertex(Triangle, 1),
                                         GetTriangleVertex(Triangle, 2)};
            const FVec3d AB = FVec3d(Corners[1]) - FVec3d(Corners[0]);
            const FVec3d AC = FVec3d(Corners[2]) - FVec3d(Corners[0]);
            if (LengthSquared(Cross(AB, AC)) > 1.0e-12 * LengthSquared(AB) * LengthSquared(AC))
            {
                Tree.Insert(BoundsOf(Corners), Triangle);
            }
        }
        FindActiveEdges();
    }

    void FTriangleMeshShape::FindActiveEdges()
    {
        constexpr uint8 AllActive = 0x3F;
        // Seno de 5°: con menos ángulo la superficie se considera lisa.
        constexpr double SmoothSine = 0.087;
        ActiveEdges.assign(static_cast<size_t>(GetTriangleCount()), AllActive);

        // Los modelos repiten vértices en las costuras (otra normal, otra textura): se comparan por posición.
        TArray<uint32> Order(Vertices.size());
        std::iota(Order.begin(), Order.end(), 0u);
        const auto Key = [this](uint32 Index) { return std::tie(Vertices[Index].X, Vertices[Index].Y, Vertices[Index].Z); };
        std::sort(Order.begin(), Order.end(), [&](uint32 L, uint32 R) { return Key(L) < Key(R); });
        TArray<uint32> Welded(Vertices.size());
        for (size_t Index = 0; Index < Order.size(); ++Index)
        {
            const bool bSame = Index > 0 && Key(Order[Index]) == Key(Order[Index - 1]);
            Welded[Order[Index]] = bSame ? Welded[Order[Index - 1]] : Order[Index];
        }

        struct FEdge
        {
            uint32 Low = 0;
            uint32 High = 0;
            int32 Triangle = 0;
            int32 Corner = 0;
        };
        TArray<FEdge> Edges;
        for (int32 Triangle = 0; Triangle < GetTriangleCount(); ++Triangle)
        {
            const auto Vertex = [&](int32 Corner) { return Welded[Indices[static_cast<size_t>(Triangle * 3 + Corner)]]; };
            // Los triángulos sin área no están en el árbol ni cuentan como vecinos.
            const FVec3d AB = FVec3d(Vertices[Vertex(1)]) - FVec3d(Vertices[Vertex(0)]);
            const FVec3d AC = FVec3d(Vertices[Vertex(2)]) - FVec3d(Vertices[Vertex(0)]);
            if (LengthSquared(Cross(AB, AC)) <= 1.0e-12 * LengthSquared(AB) * LengthSquared(AC))
            {
                continue;
            }
            for (int32 Corner = 0; Corner < 3; ++Corner)
            {
                const uint32 From = Vertex(Corner);
                const uint32 To = Vertex((Corner + 1) % 3);
                Edges.push_back({std::min(From, To), std::max(From, To), Triangle, Corner});
            }
        }
        const auto SameEdge = [](const FEdge& L, const FEdge& R) { return L.Low == R.Low && L.High == R.High; };
        std::sort(Edges.begin(), Edges.end(), [](const FEdge& L, const FEdge& R)
                  { return std::tie(L.Low, L.High, L.Triangle) < std::tie(R.Low, R.High, R.Triangle); });

        const auto Classify = [&](const FEdge& Edge, const FEdge& Neighbor)
        {
            const FVec3d From(GetTriangleVertex(Edge.Triangle, Edge.Corner));
            const FVec3d To(GetTriangleVertex(Edge.Triangle, (Edge.Corner + 1) % 3));
            const FVec3d Own(GetTriangleVertex(Edge.Triangle, (Edge.Corner + 2) % 3));
            const FVec3d Other(GetTriangleVertex(Neighbor.Triangle, (Neighbor.Corner + 2) % 3));
            const FVec3d Along = Normalize(To - From);
            const FVec3d Normal = Normalize(Cross(To - From, Own - From));
            // Hacia fuera del triángulo, dentro de su plano.
            const FVec3d Outward = Cross(Along, Normal);
            const FVec3d Reach = (Other - From) - Along * Dot(Other - From, Along);
            const double Sine = Dot(Reach, Normal) / Length(Reach);
            uint8 Active = 0;
            if (Sine < -SmoothSine)
            {
                Active = 1; // El vecino baja: sobresale por delante.
            }
            else if (Sine > SmoothSine)
            {
                Active = 8; // El vecino sube: sobresale por detrás.
            }
            else if (Dot(Reach, Outward) < 0.0)
            {
                Active = 1 | 8; // Doblado sobre sí mismo: es un filo.
            }
            uint8& Bits = ActiveEdges[static_cast<size_t>(Edge.Triangle)];
            Bits = static_cast<uint8>((Bits & ~(9u << Edge.Corner)) | (static_cast<uint32>(Active) << Edge.Corner));
        };
        for (size_t Begin = 0; Begin < Edges.size();)
        {
            size_t End = Begin + 1;
            while (End < Edges.size() && SameEdge(Edges[Begin], Edges[End]))
            {
                ++End;
            }
            if (End - Begin == 2) // Un borde, o tres caras en la misma arista, se quedan activos.
            {
                Classify(Edges[Begin], Edges[Begin + 1]);
                Classify(Edges[Begin + 1], Edges[Begin]);
            }
            Begin = End;
        }
    }

    FAabb FTriangleMeshShape::ComputeBounds(const FPose& Pose) const
    {
        // Caja de la caja local girada: algo más holgada, pero no recorre los vértices.
        const FVector3 Half = LocalBounds.GetHalfExtent();
        const FVector3 X = Pose.Rotation.GetAxisX() * Half.X;
        const FVector3 Y = Pose.Rotation.GetAxisY() * Half.Y;
        const FVector3 Z = Pose.Rotation.GetAxisZ() * Half.Z;
        const FVector3 Extent{FMath::Abs(X.X) + FMath::Abs(Y.X) + FMath::Abs(Z.X), FMath::Abs(X.Y) + FMath::Abs(Y.Y) + FMath::Abs(Z.Y),
                              FMath::Abs(X.Z) + FMath::Abs(Y.Z) + FMath::Abs(Z.Z)};
        return FAabb::FromCenter(Pose.TransformPoint(LocalBounds.GetCenter()), Extent);
    }
}
