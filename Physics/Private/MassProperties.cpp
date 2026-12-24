// MassProperties.cpp — integrales de volumen de cada forma (ver MassProperties.h).
#include "MassProperties.h"

#include <algorithm>
#include <limits>

#include "PhysicsMath.h"

namespace Faro::Physics
{
    namespace
    {
        // Volumen e inercia por unidad de densidad. La inercia va como matriz simétrica:
        // diagonal y productos XY, XZ, YZ (ya con su signo).
        struct FVolume
        {
            double Volume = 0.0;
            FVec3d Center;
            FVec3d Diagonal;
            double XY = 0.0;
            double XZ = 0.0;
            double YZ = 0.0;
            double InnerRadius = 0.0;
        };

        FVolume MeasureSphere(double Radius)
        {
            FVolume Result;
            Result.Volume = 4.0 / 3.0 * FMath::Pi * Radius * Radius * Radius;
            const double Inertia = 0.4 * Result.Volume * Radius * Radius;
            Result.Diagonal = {Inertia, Inertia, Inertia};
            Result.InnerRadius = Radius;
            return Result;
        }

        FVolume MeasureBox(const FVec3d& H)
        {
            FVolume Result;
            Result.Volume = 8.0 * H.X * H.Y * H.Z;
            Result.Diagonal = FVec3d{H.Y * H.Y + H.Z * H.Z, H.X * H.X + H.Z * H.Z, H.X * H.X + H.Y * H.Y} * (Result.Volume / 3.0);
            Result.InnerRadius = std::min({H.X, H.Y, H.Z});
            return Result;
        }

        // Un cilindro más las dos mitades de una esfera, separadas la longitud del cilindro.
        FVolume MeasureCapsule(double Radius, double HalfLength)
        {
            const FVolume Sphere = MeasureSphere(Radius);
            const double Length = 2.0 * HalfLength;
            const double Cylinder = FMath::Pi * Radius * Radius * Length;
            const double Side = Cylinder * (Length * Length / 12.0 + Radius * Radius / 4.0) +
                                Sphere.Volume * (0.4 * Radius * Radius + Length * Length / 4.0 + 0.375 * Length * Radius);
            FVolume Result;
            Result.Volume = Sphere.Volume + Cylinder;
            Result.Diagonal = {Side, Side, 0.5 * Cylinder * Radius * Radius + Sphere.Diagonal.Z};
            Result.InnerRadius = Radius;
            return Result;
        }

        // Se trocea en tetraedros con un vértice común; la integral de cada uno es exacta.
        FVolume MeasureHull(const FConvexHullShape& Hull)
        {
            const FVec3d Origin(Hull.GetVertices()[0]);
            FVolume Result;
            FVec3d FirstMoment;
            FVec3d Squares;
            double XY = 0.0;
            double XZ = 0.0;
            double YZ = 0.0;
            for (const FConvexFace& Face : Hull.GetFaces())
            {
                const auto Corner = [&](size_t Index)
                { return FVec3d(Hull.GetVertices()[static_cast<size_t>(Face.Vertices[Index])]) - Origin; };
                for (size_t Index = 2; Index < Face.Vertices.size(); ++Index)
                {
                    const FVec3d Corners[3] = {Corner(0), Corner(Index - 1), Corner(Index)};
                    // Seis veces el volumen. El vértice común está en la propia envolvente: nunca es negativo.
                    const double Det = std::abs(Dot(Corners[0], Cross(Corners[1], Corners[2])));
                    const FVec3d Sum = Corners[0] + Corners[1] + Corners[2];
                    Result.Volume += Det / 6.0;
                    FirstMoment = FirstMoment + Sum * (Det / 24.0);
                    const auto Accumulate = [&](const FVec3d& P)
                    {
                        const double Scale = Det / 120.0;
                        Squares = Squares + FVec3d{P.X * P.X, P.Y * P.Y, P.Z * P.Z} * Scale;
                        XY += P.X * P.Y * Scale;
                        XZ += P.X * P.Z * Scale;
                        YZ += P.Y * P.Z * Scale;
                    };
                    Accumulate(Corners[0]);
                    Accumulate(Corners[1]);
                    Accumulate(Corners[2]);
                    Accumulate(Sum);
                }
            }
            const FVec3d C = FirstMoment * (1.0 / Result.Volume);
            // Teorema de los ejes paralelos: de los momentos en el vértice a los del centro de masas.
            Squares = Squares - FVec3d{C.X * C.X, C.Y * C.Y, C.Z * C.Z} * Result.Volume;
            Result.Diagonal = {Squares.Y + Squares.Z, Squares.X + Squares.Z, Squares.X + Squares.Y};
            Result.XY = -(XY - Result.Volume * C.X * C.Y);
            Result.XZ = -(XZ - Result.Volume * C.X * C.Z);
            Result.YZ = -(YZ - Result.Volume * C.Y * C.Z);
            Result.Center = Origin + C;
            Result.InnerRadius = std::numeric_limits<double>::max();
            for (const FConvexFace& Face : Hull.GetFaces())
            {
                Result.InnerRadius = std::min(Result.InnerRadius, Face.Offset - Dot(FVec3d(Face.Normal), Result.Center));
            }
            Result.InnerRadius = std::max(Result.InnerRadius, 0.0);
            return Result;
        }

