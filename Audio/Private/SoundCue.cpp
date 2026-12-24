// SoundCue.cpp — ver SoundCue.h.
#include "SoundCue.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Faro::Audio
{
    namespace
    {
        bool ValidateNode(const FSoundCueNode& Node, int32 Depth, int32& Count, FString& OutError)
        {
            if (Depth > FSoundCue::MaxDepth || ++Count > FSoundCue::MaxNodes)
            {
                OutError = FARO_TEXT("Assets", "CueGrande", "el cue tiene demasiadas piezas o demasiados niveles.").ToString();
                return false;
            }
            const bool bPitchOk = std::isfinite(Node.MinSemitones) && std::isfinite(Node.MaxSemitones) && Node.MinSemitones <= Node.MaxSemitones &&
                                  std::abs(Node.MinSemitones) <= FSoundCue::MaxSemitones && std::abs(Node.MaxSemitones) <= FSoundCue::MaxSemitones;
            if (Node.Type > ESoundCueNode::Concatenate || !bPitchOk || Node.VolumePercent < 0 || Node.VolumePercent > 100 ||
                Node.Children.size() > static_cast<size_t>(GetMaxChildren(Node.Type)))
            {
                OutError = FARO_TEXT("Assets", "CueDanado", "el cue tiene una pieza con valores no válidos.").ToString();
                return false;
            }
            return std::all_of(Node.Children.begin(), Node.Children.end(),
                               [&](const FSoundCueNode& Child) { return ValidateNode(Child, Depth + 1, Count, OutError); });
        }

        void CollectSounds(const FSoundCueNode& Node, std::vector<FGuid>& Out)
        {
            if (Node.Type == ESoundCueNode::Sound && Node.Sound.IsValid() && std::find(Out.begin(), Out.end(), Node.Sound) == Out.end())
            {
                Out.push_back(Node.Sound);
            }
            for (const FSoundCueNode& Child : Node.Children)
            {
                CollectSounds(Child, Out);
            }
        }

        [[nodiscard]] size_t CountNodes(const FSoundCueNode& Node)
        {
            size_t Count = 1;
            for (const FSoundCueNode& Child : Node.Children)
            {
                Count += CountNodes(Child);
            }
            return Count;
        }

        // Index: posición de Node al recorrer el árbol; identifica su memoria.
        void Evaluate(const FSoundCueNode& Node, size_t Index, float Pitch, float Volume, FSoundCueState& State, std::vector<FSoundCueStep>& Out)
        {
            Volume *= static_cast<float>(Node.VolumePercent) / 100.0f;
            if (Node.Type == ESoundCueNode::Sound)
            {
                if (Node.Sound.IsValid())
                {
                    Out.push_back({Node.Sound, Pitch, Volume});
                }
                return;
            }
            if (Node.Type == ESoundCueNode::Pitch)
            {
                const float Semitones = Node.MinSemitones + (Node.MaxSemitones - Node.MinSemitones) * State.NextRandom();
                Pitch *= std::exp2(Semitones / 12.0f);
            }
            int32 Chosen = -1; // -1 = todos
            if (Node.Type == ESoundCueNode::Random && !Node.Children.empty())
            {
                const int32 Count = static_cast<int32>(Node.Children.size());
                const int32 Last = State.LastChoices[Index];
                // Se sortea entre los demás y se salta el último: más corto que repetir el sorteo hasta que cambie.
                const bool bSkipLast = Count > 1 && Last >= 0 && Last < Count;
                const int32 Options = bSkipLast ? Count - 1 : Count;
                Chosen = std::min(static_cast<int32>(State.NextRandom() * static_cast<float>(Options)), Options - 1);
                Chosen += bSkipLast && Chosen >= Last ? 1 : 0;
                State.LastChoices[Index] = Chosen;
            }
            size_t ChildIndex = Index + 1;
            for (size_t Child = 0; Child < Node.Children.size(); ++Child)
            {
                if (Chosen < 0 || static_cast<size_t>(Chosen) == Child)
                {
                    Evaluate(Node.Children[Child], ChildIndex, Pitch, Volume, State, Out);
                }
                ChildIndex += CountNodes(Node.Children[Child]);
            }
        }
    }

    FText GetSoundCueNodeDisplayName(ESoundCueNode Type)
    {
        switch (Type)
        {
        case ESoundCueNode::Random: return FARO_TEXT("Audio", "Cue.Random", "Aleatorio");
        case ESoundCueNode::Pitch: return FARO_TEXT("Audio", "Cue.Pitch", "Tono");
        case ESoundCueNode::Concatenate: return FARO_TEXT("Audio", "Cue.Concatenate", "Concatenar");
        case ESoundCueNode::Sound:
        default: return FARO_TEXT("Audio", "Cue.Sound", "Sonido");
        }
    }

    int32 GetMaxChildren(ESoundCueNode Type) noexcept
    {
        return Type == ESoundCueNode::Sound ? 0 : (Type == ESoundCueNode::Pitch ? 1 : std::numeric_limits<int32>::max());
    }

    bool FSoundCue::Validate(FString& OutError) const
    {
        int32 Count = 0;
        return ValidateNode(Root, 1, Count, OutError);
    }

    std::vector<FGuid> FSoundCue::GetSounds() const
    {
        std::vector<FGuid> Result;
        CollectSounds(Root, Result);
        return Result;
    }

    float FSoundCueState::NextRandom() noexcept
    {
        // xorshift32: el cero lo dejaría parado para siempre.
        Seed = Seed == 0 ? 0x9E3779B9u : Seed;
        Seed ^= Seed << 13;
        Seed ^= Seed >> 17;
        Seed ^= Seed << 5;
        return static_cast<float>(Seed >> 8) / 16777216.0f;
    }

    std::vector<FSoundCueStep> EvaluateCue(const FSoundCue& Cue, FSoundCueState& State)
    {
        State.LastChoices.resize(CountNodes(Cue.Root), -1);
        std::vector<FSoundCueStep> Steps;
        Evaluate(Cue.Root, 0, 1.0f, 1.0f, State, Steps);
        return Steps;
    }
}
