// AudioEngine.cpp — voces de XAudio2, submezclas por grupo y streaming (ver AudioEngine.h).
//
//   voz de cada sonido → [efecto binaural] → submezcla de su grupo → voz maestra → dispositivo
#include "AudioEngine.h"

#include "Profiler.h"
#include <windows.h>

// x3daudio.h arrastra DirectXMath, que pide <assert.h>; en Windows ese nombre encuentra nuestro Assert.h.
#define assert(Expression) (static_cast<void>(0))
#include <x3daudio.h>
#undef assert
#include <xaudio2.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "BinauralEffect.h"
#include "SoundReader.h"

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")

namespace Faro::Audio
{
    namespace
    {
        constexpr float MinPitch = 0.25f;
        constexpr float MaxPitch = 4.0f;
        constexpr float DeviceRetrySeconds = 3.0f;
        constexpr float StopFadeSeconds = 0.03f; // lo que tarda XAudio2 en bajar el volumen sin chasquido
        constexpr float Pi = 3.14159265358979f;

        // Con cuatro trozos de 0,2 s, el hilo de streaming puede retrasarse más de medio segundo sin cortes.
        constexpr size_t StreamBufferCount = 4;
        constexpr float StreamBufferSeconds = 0.2f;
        constexpr std::chrono::milliseconds StreamPollInterval{40};

        // Lo que decodifica el hilo de streaming para una voz.
        struct FStream
        {
            IXAudio2SourceVoice* Source = nullptr;
            std::unique_ptr<FSoundReader> Reader;
            std::vector<int16> Buffers[StreamBufferCount];
            size_t Next = 0;
            bool bLoop = false;
            bool bEnded = false; // ya se ha enviado el último trozo

            // Llena los trozos que estén libres.
            void Pump()
            {
                XAUDIO2_VOICE_STATE State = {};
                Source->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);
                for (size_t Queued = State.BuffersQueued; Queued < StreamBufferCount && !bEnded; ++Queued)
                {
                    std::vector<int16>& Samples = Buffers[Next];
                    const size_t Channels = Samples.size() / FramesPerBuffer;
                    const size_t Frames = Reader->Read(Samples, bLoop);
                    bEnded = Frames < FramesPerBuffer;
                    if (Frames == 0)
                    {
                        Source->Discontinuity(); // el trozo anterior era justo el último
                        return;
                    }
                    XAUDIO2_BUFFER Buffer = {};
                    Buffer.Flags = bEnded ? XAUDIO2_END_OF_STREAM : 0u;
                    Buffer.AudioBytes = static_cast<UINT32>(Frames * Channels * sizeof(int16));
                    Buffer.pAudioData = reinterpret_cast<const BYTE*>(Samples.data());
                    if (FAILED(Source->SubmitSourceBuffer(&Buffer)))
                    {
                        bEnded = true;
                        return;
                    }
                    Next = (Next + 1) % StreamBufferCount;
                }
            }

            size_t FramesPerBuffer = 0;
        };

