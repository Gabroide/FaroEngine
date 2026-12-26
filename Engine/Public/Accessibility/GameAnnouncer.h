// GameAnnouncer.h — lo que usa un juego para contar con palabras lo que pasa (12B).
//
//     AnnounceToPlayer(FARO_TEXT("MiJuego", "Puerta", "Se abre la puerta norte.").ToString());
//     AnnounceToPlayer(Aviso, {.Importance = EGameAnnounceImportance::Essential, .bInterrupt = true});
//
// El juego no elige cómo suena: quien lo ejecuta (el Runtime) lo manda al lector de pantalla o al narrador integrado,
// según la verbosidad que quiera el jugador. Engine no depende de AccessibilityKit: solo conoce este enganche.
// Desde un grafo: el nodo AnnounceToPlayer de cualquier actor.
//
// Qué anunciar: lo que quien ve la pantalla sabe sin que se lo digan (alguien se acerca, una puerta se abre), no lo que
// ya suena. Una frase corta y completa. Solo desde el hilo del juego.
#pragma once

#include <functional>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro
{
    enum class EGameAnnounceImportance : uint8
    {
        Essential, // sin saberlo no se puede jugar: se dice siempre
        Normal,
        Detail, // ambiente: solo con verbosidad detallada
    };

    struct FGameAnnounceOptions
    {
        EGameAnnounceImportance Importance = EGameAnnounceImportance::Normal;
        // Se dice ya y sustituye a lo que quede por decir. Para peligros, no para todo.
        bool bInterrupt = false;
    };

    using FGameAnnounceHandler = std::function<void(const FString& Text, const FGameAnnounceOptions& Options)>;

    // Lo pone quien ejecuta el juego; vacío para quitarlo antes de destruir lo que use.
    void SetGameAnnounceHandler(FGameAnnounceHandler Handler);

    // Sin nadie que lo atienda (las pruebas, el editor) queda en el registro. Un texto vacío no hace nada.
    void AnnounceToPlayer(const FString& Text, const FGameAnnounceOptions& Options = {});
}
