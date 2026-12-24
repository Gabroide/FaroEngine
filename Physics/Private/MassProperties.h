// MassProperties.h — masa, centro de masas e inercia de una forma convexa.
#pragma once

#include "CollisionShape.h"

namespace Faro::Physics
{
    // Matriz de 3x3 por filas. Solo se usa para inercias, que son simétricas.
    struct FMatrix33
    {
        FVector3 RowX;
        FVector3 RowY;
        FVector3 RowZ;

        [[nodiscard]] constexpr FVector3 operator*(const FVector3& V) const noexcept
        {
            return {FVector3::Dot(RowX, V), FVector3::Dot(RowY, V), FVector3::Dot(RowZ, V)};
        }
    };

    struct FMassProperties
    {
        float Mass = 0.0f;           // Kilogramos.
        FVector3 CenterOfMass;       // En el espacio de la forma.
        FMatrix33 InverseInertia;    // Respecto al centro de masas, en el espacio de la forma.
        // Radio de la mayor esfera centrada en el centro de masas que cabe dentro (aproximado).
        float InnerRadius = 0.0f;
    };

    // Density en kg/cm³. Con MassOverride > 0 se usa esa masa, repartida igual.
    [[nodiscard]] FMassProperties ComputeMassProperties(const FConvexShape& Shape, float Density, float MassOverride);

    // Inercia inversa en los ejes del mundo: R · I⁻¹ · Rᵀ.
    [[nodiscard]] FMatrix33 RotateInertia(const FMatrix33& Local, const FQuat& Rotation) noexcept;
}
