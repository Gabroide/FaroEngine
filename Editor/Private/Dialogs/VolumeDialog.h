// VolumeDialog.h — volumen general y de cada grupo de sonidos (etapa 10).
//
// Un deslizador y una casilla de silencio por grupo. Los cambios se oyen al momento, con un tono de prueba
// del grupo; Cancelar los deshace.
#pragma once

#include <windows.h>

#include <functional>

#include "AudioMixer.h"

namespace Faro::Editor
{
    // Listen: un tono por ese grupo, para oír el nivel. true si se aceptó.
    bool RunVolumeDialog(HWND Owner, Audio::FAudioMixSettings& InOutMix, const std::function<void(const Audio::FAudioMixSettings&)>& Apply,
                         const std::function<void(Audio::EAudioGroup)>& Listen, HFONT Font);
}
