// SequencePreview.cpp — ver SequencePreview.h.
#include "Sequencer/SequencePreview.h"

#include "Components/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/World.h"

namespace Faro::Editor
{
    void FSequencePreview::Show(const FLevelSequence& Sequence, UWorld& World, float Frame, bool bReduceMotion)
    {
        Restore(); // se parte siempre del nivel real: así no se acumula nada
        for (const FSequenceTrack& Track : Sequence.Tracks)
        {
            AActor* const Actor = Track.Type == ESequenceTrackType::Transform && Track.bEnabled && !Track.Keys.empty() ? World.FindActor(FName(Track.Actor)) : nullptr;
            if (Actor != nullptr && Actor->GetRootComponent() != nullptr)
            {
                Before.emplace_back(Actor, Actor->GetRootComponent()->GetRelativeTransform());
            }
        }
        ApplySequenceTransforms(Sequence, World, Frame, bReduceMotion);

        const FSequenceTrack* const Track = FindSequenceCameraTrack(Sequence);
        const FSequenceKey* const Shot = Track != nullptr ? FindSequenceShot(*Track, Frame) : nullptr;
        const AActor* const Actor = Shot != nullptr && !Shot->Camera.IsEmpty() ? World.FindActor(FName(Shot->Camera)) : nullptr;
        if (const auto* const Component = Actor != nullptr ? Actor->FindComponentByClass<UCameraComponent>() : nullptr)
        {
            Camera = Component->GetCameraView();
            if (const float FieldOfView = EvaluateSequenceFieldOfView(*Track, Frame, bReduceMotion); FieldOfView > 0.0f)
            {
                Camera->FieldOfViewY = FieldOfView;
            }
        }
    }

    void FSequencePreview::Restore()
    {
        for (const auto& [Actor, Transform] : Before)
        {
            if (AActor* const Found = Actor.Get(); Found != nullptr && Found->GetRootComponent() != nullptr)
            {
                Found->GetRootComponent()->SetRelativeTransform(Transform);
            }
        }
        Before.clear();
        Camera.reset();
    }

    bool FSequencePreview::End()
    {
        const bool bActive = IsActive();
        Restore();
        return bActive;
    }
}
