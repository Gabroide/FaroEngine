// SoundCueDialog.h — editar un Sound Cue (etapa 10).
//
// Un árbol nativo con las piezas y, debajo, los valores de la elegida. No es un grafo con cables: el orden y
// el sangrado del árbol dicen lo mismo, y un árbol se lee y se recorre con cualquier lector de pantalla.
#pragma once

#include <windows.h>

#include <optional>

#include "Sound/SoundCueModel.h"

namespace Faro::Editor
{
    struct FSoundCueDialogDesc
    {
        FString Name;
        FSoundNameLookup GetSoundName;
        // Pide un sonido; nada si se canceló.
        std::function<std::optional<FGuid>(HWND Owner)> PickSound;
        // Lo reproduce o, si ya sonaba, lo para. Lo que haya que decir, o vacío.
        std::function<FString(const Audio::FSoundCue& Cue)> Listen;
    };

    // true si se aceptó y algo ha cambiado.
    bool RunSoundCueDialog(HWND Owner, const FSoundCueDialogDesc& Desc, Audio::FSoundCue& InOutCue, HFONT Font);
}
