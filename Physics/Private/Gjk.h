// Gjk.h — distancia y penetración entre dos formas convexas (GJK y EPA).
#pragma once

#include "PhysicsMath.h"

namespace Faro::Physics
{
    // Una forma convexa colocada. La pose es relativa a un origen común cercano a las dos formas.
    struct FConvexProxy
    {
        const FConvexShape* Shape = nullptr;
        FPoseD Pose;

        // Punto del núcleo más lejano en una dirección del espacio común.
        [[nodiscard]] FVec3d GetSupport(const FVec3d& Direction) const
        {
            return Pose.TransformPoint(FVec3d(Shape->GetSupport(Normalize(Pose.Unrotate(Direction)).ToFloat())));
        }
    };

    // Puntos más cercanos o, si las formas se solapan, los de penetración mínima. Incluye los radios.
    struct FClosestPoints
    {
        // false: la separación supera la distancia máxima pedida y el resto de campos no vale.
        bool bWithinRange = false;
        // Negativa = profundidad de penetración.
        double Separation = 0.0;
        // Unitaria, de A hacia B. Mover B por ella -Separation deshace la penetración.
        FVec3d Normal;
        // Sobre la superficie de cada forma: PointB - PointA = Normal * Separation.
        FVec3d PointA;
        FVec3d PointB;
    };

    [[nodiscard]] FClosestPoints ComputeClosestPoints(const FConvexProxy& A, const FConvexProxy& B, double MaxDistance);

    // Solo sí o no: se ahorra el cálculo de la penetración.
    [[nodiscard]] bool TestOverlap(const FConvexProxy& A, const FConvexProxy& B);
}
