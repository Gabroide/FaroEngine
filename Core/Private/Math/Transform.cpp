// Transform.cpp — ver Transform.h.
#include "Math/Transform.h"

namespace Faro
{
    namespace
    {
        // 1/x componente a componente, con 0 si x es casi cero: una escala 0 aplasta el objeto
        // y no tiene inversa; mejor un resultado finito que infinitos que se propaguen.
        FVector3 SafeReciprocal(const FVector3& V)
        {
            return {FMath::IsNearlyZero(V.X, FMath::SmallNumber) ? 0.0f : 1.0f / V.X,
                    FMath::IsNearlyZero(V.Y, FMath::SmallNumber) ? 0.0f : 1.0f / V.Y,
                    FMath::IsNearlyZero(V.Z, FMath::SmallNumber) ? 0.0f : 1.0f / V.Z};
        }
    }

    FVector3 FTransform::TransformPosition(const FVector3& P) const noexcept
    {
        return Rotation.RotateVector(Scale3D * P) + Translation;
    }

    FVector3 FTransform::TransformVector(const FVector3& V) const noexcept
    {
        return Rotation.RotateVector(Scale3D * V);
    }

    FVector3 FTransform::InverseTransformPosition(const FVector3& P) const noexcept
    {
        return Rotation.UnrotateVector(P - Translation) * SafeReciprocal(Scale3D);
    }

    FVector3 FTransform::InverseTransformVector(const FVector3& V) const noexcept
    {
        return Rotation.UnrotateVector(V) * SafeReciprocal(Scale3D);
    }

    FTransform FTransform::operator*(const FTransform& Parent) const noexcept
    {
        FTransform Result;
        Result.Rotation = Parent.Rotation * Rotation;
        Result.Scale3D = Scale3D * Parent.Scale3D;
        Result.Translation = Parent.TransformPosition(Translation);
        return Result;
    }

    FTransform FTransform::Inverse() const noexcept
    {
        FTransform Result;
        Result.Rotation = Rotation.Inverse();
        Result.Scale3D = SafeReciprocal(Scale3D);
        Result.Translation = Result.Rotation.RotateVector(-Translation) * Result.Scale3D;
        return Result;
    }
}
