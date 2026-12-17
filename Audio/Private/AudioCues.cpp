// AudioCues.cpp — tonos sintetizados con XAudio2 (ver AudioCues.h).
//
// Cada tono es una voz de origen mono con su propio búfer de muestras (float, 44,1 kHz). XAudio2
// lee el búfer mientras suena, así que el búfer vive junto a la voz hasta que esta termina; en
// cada tono nuevo se destruyen las voces que ya acabaron. El paneo se hace con la matriz de
// salida (mono → canales del dispositivo), no tocando las muestras.
#include "AudioCues.h"

#include <windows.h>

#include <xaudio2.h>

#include <cmath>
#include <vector>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")

namespace Faro::Audio
{
    namespace
    {
        constexpr uint32 SampleRate = 44100;
        constexpr size_t MaxVoices = 16;       // más tonos a la vez solo serían ruido
        constexpr float AttackSeconds = 0.005f; // rampas de entrada y salida: sin chasquidos
        constexpr float ReleaseSeconds = 0.015f;
        constexpr float Pi = 3.14159265358979f;
    }

    struct FAudioCues::FImpl
    {
        struct FVoice
        {
            IXAudio2SourceVoice* Voice = nullptr;
            std::vector<float> Samples;
        };

        IXAudio2* Engine = nullptr;
        IXAudio2MasteringVoice* Master = nullptr;
        uint32 OutputChannels = 2;
        std::vector<FVoice*> Voices;
        bool bComInitialized = false;
    };

    void ComputePanGains(float Pan, float& OutLeft, float& OutRight) noexcept
    {
        const float Clamped = Pan < -1.0f ? -1.0f : (Pan > 1.0f ? 1.0f : Pan);
        const float Angle = (Clamped + 1.0f) * 0.25f * Pi; // 0 … π/2
        OutLeft = std::cos(Angle);
        OutRight = std::sin(Angle);
    }

    FAudioCues& FAudioCues::Get()
    {
        static FAudioCues Instance;
        return Instance;
    }

    FAudioCues::~FAudioCues()
    {
        Shutdown();
    }

    bool FAudioCues::EnsureStarted()
    {
        if (bTriedStart)
        {
            return bAvailable;
        }
        bTriedStart = true;
        Impl = new FImpl;
        // XAudio2 usa COM. Si el hilo ya tiene otro modelo, sirve igual (RPC_E_CHANGED_MODE).
        const HRESULT ComResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        Impl->bComInitialized = SUCCEEDED(ComResult);
        if (FAILED(XAudio2Create(&Impl->Engine, 0, XAUDIO2_DEFAULT_PROCESSOR)) ||
            FAILED(Impl->Engine->CreateMasteringVoice(&Impl->Master)))
        {
            Shutdown();
            bTriedStart = true; // no se reintenta en cada tono: sin dispositivo, mudo
            return false;
        }
        XAUDIO2_VOICE_DETAILS Details = {};
        Impl->Master->GetVoiceDetails(&Details);
        Impl->OutputChannels = Details.InputChannels > 0 ? Details.InputChannels : 2;
        bAvailable = true;
        return true;
    }

    void FAudioCues::Shutdown()
    {
        if (Impl == nullptr)
        {
            return;
        }
        for (FImpl::FVoice* Voice : Impl->Voices)
        {
            Voice->Voice->DestroyVoice(); // se detiene antes de liberar sus muestras
            delete Voice;
        }
        Impl->Voices.clear();
        if (Impl->Master != nullptr)
        {
            Impl->Master->DestroyVoice();
        }
        if (Impl->Engine != nullptr)
        {
            Impl->Engine->Release();
        }
        if (Impl->bComInitialized)
        {
            CoUninitialize();
        }
        delete Impl;
        Impl = nullptr;
        bAvailable = false;
        bTriedStart = false;
    }

    void FAudioCues::ReleaseFinishedVoices()
    {
        auto& Voices = Impl->Voices;
        for (size_t Index = 0; Index < Voices.size();)
        {
            XAUDIO2_VOICE_STATE State = {};
            Voices[Index]->Voice->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if (State.BuffersQueued == 0)
            {
                Voices[Index]->Voice->DestroyVoice();
                delete Voices[Index];
                Voices.erase(Voices.begin() + static_cast<std::ptrdiff_t>(Index));
            }
            else
            {
                ++Index;
            }
        }
    }

    void FAudioCues::PlayTone(const FToneDesc& Tone)
    {
        if (!EnsureStarted() || Tone.DurationSeconds <= 0.0f || Tone.Gain <= 0.0f || Tone.FrequencyHz <= 0.0f)
        {
            return;
        }
        ReleaseFinishedVoices();
        if (Impl->Voices.size() >= MaxVoices)
        {
            return;
        }

        WAVEFORMATEX Format = {};
        Format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        Format.nChannels = 1;
        Format.nSamplesPerSec = SampleRate;
        Format.wBitsPerSample = 32;
        Format.nBlockAlign = static_cast<WORD>(Format.nChannels * Format.wBitsPerSample / 8);
        Format.nAvgBytesPerSec = Format.nSamplesPerSec * Format.nBlockAlign;

        auto* Voice = new FImpl::FVoice;
        if (FAILED(Impl->Engine->CreateSourceVoice(&Voice->Voice, &Format)))
        {
            delete Voice;
            return;
        }

        const size_t Count = static_cast<size_t>(Tone.DurationSeconds * SampleRate);
        const float Gain = Tone.Gain > 1.0f ? 1.0f : Tone.Gain;
        Voice->Samples.resize(Count);
        for (size_t Index = 0; Index < Count; ++Index)
        {
            const float Time = static_cast<float>(Index) / SampleRate;
            const float Remaining = Tone.DurationSeconds - Time;
            float Envelope = 1.0f;
            Envelope = Time < AttackSeconds ? Time / AttackSeconds : Envelope;
            Envelope = Remaining < ReleaseSeconds ? (Remaining > 0.0f ? Remaining / ReleaseSeconds : 0.0f) : Envelope;
            Voice->Samples[Index] = Gain * Envelope * std::sin(2.0f * Pi * Tone.FrequencyHz * Time);
        }

        // Mono → canales del dispositivo: izquierda y derecha según el paneo; el resto, silencio.
        float Left = 0.0f;
        float Right = 0.0f;
        ComputePanGains(Tone.Pan, Left, Right);
        std::vector<float> Matrix(Impl->OutputChannels, 0.0f);
        Matrix[0] = Left;
        if (Impl->OutputChannels > 1)
        {
            Matrix[1] = Right;
        }
        else
        {
            Matrix[0] = 1.0f; // un solo altavoz: sin paneo posible
        }
        Voice->Voice->SetOutputMatrix(nullptr, 1, Impl->OutputChannels, Matrix.data());

        XAUDIO2_BUFFER Buffer = {};
        Buffer.Flags = XAUDIO2_END_OF_STREAM;
        Buffer.AudioBytes = static_cast<UINT32>(Count * sizeof(float));
        Buffer.pAudioData = reinterpret_cast<const BYTE*>(Voice->Samples.data());
        if (FAILED(Voice->Voice->SubmitSourceBuffer(&Buffer)) || FAILED(Voice->Voice->Start()))
        {
            Voice->Voice->DestroyVoice();
            delete Voice;
            return;
        }
        Impl->Voices.push_back(Voice);
    }
}
