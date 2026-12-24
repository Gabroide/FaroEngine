// AudioTests.cpp — etapa 10: atenuación, oído izquierdo y derecho, prioridades, mezclador, cues y voces.
//
// Casi todo se prueba sin dispositivo: FAudioEngine(false) avanza los sonidos con el reloj. La última prueba
// usa el dispositivo real, si lo hay, a un volumen que no se oye.
#include <algorithm>
#include <cmath>
#include <thread>

#include "../../Audio/Private/BinauralEffect.h"
#include "AudioEngine.h"
#include "FileSystem/VirtualFileSystem.h"
#include "SoundCue.h"
#include "SoundReader.h"
#include "TestFramework.h"

#pragma warning(push, 0)
#include <xapo.h>
#pragma warning(pop)

using namespace Faro;
using namespace Faro::Audio;

namespace
{
    [[nodiscard]] std::shared_ptr<const FSoundData> MakeSound(float Seconds, uint32 Rate = 1000)
    {
        auto Sound = std::make_shared<FSoundData>();
        Sound->SampleRate = Rate;
        Sound->ChannelCount = 1;
        Sound->Samples.assign(static_cast<size_t>(Seconds * static_cast<float>(Rate)), int16{1000});
        return Sound;
    }

    [[nodiscard]] FGuid MakeId(uint8 Value)
    {
        FGuid Id;
        Id.Bytes[0] = Value;
        return Id;
    }

    [[nodiscard]] FSoundCueNode SoundNode(uint8 Value)
    {
        return {.Type = ESoundCueNode::Sound, .Sound = MakeId(Value)};
    }
}

FARO_TEST(Audio, AudioAttenuation)
{
    for (const EAttenuationCurve Curve : {EAttenuationCurve::Linear, EAttenuationCurve::Natural, EAttenuationCurve::Sharp})
    {
        const FAttenuation Desc{Curve, 100.0f, 1000.0f};
        FARO_EXPECT_NEAR(ComputeAttenuation(Desc, 0.0f), 1.0f, 1.e-5f);
        FARO_EXPECT_NEAR(ComputeAttenuation(Desc, 100.0f), 1.0f, 1.e-5f);
        FARO_EXPECT_NEAR(ComputeAttenuation(Desc, 1100.0f), 0.0f, 1.e-5f);
        float Previous = 1.0f;
        for (float Distance = 100.0f; Distance <= 1200.0f; Distance += 10.0f)
        {
            const float Gain = ComputeAttenuation(Desc, Distance);
            FARO_EXPECT(Gain <= Previous + 1.e-5f && Previous - Gain < 0.12f); // siempre baja, y sin saltos
            Previous = Gain;
        }
    }
    FARO_EXPECT_NEAR(ComputeAttenuation({EAttenuationCurve::Natural, 100.0f, 1000.0f}, 200.0f), 0.5f, 1.e-3f);
    // Medidas absurdas: ni división por cero ni NaN.
    FARO_EXPECT_NEAR(ComputeAttenuation({EAttenuationCurve::Natural, 0.0f, 0.0f}, 0.0f), 1.0f, 1.e-5f);
    FARO_EXPECT_NEAR(ComputeAttenuation({EAttenuationCurve::Natural, 0.0f, 0.0f}, 1.0f), 0.0f, 1.e-5f);
    FARO_EXPECT(ComputeOcclusionGain(0.0f) == 1.0f && ComputeOcclusionGain(1.0f) < 0.5f && ComputeOcclusionGain(1.0f) > 0.0f);
    FARO_EXPECT(ComputeOcclusionCutoff(1.0f) < ComputeOcclusionCutoff(0.5f) && ComputeOcclusionCutoff(0.5f) < ComputeOcclusionCutoff(0.0f));
}

