// Vector4.h — vector de 4 componentes: coordenadas homogéneas (W = 1 punto, W = 0 dirección)
// y datos que se envían a la GPU en grupos de cuatro floats.
#pragma once

#include "Math/Vector3.h"

namespace Faro
{
    struct FVector4
    {
        float X = 0.0f;
        float Y = 0.0f;
        float Z = 0.0f;
        float W = 0.0f;

        constexpr FVector4() noexcept = default;
        constexpr FVector4(float InX, float InY, float InZ, float InW) noexcept : X(InX), Y(InY), Z(InZ), W(InW) {}
        constexpr FVector4(const FVector3& V, float InW) noexcept : X(V.X), Y(V.Y), Z(V.Z), W(InW) {}

        [[nodiscard]] constexpr FVector3 XYZ() const noexcept { return {X, Y, Z}; }

        [[nodiscard]] constexpr FVector4 operator+(const FVector4& V) const noexcept { return {X + V.X, Y + V.Y, Z + V.Z, W + V.W}; }
        [[nodiscard]] constexpr FVector4 operator-(const FVector4& V) const noexcept { return {X - V.X, Y - V.Y, Z - V.Z, W - V.W}; }
        [[nodiscard]] constexpr FVector4 operator*(float S) const noexcept { return {X * S, Y * S, Z * S, W * S}; }
        [[nodiscard]] constexpr FVector4 operator-() const noexcept { return {-X, -Y, -Z, -W}; }

        [[nodiscard]] static constexpr float Dot(const FVector4& A, const FVector4& B) noexcept
        {
            return A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W;
        }

        [[nodiscard]] constexpr bool Equals(const FVector4& V, float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            return FMath::IsNearlyEqual(X, V.X, Tolerance) && FMath::IsNearlyEqual(Y, V.Y, Tolerance) &&
                   FMath::IsNearlyEqual(Z, V.Z, Tolerance) && FMath::IsNearlyEqual(W, V.W, Tolerance);
        }
        [[nodiscard]] constexpr bool operator==(const FVector4&) const noexcept = default;
    };
}
