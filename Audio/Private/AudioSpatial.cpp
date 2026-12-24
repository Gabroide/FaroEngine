// AudioSpatial.cpp — ver AudioSpatial.h.
#include "AudioSpatial.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace Faro::Audio
{
    namespace
    {
        constexpr float HalfPi = 1.57079632679f;
        constexpr float HeadRadius = 8.75f;       // cm
        constexpr float SpeedOfSound = 34300.0f;  // cm/s
        constexpr float OpenCutoff = 20000.0f;    // Hz: no se nota
        constexpr float ShadowCutoff = 3000.0f;   // oído lejano, con el sonido justo al lado
        constexpr float RearCutoff = 5000.0f;     // justo detrás
        constexpr float FarEarMinimum = 0.3f;     // fracción del oído cercano: el lejano nunca calla del todo
        constexpr float InsideHead = 30.0f;       // cm: más cerca, la dirección deja de tener sentido
        constexpr float InaudibleGain = 0.001f;   // -60 dB

        // Las frecuencias se perciben por proporciones: se interpola en logaritmos.
        [[nodiscard]] float BlendCutoff(float From, float To, float Alpha) noexcept
        {
            return From * std::pow(To / From, std::clamp(Alpha, 0.0f, 1.0f));
        }
    }

    FText GetAttenuationCurveDisplayName(EAttenuationCurve Curve)
    {
        switch (Curve)
        {
        case EAttenuationCurve::Linear: return FARO_TEXT("Audio", "Curva.Linear", "Uniforme");
        case EAttenuationCurve::Sharp: return FARO_TEXT("Audio", "Curva.Sharp", "Solo de cerca");
        case EAttenuationCurve::Natural:
        default: return FARO_TEXT("Audio", "Curva.Natural", "Natural");
        }
    }

    float ComputeAttenuation(const FAttenuation& Attenuation, float Distance) noexcept
    {
        const float Inner = std::max(Attenuation.InnerRadius, 0.0f);
        const float Falloff = std::max(Attenuation.FalloffDistance, 0.0f);
        if (Distance <= Inner)
        {
            return 1.0f;
        }
        if (Distance >= Inner + Falloff)
        {
            return 0.0f;
        }
        const float Remaining = 1.0f - (Distance - Inner) / Falloff;
        switch (Attenuation.Curve)
        {
        case EAttenuationCurve::Linear: return Remaining;
        case EAttenuationCurve::Sharp: return Remaining * Remaining * Remaining * Remaining;
        case EAttenuationCurve::Natural:
        default:
        {
            // Inversa de la distancia (la mitad al doble de lejos), llevada a cero en el límite: sin eso, un
            // sonido se cortaría de golpe al salir de su alcance. Reference evita dividir por cero.
            const float Reference = std::max(Inner, 0.05f * Falloff);
            return Reference / (Reference + Distance - Inner) * std::min(Remaining * 2.0f, 1.0f);
        }
        }
    }

    FBinauralParams ComputeBinaural(const FAudioListener& Listener, const FVector3& Source, float LeftGain, float RightGain) noexcept
    {
        FBinauralParams Result;
        const FVector3 Offset = Source - Listener.Location;
        const float Distance = std::sqrt(FVector3::Dot(Offset, Offset));
        const float Certainty = std::min(Distance / InsideHead, 1.0f);
        // Con X delante, Y derecha y Z arriba, derecha = arriba × delante.
        const FVector3 RightAxis = FVector3::Cross(Listener.Up, Listener.Forward);
        const float Scale = Distance > 0.0f ? Certainty / Distance : 0.0f;
        const float Side = std::clamp(FVector3::Dot(Offset, RightAxis) * Scale, -1.0f, 1.0f); // -1 izquierda … 1 derecha
        const float Front = std::clamp(FVector3::Dot(Offset, Listener.Forward) * Scale, -1.0f, 1.0f);

        // Woodworth: lo que rodea el sonido para llegar al oído lejano, con la cabeza como una esfera.
        const float Angle = std::asin(std::abs(Side));
        const float Delay = HeadRadius / SpeedOfSound * (Angle + std::abs(Side));
        const float Rear = BlendCutoff(OpenCutoff, RearCutoff, std::max(-Front, 0.0f));
        const float Shadow = BlendCutoff(OpenCutoff, ShadowCutoff, std::abs(Side));

        Result.Left = {LeftGain, 0.0f, Rear};
        Result.Right = {RightGain, 0.0f, Rear};
        FEarParams& Far = Side > 0.0f ? Result.Left : Result.Right;
        const FEarParams& Near = Side > 0.0f ? Result.Right : Result.Left;
        // Un oído en silencio total no es natural (cansa) y dejaría sin efecto el retardo.
        Far.Gain = std::max(Far.Gain, Near.Gain * FarEarMinimum);
        Far.DelaySeconds = Delay;
        Far.CutoffHz = std::min(Rear, Shadow);
        return Result;
    }

    float ComputeOcclusionGain(float Occlusion) noexcept
    {
        // Al otro lado de una pared aún se oye: que no desaparezca es lo que permite buscarlo.
        return 1.0f - 0.6f * std::clamp(Occlusion, 0.0f, 1.0f);
    }

    float ComputeOcclusionCutoff(float Occlusion) noexcept
    {
        return BlendCutoff(OpenCutoff, 900.0f, Occlusion);
    }

    void ComputePanGains(float Pan, float& OutLeft, float& OutRight) noexcept
    {
        const float Angle = (std::clamp(Pan, -1.0f, 1.0f) + 1.0f) * 0.5f * HalfPi; // 0 … π/2
        OutLeft = std::cos(Angle);
        OutRight = std::sin(Angle);
    }

    std::vector<bool> SelectVoices(std::span<const FVoiceRank> Voices, size_t MaxVoices)
    {
        std::vector<size_t> Order(Voices.size());
        std::iota(Order.begin(), Order.end(), size_t{0});
        std::sort(Order.begin(), Order.end(),
                  [&Voices](size_t L, size_t R)
                  {
                      const FVoiceRank& A = Voices[L];
                      const FVoiceRank& B = Voices[R];
                      if (A.Priority != B.Priority)
                      {
                          return A.Priority > B.Priority;
                      }
                      return A.Audibility != B.Audibility ? A.Audibility > B.Audibility : A.Id < B.Id;
                  });
        std::vector<bool> Selected(Voices.size(), false);
        size_t Count = 0;
        for (const size_t Index : Order)
        {
            if (Count < MaxVoices && Voices[Index].Audibility > InaudibleGain)
            {
                Selected[Index] = true;
                ++Count;
            }
        }
        return Selected;
    }
}
