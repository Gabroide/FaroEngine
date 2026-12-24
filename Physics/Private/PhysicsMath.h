// PhysicsMath.h — vectores y poses en doble precisión, solo para los cálculos internos.
//
// GJK y EPA restan números casi iguales una y otra vez; con float esas restas dejan sin cifras
// buenas las normales y las profundidades pequeñas. La API sigue en float: solo se calcula en double,
// y siempre con posiciones relativas a uno de los objetos, para no perder precisión lejos del origen.
#pragma once

#include <cmath>

#include "CollisionShape.h"

namespace Faro::Physics
{
    struct FVec3d
    {
        double X = 0.0;
        double Y = 0.0;
        double Z = 0.0;

        constexpr FVec3d() noexcept = default;
        constexpr FVec3d(double InX, double InY, double InZ) noexcept : X(InX), Y(InY), Z(InZ) {}
        constexpr explicit FVec3d(const FVector3& V) noexcept : X(V.X), Y(V.Y), Z(V.Z) {}

        [[nodiscard]] constexpr FVec3d operator+(const FVec3d& V) const noexcept { return {X + V.X, Y + V.Y, Z + V.Z}; }
        [[nodiscard]] constexpr FVec3d operator-(const FVec3d& V) const noexcept { return {X - V.X, Y - V.Y, Z - V.Z}; }
        [[nodiscard]] constexpr FVec3d operator-() const noexcept { return {-X, -Y, -Z}; }
        [[nodiscard]] constexpr FVec3d operator*(double S) const noexcept { return {X * S, Y * S, Z * S}; }
        [[nodiscard]] FVector3 ToFloat() const noexcept
        {
            return {static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z)};
        }
    };

    [[nodiscard]] constexpr double Dot(const FVec3d& A, const FVec3d& B) noexcept { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
    [[nodiscard]] constexpr FVec3d Cross(const FVec3d& A, const FVec3d& B) noexcept
    {
        return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X};
    }
    [[nodiscard]] constexpr double LengthSquared(const FVec3d& V) noexcept { return Dot(V, V); }
    [[nodiscard]] inline double Length(const FVec3d& V) noexcept { return std::sqrt(LengthSquared(V)); }
    // Zero si el vector es nulo.
    [[nodiscard]] inline FVec3d Normalize(const FVec3d& V) noexcept
    {
        const double Size = Length(V);
        return Size > 0.0 ? V * (1.0 / Size) : FVec3d{};
    }
    // Un vector unitario cualquiera perpendicular a N (unitario).
    [[nodiscard]] inline FVec3d AnyPerpendicular(const FVec3d& N) noexcept
    {
        // Se parte del eje menos alineado con N para que el producto vectorial no sea casi nulo.
        return Normalize(Cross(N, std::abs(N.Z) < 0.7 ? FVec3d{0.0, 0.0, 1.0} : FVec3d{1.0, 0.0, 0.0}));
    }

    // Pose con la rotación como matriz: se aplica cientos de veces por par y así cada una es barata.
    struct FPoseD
    {
        FVec3d Position;
        FVec3d AxisX{1.0, 0.0, 0.0};
        FVec3d AxisY{0.0, 1.0, 0.0};
        FVec3d AxisZ{0.0, 0.0, 1.0};

        FPoseD() noexcept = default;
        FPoseD(const FVec3d& InPosition, const FQuat& Q) noexcept : Position(InPosition)
        {
            const double Scale = 2.0 / (double{Q.X} * Q.X + double{Q.Y} * Q.Y + double{Q.Z} * Q.Z + double{Q.W} * Q.W);
            const double X = Q.X;
            const double Y = Q.Y;
            const double Z = Q.Z;
            const double W = Q.W;
            AxisX = {1.0 - Scale * (Y * Y + Z * Z), Scale * (X * Y + Z * W), Scale * (X * Z - Y * W)};
            AxisY = {Scale * (X * Y - Z * W), 1.0 - Scale * (X * X + Z * Z), Scale * (Y * Z + X * W)};
            AxisZ = {Scale * (X * Z + Y * W), Scale * (Y * Z - X * W), 1.0 - Scale * (X * X + Y * Y)};
        }

        [[nodiscard]] FVec3d Rotate(const FVec3d& V) const noexcept { return AxisX * V.X + AxisY * V.Y + AxisZ * V.Z; }
        [[nodiscard]] FVec3d Unrotate(const FVec3d& V) const noexcept { return {Dot(AxisX, V), Dot(AxisY, V), Dot(AxisZ, V)}; }
        [[nodiscard]] FVec3d TransformPoint(const FVec3d& P) const noexcept { return Position + Rotate(P); }
    };

    // Triángulo suelto de una malla, tratado como una convexa más. Es interno: para el resto del
    // motor los triángulos solo existen dentro de su malla.
    class FTriangleShape final : public FConvexShape
    {
    public:
        FTriangleShape(const FTriangleMeshShape& Mesh, int32 Triangle)
            : FConvexShape(EShapeType::Convex, 0.0f),
              Corners{Mesh.GetTriangleVertex(Triangle, 0), Mesh.GetTriangleVertex(Triangle, 1), Mesh.GetTriangleVertex(Triangle, 2)}
        {
        }
        [[nodiscard]] FVector3 GetSupport(const FVector3& LocalDirection) const override;
        void GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const override;

    private:
        FVector3 Corners[3];
    };
}
