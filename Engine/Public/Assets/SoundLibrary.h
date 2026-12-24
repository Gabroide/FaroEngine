// SoundLibrary.h — de "la ruta de un sonido o de un cue" a lo que reproduce el motor de audio.
//
// Los sonidos se cargan la primera vez que hacen falta y se quedan en memoria: cien pisadas comparten un
// solo sonido. De dónde salen los assets lo dice quien arranca (el registro en el editor, lo cocinado en
// el Runtime); un juego también puede añadir sonidos generados por código.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Assets/AssetMesh.h"
#include "AudioEngine.h"
#include "SoundCue.h"

namespace Faro
{
    // Lista para reproducir una vez. Un cue da algo distinto en cada una.
    struct FSoundPlayback
    {
        std::vector<Audio::FSoundSegment> Segments;
        bool bIsCue = false;
    };

    class FSoundLibrary
    {
    public:
        using FPathResolver = std::function<FGuid(std::string_view Path)>;

        static FSoundLibrary& Get();

        void SetSource(FPathResolver InResolver, FAssetLoader InLoader);
        // Olvida lo cargado (un asset ha cambiado). Lo que está sonando no se corta. Los generados se quedan.
        void Invalidate();

        // Path: cualquier texto que no choque con una ruta real, por ejemplo "generado:paso".
        void AddGenerated(const std::string& Path, Audio::FSoundData Sound);

        bool MakePlayback(std::string_view Path, Audio::FSoundCueState& State, FSoundPlayback& Out, FString& OutError);
        bool MakePlayback(const FGuid& Id, Audio::FSoundCueState& State, FSoundPlayback& Out, FString& OutError);
        // Para un cue que aún no se ha guardado (el editor de cues). Los sonidos que falten se saltan.
        bool MakePlayback(const Audio::FSoundCue& Cue, Audio::FSoundCueState& State, FSoundPlayback& Out, FString& OutError);

    private:
        struct FEntry
        {
            std::shared_ptr<const Audio::FSoundData> Sound; // uno de los dos
            std::shared_ptr<const Audio::FSoundCue> Cue;
            FString Error; // no vacío = no se pudo cargar; se recuerda para no insistir en cada fotograma
        };
        const FEntry& Load(const FGuid& Id);

        FPathResolver Resolver;
        FAssetLoader Loader;
        std::unordered_map<FGuid, FEntry> Entries;
        std::unordered_map<std::string, std::shared_ptr<const Audio::FSoundData>> Generated;
    };
}
