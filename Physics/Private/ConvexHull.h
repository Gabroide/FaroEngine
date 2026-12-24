// ConvexHull.h — cálculo de la envolvente convexa de una nube de puntos.
#pragma once

#include <span>

#include "CollisionShape.h"

namespace Faro::Physics
{
    // Devuelve false si los puntos no encierran volumen (menos de cuatro, alineados o coplanarios).
    [[nodiscard]] bool BuildConvexHull(std::span<const FVector3> Points, TArray<FVector3>& OutVertices,
                                       TArray<FConvexFace>& OutFaces);
}
