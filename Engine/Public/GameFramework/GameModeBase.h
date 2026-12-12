// GameModeBase.h — AGameModeBase (las reglas de la partida) y APlayerStart (dónde aparece un jugador).
//
// QUIÉN CREA QUÉ (como en Unreal, simplificado a un jugador local y sin red):
//
//   UWorld::BeginPlay
//     └─ crea el GameMode (si se indicó su clase con UWorld::SetGameModeClass) y llama a StartPlay:
//          InitGame   → crea el GameState (estado que todos pueden consultar).
//          Login      → crea el PlayerController, su PlayerState y su HUD.
//          PostLogin  → RestartPlayer: crea el pawn por defecto en un APlayerStart y lo posee.
//     └─ después, BeginPlay de TODOS los actores (también los recién creados), así que el
//        BeginPlay de cualquier actor ya encuentra al jugador y a su pawn.
//
// Las clases se eligen con punteros a UClass (DefaultPawnClass...), no con plantillas: un juego
// deriva su GameMode y cambia esas clases en el constructor, o el editor las elegirá de una lista.
// Todo lo que crea el GameMode es transitorio (AActor::IsTransient): no se guarda con el nivel.
#pragma once

#include "GameFramework/Actor.h"

namespace Faro
{
    class AController;
    class AGameStateBase;
    class APawn;
    class APlayerController;

    class APlayerStart : public AActor
    {
        FARO_CLASS(APlayerStart, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "APlayerStart", "inicio de jugador"),
                           FARO_TEXT("Tipos", "APlayerStart.Description", "Lugar y orientación en que aparece el jugador al empezar."))
    public:
        APlayerStart();
        FARO_PROPERTY("Inicio", FName, PlayerStartTag,
                      .Tooltip(FARO_TEXT("PlayerStart", "PlayerStartTag.Tooltip", "Etiqueta opcional para elegir este inicio por nombre.")));
    };

    class AGameModeBase : public AActor
    {
        FARO_CLASS(AGameModeBase, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AGameModeBase", "modo de juego"),
                           FARO_TEXT("Tipos", "AGameModeBase.Description",
                                     "Reglas de la partida: qué jugador, pawn, estado y HUD se crean y dónde aparece el jugador."))
    public:
        AGameModeBase();

        // Clases que se crean (deben derivar de la clase indicada; si no, se usa la base).
        const UClass* GameStateClass = nullptr;        // AGameStateBase
        const UClass* PlayerControllerClass = nullptr; // APlayerController
        const UClass* PlayerStateClass = nullptr;      // APlayerState
        const UClass* HUDClass = nullptr;              // AHUD
        const UClass* DefaultPawnClass = nullptr;      // APawn (por defecto ACharacter); nullptr = sin pawn

        // Lo llama UWorld::BeginPlay (ver la cabecera). Crea el jugador local.
        virtual void StartPlay();
        [[nodiscard]] bool HasMatchStarted() const noexcept { return bMatchStarted; }

        virtual void InitGame();
        // Crea el controlador del jugador, su estado y su HUD (sin pawn todavía).
        virtual APlayerController* Login(FName PlayerName);
        virtual void PostLogin(APlayerController* NewPlayer);
        // Crea un pawn nuevo para el controlador (destruye el anterior si lo tenía) y lo posee.
        virtual APawn* RestartPlayer(AController* NewPlayer);
        // Primer APlayerStart del mundo (o nullptr: se aparece en el origen).
        [[nodiscard]] virtual AActor* FindPlayerStart(AController* Player) const;

        [[nodiscard]] AGameStateBase* GetGameState() const noexcept { return GameState; }
        [[nodiscard]] int32 GetNumPlayers() const noexcept { return static_cast<int32>(Players.size()); }
        [[nodiscard]] const TArray<APlayerController*>& GetPlayers() const noexcept { return Players; }

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    private:
        // Clase válida o la base si Class es nulo o no deriva de Base.
        [[nodiscard]] static const UClass& ResolveClass(const UClass* Class, const UClass& Base);
        // Crea un actor transitorio del juego en el nivel persistente.
        AActor* SpawnGameActor(const UClass& Class, FName Name, const FVector3& Location = FVector3::Zero,
                               const FRotator& Rotation = FRotator::Zero);

        AGameStateBase* GameState = nullptr;
        TArray<APlayerController*> Players;
        bool bMatchStarted = false;
    };
}
