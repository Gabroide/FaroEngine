// SoundCueModel.h — editar el árbol de un Sound Cue y contarlo con palabras (etapa 10). Sin ventanas: se prueba.
#pragma once

#include <functional>
#include <optional>

#include "Containers/Array.h"
#include "SoundCue.h"

namespace Faro::Editor
{
    // Qué hijo tomar en cada nivel desde la raíz. Vacío = la raíz.
    using FCuePath = TArray<int32>;
    // Nombre visible de un sonido; vacío si ya no existe.
    using FSoundNameLookup = std::function<FString(const FGuid& Id)>;

    // nullptr si la ruta no lleva a ninguna pieza.
    [[nodiscard]] Audio::FSoundCueNode* FindCueNode(Audio::FSoundCue& Cue, const FCuePath& Path);

    // Mete Node dentro de la pieza elegida, al final; si no cabe (un sonido, o un tono que ya tiene su
    // pieza), justo detrás de ella. Devuelve dónde ha quedado, o nada si no cabe en ningún sitio. OutError
    // solo se rellena si el cue entero se pasaría de piezas o de niveles.
    [[nodiscard]] std::optional<FCuePath> AddCueNode(Audio::FSoundCue& Cue, const FCuePath& Selected, Audio::FSoundCueNode Node,
                                                     FString* OutError = nullptr);
    // La raíz no se quita. Con todo lo que contiene.
    bool RemoveCueNode(Audio::FSoundCue& Cue, const FCuePath& Path);
    // Delta -1 = antes, 1 = después, dentro de su grupo. Path sigue a la pieza.
    bool MoveCueNode(Audio::FSoundCue& Cue, FCuePath& Path, int32 Delta);
    // Un tono solo puede tener una pieza: si hay más, no se puede convertir.
    bool ChangeCueNodeType(Audio::FSoundCue& Cue, const FCuePath& Path, Audio::ESoundCueNode Type);

    // Con el signo menos de verdad: el guion no todos los lectores lo leen.
    [[nodiscard]] FString FormatSemitones(float Value);
    // Texto de la fila: "Tono, de −2 a 2 semitonos, volumen 80 por ciento".
    [[nodiscard]] FString DescribeCueNode(const Audio::FSoundCueNode& Node, const FSoundNameLookup& Names);
    // Todo el cue en una frase: "Elige al azar entre 3: Paso1; Paso2; Paso3."
    [[nodiscard]] FString DescribeCue(const Audio::FSoundCue& Cue, const FSoundNameLookup& Names);
}
