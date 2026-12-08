// MathUtility.h — constantes y funciones matemáticas escalares (FMath).
//
// Convenciones de todo el módulo de matemáticas (iguales a Unreal):
//   - Unidades: centímetros. Ángulos de cara al usuario en GRADOS (FRotator); internamente,
//     las funciones trigonométricas trabajan en radianes.
//   - Ejes: X hacia delante, Y a la derecha, Z hacia arriba. Es un sistema "zurdo", el mismo
//     que usa Direct3D, así que no hay que invertir nada al enviar datos a la GPU.
//   - Precisión: float. Las comparaciones usan tolerancias (IsNearlyEqual), nunca ==, porque
//     los redondeos de coma flotante hacen que 0.1 + 0.2 no sea exactamente 0.3.
#pragma once

#include <cmath>

#include "CoreTypes.h"

namespace Faro
{
    struct FMath
    {
        static constexpr float Pi = 3.14159265358979323846f;
        static constexpr float TwoPi = 2.0f * Pi;
        static constexpr float HalfPi = 0.5f * Pi;
        // Tolerancia para "es prácticamente cero" en divisiones y normalizaciones.
        static constexpr float SmallNumber = 1.e-8f;
        // Tolerancia por defecto para comparar resultados de cálculos.
        static constexpr float KindaSmallNumber = 1.e-4f;

        template <typename T>
        [[nodiscard]] static constexpr T Min(T A, T B) noexcept { return A < B ? A : B; }
        template <typename T>
        [[nodiscard]] static constexpr T Max(T A, T B) noexcept { return A > B ? A : B; }
        template <typename T>
        [[nodiscard]] static constexpr T Clamp(T Value, T Low, T High) noexcept { return Value < Low ? Low : (Value > High ? High : Value); }
        template <typename T>
        [[nodiscard]] static constexpr T Abs(T Value) noexcept { return Value < T(0) ? -Value : Value; }
        template <typename T>
        [[nodiscard]] static constexpr T Square(T Value) noexcept { return Value * Value; }
        // Interpolación lineal: Alpha 0 devuelve A, Alpha 1 devuelve B.
        template <typename T>
        [[nodiscard]] static constexpr T Lerp(const T& A, const T& B, float Alpha) noexcept { return A + (B - A) * Alpha; }

        [[nodiscard]] static constexpr float DegreesToRadians(float Degrees) noexcept { return Degrees * (Pi / 180.0f); }
        [[nodiscard]] static constexpr float RadiansToDegrees(float Radians) noexcept { return Radians * (180.0f / Pi); }

        [[nodiscard]] static constexpr bool IsNearlyEqual(float A, float B, float Tolerance = KindaSmallNumber) noexcept
        {
            return Abs(A - B) <= Tolerance;
        }
        [[nodiscard]] static constexpr bool IsNearlyZero(float Value, float Tolerance = KindaSmallNumber) noexcept
        {
            return Abs(Value) <= Tolerance;
        }

        [[nodiscard]] static float Sqrt(float Value) noexcept { return std::sqrt(Value); }
        [[nodiscard]] static float InvSqrt(float Value) noexcept { return 1.0f / std::sqrt(Value); }
        [[nodiscard]] static float Sin(float Radians) noexcept { return std::sin(Radians); }
        [[nodiscard]] static float Cos(float Radians) noexcept { return std::cos(Radians); }
        [[nodiscard]] static float Tan(float Radians) noexcept { return std::tan(Radians); }
        [[nodiscard]] static float Atan2(float Y, float X) noexcept { return std::atan2(Y, X); }
        // Asin y Acos recortan la entrada a [-1, 1]: un 1.0000001 por redondeo daría NaN.
        [[nodiscard]] static float Asin(float Value) noexcept { return std::asin(Clamp(Value, -1.0f, 1.0f)); }
        [[nodiscard]] static float Acos(float Value) noexcept { return std::acos(Clamp(Value, -1.0f, 1.0f)); }
        [[nodiscard]] static float Fmod(float X, float Y) noexcept { return std::fmod(X, Y); }

        static void SinCos(float* OutSin, float* OutCos, float Radians) noexcept
        {
            *OutSin = std::sin(Radians);
            *OutCos = std::cos(Radians);
        }

        // Lleva un ángulo en grados al intervalo (-180, 180]. 270 → -90, -190 → 170.
        [[nodiscard]] static float UnwindDegrees(float Degrees) noexcept
        {
            Degrees = std::fmod(Degrees, 360.0f);
            if (Degrees > 180.0f)
            {
                Degrees -= 360.0f;
            }
            else if (Degrees <= -180.0f)
            {
                Degrees += 360.0f;
            }
            return Degrees;
        }
    };
}
