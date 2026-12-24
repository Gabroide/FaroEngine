// SoundPump.h — hace avanzar el motor de audio mientras algo suena (etapa 10).
#pragma once

namespace Faro::Editor
{
    // Hay que llamarla tras pedir un sonido. A partir de ahí la repite un temporizador de Windows hasta que
    // todo acaba: también con un menú o un diálogo abierto, cuando el bucle principal del editor no corre.
    void PumpAudio();
}
