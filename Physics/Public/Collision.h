// Collision.h — fase estrecha: contactos exactos entre dos formas y consultas contra una forma.
//
// Aquí no hay "mundo": cada función trabaja con formas y poses sueltas. FCollisionWorld las usa con
// los candidatos que le da el árbol de cajas.
#pragma once

#include <array>
#include <span>

#include "CollisionShape.h"

namespace Faro::Physics
{
    struct FContactPoint
    {
        // Sobre la superficie de cada forma, en el mundo.
        FVector3 PointOnA;
        FVector3 PointOnB;
        // Distancia entre los dos puntos a lo largo de la normal; negativa si hay penetración.
        float Separation = 0.0f;
    };

    // Conjunto de puntos que comparten normal. Una caja apoyada necesita varios: con uno solo la
    // simulación la vería en equilibrio sobre un alfiler y se tambalearía. Más de cuatro no aportan nada.
    struct FContactManifold
    {
        static constexpr int32 MaxPoints = 4;

        // Unitaria, de A hacia B.
        FVector3 Normal;
        std::array<FContactPoint, MaxPoints> Points;
        int32 PointCount = 0;
        // Triángulo de cada malla; -1 si la forma es convexa.
        int32 TriangleA = -1;
        int32 TriangleB = -1;

        [[nodiscard]] std::span<const FContactPoint> GetPoints() const noexcept
        {
            return {Points.data(), static_cast<size_t>(PointCount)};
        }
        [[nodiscard]] float GetDeepestSeparation() const noexcept
        {
            float Deepest = Points[0].Separation;
            for (const FContactPoint& Point : GetPoints())
            {
                Deepest = FMath::Min(Deepest, Point.Separation);
            }
            return Deepest;
        }
    };

    // Resultado de un rayo o de un barrido.
    struct FShapeHit
    {
        // Fracción del recorrido, de 0 a 1.
        float Time = 0.0f;
        // Punto de contacto y normal de la superficie golpeada, hacia quien llega.
        FVector3 Position;
        FVector3 Normal;
        // La consulta empezó ya dentro de la forma: Time vale 0. En un barrido, mover la forma por
        // Normal * PenetrationDepth la saca.
        bool bStartPenetrating = false;
        float PenetrationDepth = 0.0f;
        int32 Triangle = -1;
    };

    // Un barrido se detiene como mucho a esta distancia (cm) de la superficie, sin llegar a tocarla:
    // si acabara dentro, el siguiente movimiento empezaría atascado.
    inline constexpr float SweepSkin = 0.001f;

    // Vacía OutManifolds y lo rellena: un elemento entre convexas, uno por triángulo con mallas. Incluye
    // también los contactos separados hasta MaxDistance. Devuelve true si hay alguno.
    bool Collide(const FCollisionShape& A, const FPose& PoseA, const FCollisionShape& B, const FPose& PoseB,
                 TArray<FContactManifold>& OutManifolds, float MaxDistance = 0.0f);

    // ¿Se tocan? Más barato que Collide.
    [[nodiscard]] bool Overlap(const FCollisionShape& A, const FPose& PoseA, const FCollisionShape& B, const FPose& PoseB);

    // Rayo de Start a Start + Delta. Solo cuentan los impactos con Time <= MaxTime.
    bool Raycast(const FCollisionShape& Shape, const FPose& Pose, const FVector3& Start, const FVector3& Delta, FShapeHit& OutHit,
                 float MaxTime = 1.0f);

    // Desplaza Moving, sin girarla, desde MovingPose a lo largo de Delta hasta chocar con Target. Lo que
    // ya toca pero se aleja o resbala no cuenta: si no, nada podría deslizarse por el suelo.
    bool Sweep(const FConvexShape& Moving, const FPose& MovingPose, const FVector3& Delta, const FCollisionShape& Target,
               const FPose& TargetPose, FShapeHit& OutHit, float MaxTime = 1.0f);
}
