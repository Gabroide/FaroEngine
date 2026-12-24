// SoundCueModel.cpp — ver SoundCueModel.h.
#include "Sound/SoundCueModel.h"

#include <algorithm>

#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    using namespace Faro::Audio;

    namespace
    {
        [[nodiscard]] FString GetSoundName(const FSoundCueNode& Node, const FSoundNameLookup& Names)
        {
            const FString Name = Names ? Names(Node.Sound) : FString();
            return Name.IsEmpty() ? FARO_TEXT("Editor", "CueSonidoPerdido", "sonido que ya no existe").ToString() : Name;
        }

        // El menos largo se lee como menos; el guion, a veces se lo salta el lector.
        [[nodiscard]] FString DescribePart(const FSoundCueNode& Node, const FSoundNameLookup& Names)
        {
            if (Node.Type == ESoundCueNode::Sound)
            {
                return GetSoundName(Node, Names);
            }
            if (Node.Children.empty())
            {
                return FARO_TEXT("Editor", "CueParteVacia", "nada").ToString();
            }
            TArray<FString> Parts;
            for (const FSoundCueNode& Child : Node.Children)
            {
                Parts.push_back(DescribePart(Child, Names));
            }
            const FString List = FString::Join(Parts, "; ");
            switch (Node.Type)
            {
            case ESoundCueNode::Random:
                return Parts.size() == 1 ? List : FormatText(FARO_TEXT("Editor", "CueParteAzar", "uno al azar entre {}: {}"), Parts.size(), List);
            case ESoundCueNode::Pitch:
                return FormatText(FARO_TEXT("Editor", "CueParteTono", "con el tono entre {} y {} semitonos: {}"), FormatSemitones(Node.MinSemitones),
                                  FormatSemitones(Node.MaxSemitones), List);
            case ESoundCueNode::Concatenate:
            case ESoundCueNode::Sound:
            default:
                return Parts.size() == 1 ? List : FormatText(FARO_TEXT("Editor", "CueParteSeguidos", "{} seguidos: {}"), Parts.size(), List);
            }
        }
    }

    FString FormatSemitones(float Value) { return Value < 0.0f ? FString::Printf("−{}", FormatEditorNumber(-Value)) : FormatEditorNumber(Value); }

    FSoundCueNode* FindCueNode(FSoundCue& Cue, const FCuePath& Path)
    {
        FSoundCueNode* Node = &Cue.Root;
        for (const int32 Index : Path)
        {
            if (Index < 0 || static_cast<size_t>(Index) >= Node->Children.size())
            {
                return nullptr;
            }
            Node = &Node->Children[static_cast<size_t>(Index)];
        }
        return Node;
    }

    std::optional<FCuePath> AddCueNode(FSoundCue& Cue, const FCuePath& Selected, FSoundCueNode Node, FString* OutError)
    {
        const auto HasRoom = [](const FSoundCueNode& Parent) { return static_cast<int64>(Parent.Children.size()) < GetMaxChildren(Parent.Type); };
        FSoundCue Result = Cue; // solo se queda si el conjunto sigue siendo válido
        FCuePath Path = Selected;
        FSoundCueNode* Parent = FindCueNode(Result, Path);
        if (Parent == nullptr)
        {
            return std::nullopt;
        }
        int32 Where = static_cast<int32>(Parent->Children.size());
        while (!HasRoom(*Parent))
        {
            if (Path.empty())
            {
                return std::nullopt;
            }
            Where = Path.back() + 1;
            Path.pop_back();
            Parent = FindCueNode(Result, Path);
        }
        Parent->Children.insert(Parent->Children.begin() + Where, std::move(Node));
        FString Error;
        if (!Result.Validate(Error))
        {
            if (OutError != nullptr)
            {
                *OutError = Error;
            }
            return std::nullopt;
        }
        Path.push_back(Where);
        Cue = std::move(Result);
        return Path;
    }

    bool RemoveCueNode(FSoundCue& Cue, const FCuePath& Path)
    {
        if (Path.empty() || FindCueNode(Cue, Path) == nullptr)
        {
            return false;
        }
        FSoundCueNode* const Parent = FindCueNode(Cue, FCuePath(Path.begin(), Path.end() - 1));
        Parent->Children.erase(Parent->Children.begin() + Path.back());
        return true;
    }

    bool MoveCueNode(FSoundCue& Cue, FCuePath& Path, int32 Delta)
    {
        if (Path.empty() || FindCueNode(Cue, Path) == nullptr)
        {
            return false;
        }
        FSoundCueNode* const Parent = FindCueNode(Cue, FCuePath(Path.begin(), Path.end() - 1));
        const int32 Target = Path.back() + Delta;
        if (Target < 0 || static_cast<size_t>(Target) >= Parent->Children.size())
        {
            return false;
        }
        std::swap(Parent->Children[static_cast<size_t>(Path.back())], Parent->Children[static_cast<size_t>(Target)]);
        Path.back() = Target;
        return true;
    }

    bool ChangeCueNodeType(FSoundCue& Cue, const FCuePath& Path, ESoundCueNode Type)
    {
        FSoundCueNode* const Node = FindCueNode(Cue, Path);
        if (Node == nullptr || Node->Type == ESoundCueNode::Sound || Type == ESoundCueNode::Sound ||
            static_cast<int64>(Node->Children.size()) > GetMaxChildren(Type))
        {
            return false;
        }
        Node->Type = Type;
        return true;
    }

    FString DescribeCueNode(const FSoundCueNode& Node, const FSoundNameLookup& Names)
    {
        FString Text = GetSoundCueNodeDisplayName(Node.Type).ToString();
        switch (Node.Type)
        {
        case ESoundCueNode::Sound:
            Text = GetSoundName(Node, Names);
            break;
        case ESoundCueNode::Pitch:
            Text = FormatText(FARO_TEXT("Editor", "CueFilaTono", "{}, de {} a {} semitonos"), Text, FormatSemitones(Node.MinSemitones),
                              FormatSemitones(Node.MaxSemitones));
            break;
        default:
            break;
        }
        if (Node.Type != ESoundCueNode::Sound && Node.Children.empty())
        {
            Text = FormatText(FARO_TEXT("Editor", "CueFilaVacia", "{}, sin piezas"), Text);
        }
        return Node.VolumePercent == 100 ? Text : FormatText(FARO_TEXT("Editor", "CueFilaVolumen", "{}, volumen {} por ciento"), Text, Node.VolumePercent);
    }

    FString DescribeCue(const FSoundCue& Cue, const FSoundNameLookup& Names)
    {
        return Cue.GetSounds().empty() ? FARO_TEXT("Editor", "CueSinSonidos", "Sound Cue sin sonidos: no se oirá nada.").ToString()
                                       : FormatText(FARO_TEXT("Editor", "CueDescripcion", "Sound Cue. Suena {}."), DescribePart(Cue.Root, Names));
    }
}
