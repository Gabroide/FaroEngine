// BinauralEffect.h — efecto de XAudio2 que coloca un sonido entre los dos oídos (ver AudioSpatial.h).
//
// XAudio2 sabe repartir volumen entre altavoces, pero no retrasar un canal ni quitar agudos solo a uno.
// Se hace con un XAPO: un objeto al que XAudio2 pasa las muestras de la voz en su propio hilo. Entran
// los canales que tenga el sonido y salen dos.
#pragma once

#include <windows.h>

#include <xaudio2.h>

#include "AudioSpatial.h"

namespace Faro::Audio
{
    // Con una referencia para quien llama. nullptr si falta memoria. Los parámetros se cambian con
    // IXAudio2Voice::SetEffectParameters y un FBinauralParams.
    [[nodiscard]] IUnknown* CreateBinauralEffect(const FBinauralParams& Initial) noexcept;
}