        FVolume Measure(const FConvexShape& Shape)
        {
            switch (Shape.GetType())
            {
            case EShapeType::Box:
                return MeasureBox(FVec3d(static_cast<const FBoxShape&>(Shape).GetHalfExtent()));
            case EShapeType::Capsule:
                return MeasureCapsule(Shape.GetRadius(), static_cast<const FCapsuleShape&>(Shape).GetSegmentHalfLength());
            case EShapeType::Convex:
                return MeasureHull(static_cast<const FConvexHullShape&>(Shape));
            default:
                return MeasureSphere(Shape.GetRadius());
            }
        }
    }

    FMassProperties ComputeMassProperties(const FConvexShape& Shape, float Density, float MassOverride)
    {
        const FVolume V = Measure(Shape);
        FMassProperties Result;
        const double Mass = MassOverride > 0.0f ? MassOverride : V.Volume * Density;
        Result.Mass = static_cast<float>(Mass);
        Result.CenterOfMass = V.Center.ToFloat();
        Result.InnerRadius = static_cast<float>(V.InnerRadius);
        // Inversa de la matriz simétrica por cofactores.
        const FVec3d& D = V.Diagonal;
        const double CXX = D.Y * D.Z - V.YZ * V.YZ;
        const double CXY = V.XZ * V.YZ - V.XY * D.Z;
        const double CXZ = V.XY * V.YZ - V.XZ * D.Y;
        const double CYY = D.X * D.Z - V.XZ * V.XZ;
        const double CYZ = V.XY * V.XZ - D.X * V.YZ;
        const double CZZ = D.X * D.Y - V.XY * V.XY;
        const double Determinant = D.X * CXX + V.XY * CXY + V.XZ * CXZ;
        if (Mass > 0.0 && Determinant > 0.0)
        {
            const double Scale = V.Volume / (Determinant * Mass);
            Result.InverseInertia = {(FVec3d{CXX, CXY, CXZ} * Scale).ToFloat(), (FVec3d{CXY, CYY, CYZ} * Scale).ToFloat(),
                                     (FVec3d{CXZ, CYZ, CZZ} * Scale).ToFloat()};
        }
        return Result;
    }

    FMatrix33 RotateInertia(const FMatrix33& Local, const FQuat& Rotation) noexcept
    {
        // Cada fila (igual a su columna, por simetría) es el resultado de aplicar la matriz a un eje.
        const auto Apply = [&](const FVector3& Axis) { return Rotation.RotateVector(Local * Rotation.UnrotateVector(Axis)); };
        return {Apply(FVector3::Forward), Apply(FVector3::Right), Apply(FVector3::Up)};
    }
}
