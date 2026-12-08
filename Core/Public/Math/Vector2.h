// Vector2.h — vector de 2 componentes (coordenadas de pantalla, UV, tamaños 2D).
#pragma once

#include "Math/MathUtility.h"

namespace Faro
{
    struct FVector2
    {
        float X = 0.0f;
        float Y = 0.0f;

        constexpr FVector2() noexcept = default;
        constexpr FVector2(float InX, float InY) noexcept : X(InX), Y(InY) {}
        constexpr explicit FVector2(float Value) noexcept : X(Value), Y(Value) {}

        static const FVector2 Zero;
        static const FVector2 One;

        [[nodiscard]] constexpr FVector2 operator+(const FVector2& V) const noexcept { return {X + V.X, Y + V.Y}; }
        [[nodiscard]] constexpr FVector2 operator-(const FVector2& V) const noexcept { return {X - V.X, Y - V.Y}; }
        // Producto componente a componente (no es el producto escalar: para eso, Dot).
        [[nodiscard]] constexpr FVector2 operator*(const FVector2& V) const noexcept { return {X * V.X, Y * V.Y}; }
        [[nodiscard]] constexpr FVector2 operator*(float S) const noexcept { return {X * S, Y * S}; }
        [[nodiscard]] constexpr FVector2 operator/(float S) const noexcept { return {X / S, Y / S}; }
        [[nodiscard]] constexpr FVector2 operator-() const noexcept { return {-X, -Y}; }
        constexpr FVector2& operator+=(const FVector2& V) noexcept { X += V.X; Y += V.Y; return *this; }
        constexpr FVector2& operator-=(const FVector2& V) noexcept { X -= V.X; Y -= V.Y; return *this; }
        constexpr FVector2& operator*=(float S) noexcept { X *= S; Y *= S; return *this; }

        [[nodiscard]] static constexpr float Dot(const FVector2& A, const FVector2& B) noexcept { return A.X * B.X + A.Y * B.Y; }
        // "Producto vectorial" 2D: la Z del producto vectorial 3D. Su signo dice si B está a la
        // izquierda o a la derecha de A.
        [[nodiscard]] static constexpr float Cross(const FVector2& A, const FVector2& B) noexcept { return A.X * B.Y - A.Y * B.X; }

        [[nodiscard]] constexpr float LengthSquared() const noexcept { return X * X + Y * Y; }
        [[nodiscard]] float Length() const noexcept { return FMath::Sqrt(LengthSquared()); }

        // Vector de longitud 1 en la misma dirección; Zero si el vector es casi nulo (en lugar
        // de dividir por cero y llenar todo de NaN).
        [[nodiscard]] FVector2 GetSafeNormal(float Tolerance = FMath::SmallNumber) const noexcept
        {
            const float SquaredLength = LengthSquared();
            return SquaredLength > Tolerance ? *this * FMath::InvSqrt(SquaredLength) : FVector2{};
        }

        [[nodiscard]] constexpr bool Equals(const FVector2& V, float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            return FMath::IsNearlyEqual(X, V.X, Tolerance) && FMath::IsNearlyEqual(Y, V.Y, Tolerance);
        }
        [[nodiscard]] constexpr bool operator==(const FVector2&) const noexcept = default;
    };

    [[nodiscard]] constexpr FVector2 operator*(float S, const FVector2& V) noexcept { return V * S; }

    inline constexpr FVector2 FVector2::Zero{0.0f, 0.0f};
    inline constexpr FVector2 FVector2::One{1.0f, 1.0f};
}
