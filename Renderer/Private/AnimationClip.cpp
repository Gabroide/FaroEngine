// AnimationClip.cpp — muestreo y retarget de clips (ver AnimationClip.h).
#include "AnimationClip.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "String/Text.h"

namespace Faro::Renderer
{
    namespace
    {
        FVector3 Interpolate(const FVector3& A, const FVector3& B, float Alpha) noexcept { return FMath::Lerp(A, B, Alpha); }
        FQuat Interpolate(const FQuat& A, const FQuat& B, float Alpha) noexcept { return FQuat::Slerp(A, B, Alpha); }

        template <typename T>
        T SampleTrack(const TAnimationTrack<T>& Track, float Time)
        {
            const auto Next = std::upper_bound(Track.Times.begin(), Track.Times.end(), Time);
            if (Next == Track.Times.begin())
            {
                return Track.Values.front();
            }
            const size_t Before = static_cast<size_t>(Next - Track.Times.begin()) - 1;
            if (Next == Track.Times.end() || Track.bStep)
            {
                return Track.Values[Before];
            }
            const float Alpha = (Time - Track.Times[Before]) / (*Next - Track.Times[Before]);
            return Interpolate(Track.Values[Before], Track.Values[Before + 1], Alpha);
        }

        template <typename T>
        bool IsTrackValid(const TAnimationTrack<T>& Track) noexcept
        {
            if (Track.Times.size() != Track.Values.size())
            {
                return false;
            }
            for (size_t Index = 0; Index < Track.Times.size(); ++Index)
            {
                if (!std::isfinite(Track.Times[Index]) || Track.Times[Index] < 0.0f || (Index > 0 && Track.Times[Index] <= Track.Times[Index - 1]))
                {
                    return false;
                }
            }
            return true;
        }

        // Giros de reposo acumulados desde la raíz: de los ejes de cada hueso a los del modelo.
        TArray<FQuat> ComputeRestRotations(const FSkeleton& Skeleton)
        {
            TArray<FQuat> Out;
            Out.reserve(Skeleton.Bones.size());
            for (const FSkeletonBone& Bone : Skeleton.Bones)
            {
                Out.push_back(Bone.Parent >= 0 ? (Out[static_cast<size_t>(Bone.Parent)] * Bone.LocalRest.Rotation).GetNormalized()
                                               : Bone.LocalRest.Rotation);
            }
            return Out;
        }

        // ¿Está entre la raíz y la cadera? La cadera es donde el esqueleto se ramifica por primera vez.
        bool IsAboveFirstBranch(const FSkeleton& Skeleton, int32 Bone)
        {
            for (int32 Parent = Skeleton.Bones[static_cast<size_t>(Bone)].Parent; Parent >= 0; Parent = Skeleton.Bones[static_cast<size_t>(Parent)].Parent)
            {
                if (std::ranges::count(Skeleton.Bones, Parent, &FSkeletonBone::Parent) > 1)
                {
                    return false;
                }
            }
            return true;
        }

        // Altura de un hueso sobre el más bajo de su esqueleto.
        float GetRestHeight(const TArray<FMatrix44>& Globals, int32 Bone)
        {
            float Lowest = Globals.front().GetOrigin().Z;
            for (const FMatrix44& Global : Globals)
            {
                Lowest = FMath::Min(Lowest, Global.GetOrigin().Z);
            }
            return Globals[static_cast<size_t>(Bone)].GetOrigin().Z - Lowest;
        }
    }

    void FAnimationClip::Sample(float Time, bool bLoop, FSkeletonPose& Pose) const
    {
        if (bLoop && Duration > 0.0f)
        {
            Time = std::fmod(Time, Duration);
            Time = Time < 0.0f ? Time + Duration : Time;
        }
        for (const FBoneTrack& Track : Tracks)
        {
            if (Track.Bone < 0 || static_cast<size_t>(Track.Bone) >= Pose.size())
            {
                continue;
            }
            FTransform& Local = Pose[static_cast<size_t>(Track.Bone)];
            if (!Track.Translation.IsEmpty())
            {
                Local.Translation = SampleTrack(Track.Translation, Time);
            }
            if (!Track.Rotation.IsEmpty())
            {
                Local.Rotation = SampleTrack(Track.Rotation, Time);
            }
            if (!Track.Scale.IsEmpty())
            {
                Local.Scale3D = SampleTrack(Track.Scale, Time);
            }
        }
    }

