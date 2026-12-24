// BinauralEffect.cpp — ver BinauralEffect.h.
#include "BinauralEffect.h"

#pragma warning(push, 0)
#include <xapobase.h>
#pragma warning(pop)

#include <algorithm>
#include <cmath>
#include <new>

#pragma comment(lib, "xapobase.lib")

namespace Faro::Audio
{
    namespace
    {
        constexpr size_t DelayCapacity = 256; // muestras; potencia de dos. 0,7 ms a 192 kHz son 135
        constexpr float TwoPi = 6.28318530718f;
        // Los cambios se reparten en unos 5 ms: un salto de retardo o de volumen se oye como un chasquido.
        constexpr float SmoothingSeconds = 0.005f;

        // {8E0B6C52-3F0D-4B7E-9E43-5A1D6B2C7F10}
        constexpr CLSID BinauralEffectId = {0x8e0b6c52, 0x3f0d, 0x4b7e, {0x9e, 0x43, 0x5a, 0x1d, 0x6b, 0x2c, 0x7f, 0x10}};

        const XAPO_REGISTRATION_PROPERTIES Registration = {
            BinauralEffectId,
            L"Faro binaural",
            L"Faro Engine",
            1,
            0,
            // Sin CHANNELS_MUST_MATCH (entra uno y salen dos) ni INPLACE.
            XAPO_FLAG_FRAMERATE_MUST_MATCH | XAPO_FLAG_BITSPERSAMPLE_MUST_MATCH | XAPO_FLAG_BUFFERCOUNT_MUST_MATCH,
            1,
            1,
            1,
            1,
        };

        class FBinauralEffect final : public CXAPOParametersBase
        {
        public:
            explicit FBinauralEffect(const FBinauralParams& Initial) noexcept
                : CXAPOParametersBase(&Registration, reinterpret_cast<BYTE*>(Blocks), sizeof(FBinauralParams), FALSE)
            {
                std::fill(std::begin(Blocks), std::end(Blocks), Initial);
            }

            STDMETHOD(LockForProcess)
            (UINT32 InputCount, const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS* Input, UINT32 OutputCount,
             const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS* Output) override
            {
                const HRESULT Result = CXAPOParametersBase::LockForProcess(InputCount, Input, OutputCount, Output);
                if (FAILED(Result))
                {
                    return Result;
                }
                if (Output[0].pFormat->nChannels != 2)
                {
                    CXAPOParametersBase::UnlockForProcess();
                    return XAPO_E_FORMAT_UNSUPPORTED;
                }
                InputChannels = Input[0].pFormat->nChannels;
                SampleRate = static_cast<float>(Input[0].pFormat->nSamplesPerSec);
                Smoothing = 1.0f - std::exp(-1.0f / (SmoothingSeconds * SampleRate));
                std::fill(std::begin(History), std::end(History), 0.0f);
                bFirst = true;
                return Result;
            }

            STDMETHOD_(void, Process)
            (UINT32, const XAPO_PROCESS_BUFFER_PARAMETERS* Input, UINT32, XAPO_PROCESS_BUFFER_PARAMETERS* Output, BOOL bEnabled) override
            {
                const FBinauralParams& Params = *reinterpret_cast<const FBinauralParams*>(BeginProcess());
                const float* In = static_cast<const float*>(Input[0].pBuffer);
                float* Out = static_cast<float*>(Output[0].pBuffer);
                const UINT32 FrameCount = Input[0].ValidFrameCount;
                const bool bSilent = Input[0].BufferFlags == XAPO_BUFFER_SILENT; // el búfer no vale: son ceros

                const FEarParams* const Targets[2] = {&Params.Left, &Params.Right};
                float Gains[2];
                float Delays[2];
                float Filters[2];
                for (size_t Ear = 0; Ear < 2; ++Ear)
                {
                    Gains[Ear] = bEnabled ? Targets[Ear]->Gain : 1.0f;
                    Delays[Ear] = bEnabled ? std::clamp(Targets[Ear]->DelaySeconds * SampleRate, 0.0f, static_cast<float>(DelayCapacity - 2)) : 0.0f;
                    // Filtro paso bajo de un polo: barato y suficiente para imitar la sombra de la cabeza.
                    Filters[Ear] = bEnabled ? 1.0f - std::exp(-TwoPi * Targets[Ear]->CutoffHz / SampleRate) : 1.0f;
                    if (bFirst)
                    {
                        Ears[Ear] = {Gains[Ear], Delays[Ear], Filters[Ear], 0.0f};
                    }
                }
                bFirst = false;

                for (UINT32 Frame = 0; Frame < FrameCount; ++Frame)
                {
                    float Mono = 0.0f;
                    for (UINT32 Channel = 0; !bSilent && Channel < InputChannels; ++Channel)
                    {
                        Mono += In[Frame * InputChannels + Channel];
                    }
                    History[Cursor] = Mono / static_cast<float>(InputChannels);
                    for (size_t Ear = 0; Ear < 2; ++Ear)
                    {
                        FEarState& State = Ears[Ear];
                        State.Gain += (Gains[Ear] - State.Gain) * Smoothing;
                        State.Delay += (Delays[Ear] - State.Delay) * Smoothing;
                        State.Filter += (Filters[Ear] - State.Filter) * Smoothing;
                        // El retardo casi nunca es un número entero de muestras: se mezclan las dos vecinas.
                        const size_t Whole = static_cast<size_t>(State.Delay);
                        const float Fraction = State.Delay - static_cast<float>(Whole);
                        const float Newer = History[(Cursor + DelayCapacity - Whole) % DelayCapacity];
                        const float Older = History[(Cursor + DelayCapacity - Whole - 1) % DelayCapacity];
                        State.Low += (Newer + (Older - Newer) * Fraction - State.Low) * State.Filter;
                        Out[Frame * 2 + Ear] = State.Low * State.Gain;
                    }
                    Cursor = (Cursor + 1) % DelayCapacity;
                }
                Output[0].ValidFrameCount = FrameCount;
                // Con entrada en silencio aún puede quedar la cola del retardo: se entrega como válida.
                Output[0].BufferFlags = XAPO_BUFFER_VALID;
                EndProcess();
            }

        private:
            struct FEarState
            {
                float Gain = 0.0f;
                float Delay = 0.0f;
                float Filter = 1.0f;
                float Low = 0.0f;
            };

            FBinauralParams Blocks[3]; // CXAPOParametersBase alterna entre tres para no bloquear el hilo de audio
            FEarState Ears[2];
            float History[DelayCapacity] = {};
            size_t Cursor = 0;
            UINT32 InputChannels = 1;
            float SampleRate = 48000.0f;
            float Smoothing = 1.0f;
            bool bFirst = true;
        };
    }

    IUnknown* CreateBinauralEffect(const FBinauralParams& Initial) noexcept
    {
        return static_cast<IXAPO*>(new (std::nothrow) FBinauralEffect(Initial));
    }
}
