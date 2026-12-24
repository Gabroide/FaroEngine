// AudioSpatial.h — la parte del sonido 3D que son solo cuentas: sin dispositivo y con pruebas.
//
// Para saber de dónde viene un sonido, el cerebro compara lo que llega a cada oído. Con auriculares:
//   - Diferencia de volumen: el oído lejano oye menos. Es lo que hace un paneo.
//   - Retardo: al oído lejano le llega hasta 0,7 milésimas más tarde.
//   - Sombra de la cabeza: el oído lejano pierde agudos. Y lo de detrás pierde un poco en los dos,
//     por la forma de la oreja: es la única pista para no confundir delante con detrás.
// X3DAudio calcula el reparto entre altavoces; lo demás se añade aquí si la salida es estéreo. No es una
// HRTF medida: la altura no se distingue y delante y detrás se parecen. Girar la cabeza lo aclara.
#pragma once

#include <span>
#include <vector>

#include "CoreTypes.h"
#include "Math/Vector3.h"
#include "Reflection/Reflection.h"
#include "String/Text.h"

namespace Faro::Audio
{
    // Linear: baja por igual en todo el recorrido. Natural: como en la realidad, deprisa cerca y despacio
    // lejos. Sharp: apenas se oye hasta estar cerca (un secreto, un susurro).
    FARO_ENUM(EAttenuationCurve, uint8, Linear, Natural, Sharp);
    [[nodiscard]] FText GetAttenuationCurveDisplayName(EAttenuationCurve Curve);

    struct FAttenuation
    {
        EAttenuationCurve Curve = EAttenuationCurve::Natural;
        float InnerRadius = 100.0f;      // cm: hasta aquí, a pleno volumen
        float FalloffDistance = 2000.0f; // cm: desde InnerRadius hasta dejar de oírse
    };

    // 1 dentro de InnerRadius, 0 a partir de InnerRadius + FalloffDistance.
    [[nodiscard]] float ComputeAttenuation(const FAttenuation& Attenuation, float Distance) noexcept;

    // Quién escucha: normalmente, la cámara.
    struct FAudioListener
    {
        FVector3 Location;
        FVector3 Forward = FVector3::Forward;
        FVector3 Up = FVector3::Up;
    };

    struct FEarParams
    {
        float Gain = 1.0f;
        float DelaySeconds = 0.0f;
        float CutoffHz = 20000.0f;
    };
    struct FBinauralParams
    {
        FEarParams Left;
        FEarParams Right;
    };
    // LeftGain y RightGain: reparto de partida (el de X3DAudio).
    [[nodiscard]] FBinauralParams ComputeBinaural(const FAudioListener& Listener, const FVector3& Source, float LeftGain, float RightGain) noexcept;

    // Lo que tapa una pared: menos volumen y menos agudos. Occlusion de 0 (nada) a 1 (del todo).
    [[nodiscard]] float ComputeOcclusionGain(float Occlusion) noexcept;
    [[nodiscard]] float ComputeOcclusionCutoff(float Occlusion) noexcept;

    // Ganancias izquierda y derecha de un paneo de igual potencia: el volumen percibido no cambia al
    // mover el sonido de un lado a otro. Pan de -1 a 1.
    void ComputePanGains(float Pan, float& OutLeft, float& OutRight) noexcept;

    // Cuántos sonidos suenan a la vez está limitado. Gana la prioridad; a igualdad, el que más se oye;
    // y si no, el más antiguo, para que dos sonidos iguales no se quiten el sitio sin parar.
    struct FVoiceRank
    {
        uint64 Id = 0;
        int32 Priority = 50;
        float Audibility = 1.0f; // volumen final estimado; casi 0 = no merece una voz
    };
    [[nodiscard]] std::vector<bool> SelectVoices(std::span<const FVoiceRank> Voices, size_t MaxVoices);
}
