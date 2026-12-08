// Transform.h — escala, rotación y traslación de un objeto (lo que muestra el panel Detalles).
//
// Transformar un punto P: primero se escala, luego se rota y por último se traslada:
//   P' = Rotation(Scale3D * P) + Translation
// Guardar las tres partes por separado (y no una matriz) permite editarlas, interpolarlas y
// combinarlas sin acumular errores. Para la GPU se convierte con ToMatrixWithScale().
//
// Composición (igual que Unreal): A * B aplica primero A y después B; es decir, si A es la
// transformada de un hijo relativa a su padre y B la del padre en el mundo, A * B es la del
// hijo en el mundo. Exacta con escala uniforme; con escala no uniforme y rotación, la
// combinación tendría cizalla, que FTransform no puede representar.
#pragma once

#include "Math/Matrix44.h"
#include "Math/Quat.h"
#include "Math/Vector3.h"

namespace Faro
{
    struct FTransform
    {
        FQuat Rotation = FQuat::Identity;
        FVector3 Translation = FVector3::Zero;
        FVector3 Scale3D = FVector3::One;

        constexpr FTransform() noexcept = default;
        constexpr FTransform(const FQuat& InRotation, const FVector3& InTranslation,
                             const FVector3& InScale3D = FVector3::One) noexcept
            : Rotation(InRotation), Translation(InTranslation), Scale3D(InScale3D)
        {
        }
        explicit FTransform(const FVector3& InTranslation) noexcept : Translation(InTranslation) {}
        FTransform(const FRotator& InRotation, const FVector3& InTranslation, const FVector3& InScale3D = FVector3::One) noexcept
            : Rotation(InRotation.Quaternion()), Translation(InTranslation), Scale3D(InScale3D)
        {
        }

        static const FTransform Identity;

        [[nodiscard]] FVector3 TransformPosition(const FVector3& P) const noexcept;
        [[nodiscard]] FVector3 TransformVector(const FVector3& V) const noexcept;
        // Operaciones inversas exactas (también con escala no uniforme).
        [[nodiscard]] FVector3 InverseTransformPosition(const FVector3& P) const noexcept;
        [[nodiscard]] FVector3 InverseTransformVector(const FVector3& V) const noexcept;

        [[nodiscard]] FTransform operator*(const FTransform& Parent) const noexcept;
        // Inversa: exacta con escala uniforme (ver nota de composición).
        [[nodiscard]] FTransform Inverse() const noexcept;

        [[nodiscard]] FMatrix44 ToMatrixWithScale() const noexcept
        {
            return FMatrix44::MakeScaleRotationTranslation(Scale3D, Rotation, Translation);
        }

        [[nodiscard]] bool Equals(const FTransform& Other, float Tolerance = FMath::KindaSmallNumber) const noexcept
        {
            return Rotation.Equals(Other.Rotation, Tolerance) && Translation.Equals(Other.Translation, Tolerance) &&
                   Scale3D.Equals(Other.Scale3D, Tolerance);
        }
    };

    inline constexpr FTransform FTransform::Identity{};
}
