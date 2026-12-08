// Quat.h — cuaternión de rotación.
//
// Un cuaternión unitario (X, Y, Z, W) representa una rotación de ángulo A alrededor del eje E
// como (E·sin(A/2), cos(A/2)). Ventajas frente a tres ángulos: se combinan con una
// multiplicación, se interpolan suavemente (Slerp) y no sufren bloqueo de cardán.
//
// Orden de composición (igual que Unreal): A * B aplica PRIMERO B y DESPUÉS A.
#pragma once

#include "Math/Rotator.h"
#include "Math/Vector3.h"

namespace Faro
{
    struct FQuat
    {
        float X = 0.0f;
        float Y = 0.0f;
        float Z = 0.0f;
        float W = 1.0f;

        constexpr FQuat() noexcept = default;
        constexpr FQuat(float InX, float InY, float InZ, float InW) noexcept : X(InX), Y(InY), Z(InZ), W(InW) {}
        // Rotación de AngleRadians alrededor de Axis (que debe estar normalizado), regla de la
        // mano derecha en coordenadas matemáticas.
        FQuat(const FVector3& Axis, float AngleRadians) noexcept;

        static const FQuat Identity;

        [[nodiscard]] static FQuat MakeFromRotator(const FRotator& R) noexcept;
        [[nodiscard]] FRotator Rotator() const noexcept;

        // Composición: (A * B).RotateVector(V) == A.RotateVector(B.RotateVector(V)).
        [[nodiscard]] constexpr FQuat operator*(const FQuat& Q) const noexcept
        {
            return {W * Q.X + X * Q.W + Y * Q.Z - Z * Q.Y,
                    W * Q.Y - X * Q.Z + Y * Q.W + Z * Q.X,
                    W * Q.Z + X * Q.Y - Y * Q.X + Z * Q.W,
                    W * Q.W - X * Q.X - Y * Q.Y - Z * Q.Z};
        }

        [[nodiscard]] FVector3 RotateVector(const FVector3& V) const noexcept;
        [[nodiscard]] FVector3 UnrotateVector(const FVector3& V) const noexcept { return Inverse().RotateVector(V); }

        // Para un cuaternión unitario, la inversa es el conjugado (eje opuesto, mismo ángulo).
        [[nodiscard]] constexpr FQuat Inverse() const noexcept { return {-X, -Y, -Z, W}; }

        [[nodiscard]] static constexpr float Dot(const FQuat& A, const FQuat& B) noexcept
        {
            return A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W;
        }
        [[nodiscard]] float Size() const noexcept { return FMath::Sqrt(Dot(*this, *this)); }
        // Los redondeos acumulados "desnormalizan" el cuaternión tras muchas multiplicaciones:
        // normalizar de vez en cuando evita que la rotación empiece a escalar.
        [[nodiscard]] FQuat GetNormalized(float Tolerance = FMath::SmallNumber) const noexcept;
        [[nodiscard]] bool IsNormalized() const noexcept { return FMath::IsNearlyEqual(Dot(*this, *this), 1.0f, 0.01f); }

        [[nodiscard]] FVector3 GetAxisX() const noexcept { return RotateVector(FVector3::Forward); }
        [[nodiscard]] FVector3 GetAxisY() const noexcept { return RotateVector(FVector3::Right); }
        [[nodiscard]] FVector3 GetAxisZ() const noexcept { return RotateVector(FVector3::Up); }

        // Ángulo (radianes) entre dos rotaciones: cuánto hay que girar para pasar de una a otra.
        [[nodiscard]] static float AngularDistance(const FQuat& A, const FQuat& B) noexcept;

        // Interpolación esférica: velocidad angular constante y camino más corto.
        [[nodiscard]] static FQuat Slerp(const FQuat& A, const FQuat& B, float Alpha) noexcept;

        // Q y -Q representan la MISMA rotación; Equals lo tiene en cuenta.
        [[nodiscard]] bool Equals(const FQuat& Q, float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            const bool bSame = FMath::IsNearlyEqual(X, Q.X, Tolerance) && FMath::IsNearlyEqual(Y, Q.Y, Tolerance) &&
                               FMath::IsNearlyEqual(Z, Q.Z, Tolerance) && FMath::IsNearlyEqual(W, Q.W, Tolerance);
            const bool bOpposite = FMath::IsNearlyEqual(X, -Q.X, Tolerance) && FMath::IsNearlyEqual(Y, -Q.Y, Tolerance) &&
                                   FMath::IsNearlyEqual(Z, -Q.Z, Tolerance) && FMath::IsNearlyEqual(W, -Q.W, Tolerance);
            return bSame || bOpposite;
        }
    };

    inline constexpr FQuat FQuat::Identity{0.0f, 0.0f, 0.0f, 1.0f};
}
