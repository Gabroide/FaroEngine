// AnimationClip.h — clip de animación: cómo cambia cada hueso con el tiempo, y retarget (13A).
//
// Cada pista guarda claves (instante y valor) de una parte de un hueso. Entre dos claves se interpola,
// así que diez claves por segundo bastan para un movimiento suave a cualquier velocidad de fotograma.
// Un hueso sin pista se queda en la pose de reposo.
#pragma once

#include "Skeleton.h"

namespace Faro::Renderer
{
    template <typename T>
    struct TAnimationTrack
    {
        TArray<float> Times; // segundos, en orden estrictamente creciente
        TArray<T> Values;    // tantos como Times
        bool bStep = false;  // sin interpolar: el valor salta en cada clave

        [[nodiscard]] bool IsEmpty() const noexcept { return Times.empty(); }
    };

    struct FBoneTrack
    {
        int32 Bone = -1;
        TAnimationTrack<FVector3> Translation;
        TAnimationTrack<FQuat> Rotation;
        TAnimationTrack<FVector3> Scale;
    };

    struct FAnimationClip
    {
        FString Name;
        float Duration = 0.0f; // segundos
        TArray<FBoneTrack> Tracks;

        // Escribe en Pose los huesos con pista; los demás no se tocan (quien llama parte del reposo).
        // Con bLoop, Time da la vuelta; sin él, se queda en la primera o la última clave.
        void Sample(float Time, bool bLoop, FSkeletonPose& Pose) const;
        [[nodiscard]] bool Validate(const FSkeleton& Skeleton, FString& OutError) const;
    };

    // Qué ha pasado al trasladar un clip: sin esto, un brazo quieto no se sabría si es el clip o el nombre.
    struct FRetargetReport
    {
        int32 MatchedBones = 0;
        TArray<FString> MissingBones; // animados en el origen y sin pareja en el destino
    };

    // Adapta un clip a otro esqueleto emparejando los huesos por nombre (NormalizeBoneName).
    //
    // Los giros se copian como diferencia con la pose de reposo, medida en los ejes del MODELO: los ejes
    // propios de cada hueso cambian de un programa a otro, pero «la pierna va hacia delante» no. Exige que
    // las dos poses de reposo se parezcan (brazos caídos con brazos caídos).
    // Los desplazamientos solo se copian hasta la cadera, escalados por su altura; copiar los demás daría al
    // destino las proporciones del origen. Las pistas de escala no se copian.
    [[nodiscard]] FAnimationClip RetargetClip(const FAnimationClip& Clip, const FSkeleton& Source, const FSkeleton& Target,
                                              FRetargetReport* OutReport = nullptr);
}
