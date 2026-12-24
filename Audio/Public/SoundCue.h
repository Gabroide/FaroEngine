// SoundCue.h — Sound Cue: una receta para que un sonido no sea siempre igual.
//
// Oír diez veces seguidas el mismo paso cansa y suena a máquina. Un cue combina sonidos con cuatro piezas:
//   Sound        un sonido importado.
//   Random       elige uno de sus hijos al azar, sin repetir el anterior.
//   Pitch        cambia un poco el tono de su hijo, al azar entre dos límites.
//   Concatenate  sus hijos, uno detrás de otro.
// Se anidan en árbol. Evaluarlo da una lista de pasos ("este sonido, con este tono, y luego este otro") que
// el motor de audio reproduce: aquí no se toca el dispositivo, así que se puede probar con una semilla fija.
#pragma once

#include <vector>

#include "CoreTypes.h"
#include "Guid.h"
#include "String/Text.h"
#include "Reflection/Reflection.h"

namespace Faro::Audio
{
    // Los valores se guardan en disco: añadir al final, no reordenar.
    FARO_ENUM(ESoundCueNode, uint8, Sound, Random, Pitch, Concatenate);
    [[nodiscard]] FText GetSoundCueNodeDisplayName(ESoundCueNode Type);

    struct FSoundCueNode
    {
        ESoundCueNode Type = ESoundCueNode::Sound;
        FGuid Sound;                 // Sound
        float MinSemitones = -2.0f;  // Pitch: 12 semitonos = una octava
        float MaxSemitones = 2.0f;
        int32 VolumePercent = 100;   // de esta pieza y todo lo que contiene
        std::vector<FSoundCueNode> Children;

        bool operator==(const FSoundCueNode&) const = default;
    };

    struct FSoundCue
    {
        FSoundCueNode Root{.Type = ESoundCueNode::Random};

        static constexpr int32 MaxDepth = 16;
        static constexpr int32 MaxNodes = 256;
        static constexpr float MaxSemitones = 24.0f;

        [[nodiscard]] bool Validate(FString& OutError) const;
        // Sonidos que usa, sin repetir.
        [[nodiscard]] std::vector<FGuid> GetSounds() const;

        bool operator==(const FSoundCue&) const = default;
    };

    // Un hijo, Sound ninguno; los demás, los que haga falta.
    [[nodiscard]] int32 GetMaxChildren(ESoundCueNode Type) noexcept;

    struct FSoundCueStep
    {
        FGuid Sound;
        float Pitch = 1.0f; // 2 = una octava más agudo
        float Volume = 1.0f;
    };

    // Azar y memoria de un cue que se repite. Cada componente tiene la suya.
    struct FSoundCueState
    {
        uint32 Seed = 0x9E3779B9u;
        std::vector<int32> LastChoices; // por pieza, en el orden del árbol

        // Uniforme en [0, 1).
        [[nodiscard]] float NextRandom() noexcept;
    };

    // Vacío si no hay ningún sonido que tocar.
    [[nodiscard]] std::vector<FSoundCueStep> EvaluateCue(const FSoundCue& Cue, FSoundCueState& State);
}