FARO_TEST(Audio, AudioBinauralDirections)
{
    const FAudioListener Listener; // mira a +X; la derecha es +Y
    const FBinauralParams Right = ComputeBinaural(Listener, {0, 500, 0}, 0.0f, 1.0f);
    FARO_EXPECT(Right.Left.DelaySeconds > 0.0005f && Right.Left.DelaySeconds < 0.0008f && Right.Right.DelaySeconds == 0.0f);
    FARO_EXPECT(Right.Left.Gain > 0.1f && Right.Left.Gain < Right.Right.Gain); // el oído lejano oye menos, pero oye
    FARO_EXPECT(Right.Left.CutoffHz < Right.Right.CutoffHz);
    const FBinauralParams Left = ComputeBinaural(Listener, {0, -500, 0}, 1.0f, 0.0f);
    FARO_EXPECT(Left.Right.DelaySeconds > 0.0005f && Left.Left.DelaySeconds == 0.0f);
    const FBinauralParams Front = ComputeBinaural(Listener, {500, 0, 0}, 0.7f, 0.7f);
    const FBinauralParams Back = ComputeBinaural(Listener, {-500, 0, 0}, 0.7f, 0.7f);
    FARO_EXPECT_NEAR(Front.Left.DelaySeconds, 0.0f, 1.e-6f);
    FARO_EXPECT(Back.Left.CutoffHz < Front.Left.CutoffHz && Back.Right.CutoffHz < Front.Right.CutoffHz);
    // Al mirar hacia la derecha, lo que estaba a la derecha queda delante.
    const FBinauralParams Turned = ComputeBinaural({{}, FVector3::Right, FVector3::Up}, {0, 500, 0}, 0.7f, 0.7f);
    FARO_EXPECT_NEAR(Turned.Left.DelaySeconds, 0.0f, 1.e-6f);
    // Justo encima de quien escucha no hay dirección.
    const FBinauralParams Inside = ComputeBinaural(Listener, {}, 0.7f, 0.7f);
    FARO_EXPECT(Inside.Left.DelaySeconds == 0.0f && Inside.Left.Gain == Inside.Right.Gain);
}

// El efecto de verdad, sin dispositivo: un impulso debe salir antes y más fuerte por el oído cercano.
FARO_TEST(Audio, AudioBinauralEffect)
{
    IUnknown* const Unknown = CreateBinauralEffect({{1.0f, 0.0f, 20000.0f}, {0.3f, 0.0005f, 3000.0f}});
    IXAPO* Effect = nullptr;
    FARO_EXPECT(Unknown != nullptr && SUCCEEDED(Unknown->QueryInterface(__uuidof(IXAPO), reinterpret_cast<void**>(&Effect))));
    const auto MakeFormat = [](WORD Channels)
    {
        WAVEFORMATEX Format = {};
        Format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        Format.nChannels = Channels;
        Format.nSamplesPerSec = 48000;
        Format.wBitsPerSample = 32;
        Format.nBlockAlign = static_cast<WORD>(Channels * 4);
        Format.nAvgBytesPerSec = 48000u * Format.nBlockAlign;
        return Format;
    };
    constexpr UINT32 Frames = 480;
    for (const WORD Channels : {WORD{1}, WORD{2}})
    {
        const WAVEFORMATEX InFormat = MakeFormat(Channels);
        const WAVEFORMATEX OutFormat = MakeFormat(2);
        const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS LockIn = {&InFormat, Frames};
        const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS LockOut = {&OutFormat, Frames};
        FARO_EXPECT(SUCCEEDED(Effect->LockForProcess(1, &LockIn, 1, &LockOut)));
        alignas(16) float In[Frames * 2] = {};
        alignas(16) float Out[Frames * 2] = {};
        std::fill_n(In, Channels, 1.0f);
        const XAPO_PROCESS_BUFFER_PARAMETERS ProcessIn = {In, XAPO_BUFFER_VALID, Frames};
        XAPO_PROCESS_BUFFER_PARAMETERS ProcessOut = {Out, XAPO_BUFFER_VALID, Frames};
        Effect->Process(1, &ProcessIn, 1, &ProcessOut, TRUE);
        UINT32 PeakFrame[2] = {};
        for (UINT32 Frame = 0; Frame < Frames; ++Frame)
        {
            for (UINT32 Ear = 0; Ear < 2; ++Ear)
            {
                PeakFrame[Ear] = Out[Frame * 2 + Ear] > Out[PeakFrame[Ear] * 2 + Ear] ? Frame : PeakFrame[Ear];
            }
        }
        FARO_EXPECT(PeakFrame[0] == 0 && PeakFrame[1] == 24); // 0,5 ms a 48 kHz
        FARO_EXPECT(Out[0] > 0.8f && Out[24 * 2 + 1] > 0.0f && Out[24 * 2 + 1] < 0.3f);
        Effect->UnlockForProcess();
    }
    Effect->Release();
    Unknown->Release();
}

