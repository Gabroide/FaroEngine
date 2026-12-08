// Rotator.h — rotación expresada como tres ángulos en GRADOS (la forma "humana").
//
//   Pitch: cabeceo, giro alrededor de Y. Positivo = mirar hacia arriba.
//   Yaw:   guiñada, giro alrededor de Z. Positivo = girar a la derecha (de X hacia Y).
//   Roll:  alabeo, giro alrededor de X.
//
// Se aplica primero Roll, luego Pitch y por último Yaw (igual que Unreal). Es la forma que se
// muestra en el editor y se teclea en los campos; para COMBINAR rotaciones o interpolar usa
// FQuat, que no sufre bloqueo de cardán.
#pragma once

#include "Math/Vector3.h"

namespace Faro
{
    struct FQuat;

    struct FRotator
    {
        float Pitch = 0.0f;
        float Yaw = 0.0f;
        float Roll = 0.0f;

        constexpr FRotator() noexcept = default;
        constexpr FRotator(float InPitch, float InYaw, float InRoll) noexcept : Pitch(InPitch), Yaw(InYaw), Roll(InRoll) {}

        static const FRotator Zero;

        [[nodiscard]] constexpr FRotator operator+(const FRotator& R) const noexcept { return {Pitch + R.Pitch, Yaw + R.Yaw, Roll + R.Roll}; }
        [[nodiscard]] constexpr FRotator operator-(const FRotator& R) const noexcept { return {Pitch - R.Pitch, Yaw - R.Yaw, Roll - R.Roll}; }
        [[nodiscard]] constexpr FRotator operator*(float S) const noexcept { return {Pitch * S, Yaw * S, Roll * S}; }

        // Los tres ángulos llevados a (-180, 180].
        [[nodiscard]] FRotator GetNormalized() const noexcept
        {
            return {FMath::UnwindDegrees(Pitch), FMath::UnwindDegrees(Yaw), FMath::UnwindDegrees(Roll)};
        }

        [[nodiscard]] FQuat Quaternion() const noexcept;
        [[nodiscard]] FVector3 RotateVector(const FVector3& V) const noexcept;
        [[nodiscard]] FVector3 UnrotateVector(const FVector3& V) const noexcept;
        // Dirección "hacia delante" de esta rotación (Forward rotado).
        [[nodiscard]] FVector3 Vector() const noexcept;

        // Compara ángulos módulo 360: 180 y -180 son iguales.
        [[nodiscard]] bool Equals(const FRotator& R, float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            return FMath::Abs(FMath::UnwindDegrees(Pitch - R.Pitch)) <= Tolerance &&
                   FMath::Abs(FMath::UnwindDegrees(Yaw - R.Yaw)) <= Tolerance &&
                   FMath::Abs(FMath::UnwindDegrees(Roll - R.Roll)) <= Tolerance;
        }
        [[nodiscard]] constexpr bool operator==(const FRotator&) const noexcept = default;
    };

    inline constexpr FRotator FRotator::Zero{0.0f, 0.0f, 0.0f};
}
