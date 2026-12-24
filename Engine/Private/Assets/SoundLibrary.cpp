// SoundLibrary.cpp — ver SoundLibrary.h.
#include "Assets/SoundLibrary.h"

#include "Assets/AssetPayloads.h"
#include "String/Text.h"

namespace Faro
{
    FSoundLibrary& FSoundLibrary::Get()
    {
        static FSoundLibrary Instance;
        return Instance;
    }

    void FSoundLibrary::SetSource(FPathResolver InResolver, FAssetLoader InLoader)
    {
        Resolver = std::move(InResolver);
        Loader = std::move(InLoader);
        Invalidate();
    }

    void FSoundLibrary::Invalidate()
    {
        Entries.clear();
    }

    void FSoundLibrary::AddGenerated(const std::string& Path, Audio::FSoundData Sound)
    {
        Generated[Path] = std::make_shared<const Audio::FSoundData>(std::move(Sound));
    }

    const FSoundLibrary::FEntry& FSoundLibrary::Load(const FGuid& Id)
    {
        const auto [It, bNew] = Entries.try_emplace(Id);
        FEntry& Entry = It->second;
        if (!bNew)
        {
            return Entry;
        }
        FAsset Asset;
        if (!Loader)
        {
            Entry.Error = FARO_TEXT("Assets", "SonidoSinOrigen", "no hay ningún contenido abierto.").ToString();
        }
        else if (Loader(Id, Asset, Entry.Error))
        {
            Audio::FSoundData Sound;
            Audio::FSoundCue Cue;
            if (Asset.Header.Type == EAssetType::Sound && ReadSoundPayload(Asset.Payload, Sound, Entry.Error))
            {
                Entry.Sound = std::make_shared<const Audio::FSoundData>(std::move(Sound));
            }
            else if (Asset.Header.Type == EAssetType::SoundCue && ReadSoundCuePayload(Asset.Payload, Cue, Entry.Error))
            {
                Entry.Cue = std::make_shared<const Audio::FSoundCue>(std::move(Cue));
            }
            else if (Entry.Error.IsEmpty())
            {
                Entry.Error = FARO_TEXT("Assets", "NoEsSonido", "el asset no es un sonido ni un Sound Cue.").ToString();
            }
        }
        return Entry;
    }

    bool FSoundLibrary::MakePlayback(std::string_view Path, Audio::FSoundCueState& State, FSoundPlayback& Out, FString& OutError)
    {
        if (const auto Found = Generated.find(std::string(Path)); Found != Generated.end())
        {
            Out = {};
            Out.Segments.push_back({.Sound = Found->second});
            return true;
        }
        const FGuid Id = Resolver ? Resolver(Path) : FGuid{};
        if (!Id.IsValid())
        {
            OutError = FormatText(FARO_TEXT("Assets", "SonidoNoExiste", "no existe el sonido {}."), Path);
            return false;
        }
        return MakePlayback(Id, State, Out, OutError);
    }

    bool FSoundLibrary::MakePlayback(const FGuid& Id, Audio::FSoundCueState& State, FSoundPlayback& Out, FString& OutError)
    {
        const FEntry& Entry = Load(Id);
        if (Entry.Cue != nullptr)
        {
            const std::shared_ptr<const Audio::FSoundCue> Cue = Entry.Cue; // cargar sus sonidos toca Entries
            return MakePlayback(*Cue, State, Out, OutError);
        }
        if (Entry.Sound == nullptr)
        {
            OutError = Entry.Error;
            return false;
        }
        Out = {};
        Out.Segments.push_back({.Sound = Entry.Sound});
        return true;
    }

    bool FSoundLibrary::MakePlayback(const Audio::FSoundCue& Cue, Audio::FSoundCueState& State, FSoundPlayback& Out, FString& OutError)
    {
        Out = {};
        Out.bIsCue = true;
        FString Error;
        for (const Audio::FSoundCueStep& Step : Audio::EvaluateCue(Cue, State))
        {
            const FEntry& Entry = Load(Step.Sound);
            if (Entry.Sound != nullptr)
            {
                Out.Segments.push_back({Entry.Sound, Step.Pitch, Step.Volume});
            }
            else
            {
                Error = Entry.Error;
            }
        }
        if (Out.Segments.empty())
        {
            OutError = Error.IsEmpty() ? FARO_TEXT("Assets", "CueVacio", "el Sound Cue no tiene ningún sonido.").ToString() : Error;
            return false;
        }
        return true;
    }
}
