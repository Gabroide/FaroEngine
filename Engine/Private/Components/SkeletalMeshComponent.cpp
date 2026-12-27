// SkeletalMeshComponent.cpp — ver SkeletalMeshComponent.h.
#include "Components/SkeletalMeshComponent.h"

#include "Profiler.h"
#include <cmath>

#include "Assets/SkeletalMeshLibrary.h"
#include "GameFramework/World.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(USkeletalMeshComponent);

    namespace
    {
        bool GSkeletalReduceMotion = false;
    }

    USkeletalMeshComponent::USkeletalMeshComponent()
    {
        // Al final del fotograma: la pose depende de lo que el personaje haya acabado haciendo.
        bCanEverTick = true;
        TickGroup = ETickGroup::PostPhysics;
    }

    void USkeletalMeshComponent::SetReduceMotion(bool bReduce) noexcept
    {
        GSkeletalReduceMotion = bReduce;
    }

    bool USkeletalMeshComponent::ShouldReduceMotion() noexcept
    {
        return GSkeletalReduceMotion;
    }

    bool USkeletalMeshComponent::LoadMesh(FString& OutError)
    {
        std::shared_ptr<const Renderer::FSkeletalMeshData> Loaded = FSkeletalMeshLibrary::Get().Load(MeshPath, OutError);
        const bool bLoaded = Loaded != nullptr;
        SetMesh(std::move(Loaded));
        if (!bLoaded)
        {
            return false;
        }
        if (!AnimationName.IsEmpty() && !PlayClip(AnimationName.View(), 0.0f))
        {
            OutError = FormatText(FARO_TEXT("Assets", "ClipNoExiste", "La malla {} no tiene la animación «{}»."), MeshPath, AnimationName);
            return false;
        }
        return true;
    }

    void USkeletalMeshComponent::SetMesh(std::shared_ptr<const Renderer::FSkeletalMeshData> InMesh)
    {
        Mesh = std::move(InMesh);
        ExtraClips.clear(); // eran para el esqueleto anterior
        Current = {};
        TransitionLeft = 0.0f;
        EvaluatePose();
    }

    bool USkeletalMeshComponent::AddClip(Renderer::FAnimationClip Clip)
    {
        FString Error;
        if (Mesh == nullptr || !Clip.Validate(Mesh->Skeleton, Error))
        {
            return false;
        }
        ExtraClips.push_back(std::move(Clip));
        return true;
    }

    TArray<FString> USkeletalMeshComponent::GetClipNames() const
    {
        TArray<FString> Names;
        for (int32 Index = 0; GetClip(Index) != nullptr; ++Index)
        {
            Names.push_back(GetClip(Index)->Name);
        }
        return Names;
    }

    const Renderer::FAnimationClip* USkeletalMeshComponent::GetClip(int32 Index) const
    {
        if (Mesh == nullptr || Index < 0)
        {
            return nullptr;
        }
        const size_t Position = static_cast<size_t>(Index);
        const size_t OwnCount = Mesh->Clips.size();
        if (Position < OwnCount)
        {
            return &Mesh->Clips[Position];
        }
        return Position - OwnCount < ExtraClips.size() ? &ExtraClips[Position - OwnCount] : nullptr;
    }

    int32 USkeletalMeshComponent::FindClip(std::string_view ClipName) const
    {
        for (int32 Index = 0; GetClip(Index) != nullptr; ++Index)
        {
            if (GetClip(Index)->Name.View() == ClipName)
            {
                return Index;
            }
        }
        return -1;
    }

    bool USkeletalMeshComponent::PlayClip(std::string_view ClipName, float TransitionSeconds, bool bLoop)
    {
        const int32 Index = FindClip(ClipName);
        if (Index < 0)
        {
            return false;
        }
        // Uno sin bucle que ya ha terminado sí se repite: si no, no habría forma de saltar dos veces.
        if (Current.A != Index || Current.B >= 0 || Current.bLoop != bLoop || IsFinished())
        {
            StartLayer({.A = Index, .bLoop = bLoop}, TransitionSeconds);
        }
        return true;
    }

    bool USkeletalMeshComponent::PlayBlend(std::string_view NameA, std::string_view NameB, float Weight, float TransitionSeconds)
    {
        const int32 A = FindClip(NameA);
        const int32 B = FindClip(NameB);
        if (A < 0 || B < 0)
        {
            return false;
        }
        Weight = FMath::Clamp(Weight, 0.0f, 1.0f);
        if (Current.A == A && Current.B == B)
        {
            Current.Weight = Weight;
        }
        else
        {
            StartLayer({.A = A, .B = B, .Weight = Weight}, TransitionSeconds);
        }
        return true;
    }

    bool USkeletalMeshComponent::StartBlend(std::string_view NameA, std::string_view NameB, float Weight, float TransitionSeconds, bool bLoop,
                                            bool bKeepPhase)
    {
        const int32 A = FindClip(NameA);
        const int32 B = NameB.empty() ? -1 : FindClip(NameB);
        if (A < 0 || (B < 0 && !NameB.empty()))
        {
            return false;
        }
        StartLayer({.A = A, .B = B, .Weight = FMath::Clamp(Weight, 0.0f, 1.0f), .Phase = bKeepPhase ? Current.Phase : 0.0f, .bLoop = bLoop}, TransitionSeconds);
        return true;
    }

    bool USkeletalMeshComponent::UpdateBlend(std::string_view NameA, std::string_view NameB, float Weight)
    {
        const int32 A = FindClip(NameA);
        const int32 B = NameB.empty() ? -1 : FindClip(NameB);
        if (A < 0 || (B < 0 && !NameB.empty()))
        {
            return false;
        }
        Current.A = A;
        Current.B = B;
        Current.Weight = FMath::Clamp(Weight, 0.0f, 1.0f);
        return true;
    }

    void USkeletalMeshComponent::StartLayer(const FLayer& Layer, float TransitionSeconds)
    {
        Current = Layer;
        TransitionFrom = Pose;
        TransitionLength = GSkeletalReduceMotion ? 0.0f : FMath::Max(TransitionSeconds, 0.0f);
        TransitionLeft = TransitionLength;
        EvaluatePose();
    }

    void USkeletalMeshComponent::Advance(float DeltaSeconds)
    {
        // El fundido no depende de PlayRate ni de la pausa: si no, parar un clip dejaría a medias el cambio.
        TransitionLeft = FMath::Max(TransitionLeft - DeltaSeconds, 0.0f);
        const Renderer::FAnimationClip* const A = GetClip(Current.A);
        const Renderer::FAnimationClip* const B = GetClip(Current.B);
        const float Duration = A == nullptr ? 0.0f : B == nullptr ? A->Duration : FMath::Lerp(A->Duration, B->Duration, Current.Weight);
        const float StartPhase = Current.Phase;
        float EndPhase = StartPhase;
        if (!bPaused && Duration > 0.0f)
        {
            const float Phase = Current.Phase + DeltaSeconds * FMath::Max(PlayRate, 0.0f) / Duration;
            Current.Phase = Current.bLoop ? Phase - std::floor(Phase) : FMath::Min(Phase, 1.0f);
            EndPhase = Phase;
        }
        EvaluatePose();
        // Lo último: quien escucha puede cambiar lo que suena.
        if (EndPhase > StartPhase)
        {
            OnPhaseAdvanced.Broadcast(StartPhase, EndPhase, Current.bLoop);
        }
    }

    void USkeletalMeshComponent::EvaluatePose()
    {
        if (Mesh == nullptr)
        {
            Pose.clear();
            return;
        }
        const auto SampleClip = [this](const Renderer::FAnimationClip* Clip) {
            Renderer::FSkeletonPose Out = Mesh->Skeleton.GetRestPose();
            if (Clip != nullptr)
            {
                Clip->Sample(Current.Phase * Clip->Duration, false, Out); // la vuelta ya la da la fase
            }
            return Out;
        };
        Pose = SampleClip(GetClip(Current.A));
        if (const Renderer::FAnimationClip* const B = GetClip(Current.B))
        {
            Pose = Renderer::BlendPoses(Pose, SampleClip(B), Current.Weight);
        }
        if (TransitionLeft > 0.0f)
        {
            // Entra y sale suave: un fundido a ritmo constante se nota al empezar y al acabar.
            const float Alpha = 1.0f - TransitionLeft / TransitionLength;
            Pose = Renderer::BlendPoses(TransitionFrom, Pose, Alpha * Alpha * (3.0f - 2.0f * Alpha));
        }
    }

    FString USkeletalMeshComponent::GetClipName() const
    {
        const Renderer::FAnimationClip* const Clip = GetClip(Current.B >= 0 && Current.Weight > 0.5f ? Current.B : Current.A);
        return Clip != nullptr ? Clip->Name : FString();
    }

    FString USkeletalMeshComponent::DescribeAnimation() const
    {
        const FString ClipName = GetClipName();
        return ClipName.IsEmpty() ? FARO_TEXT("Componente", "SinAnimacion", "Sin animación.").ToString()
                              : FormatText(FARO_TEXT("Componente", "AnimacionActual", "Animación: {}."), ClipName);
    }

    bool USkeletalMeshComponent::ShouldRender() const
    {
        return Mesh != nullptr && IsActive() && IsRegistered() && IsVisibleInHierarchy();
    }

    FSkeletalMeshRenderItem USkeletalMeshComponent::MakeRenderItem() const
    {
        FSkeletalMeshRenderItem Item;
        Item.MeshPath = MeshPath;
        Item.WorldMatrix = GetComponentTransform().ToMatrixWithScale();
        Item.SkinMatrices = Mesh != nullptr ? Mesh->ComputeSkinMatrices(Pose) : TArray<FMatrix44>{};
        Item.bCastShadow = bCastShadow;
        if (const AActor* const Owner = GetOwner())
        {
            Item.OwnerName = Owner->GetName();
        }
        Item.ComponentName = GetName();
        return Item;
    }

    void USkeletalMeshComponent::PostEditChangeProperty(FName PropertyName)
    {
        Super::PostEditChangeProperty(PropertyName);
        if (PropertyName == FName("MeshPath") || PropertyName == FName("AnimationName"))
        {
            FString Error;
            if (!MeshPath.IsEmpty() && !LoadMesh(Error))
            {
                FARO_LOG(LogWorld, Warning, "{}: {}", GetPathName(), Error);
            }
            else if (MeshPath.IsEmpty())
            {
                SetMesh(nullptr);
            }
        }
    }

    void USkeletalMeshComponent::OnRegister()
    {
        Super::OnRegister();
        FString Error;
        // Con SetMesh ya hay malla: la que se puso a mano manda.
        if (Mesh == nullptr && !MeshPath.IsEmpty() && !LoadMesh(Error))
        {
            FARO_LOG(LogWorld, Warning, "{}: {}", GetPathName(), Error);
        }
    }

    void USkeletalMeshComponent::TickComponent(float DeltaSeconds)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Animation);
        Super::TickComponent(DeltaSeconds);
        Advance(DeltaSeconds);
    }
}