FARO_TEST(Audio, AudioVoiceSelection)
{
    const FVoiceRank Voices[] = {{1, 50, 0.5f}, {2, 90, 0.1f}, {3, 50, 0.9f}, {4, 90, 0.0f}, {5, 50, 0.5f}};
    const std::vector<bool> Three = SelectVoices(Voices, 3);
    FARO_EXPECT(Three[1] && Three[2] && Three[0]); // prioridad, volumen y, a igualdad, el más antiguo
    FARO_EXPECT(!Three[3] && !Three[4]);           // lo que no se oye no gasta voz, por mucha prioridad que tenga
    FARO_EXPECT(SelectVoices({}, 3).empty());
}

FARO_TEST(Audio, AudioMixerSettings)
{
    FAudioMixSettings Mix;
    Mix.Volume(EAudioGroup::Music) = 50;
    Mix.Muted(EAudioGroup::Voice) = true;
    FARO_EXPECT(Mix.MusicVolume == 50 && Mix.bVoiceMuted);
    FARO_EXPECT_NEAR(Mix.GetGroupGain(EAudioGroup::Music), 0.25f, 1.e-5f);
    FARO_EXPECT(Mix.GetGroupGain(EAudioGroup::Voice) == 0.0f && Mix.GetMasterGain() == 1.0f);
    FARO_EXPECT(!Mix.Sanitize());
    Mix.EffectsVolume = 300;
    Mix.MasterVolume = -5;
    FARO_EXPECT(Mix.Sanitize() && Mix.EffectsVolume == 100 && Mix.MasterVolume == 0);
    FARO_EXPECT(DescribeVolume(GetAudioGroupDisplayName(EAudioGroup::Music), 70, false) == "Música: 70 por ciento.");

    // Persistencia: lo guardado vuelve igual; sin archivo, valores de serie.
    FVirtualFileSystem FileSystem;
    const std::filesystem::path Folder = std::filesystem::temp_directory_path() / L"FaroAudioTests";
    std::filesystem::remove_all(Folder);
    std::filesystem::create_directories(Folder);
    FileSystem.Mount("/Prueba", Folder);
    FAudioMixSettings Loaded;
    FARO_EXPECT(!LoadMixSettings(FileSystem, Loaded, "/Prueba/Audio.json") && Loaded.MusicVolume == 70);
    FARO_EXPECT(SaveMixSettings(FileSystem, Mix, "/Prueba/Audio.json") && LoadMixSettings(FileSystem, Loaded, "/Prueba/Audio.json"));
    FARO_EXPECT(Loaded.MusicVolume == 50 && Loaded.bVoiceMuted && Loaded.MasterVolume == 0);
    FARO_EXPECT(FileSystem.WriteTextFile("/Prueba/Audio.json", "{ roto") && !LoadMixSettings(FileSystem, Loaded, "/Prueba/Audio.json"));
    FARO_EXPECT(Loaded.MusicVolume == 70);
    std::filesystem::remove_all(Folder);
}

FARO_TEST(Audio, AudioSoundDescription)
{
    FSoundData Sound;
    Sound.SampleRate = 44100;
    Sound.ChannelCount = 2;
    Sound.Samples.assign(44100 * 2 * 5 / 2, int16{0});
    FARO_EXPECT(DescribeSound(Sound).Contains("2,5 segundos") && DescribeSound(Sound).Contains("silencio"));
    Sound.Samples[7] = -16384;
    FARO_EXPECT(DescribeSound(Sound) == "Duración: 2,5 segundos. Estéreo. 44100 hercios. Pico: 6,0 decibelios por debajo del máximo.");
    Sound.Samples[7] = -32768;
    FARO_EXPECT_NEAR(Sound.GetPeak(), 1.0f, 1.e-6f);
    FARO_EXPECT(DescribeDuration(1.0) == "1 segundo" && DescribeDuration(59.99) == "1 minuto");
    FARO_EXPECT(DescribeDuration(125.0) == "2 minutos y 5 segundos" && DescribeDuration(61.0) == "1 minuto y 1 segundo");
}

