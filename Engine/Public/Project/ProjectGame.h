// ProjectGame.h — una partida de un proyecto (etapa 14A): carga su nivel y aplica sus reglas.
//
// Sin ventanas ni teclado: recibe un FInputMapper y devuelve frases. El Runtime la muestra y la dice en voz alta, y las
// pruebas la juegan de principio a fin.
//
// ACCESIBILIDAD: todo lo que pasa se dice. Llegar a una baliza, cuál es la siguiente y hacia dónde, chocar y con qué, un
// foso antes de pisarlo, caerse y dónde se vuelve. F7 (BuildStatusText) y F8 (DescribeSurroundings) contestan en cualquier momento.
#pragma once

#include <functional>
#include <string_view>

#include "Accessibility/GameAccessibilitySettings.h"
#include "Containers/Array.h"
#include "Delegate.h"
#include "Math/Vector3.h"
#include "Project/ProjectActors.h"

namespace Faro
{
    class ACharacter;
    class APlayerController;
    class FInputMapper;
    class FJsonValue;
    class UWorld;

    enum class EGameCue : uint8
    {
        None,
        Warning,
        Success,
        Info
    };

    class FProjectGame
    {
    public:
        // Un aviso solo sustituye a los pendientes de su mismo grupo.
        using FAnnounceFunction = std::function<void(const FString& Message, EGameCue Cue, const char* Group)>;

        FProjectGame() = default;
        ~FProjectGame() { Shutdown(); }
        FProjectGame(const FProjectGame&) = delete;
        FProjectGame& operator=(const FProjectGame&) = delete;

        // El mapeador debe vivir más que la partida. Si falla, OutError es una frase para leer en voz alta.
        bool Start(std::string_view LevelPath, const FInputMapper& Mapper, FAnnounceFunction InAnnounce, FString& OutError);
        // Lo mismo con un nivel que ya está en memoria (14B): así el editor juega una copia de lo que hay, aunque no se haya guardado.
        bool Start(const FJsonValue& Level, const FInputMapper& Mapper, FAnnounceFunction InAnnounce, FString& OutError);
        void Shutdown();
        // RealSeconds: tiempo de verdad. El del juego va más despacio si el jugador lo ha pedido en las opciones.
        void Tick(float RealSeconds);

        void SetAccessibility(const FGameAccessibilitySettings& Settings) { Accessibility = Settings; }

        [[nodiscard]] UWorld* GetWorld() const noexcept { return World; }
        [[nodiscard]] APlayerController* GetPlayer() const;
        [[nodiscard]] ACharacter* GetCharacter() const;
        [[nodiscard]] EGameView GetView() const noexcept { return View; }
        [[nodiscard]] bool HasGroundPlane() const noexcept { return bGroundPlane; }
        [[nodiscard]] float GetWalkableHalfExtent() const noexcept { return WalkableHalfExtent; }

        [[nodiscard]] int32 GetGoalCount() const noexcept { return static_cast<int32>(Goals.size()); }
        [[nodiscard]] int32 GetReachedCount() const noexcept { return NextGoal; }
        [[nodiscard]] bool IsComplete() const noexcept { return !Goals.empty() && NextGoal == GetGoalCount(); }

        // bLive: con posición y distancias, que cambian sin parar. Si no, solo lo que cambia por eventos.
        [[nodiscard]] FString BuildStatusText(bool bLive) const;
        [[nodiscard]] FString DescribeSurroundings() const;
        // Lo que se dijo al empezar, para poder repetirlo.
        [[nodiscard]] const FString& GetIntroText() const noexcept { return IntroText; }
        [[nodiscard]] const FString& GetLastMessage() const noexcept { return LastMessage; }

        // --- Guardar y cargar (15A) -----------------------------------------------------------------
        // La única ranura de los juegos de las plantillas.
        static constexpr const char* QuickSlot = "rapida";
        // Los dos dicen el resultado, también si no se puede y por qué. Se guardan las balizas alcanzadas, el sitio y
        // hacia dónde se mira; no lo que se haya empujado.
        bool SaveToSlot(std::string_view Slot = QuickSlot);
        bool LoadFromSlot(std::string_view Slot = QuickSlot);
        [[nodiscard]] double GetPlayedSeconds() const noexcept { return Time; }

        // Cuando cambia lo que dice BuildStatusText(false).
        TMulticastDelegate<> OnStatusChanged;

    private:
        struct FGoal
        {
            TWeakObjectPtr<AGoalPoint> Actor;
            FString Label;
            FVector3 Location;
            float Radius = 0.0f;
        };

        bool StartWith(const std::function<bool(UWorld&)>& Load, const FInputMapper& Mapper, FAnnounceFunction InAnnounce, FString& OutError);
        void ApplyRules(const ALevelRules* Rules);
        void BindEvents();
        void ApplyAimAssist(float DeltaSeconds);
        void CheckEdges();
        void CheckEdgeStop();
        void CheckFall();
        void CheckGoals();
        [[nodiscard]] FString DescribeNextGoal() const; // «meta, a la derecha, a 5 metros»
        [[nodiscard]] FString RestoreFrom(const class UProjectSaveGame& Save); // vacío si ha ido bien
        void Say(const FString& Message, EGameCue Cue, const char* Group);

        UWorld* World = nullptr;
        const FInputMapper* Mapper = nullptr;
        FAnnounceFunction Announce;
        FGameAccessibilitySettings Accessibility;
        TArray<FGoal> Goals;
        int32 NextGoal = 0;
        EGameView View = EGameView::ThirdPerson;
        bool bGroundPlane = true;
        bool bStopAtEdges = true;
        float WalkableHalfExtent = 0.0f;
        float FallHeight = 0.0f;
        FString IntroText;
        FString WinText;
        FVector3 Checkpoint;
        float SideLine = 0.0f; // la X de la que no se sale en la vista de lado
        int32 WarnedEdge = 0;
        bool bPushingEdge = false;
        double Time = 0.0;
        double LastWallWarning = -100.0;
        bool bIntroPending = true;
        FString LastMessage;
    };
}