        [[nodiscard]] X3DAUDIO_VECTOR ToX3D(const FVector3& V) noexcept
        {
            // X3DAudio: X derecha, Y arriba, Z delante.
            return {V.Y, V.Z, V.X};
        }
    }

    struct FAudioEngine::FVoice
    {
        uint64 Id = 0;
        FPlayParams Params;
        std::vector<FSoundSegment> Segments;
        size_t Segment = 0;
        double Position = 0.0; // muestra por canal dentro del paso actual
        bool bPaused = false;
        bool bStopping = false;
        float StopSeconds = 0.0f;

        // Solo con voz real.
        IXAudio2SourceVoice* Source = nullptr;
        double StartPosition = 0.0; // Position cuando se creó la voz
        std::shared_ptr<FStream> Stream;
        bool bBinaural = false;
        bool bSourceRunning = false;

        [[nodiscard]] const FSoundSegment& Current() const { return Segments[Segment]; }
        [[nodiscard]] bool LoopsSeamlessly() const noexcept { return Params.bLoop && Segments.size() == 1; }
        [[nodiscard]] float GetPitch() const { return std::clamp(Params.Pitch * Current().Pitch, MinPitch, MaxPitch); }
    };

    struct FAudioEngine::FDevice final : IXAudio2EngineCallback
    {
        IXAudio2* Engine = nullptr;
        IXAudio2MasteringVoice* Master = nullptr;
        IXAudio2SubmixVoice* Groups[AudioGroupCount] = {};
        X3DAUDIO_HANDLE Spatial = {};
        UINT32 Channels = 2;
        UINT32 SampleRate = 48000;
        std::atomic<bool> bLost = false;
        bool bComInitialized = false;

        std::mutex StreamMutex;
        std::condition_variable StreamWake;
        std::vector<std::shared_ptr<FStream>> Streams;
        std::thread StreamThread;
        bool bStopStreaming = false;

        FDevice() = default;
        FDevice(const FDevice&) = delete;
        FDevice& operator=(const FDevice&) = delete;

        STDMETHOD_(void, OnProcessingPassStart)() override {}
        STDMETHOD_(void, OnProcessingPassEnd)() override {}
        // Llega desde el hilo de XAudio2 (dispositivo desconectado): no se puede destruir nada aquí.
        STDMETHOD_(void, OnCriticalError)(HRESULT) override { bLost = true; }

        bool Start()
        {
            // XAudio2 usa COM. Si el hilo ya tiene otro modelo, sirve igual (RPC_E_CHANGED_MODE).
            bComInitialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
            if (FAILED(XAudio2Create(&Engine, 0, XAUDIO2_DEFAULT_PROCESSOR)) || FAILED(Engine->RegisterForCallbacks(this)) ||
                FAILED(Engine->CreateMasteringVoice(&Master)))
            {
                return false;
            }
            XAUDIO2_VOICE_DETAILS Details = {};
            Master->GetVoiceDetails(&Details);
            Channels = std::max(Details.InputChannels, 1u);
            SampleRate = Details.InputSampleRate;
            DWORD Mask = 0;
            Master->GetChannelMask(&Mask);
            if (Mask == 0)
            {
                Mask = Channels == 1 ? SPEAKER_FRONT_CENTER : SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
            }
            if (FAILED(X3DAudioInitialize(Mask, 34300.0f, Spatial))) // velocidad del sonido en cm/s
            {
                return false;
            }
            for (IXAudio2SubmixVoice*& Group : Groups)
            {
                if (FAILED(Engine->CreateSubmixVoice(&Group, Channels, SampleRate)))
                {
                    return false;
                }
            }
            return true;
        }

        ~FDevice()
        {
            {
                const std::lock_guard Lock(StreamMutex);
                bStopStreaming = true;
            }
            StreamWake.notify_all();
            if (StreamThread.joinable())
            {
                StreamThread.join();
            }
            for (IXAudio2SubmixVoice* Group : Groups)
            {
                if (Group != nullptr)
                {
                    Group->DestroyVoice();
                }
            }
            if (Master != nullptr)
            {
                Master->DestroyVoice();
            }
            if (Engine != nullptr)
            {
                Engine->UnregisterForCallbacks(this);
                Engine->Release();
            }
            if (bComInitialized)
            {
                CoUninitialize();
            }
        }

        void AddStream(std::shared_ptr<FStream> Stream)
        {
            Stream->Pump(); // el primer trozo, ya: así empieza sin esperar al hilo
            {
                const std::lock_guard Lock(StreamMutex);
                Streams.push_back(std::move(Stream));
            }
            if (!StreamThread.joinable())
            {
                StreamThread = std::thread([this] { StreamLoop(); });
            }
            StreamWake.notify_all();
        }

        // Al volver, el hilo ya no toca la voz: se puede destruir.
        void RemoveStream(const std::shared_ptr<FStream>& Stream)
        {
            const std::lock_guard Lock(StreamMutex);
            std::erase(Streams, Stream);
        }

        void StreamLoop()
        {
            std::unique_lock Lock(StreamMutex);
            while (!bStopStreaming)
            {
                for (const std::shared_ptr<FStream>& Stream : Streams)
                {
                    Stream->Pump();
                }
                if (Streams.empty())
                {
                    StreamWake.wait(Lock, [this] { return bStopStreaming || !Streams.empty(); });
                }
                else
                {
                    StreamWake.wait_for(Lock, StreamPollInterval, [this] { return bStopStreaming; });
                }
            }
        }
    };

    FSoundData MakeTone(const FToneDesc& Tone)
    {
        constexpr uint32 Rate = 44100;
        constexpr float AttackSeconds = 0.005f;
        constexpr float ReleaseSeconds = 0.015f;
        FSoundData Sound;
        Sound.SampleRate = Rate;
        Sound.ChannelCount = 1;
        const float Gain = std::clamp(Tone.Gain, 0.0f, 1.0f);
        const float Duration = std::clamp(Tone.DurationSeconds, 0.0f, 10.0f);
        Sound.Samples.resize(static_cast<size_t>(Duration * Rate));
        for (size_t Index = 0; Index < Sound.Samples.size(); ++Index)
        {
            const float Time = static_cast<float>(Index) / Rate;
            const float Envelope = std::clamp(std::min(Time / AttackSeconds, (Duration - Time) / ReleaseSeconds), 0.0f, 1.0f);
            Sound.Samples[Index] = static_cast<int16>(std::lround(32767.0f * Gain * Envelope * std::sin(2.0f * Pi * Tone.FrequencyHz * Time)));
        }
        return Sound;
    }

    FAudioEngine& FAudioEngine::Get()
    {
        static FAudioEngine Instance;
        return Instance;
    }

    FAudioEngine::FAudioEngine(bool bInUseDevice) : bUseDevice(bInUseDevice) {}

    FAudioEngine::~FAudioEngine()
    {
        Shutdown();
    }

    void FAudioEngine::Shutdown()
    {
        StopDevice();
        Voices.clear();
        RetrySeconds = 0.0f;
    }

    bool FAudioEngine::IsAvailable() const noexcept
    {
        return Device != nullptr;
    }

    void FAudioEngine::StartDevice()
    {
        if (!bUseDevice || Device != nullptr || RetrySeconds > 0.0f)
        {
            return;
        }
        auto NewDevice = std::make_unique<FDevice>();
        if (!NewDevice->Start())
        {
            RetrySeconds = DeviceRetrySeconds; // sin dispositivo; quizá lo conecten
            return;
        }
        Device = std::move(NewDevice);
        ApplyMix();
    }

    void FAudioEngine::StopDevice()
    {
        for (const std::unique_ptr<FVoice>& Voice : Voices)
        {
            Virtualize(*Voice);
        }
        Device.reset();
    }

    FAudioEngine::FVoice* FAudioEngine::Find(FSoundHandle Handle) const
    {
        const auto Found = std::find_if(Voices.begin(), Voices.end(), [&](const auto& Voice) { return Voice->Id == Handle.Id; });
        return Found != Voices.end() && !(*Found)->bStopping ? Found->get() : nullptr;
    }

    FSoundHandle FAudioEngine::Play(std::shared_ptr<const FSoundData> Sound, const FPlayParams& Params)
    {
        std::vector<FSoundSegment> Segments;
        Segments.push_back({.Sound = std::move(Sound)});
        return Play(std::move(Segments), Params);
    }

    FSoundHandle FAudioEngine::Play(std::vector<FSoundSegment> Segments, const FPlayParams& Params)
    {
        std::erase_if(Segments, [](const FSoundSegment& Segment) { return Segment.Sound == nullptr || !Segment.Sound->IsValid(); });
        if (Segments.empty())
        {
            return {};
        }
        auto Voice = std::make_unique<FVoice>();
        Voice->Id = NextId++;
        Voice->Params = Params;
        Voice->Segments = std::move(Segments);
        const FSoundHandle Handle{Voice->Id};
        Voices.push_back(std::move(Voice));
        StartDevice();
        // Sin esperar a Update: un aviso debe sonar en cuanto pasa lo que avisa. Si no caben todas las
        // voces, el reparto lo decide el siguiente Update.
        if (Device != nullptr && static_cast<size_t>(GetRealVoiceCount()) < MaxRealVoices && ComputeAudibility(*Voices.back()) > 0.001f)
        {
            Realize(*Voices.back());
        }
        return Handle;
    }

    FSoundHandle FAudioEngine::PlayTone(const FToneDesc& Tone, EAudioGroup Group)
    {
        return Play(std::make_shared<const FSoundData>(MakeTone(Tone)), {.Group = Group, .Priority = 80, .Pan = Tone.Pan});
    }

    void FAudioEngine::Stop(FSoundHandle Handle)
    {
        FVoice* const Voice = Find(Handle);
        if (Voice == nullptr)
        {
            return;
        }
        Voice->bStopping = true;
        Voice->StopSeconds = StopFadeSeconds;
        if (Voice->Source != nullptr)
        {
            Voice->Source->SetVolume(0.0f); // XAudio2 lo baja en rampa; se destruye después
        }
    }

    void FAudioEngine::StopAll()
    {
        for (size_t Index = 0; Index < Voices.size(); ++Index)
        {
            Stop({Voices[Index]->Id});
        }
    }

    bool FAudioEngine::IsPlaying(FSoundHandle Handle) const
    {
        const FVoice* const Voice = Find(Handle);
        if (Voice == nullptr)
        {
            return false;
        }
        // El último paso puede haber terminado sin que haya pasado aún por Update.
        if (Voice->Source != nullptr && Voice->Segment + 1 == Voice->Segments.size() && !Voice->Params.bLoop && Voice->Stream == nullptr)
        {
            XAUDIO2_VOICE_STATE State = {};
            Voice->Source->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            return State.BuffersQueued > 0;
        }
        return true;
    }

    void FAudioEngine::SetPaused(FSoundHandle Handle, bool bPaused)
    {
        if (FVoice* const Voice = Find(Handle))
        {
            Voice->bPaused = bPaused;
            ApplyParams(*Voice);
        }
    }

    void FAudioEngine::SetVolume(FSoundHandle Handle, float Volume)
    {
        if (FVoice* const Voice = Find(Handle))
        {
            Voice->Params.Volume = Volume;
        }
    }

    void FAudioEngine::SetPitch(FSoundHandle Handle, float Pitch)
    {
        if (FVoice* const Voice = Find(Handle))
        {
            Voice->Params.Pitch = Pitch;
        }
    }

    void FAudioEngine::SetLocation(FSoundHandle Handle, const FVector3& Location)
    {
        if (FVoice* const Voice = Find(Handle))
        {
            Voice->Params.Location = Location;
        }
    }

    void FAudioEngine::SetOcclusion(FSoundHandle Handle, float Occlusion)
    {
        if (FVoice* const Voice = Find(Handle))
        {
            Voice->Params.Occlusion = Occlusion;
        }
    }

    void FAudioEngine::SetMix(const FAudioMixSettings& NewMix)
    {
        Mix = NewMix;
        Mix.Sanitize();
        ApplyMix();
    }

    void FAudioEngine::ApplyMix()
    {
        if (Device == nullptr)
        {
            return;
        }
        Device->Master->SetVolume(Mix.GetMasterGain());
        for (const EAudioGroup Group : AudioGroups)
        {
            Device->Groups[static_cast<size_t>(Group)]->SetVolume(Mix.GetGroupGain(Group));
        }
    }

    void FAudioEngine::SetGroupPaused(EAudioGroup Group, bool bPaused)
    {
        bool& Current = GroupPaused[static_cast<size_t>(Group)];
        if (Current == bPaused)
        {
            return;
        }
        Current = bPaused;
        for (const std::unique_ptr<FVoice>& Voice : Voices)
        {
            ApplyParams(*Voice);
        }
    }

    bool FAudioEngine::IsVoicePaused(const FVoice& Voice) const
    {
        return !Voice.bStopping && (Voice.bPaused || GroupPaused[static_cast<size_t>(Voice.Params.Group)]);
    }

    int32 FAudioEngine::GetRealVoiceCount() const noexcept
    {
        return static_cast<int32>(std::count_if(Voices.begin(), Voices.end(), [](const auto& Voice) { return Voice->Source != nullptr; }));
    }

    float FAudioEngine::ComputeAudibility(const FVoice& Voice) const
    {
        const FPlayParams& Params = Voice.Params;
        float Gain = std::max(Params.Volume * Voice.Current().Volume, 0.0f) * Mix.GetGroupGain(Params.Group) * Mix.GetMasterGain();
        if (Params.bSpatial)
        {
            const FVector3 Offset = Params.Location - Listener.Location;
            Gain *= ComputeAttenuation(Params.Attenuation, std::sqrt(FVector3::Dot(Offset, Offset))) * ComputeOcclusionGain(Params.Occlusion);
        }
        return Gain;
    }

    void FAudioEngine::Realize(FVoice& Voice)
    {
        const std::shared_ptr<const FSoundData> Sound = Voice.Current().Sound;
        WAVEFORMATEX Format = {};
        Format.wFormatTag = WAVE_FORMAT_PCM;
        Format.nChannels = Sound->ChannelCount;
        Format.nSamplesPerSec = Sound->SampleRate;
        Format.wBitsPerSample = 16;
        Format.nBlockAlign = static_cast<WORD>(Format.nChannels * 2);
        Format.nAvgBytesPerSec = Format.nSamplesPerSec * Format.nBlockAlign;

        XAUDIO2_SEND_DESCRIPTOR Send = {0, Device->Groups[static_cast<size_t>(Voice.Params.Group)]};
        const XAUDIO2_VOICE_SENDS Sends = {1, &Send};
        XAUDIO2_EFFECT_DESCRIPTOR Effect = {nullptr, TRUE, 2};
        const XAUDIO2_EFFECT_CHAIN Chain = {1, &Effect};
        // Con más de dos altavoces ya hay sonido detrás de verdad: basta el reparto de X3DAudio.
        Voice.bBinaural = Voice.Params.bSpatial && Device->Channels == 2;
        if (Voice.bBinaural)
        {
            Effect.pEffect = CreateBinauralEffect(ComputeBinaural(Listener, Voice.Params.Location, 0.707f, 0.707f));
            Voice.bBinaural = Effect.pEffect != nullptr;
        }
        const HRESULT Created = Device->Engine->CreateSourceVoice(&Voice.Source, &Format, XAUDIO2_VOICE_USEFILTER, MaxPitch, nullptr, &Sends,
                                                                  Voice.bBinaural ? &Chain : nullptr);
        if (Effect.pEffect != nullptr)
        {
            Effect.pEffect->Release(); // la voz conserva su propia referencia
        }
        if (FAILED(Created))
        {
            Voice.Source = nullptr;
            return;
        }
        const size_t FrameCount = Sound->GetFrameCount();
        const size_t Start = std::min(static_cast<size_t>(Voice.Position), FrameCount - 1);
        Voice.StartPosition = static_cast<double>(Start);
        Voice.bSourceRunning = false;
        if (Sound->IsStreamed())
        {
            auto Stream = std::make_shared<FStream>();
            Stream->Source = Voice.Source;
            Stream->Reader = FSoundReader::Open(Sound);
            Stream->bLoop = Voice.LoopsSeamlessly();
            Stream->FramesPerBuffer = static_cast<size_t>(StreamBufferSeconds * static_cast<float>(Sound->SampleRate));
            for (std::vector<int16>& Buffer : Stream->Buffers)
            {
                Buffer.resize(Stream->FramesPerBuffer * Sound->ChannelCount);
            }
            if (Stream->Reader == nullptr)
            {
                Virtualize(Voice);
                return;
            }
            Stream->Reader->Seek(Start);
            Voice.Stream = Stream;
            Device->AddStream(std::move(Stream));
        }
        else
        {
            XAUDIO2_BUFFER Buffer = {};
            Buffer.Flags = XAUDIO2_END_OF_STREAM;
            Buffer.AudioBytes = static_cast<UINT32>(Sound->Samples.size() * sizeof(int16));
            Buffer.pAudioData = reinterpret_cast<const BYTE*>(Sound->Samples.data());
            Buffer.PlayBegin = static_cast<UINT32>(Start);
            Buffer.LoopCount = Voice.LoopsSeamlessly() ? XAUDIO2_LOOP_INFINITE : 0u;
            if (FAILED(Voice.Source->SubmitSourceBuffer(&Buffer)))
            {
                Virtualize(Voice);
                return;
            }
        }
        ApplyParams(Voice);
    }

    void FAudioEngine::Virtualize(FVoice& Voice)
    {
        if (Voice.Source == nullptr)
        {
            return;
        }
        if (Voice.Stream != nullptr)
        {
            Device->RemoveStream(Voice.Stream);
        }
        Voice.Source->DestroyVoice(); // espera a que XAudio2 suelte las muestras
        Voice.Source = nullptr;
        Voice.Stream.reset();
        Voice.bSourceRunning = false;
    }

    void FAudioEngine::ApplyParams(FVoice& Voice)
    {
        if (Voice.Source == nullptr || Voice.bStopping)
        {
            return;
        }
        const FPlayParams& Params = Voice.Params;
        IXAudio2SubmixVoice* const Group = Device->Groups[static_cast<size_t>(Params.Group)];
        const UINT32 OutChannels = Device->Channels;
        const UINT32 SourceChannels = Voice.Current().Sound->ChannelCount;
        float Volume = std::max(Params.Volume * Voice.Current().Volume, 0.0f);

        if (Params.bSpatial)
        {
            const FVector3 Offset = Params.Location - Listener.Location;
            const float Distance = std::sqrt(FVector3::Dot(Offset, Offset));
            // El volumen por distancia es nuestro (ComputeAttenuation): a X3DAudio se le da una curva plana.
            X3DAUDIO_DISTANCE_CURVE_POINT Flat[2] = {{0.0f, 1.0f}, {1.0f, 1.0f}};
            X3DAUDIO_DISTANCE_CURVE Curve = {Flat, 2};
            X3DAUDIO_EMITTER Emitter = {};
            Emitter.OrientFront = {0.0f, 0.0f, 1.0f};
            Emitter.OrientTop = {0.0f, 1.0f, 0.0f};
            Emitter.Position = ToX3D(Params.Location);
            Emitter.InnerRadius = 30.0f; // casi encima: que no salte de un oído al otro
            Emitter.InnerRadiusAngle = Pi / 4.0f;
            Emitter.ChannelCount = 1;
            Emitter.CurveDistanceScaler = 1.0f;
            Emitter.pVolumeCurve = &Curve;
            X3DAUDIO_LISTENER Ears = {};
            Ears.OrientFront = ToX3D(Listener.Forward);
            Ears.OrientTop = ToX3D(Listener.Up);
            Ears.Position = ToX3D(Listener.Location);
            float Spread[XAUDIO2_MAX_AUDIO_CHANNELS] = {};
            X3DAUDIO_DSP_SETTINGS Settings = {};
            Settings.pMatrixCoefficients = Spread;
            Settings.SrcChannelCount = 1;
            Settings.DstChannelCount = OutChannels;
            X3DAudioCalculate(Device->Spatial, &Ears, &Emitter, X3DAUDIO_CALCULATE_MATRIX, &Settings);
            Volume *= ComputeAttenuation(Params.Attenuation, Distance) * ComputeOcclusionGain(Params.Occlusion);
            if (Voice.bBinaural)
            {
                const FBinauralParams Binaural = ComputeBinaural(Listener, Params.Location, Spread[0], Spread[1]);
                Voice.Source->SetEffectParameters(0, &Binaural, sizeof(Binaural));
                constexpr float Identity[4] = {1.0f, 0.0f, 0.0f, 1.0f};
                Voice.Source->SetOutputMatrix(Group, 2, 2, Identity);
            }
            else
            {
                // La matriz va por altavoces de salida y, dentro, por canales del sonido.
                std::vector<float> Matrix(size_t{OutChannels} * SourceChannels);
                for (size_t Index = 0; Index < Matrix.size(); ++Index)
                {
                    Matrix[Index] = Spread[Index / SourceChannels] / static_cast<float>(SourceChannels);
                }
                Voice.Source->SetOutputMatrix(Group, SourceChannels, OutChannels, Matrix.data());
            }
            // Fórmula de XAudio2 para la frecuencia de corte; 1 = sin filtro.
            const float Cutoff = ComputeOcclusionCutoff(Params.Occlusion);
            const float Rate = static_cast<float>(Device->SampleRate);
            const XAUDIO2_FILTER_PARAMETERS Filter = {LowPassFilter,
                                                      Cutoff * 6.0f >= Rate ? XAUDIO2_MAX_FILTER_FREQUENCY : 2.0f * std::sin(Pi * Cutoff / Rate), 1.0f};
            Voice.Source->SetFilterParameters(&Filter);
        }
        else if (SourceChannels == 1 && OutChannels >= 2)
        {
            std::vector<float> Matrix(OutChannels, 0.0f);
            ComputePanGains(Params.Pan, Matrix[0], Matrix[1]);
            Voice.Source->SetOutputMatrix(Group, 1, OutChannels, Matrix.data());
        }

        Voice.Source->SetVolume(Volume);
        Voice.Source->SetFrequencyRatio(Voice.GetPitch());
        if (const bool bRun = !IsVoicePaused(Voice); bRun != Voice.bSourceRunning)
        {
            static_cast<void>(bRun ? Voice.Source->Start() : Voice.Source->Stop());
            Voice.bSourceRunning = bRun;
        }
    }

    bool FAudioEngine::Advance(FVoice& Voice, float DeltaSeconds)
    {
        if (Voice.bStopping)
        {
            Voice.StopSeconds -= DeltaSeconds;
            return Voice.Source != nullptr && Voice.StopSeconds > 0.0f;
        }
        if (IsVoicePaused(Voice))
        {
            return true;
        }
        const double FrameCount = static_cast<double>(Voice.Current().Sound->GetFrameCount());
        bool bEnded = false;
        if (Voice.Source != nullptr)
        {
            XAUDIO2_VOICE_STATE State = {};
            Voice.Source->GetState(&State);
            if (Voice.Stream != nullptr)
            {
                const std::lock_guard Lock(Device->StreamMutex);
                bEnded = Voice.Stream->bEnded && State.BuffersQueued == 0;
            }
            else
            {
                bEnded = State.BuffersQueued == 0;
            }
            Voice.Position = Voice.StartPosition + static_cast<double>(State.SamplesPlayed);
        }
        else
        {
            Voice.Position += double{DeltaSeconds} * Voice.Current().Sound->SampleRate * Voice.GetPitch();
            bEnded = !Voice.LoopsSeamlessly() && Voice.Position >= FrameCount;
        }
        if (Voice.LoopsSeamlessly())
        {
            Voice.Position = std::fmod(Voice.Position, FrameCount);
            return true;
        }
        if (!bEnded)
        {
            return true;
        }
        Virtualize(Voice);
        Voice.Position = 0.0;
        ++Voice.Segment;
        if (Voice.Segment == Voice.Segments.size())
        {
            Voice.Segment = 0;
            return Voice.Params.bLoop;
        }
        return true;
    }

    void FAudioEngine::Update(float DeltaSeconds)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Audio);
        if (Device != nullptr && Device->bLost)
        {
            StopDevice();
            RetrySeconds = 0.5f; // Windows tarda un momento en elegir otro dispositivo
        }
        RetrySeconds = std::max(RetrySeconds - DeltaSeconds, 0.0f);
        std::erase_if(Voices,
                      [&](const std::unique_ptr<FVoice>& Voice)
                      {
                          if (Advance(*Voice, DeltaSeconds))
                          {
                              return false;
                          }
                          Virtualize(*Voice);
                          return true;
                      });
        if (Voices.empty())
        {
            return;
        }
        StartDevice();
        if (Device == nullptr)
        {
            return;
        }
        std::vector<FVoiceRank> Ranks;
        Ranks.reserve(Voices.size());
        for (const std::unique_ptr<FVoice>& Voice : Voices)
        {
            // Las que se están apagando conservan su voz esas centésimas.
            Ranks.push_back({Voice->Id, Voice->bStopping ? 1000 : Voice->Params.Priority, Voice->bStopping ? 1.0f : ComputeAudibility(*Voice)});
        }
        const std::vector<bool> Selected = SelectVoices(Ranks, MaxRealVoices);
        // Primero se liberan y luego se crean: nunca hay más de MaxRealVoices.
        for (size_t Index = 0; Index < Voices.size(); ++Index)
        {
            if (!Selected[Index])
            {
                Virtualize(*Voices[Index]);
            }
        }
        for (size_t Index = 0; Index < Voices.size(); ++Index)
        {
            FVoice& Voice = *Voices[Index];
            if (Selected[Index] && Voice.Source == nullptr && !Voice.bStopping)
            {
                Realize(Voice);
            }
            else
            {
                ApplyParams(Voice);
            }
        }
    }
}