FARO_TEST(Audio, AudioSoundReader)
{
    auto Sound = std::make_shared<FSoundData>();
    Sound->SampleRate = 1000;
    Sound->ChannelCount = 2;
    Sound->Samples = {0, 1, 2, 3, 4, 5};
    const std::unique_ptr<FSoundReader> Reader = FSoundReader::Open(Sound);
    std::vector<int16> Out(8, int16{-1});
    FARO_EXPECT(Reader->Read(Out, false) == 3 && Out[5] == 5 && Out[6] == -1);
    FARO_EXPECT(Reader->Read(Out, false) == 0);
    Reader->Seek(2);
    FARO_EXPECT(Reader->Read(Out, true) == 4);
    FARO_EXPECT((Out == std::vector<int16>{4, 5, 0, 1, 2, 3, 4, 5})); // el bucle no deja hueco
    FARO_EXPECT(FSoundReader::Open(nullptr) == nullptr && FSoundReader::Open(std::make_shared<FSoundData>()) == nullptr);
}

FARO_TEST(Audio, SoundCueRandomNeverRepeats)
{
    FSoundCue Cue;
    Cue.Root.Children = {SoundNode(1), SoundNode(2), SoundNode(3)};
    FSoundCueState State;
    FGuid Last;
    int32 Counts[4] = {};
    for (int32 Index = 0; Index < 300; ++Index)
    {
        const std::vector<FSoundCueStep> Steps = EvaluateCue(Cue, State);
        FARO_EXPECT(Steps.size() == 1 && Steps[0].Sound != Last);
        Last = Steps[0].Sound;
        ++Counts[Last.Bytes[0]];
    }
    FARO_EXPECT(Counts[1] > 60 && Counts[2] > 60 && Counts[3] > 60);
    // Con un solo hijo no hay más remedio que repetir.
    Cue.Root.Children.resize(1);
    FARO_EXPECT(EvaluateCue(Cue, State).size() == 1 && EvaluateCue(Cue, State).size() == 1);
}

FARO_TEST(Audio, SoundCueNesting)
{
    // Concatenar [ Tono(+12 exacto, volumen 50) [ 1 ], 2 ]
    FSoundCue Cue;
    Cue.Root = {.Type = ESoundCueNode::Concatenate,
                .Children = {{.Type = ESoundCueNode::Pitch, .MinSemitones = 12, .MaxSemitones = 12, .VolumePercent = 50, .Children = {SoundNode(1)}},
                             SoundNode(2)}};
    FSoundCueState State;
    const std::vector<FSoundCueStep> Steps = EvaluateCue(Cue, State);
    FARO_EXPECT(Steps.size() == 2 && Steps[0].Sound == MakeId(1) && Steps[1].Sound == MakeId(2));
    FARO_EXPECT_NEAR(Steps[0].Pitch, 2.0f, 1.e-4f);
    FARO_EXPECT_NEAR(Steps[0].Volume, 0.5f, 1.e-4f);
    FARO_EXPECT_NEAR(Steps[1].Pitch, 1.0f, 1.e-4f);
    FString Error;
    FARO_EXPECT(Cue.Validate(Error) && Cue.GetSounds().size() == 2);
    Cue.Root.Children[0].Children.push_back(SoundNode(3)); // Tono solo admite uno
    FARO_EXPECT(!Cue.Validate(Error) && !Error.IsEmpty());
    FSoundCue Deep;
    FSoundCueNode* Node = &Deep.Root;
    for (int32 Depth = 0; Depth < FSoundCue::MaxDepth; ++Depth)
    {
        Node->Children.resize(1);
        Node = &Node->Children[0];
        Node->Type = ESoundCueNode::Random;
    }
    FARO_EXPECT(!Deep.Validate(Error));
}

