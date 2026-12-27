// PlaySession.h — una partida dentro del editor, sin ventanas (etapa 14B).
//
// Se juega siempre sobre una COPIA del nivel: el mundo del editor ni se toca ni se guarda, así que «volver a como estaba»
// no es una operación que pueda fallar, y vale también para lo que aún no se ha guardado.
//
//  - Jugar: hay jugador. Tiene las mismas reglas que en el Runtime (FProjectGame).
//  - Simular: no lo hay. La física y los actores corren y se mira desde fuera.
//
// CONTROL: quien juega puede devolver el teclado al editor sin parar la partida (Mayús+F1). El personaje entonces no
// recibe nada, pero el mundo sigue.
#pragma once

#include "Containers/Array.h"
#include "Object/WeakObjectPtr.h"
#include "Project/ProjectGame.h"

namespace Faro
{
    class FJsonValue;
}

namespace Faro::Editor
{
    enum class EPlayMode : uint8
    {
        Play,
        Simulate,
    };

    class FPlaySession
    {
    public:
        using FAnnounceFunction = FProjectGame::FAnnounceFunction;

        FPlaySession() = default;
        ~FPlaySession() { Stop(); }
        FPlaySession(const FPlaySession&) = delete;
        FPlaySession& operator=(const FPlaySession&) = delete;

        // Level: lo que da UWorld::SaveLevelToJson. El mapeador debe vivir más que la partida. Si falla, OutError es una
        // frase para leer en voz alta.
        bool Start(EPlayMode InMode, const FJsonValue& Level, const FInputMapper& Mapper, FAnnounceFunction Announce, FString& OutError);
        void Stop();
        [[nodiscard]] bool IsActive() const noexcept { return GetWorld() != nullptr; }
        [[nodiscard]] EPlayMode GetMode() const noexcept { return Mode; }

        void SetAccessibility(const FGameAccessibilitySettings& Settings);
        void Tick(float RealSeconds);

        void SetPaused(bool bInPaused);
        [[nodiscard]] bool IsPaused() const noexcept { return bPaused; }
        // Al simular nunca: no hay a quién controlar.
        void SetControl(bool bInControl);
        [[nodiscard]] bool HasControl() const noexcept { return bControl; }

        [[nodiscard]] UWorld* GetWorld() const noexcept { return Mode == EPlayMode::Play ? Game.GetWorld() : Simulated; }
        [[nodiscard]] const FProjectGame& GetGame() const noexcept { return Game; }
        [[nodiscard]] APlayerController* GetPlayer() const { return Mode == EPlayMode::Play ? Game.GetPlayer() : nullptr; }
        [[nodiscard]] bool HasGroundPlane() const noexcept { return bGroundPlane; }

        // «En pausa.», «El teclado es del juego.»: lo que cambia por órdenes.
        [[nodiscard]] FString DescribeState() const;
        // F7: al jugar, lo mismo que en el juego; al simular, qué se ha movido y cuánto.
        [[nodiscard]] FString DescribeStatus() const;
        // Partidas (15A): en su propia ranura, para no pisar la de quien juega el proyecto fuera del editor. Falso al simular.
        static constexpr const char* SaveSlot = "editor";
        bool SaveGame() { return Mode == EPlayMode::Play && Game.SaveToSlot(SaveSlot); }
        bool LoadGame() { return Mode == EPlayMode::Play && Game.LoadFromSlot(SaveSlot); }
        // F8. Al simular, dónde está cada actor.
        [[nodiscard]] FString DescribeSurroundings() const;
        // Al simular: qué actor con malla está más cerca de un punto, y a cuánto.
        [[nodiscard]] FString DescribeNearest(const FVector3& Point) const;

    private:
        struct FTracked
        {
            TWeakObjectPtr<AActor> Actor;
            FVector3 Start;
        };
        void UpdateInput() const;

        EPlayMode Mode = EPlayMode::Play;
        FProjectGame Game;
        UWorld* Simulated = nullptr;
        TArray<FTracked> Tracked; // al simular
        float GameSpeed = 1.0f;
        bool bPaused = false;
        bool bControl = false;
        bool bGroundPlane = true;
    };
}
