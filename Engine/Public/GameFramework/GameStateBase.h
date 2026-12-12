// GameStateBase.h — AGameStateBase y APlayerState: el estado de la partida y el de cada jugador.
//
// Por qué separados del GameMode y del controlador: en Unreal el GameMode solo existe en el
// servidor y los estados se replican a todos. Aquí no hay red, pero se conserva la separación
// porque ordena el código: las REGLAS (GameMode) deciden; el ESTADO (GameState, PlayerState) es lo
// que cualquiera puede leer (el HUD, el lector de pantalla, la interfaz) sin poder cambiar reglas.
// El PlayerState sobrevive a la muerte del pawn (guarda nombre y puntuación).
#pragma once

#include "GameFramework/Actor.h"

namespace Faro
{
    class APlayerState;

    class AGameStateBase : public AActor
    {
        FARO_CLASS(AGameStateBase, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AGameStateBase", "estado de la partida"),
                           FARO_TEXT("Tipos", "AGameStateBase.Description", "Datos de la partida que todos pueden consultar: jugadores y tiempo."))
    public:
        AGameStateBase();

        [[nodiscard]] const TArray<APlayerState*>& GetPlayerArray() const noexcept { return PlayerArray; }
        void AddPlayerState(APlayerState* PlayerState);
        void RemovePlayerState(APlayerState* PlayerState);

        // Segundos de juego desde BeginPlay (no avanza si el mundo no hace tick, por ejemplo en pausa).
        [[nodiscard]] double GetElapsedTime() const noexcept { return ElapsedTime; }

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    protected:
        void Tick(float DeltaSeconds) override;

    private:
        TArray<APlayerState*> PlayerArray;
        double ElapsedTime = 0.0;
    };

    class APlayerState : public AActor
    {
        FARO_CLASS(APlayerState, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "APlayerState", "estado del jugador"),
                           FARO_TEXT("Tipos", "APlayerState.Description", "Nombre, número y puntuación de un jugador; sobrevive a su pawn."))
    public:
        APlayerState();

        FARO_PROPERTY("Jugador", FString, PlayerName,
                      .Tooltip(FARO_TEXT("PlayerState", "PlayerName.Tooltip", "Nombre del jugador, para mostrar y anunciar.")));
        FARO_PROPERTY("Jugador", int32, PlayerId, .Tooltip(FARO_TEXT("PlayerState", "PlayerId.Tooltip", "Número del jugador, desde 1."))) = 0;
        FARO_PROPERTY("Jugador", float, Score, .Tooltip(FARO_TEXT("PlayerState", "Score.Tooltip", "Puntuación."))) = 0.0f;
    };
}