FARO_TEST(Audio, AudioEngineWithoutDevice)
{
    FAudioEngine Engine(false);
    const FSoundHandle Short = Engine.Play(MakeSound(0.5f));
    const FSoundHandle Fast = Engine.Play(MakeSound(0.5f), {.Pitch = 2.0f});
    const FSoundHandle Loop = Engine.Play(MakeSound(0.5f), {.bLoop = true});
    const FSoundHandle Paused = Engine.Play(MakeSound(0.5f), {.Group = EAudioGroup::Voice});
    Engine.SetGroupPaused(EAudioGroup::Voice, true);
    FARO_EXPECT(!Engine.IsAvailable() && Engine.GetSoundCount() == 4 && Engine.GetRealVoiceCount() == 0);
    Engine.Update(0.3f);
    FARO_EXPECT(Engine.IsPlaying(Short) && !Engine.IsPlaying(Fast));
    Engine.Update(0.3f);
    FARO_EXPECT(!Engine.IsPlaying(Short) && Engine.IsPlaying(Loop) && Engine.IsPlaying(Paused));
    Engine.SetGroupPaused(EAudioGroup::Voice, false);
    Engine.Update(0.6f);
    FARO_EXPECT(!Engine.IsPlaying(Paused) && Engine.IsPlaying(Loop));
    Engine.Stop(Loop);
    FARO_EXPECT(!Engine.IsPlaying(Loop));
    Engine.Update(0.01f);
    FARO_EXPECT(!Engine.HasSounds());
    // Un identificador antiguo, o nada que tocar: no pasa nada.
    Engine.SetVolume(Loop, 0.5f);
    Engine.Stop(Short);
    FARO_EXPECT(!Engine.Play(std::shared_ptr<const FSoundData>()).IsValid());
}

FARO_TEST(Audio, AudioEngineSequences)
{
    FAudioEngine Engine(false);
    std::vector<FSoundSegment> Segments = {{MakeSound(0.2f)}, {nullptr}, {MakeSound(0.4f), 2.0f}};
    const FSoundHandle Handle = Engine.Play(Segments);
    Engine.Update(0.21f);
    FARO_EXPECT(Engine.IsPlaying(Handle));
    Engine.Update(0.1f);
    FARO_EXPECT(Engine.IsPlaying(Handle)); // el segundo dura 0,2 s al doble de velocidad
    Engine.Update(0.11f);
    FARO_EXPECT(!Engine.IsPlaying(Handle));
    const FSoundHandle Loop = Engine.Play(Segments, {.bLoop = true});
    for (int32 Index = 0; Index < 20; ++Index)
    {
        Engine.Update(0.1f);
    }
    FARO_EXPECT(Engine.IsPlaying(Loop));
}

FARO_TEST(Audio, AudioEngineRealDevice)
{
    FAudioEngine Engine;
    FAudioMixSettings Mix;
    Mix.MasterVolume = 5; // ganancia 0,0025: inaudible, pero por encima del umbral que quita la voz
    Engine.SetMix(Mix);
    const FSoundHandle Flat = Engine.Play(MakeSound(0.1f, 44100));
    const FSoundHandle Spatial = Engine.Play(MakeSound(0.1f, 44100), {.bSpatial = true, .Location = {0, 90, 0}});
    if (!Engine.IsAvailable())
    {
        return; // equipo sin tarjeta de sonido
    }
    FARO_EXPECT(Engine.GetRealVoiceCount() == 2);
    // Más sonidos que voces: ninguno se pierde y nunca se pasa del límite.
    for (int32 Index = 0; Index < 40; ++Index)
    {
        Engine.Play(MakeSound(5.0f, 8000), {.Priority = 10});
    }
    Engine.Update(0.0f);
    FARO_EXPECT(Engine.GetSoundCount() == 42 && Engine.GetRealVoiceCount() == static_cast<int32>(FAudioEngine::MaxRealVoices));
    for (int32 Index = 0; Index < 100 && (Engine.IsPlaying(Flat) || Engine.IsPlaying(Spatial)); ++Index)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        Engine.Update(0.01f);
    }
    FARO_EXPECT(!Engine.IsPlaying(Flat) && !Engine.IsPlaying(Spatial)); // XAudio2 los ha tocado hasta el final
    Engine.StopAll();
    Engine.Update(0.1f);
    FARO_EXPECT(!Engine.HasSounds());
}
