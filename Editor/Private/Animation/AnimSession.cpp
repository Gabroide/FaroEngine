// AnimSession.cpp — ver AnimSession.h.
#include "Animation/AnimSession.h"

#include <algorithm>
#include <cmath>

namespace Faro::Editor
{
    void FAnimSession::Start(const FAnimStateMachine& InMachine, std::map<FString, float> InDurations)
    {
        Machine = std::make_shared<const FAnimStateMachine>(InMachine);
        Durations = std::move(InDurations);
        Instance.SetMachine(Machine);
        Phase = 0.0f;
        Notifies.clear();
        StateMessage = FString();
    }

    void FAnimSession::Stop()
    {
        Machine.reset();
        Instance.SetMachine(nullptr);
        Notifies.clear();
        StateMessage = FString();
    }

    float FAnimSession::GetDuration(const FString& Clip) const
    {
        const auto Found = Durations.find(Clip);
        return Found != Durations.end() && Found->second > 0.0f ? Found->second : 1.0f;
    }

    void FAnimSession::Tick(float DeltaSeconds)
    {
        if (!IsRunning() || Instance.GetState() == nullptr)
        {
            return;
        }
        // El mismo orden que en el juego: primero se decide el estado y después avanza el clip.
        const bool bFinished = !Instance.GetState()->bLoop && Phase >= 1.0f;
        if (const FAnimTransition* const Followed = Instance.Update(DeltaSeconds, bFinished))
        {
            const FAnimState& Now = *Instance.GetState();
            StateMessage = FormatText(FARO_TEXT("Animacion", "PruebaCambio", "{}: {}."), Now.Name, DescribeAnimConditions(*Followed));
            if (!Followed->bKeepPhase)
            {
                Phase = 0.0f;
            }
        }
        const FAnimBlend Blend = Instance.GetBlend();
        const float Weight = Blend.B.IsEmpty() ? 0.0f : Blend.Weight;
        const float Duration = std::lerp(GetDuration(Blend.A), Blend.B.IsEmpty() ? 1.0f : GetDuration(Blend.B), Weight);
        const bool bLoop = Instance.GetState()->bLoop;
        const float Start = Phase;
        const float End = Phase + DeltaSeconds * Blend.Rate / Duration;
        const FString& Heard = Weight > 0.5f ? Blend.B : Blend.A; // solo avisa el clip de más peso
        for (const FAnimNotify& Notify : Machine->Notifies)
        {
            if (Notify.Clip == Heard && CrossesAnimPhase(Start, End, Notify.Phase, bLoop))
            {
                Notifies.push_back(Notify);
            }
        }
        Phase = bLoop ? End - std::floor(End) : std::min(End, 1.0f);
    }

    float FAnimSession::GetStep(FName Parameter) const
    {
        // Según los valores con los que se compara: 50 para una velocidad, 0,1 para algo que va de 0 a 1.
        float Largest = 0.0f;
        for (const FAnimState& State : Machine->States)
        {
            for (const FAnimSample& Sample : State.Samples)
            {
                Largest = State.Parameter == Parameter ? std::max(Largest, std::abs(Sample.Position)) : Largest;
            }
        }
        for (const FAnimTransition& Transition : Machine->Transitions)
        {
            for (const FAnimCondition& Condition : Transition.Conditions)
            {
                Largest = Condition.Parameter == Parameter ? std::max(Largest, std::abs(Condition.Value)) : Largest;
            }
        }
        return Largest > 100.0f ? 50.0f : Largest > 10.0f ? 5.0f : Largest > 1.0f ? 1.0f : Largest > 0.0f ? 0.1f : 1.0f;
    }

    bool FAnimSession::StepValue(FName Parameter, int32 Direction)
    {
        const FAnimParameter* const Found = IsRunning() ? Machine->FindParameter(Parameter) : nullptr;
        if (Found == nullptr)
        {
            return false;
        }
        const float Old = GetValue(Parameter);
        // Redondeado al paso: sumar 0,1 diez veces no da 1.
        const float Step = GetStep(Parameter);
        const float New = Found->bFlag ? (Direction > 0 ? 1.0f : 0.0f) : std::round((Old + Step * static_cast<float>(Direction)) / Step) * Step;
        return New != Old && SetValue(Parameter, New);
    }

    FString FAnimSession::DescribeValue(FName Parameter) const
    {
        const FAnimParameter* const Found = IsRunning() ? Machine->FindParameter(Parameter) : nullptr;
        if (Found == nullptr)
        {
            return {};
        }
        const FString Value = !Found->bFlag                 ? FormatAnimNumber(GetValue(Parameter))
                              : GetValue(Parameter) != 0.0f ? FARO_TEXT("Animacion", "Si", "sí").ToString()
                                                            : FARO_TEXT("Animacion", "No", "no").ToString();
        return FString::Printf("{}: {}", Parameter, Value);
    }

    FString FAnimSession::Describe() const
    {
        if (!IsRunning() || Instance.GetState() == nullptr)
        {
            return {};
        }
        const FAnimBlend Blend = Instance.GetBlend();
        const auto Percent = static_cast<int32>(std::lround(Blend.Weight * 100.0f));
        const FString& Name = Instance.GetState()->Name;
        if (Blend.B.IsEmpty() || Percent == 0)
        {
            return FormatText(FARO_TEXT("Animacion", "PruebaClip", "Estado {}, reproduce {}."), Name, Blend.A);
        }
        return Percent == 100 ? FormatText(FARO_TEXT("Animacion", "PruebaClip", "Estado {}, reproduce {}."), Name, Blend.B)
                              : FormatText(FARO_TEXT("Animacion", "PruebaMezcla", "Estado {}, mezcla {} al {} % y {} al {} %."), Name, Blend.A, 100 - Percent, Blend.B, Percent);
    }
}
