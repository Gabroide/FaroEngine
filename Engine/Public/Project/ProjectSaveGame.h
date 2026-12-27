// ProjectSaveGame.h — lo que se guarda de una partida de las plantillas (etapa 15A). La hace y la aplica FProjectGame.
#pragma once

#include "Containers/Array.h"
#include "Math/Vector3.h"
#include "SaveGame/SaveGame.h"

namespace Faro
{
    class UProjectSaveGame : public USaveGame
    {
        FARO_CLASS(UProjectSaveGame, USaveGame)
    public:
        // Los nombres de las balizas, en su orden. Si el nivel ya no tiene las mismas, la partida no se puede seguir.
        FARO_PROPERTY("Partida", TArray<FString>, GoalLabels);
        FARO_PROPERTY("Partida", int32, ReachedGoals) = 0;
        FARO_PROPERTY("Partida", FVector3, Location);
        FARO_PROPERTY("Partida", FVector3, Checkpoint); // adónde se vuelve al caerse
        FARO_PROPERTY("Partida", float, Yaw) = 0.0f;    // hacia dónde se mira, en grados
        FARO_PROPERTY("Partida", float, Pitch) = 0.0f;
        FARO_PROPERTY("Partida", int32, Facing) = 1;    // en la vista de lado: 1, derecha; -1, izquierda
        FARO_PROPERTY("Partida", float, PlayedSeconds) = 0.0f;
    };
}
