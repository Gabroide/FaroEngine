// Skeleton.cpp — ver Skeleton.h.
#include "Skeleton.h"

#include <algorithm>

#include "String/Text.h"

namespace Faro::Renderer
{
    int32 FSkeleton::FindBone(std::string_view Name) const noexcept
    {
        const auto It = std::ranges::find_if(Bones, [Name](const FSkeletonBone& Bone) { return Bone.Name.View() == Name; });
        return It != Bones.end() ? static_cast<int32>(It - Bones.begin()) : -1;
    }

    FSkeletonPose FSkeleton::GetRestPose() const
    {
        FSkeletonPose Pose;
        Pose.reserve(Bones.size());
        for (const FSkeletonBone& Bone : Bones)
        {
            Pose.push_back(Bone.LocalRest);
        }
        return Pose;
    }

    TArray<FMatrix44> FSkeleton::ComputeGlobalMatrices(const FSkeletonPose& Pose) const
    {
        TArray<FMatrix44> Globals;
        Globals.reserve(Bones.size());
        for (size_t Index = 0; Index < Bones.size(); ++Index)
        {
            const FMatrix44 Local = (Index < Pose.size() ? Pose[Index] : Bones[Index].LocalRest).ToMatrixWithScale();
            const int32 Parent = Bones[Index].Parent;
            Globals.push_back(Parent >= 0 ? Local * Globals[static_cast<size_t>(Parent)] : Local);
        }
        return Globals;
    }

    bool FSkeleton::Validate(FString& OutError) const
    {
        for (size_t Index = 0; Index < Bones.size(); ++Index)
        {
            if (Bones[Index].Parent < -1 || Bones[Index].Parent >= static_cast<int32>(Index))
            {
                OutError = FormatText(FARO_TEXT("Assets", "HuesoPadre", "El hueso «{}» tiene un padre que no es válido."), Bones[Index].Name);
                return false;
            }
        }
        if (Bones.empty())
        {
            OutError = FARO_TEXT("Assets", "SinHuesos", "La malla no tiene huesos.").ToString();
            return false;
        }
        return true;
    }

    FSkeletonPose BlendPoses(const FSkeletonPose& A, const FSkeletonPose& B, float Alpha)
    {
        // En los extremos, la pose exacta: sin redondeos ni trabajo de más.
        if (Alpha <= 0.0f || A.size() != B.size())
        {
            return A;
        }
        if (Alpha >= 1.0f)
        {
            return B;
        }
        FSkeletonPose Out;
        Out.reserve(A.size());
        for (size_t Index = 0; Index < A.size(); ++Index)
        {
            Out.emplace_back(FQuat::Slerp(A[Index].Rotation, B[Index].Rotation, Alpha),
                             FMath::Lerp(A[Index].Translation, B[Index].Translation, Alpha),
                             FMath::Lerp(A[Index].Scale3D, B[Index].Scale3D, Alpha));
        }
        return Out;
    }

    std::string NormalizeBoneName(std::string_view Name)
    {
        if (const size_t Colon = Name.rfind(':'); Colon != std::string_view::npos)
        {
            Name.remove_prefix(Colon + 1);
        }
        std::string Out;
        Out.reserve(Name.size());
        for (const char Character : Name)
        {
            if (Character == '_' || Character == '-' || Character == '.' || Character == ' ')
            {
                continue;
            }
            // Solo ASCII: los bytes de una letra acentuada en UTF-8 se dejan como están.
            Out += Character >= 'A' && Character <= 'Z' ? static_cast<char>(Character - 'A' + 'a') : Character;
        }
        return Out;
    }
}
