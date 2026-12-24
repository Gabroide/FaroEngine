// Aabb.h — caja alineada con los ejes (Axis-Aligned Bounding Box).
//
// Es la envolvente más barata de comparar: seis restas bastan para saber que dos objetos NO se
// tocan. Por eso todo el motor de colisiones descarta primero con cajas y solo calcula las formas
// exactas cuando las cajas se solapan.
#pragma once

#include "Math/Vector3.h"

namespace Faro::Physics
{
    struct FAabb
    {
        FVector3 Min;
        FVector3 Max;

        [[nodiscard]] static constexpr FAabb FromCenter(const FVector3& Center, const FVector3& HalfExtent) noexcept
        {
            return {Center - HalfExtent, Center + HalfExtent};
        }

        [[nodiscard]] constexpr FVector3 GetCenter() const noexcept { return (Min + Max) * 0.5f; }
        [[nodiscard]] constexpr FVector3 GetHalfExtent() const noexcept { return (Max - Min) * 0.5f; }

        // Tocarse en un borde cuenta como solape: las cajas planas (un suelo) no tienen interior.
        [[nodiscard]] constexpr bool Overlaps(const FAabb& B) const noexcept
        {
            return Min.X <= B.Max.X && B.Min.X <= Max.X && Min.Y <= B.Max.Y && B.Min.Y <= Max.Y && Min.Z <= B.Max.Z &&
                   B.Min.Z <= Max.Z;
        }
        [[nodiscard]] constexpr bool Contains(const FAabb& B) const noexcept
        {
            return Min.X <= B.Min.X && Min.Y <= B.Min.Y && Min.Z <= B.Min.Z && Max.X >= B.Max.X && Max.Y >= B.Max.Y &&
                   Max.Z >= B.Max.Z;
        }
        [[nodiscard]] constexpr FAabb Union(const FAabb& B) const noexcept
        {
            return {{FMath::Min(Min.X, B.Min.X), FMath::Min(Min.Y, B.Min.Y), FMath::Min(Min.Z, B.Min.Z)},
                    {FMath::Max(Max.X, B.Max.X), FMath::Max(Max.Y, B.Max.Y), FMath::Max(Max.Z, B.Max.Z)}};
        }
        [[nodiscard]] constexpr FAabb Expand(float Margin) const noexcept
        {
            return {Min - FVector3(Margin), Max + FVector3(Margin)};
        }
        // La probabilidad de que un rayo cualquiera atraviese una caja es proporcional a su
        // superficie: el árbol la usa para decidir qué agrupar con qué.
        [[nodiscard]] constexpr float GetSurfaceArea() const noexcept
        {
            const FVector3 Size = Max - Min;
            return 2.0f * (Size.X * Size.Y + Size.Y * Size.Z + Size.Z * Size.X);
        }

        // ¿Toca el segmento Origin + Delta·t, con t en [0, MaxTime], a esta caja?
        [[nodiscard]] constexpr bool IntersectsSegment(const FVector3& Origin, const FVector3& Delta, float MaxTime) const noexcept
        {
            float Enter = 0.0f;
            float Exit = MaxTime;
            return ClipAxis(Origin.X, Delta.X, Min.X, Max.X, Enter, Exit) &&
                   ClipAxis(Origin.Y, Delta.Y, Min.Y, Max.Y, Enter, Exit) &&
                   ClipAxis(Origin.Z, Delta.Z, Min.Z, Max.Z, Enter, Exit);
        }

    private:
        static constexpr bool ClipAxis(float Origin, float Delta, float Low, float High, float& Enter, float& Exit) noexcept
        {
            if (Delta == 0.0f)
            {
                return Origin >= Low && Origin <= High;
            }
            const float Near = (Low - Origin) / Delta;
            const float Far = (High - Origin) / Delta;
            Enter = FMath::Max(Enter, FMath::Min(Near, Far));
            Exit = FMath::Min(Exit, FMath::Max(Near, Far));
            return Enter <= Exit;
        }
    };
}
