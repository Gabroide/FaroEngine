// Vector3.h — vector de 3 componentes: posiciones (cm), direcciones, escalas.
//
// Ejes: X delante, Y derecha, Z arriba (ver MathUtility.h).
#pragma once

#include "Math/MathUtility.h"

namespace Faro
{
    struct FVector3
    {
        float X = 0.0f;
        float Y = 0.0f;
        float Z = 0.0f;

        constexpr FVector3() noexcept = default;
        constexpr FVector3(float InX, float InY, float InZ) noexcept : X(InX), Y(InY), Z(InZ) {}
        constexpr explicit FVector3(float Value) noexcept : X(Value), Y(Value), Z(Value) {}

        static const FVector3 Zero;
        static const FVector3 One;
        static const FVector3 Forward; // +X
        static const FVector3 Right;   // +Y
        static const FVector3 Up;      // +Z

        [[nodiscard]] constexpr FVector3 operator+(const FVector3& V) const noexcept { return {X + V.X, Y + V.Y, Z + V.Z}; }
        [[nodiscard]] constexpr FVector3 operator-(const FVector3& V) const noexcept { return {X - V.X, Y - V.Y, Z - V.Z}; }
        // Producto componente a componente (útil para aplicar escalas).
        [[nodiscard]] constexpr FVector3 operator*(const FVector3& V) const noexcept { return {X * V.X, Y * V.Y, Z * V.Z}; }
        [[nodiscard]] constexpr FVector3 operator/(const FVector3& V) const noexcept { return {X / V.X, Y / V.Y, Z / V.Z}; }
        [[nodiscard]] constexpr FVector3 operator*(float S) const noexcept { return {X * S, Y * S, Z * S}; }
        [[nodiscard]] constexpr FVector3 operator/(float S) const noexcept { return {X / S, Y / S, Z / S}; }
        [[nodiscard]] constexpr FVector3 operator-() const noexcept { return {-X, -Y, -Z}; }
        constexpr FVector3& operator+=(const FVector3& V) noexcept { X += V.X; Y += V.Y; Z += V.Z; return *this; }
        constexpr FVector3& operator-=(const FVector3& V) noexcept { X -= V.X; Y -= V.Y; Z -= V.Z; return *this; }
        constexpr FVector3& operator*=(float S) noexcept { X *= S; Y *= S; Z *= S; return *this; }

        [[nodiscard]] static constexpr float Dot(const FVector3& A, const FVector3& B) noexcept
        {
            return A.X * B.X + A.Y * B.Y + A.Z * B.Z;
        }
        // Perpendicular a A y a B. Con estas fórmulas, Cross(Forward, Right) = Up.
        [[nodiscard]] static constexpr FVector3 Cross(const FVector3& A, const FVector3& B) noexcept
        {
            return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X};
        }

        [[nodiscard]] constexpr float LengthSquared() const noexcept { return X * X + Y * Y + Z * Z; }
        [[nodiscard]] float Length() const noexcept { return FMath::Sqrt(LengthSquared()); }
        [[nodiscard]] static float Distance(const FVector3& A, const FVector3& B) noexcept { return (B - A).Length(); }

        // Vector unitario; Zero si el vector es casi nulo (no hay dirección que conservar).
        [[nodiscard]] FVector3 GetSafeNormal(float Tolerance = FMath::SmallNumber) const noexcept
        {
            const float SquaredLength = LengthSquared();
            return SquaredLength > Tolerance ? *this * FMath::InvSqrt(SquaredLength) : FVector3{};
        }
        [[nodiscard]] bool IsNormalized() const noexcept { return FMath::IsNearlyEqual(LengthSquared(), 1.0f, 0.01f); }
        [[nodiscard]] constexpr bool IsNearlyZero(float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            return FMath::IsNearlyZero(X, Tolerance) && FMath::IsNearlyZero(Y, Tolerance) && FMath::IsNearlyZero(Z, Tolerance);
        }

        [[nodiscard]] constexpr bool Equals(const FVector3& V, float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            return FMath::IsNearlyEqual(X, V.X, Tolerance) && FMath::IsNearlyEqual(Y, V.Y, Tolerance) &&
                   FMath::IsNearlyEqual(Z, V.Z, Tolerance);
        }
        [[nodiscard]] constexpr bool operator==(const FVector3&) const noexcept = default;
    };

    [[nodiscard]] constexpr FVector3 operator*(float S, const FVector3& V) noexcept { return V * S; }

    inline constexpr FVector3 FVector3::Zero{0.0f, 0.0f, 0.0f};
    inline constexpr FVector3 FVector3::One{1.0f, 1.0f, 1.0f};
    inline constexpr FVector3 FVector3::Forward{1.0f, 0.0f, 0.0f};
    inline constexpr FVector3 FVector3::Right{0.0f, 1.0f, 0.0f};
    inline constexpr FVector3 FVector3::Up{0.0f, 0.0f, 1.0f};
}
