// Rotator.cpp — ver Rotator.h. Todo pasa por FQuat para no duplicar fórmulas.
#include "Math/Rotator.h"

#include "Math/Quat.h"

namespace Faro
{
    FQuat FRotator::Quaternion() const noexcept
    {
        return FQuat::MakeFromRotator(*this);
    }

    FVector3 FRotator::RotateVector(const FVector3& V) const noexcept
    {
        return Quaternion().RotateVector(V);
    }

    FVector3 FRotator::UnrotateVector(const FVector3& V) const noexcept
    {
        return Quaternion().UnrotateVector(V);
    }

    FVector3 FRotator::Vector() const noexcept
    {
        return RotateVector(FVector3::Forward);
    }
}