    bool FAnimationClip::Validate(const FSkeleton& Skeleton, FString& OutError) const
    {
        for (const FBoneTrack& Track : Tracks)
        {
            if (Track.Bone < 0 || static_cast<size_t>(Track.Bone) >= Skeleton.Bones.size() || !IsTrackValid(Track.Translation) ||
                !IsTrackValid(Track.Rotation) || !IsTrackValid(Track.Scale))
            {
                OutError = FormatText(FARO_TEXT("Assets", "ClipDanado", "La animación «{}» tiene claves que no son válidas."), Name);
                return false;
            }
        }
        return true;
    }

    FAnimationClip RetargetClip(const FAnimationClip& Clip, const FSkeleton& Source, const FSkeleton& Target, FRetargetReport* OutReport)
    {
        FAnimationClip Out;
        Out.Name = Clip.Name;
        Out.Duration = Clip.Duration;
        FRetargetReport Report;

        std::unordered_map<std::string, int32> TargetByName;
        for (size_t Index = 0; Index < Target.Bones.size(); ++Index)
        {
            // Dos nombres iguales tras simplificarlos: vale el primero, el más cercano a la raíz.
            TargetByName.try_emplace(NormalizeBoneName(Target.Bones[Index].Name.View()), static_cast<int32>(Index));
        }
        const TArray<FQuat> SourceRest = ComputeRestRotations(Source);
        const TArray<FQuat> TargetRest = ComputeRestRotations(Target);
        const TArray<FMatrix44> SourceGlobals = Source.ComputeGlobalMatrices({});
        const TArray<FMatrix44> TargetGlobals = Target.ComputeGlobalMatrices({});

        for (const FBoneTrack& Track : Clip.Tracks)
        {
            if (Track.Bone < 0 || static_cast<size_t>(Track.Bone) >= Source.Bones.size())
            {
                continue;
            }
            const FSkeletonBone& From = Source.Bones[static_cast<size_t>(Track.Bone)];
            const auto Found = TargetByName.find(NormalizeBoneName(From.Name.View()));
            if (Found == TargetByName.end())
            {
                Report.MissingBones.push_back(From.Name);
                continue;
            }
            ++Report.MatchedBones;
            const FSkeletonBone& To = Target.Bones[static_cast<size_t>(Found->second)];
            const FQuat FromParent = From.Parent >= 0 ? SourceRest[static_cast<size_t>(From.Parent)] : FQuat::Identity;
            const FQuat ToParent = To.Parent >= 0 ? TargetRest[static_cast<size_t>(To.Parent)] : FQuat::Identity;

            FBoneTrack Result;
            Result.Bone = Found->second;
            Result.Rotation.Times = Track.Rotation.Times;
            Result.Rotation.bStep = Track.Rotation.bStep;
            for (const FQuat& Key : Track.Rotation.Values)
            {
                // Lo que se ha movido desde el reposo, en ejes del modelo; y luego, en los del destino.
                const FQuat Delta = FromParent * Key * From.LocalRest.Rotation.Inverse() * FromParent.Inverse();
                Result.Rotation.Values.push_back((ToParent.Inverse() * Delta * ToParent * To.LocalRest.Rotation).GetNormalized());
            }
            if (!Track.Translation.IsEmpty() && IsAboveFirstBranch(Source, Track.Bone))
            {
                const float FromHeight = GetRestHeight(SourceGlobals, Track.Bone);
                const float ToHeight = GetRestHeight(TargetGlobals, Found->second);
                // Un hueso a ras de suelo no dice nada de la estatura.
                const float Ratio = FromHeight > 1.0f && ToHeight > 1.0f ? ToHeight / FromHeight : 1.0f;
                const FMatrix44 ToModel = From.Parent >= 0 ? SourceGlobals[static_cast<size_t>(From.Parent)] : FMatrix44::Identity;
                const FMatrix44 ToLocal = To.Parent >= 0 ? TargetGlobals[static_cast<size_t>(To.Parent)].Inverse() : FMatrix44::Identity;
                Result.Translation.Times = Track.Translation.Times;
                Result.Translation.bStep = Track.Translation.bStep;
                for (const FVector3& Key : Track.Translation.Values)
                {
                    const FVector3 Delta = ToModel.TransformVector(Key - From.LocalRest.Translation) * Ratio;
                    Result.Translation.Values.push_back(To.LocalRest.Translation + ToLocal.TransformVector(Delta));
                }
            }
            if (!Result.Rotation.IsEmpty() || !Result.Translation.IsEmpty())
            {
                Out.Tracks.push_back(std::move(Result));
            }
        }
        if (OutReport != nullptr)
        {
            *OutReport = std::move(Report);
        }
        return Out;
    }
}
