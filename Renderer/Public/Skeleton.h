// Skeleton.h — esqueleto de una malla animada: jerarquía de huesos y poses (13A). Sin GPU.
//
// Un hueso es una transformación relativa a la de su padre. Animar es cambiar esas transformaciones
// LOCALES: al girar el muslo, la pierna y el pie lo siguen solos, porque se expresan respecto a él.
// Una pose son las locales de todos los huesos en un instante. Se mezclan poses locales y no matrices
// globales porque la media de dos matrices de giro no es un giro (el miembro se encogería a mitad de
// la mezcla); la de dos cuaterniones con Slerp, sí.
#pragma once

#include <string>
#include <string_view>

#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "String/FaroString.h"

namespace Faro::Renderer
{
    struct FSkeletonBone
    {
        FString Name;
        int32 Parent = -1; // siempre menor que el propio índice; -1 = raíz
        FTransform LocalRest; // respecto al padre, en la pose de reposo del archivo
    };

    // Una transformación local por hueso, en el orden del esqueleto.
    using FSkeletonPose = TArray<FTransform>;

    struct FSkeleton
    {
        // Los padres van antes que los hijos: una sola pasada de principio a fin calcula las globales.
        TArray<FSkeletonBone> Bones;

        [[nodiscard]] int32 FindBone(std::string_view Name) const noexcept; // -1 si no está
        [[nodiscard]] FSkeletonPose GetRestPose() const;
        // Hueso → espacio del modelo. Matrices y no FTransform: con escalas no uniformes son exactas.
        // Los huesos que falten en Pose usan los de reposo.
        [[nodiscard]] TArray<FMatrix44> ComputeGlobalMatrices(const FSkeletonPose& Pose) const;
        [[nodiscard]] bool Validate(FString& OutError) const;
    };

    // Mezcla lineal hueso a hueso: Alpha 0 = A, 1 = B. Las dos poses son del mismo esqueleto.
    [[nodiscard]] FSkeletonPose BlendPoses(const FSkeletonPose& A, const FSkeletonPose& B, float Alpha);

    // Nombre con el que se comparan huesos de esqueletos distintos: sin el prefijo que ponen algunos
    // programas («mixamorig:Hips»), sin separadores y en minúsculas.
    [[nodiscard]] std::string NormalizeBoneName(std::string_view Name);
}
