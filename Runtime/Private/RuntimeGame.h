// RuntimeGame.h — lo que el Runtime necesita de una partida, sea el nivel de prueba (GameDemo) o un proyecto (14A).
//
// La ventana, el menú de pausa y la franja de estado hablan con esta clase y no saben cuál es. Aquí está también lo que
// las dos hacen igual: el cuerpo animado del personaje, pasar el mundo a la escena 3D y las órdenes del menú de la ventana.
#pragma once

#include <functional>

#include "Accessibility/GameAccessibilitySettings.h"
#include "Containers/Array.h"
#include "Delegate.h"
#include "ParticleRenderer.h"
#include "Project/ProjectGame.h" // EGameCue
#include "String/FaroString.h"

namespace Faro
{
    class ACharacter;
    class APlayerController;
    class FInputDemo;
    class FWindow;
    class UWorld;
    class USkeletalMeshComponent;
    namespace Renderer
    {
        class FMeshScene;
    }

    class FRuntimeGame
    {
    public:
        using ECue = EGameCue;
        // Grupo: un aviso solo sustituye a los pendientes de su mismo grupo. Así, chocar mientras se anda no
        // borra la respuesta que el jugador acaba de pedir.
        using FAnnounceFunction = std::function<void(const FString& Message, ECue Cue, const char* Group)>;

        FRuntimeGame() = default;
        virtual ~FRuntimeGame() = default;
        FRuntimeGame(const FRuntimeGame&) = delete;
        FRuntimeGame& operator=(const FRuntimeGame&) = delete;

        virtual bool Initialize(FWindow& Window, const FInputDemo& Input, FAnnounceFunction InAnnounce) = 0;
        virtual void Shutdown() = 0;
        // Una vez por fotograma, después de leer la entrada. Paused: F5 (el mundo no avanza).
        virtual void Tick(double DeltaSeconds, bool bPaused) = 0;
        // Prepara en la escena las mallas del nivel y el personaje animado. Después de Initialize.
        virtual void LoadMeshes(Renderer::FMeshScene& Scene) = 0;
        // Pasa la cámara del personaje y las mallas del mundo a la escena 3D. Devuelve las partículas, que dibuja el viewport.
        [[nodiscard]] TArray<Renderer::FParticleSprite> UpdateScene(Renderer::FMeshScene& Scene) const;
        // false = no se pudo cargar o dibujar, y el personaje sigue siendo un faro pequeño. Hay que decirlo: quien
        // no ve la pantalla no tiene otra forma de saberlo.
        [[nodiscard]] bool HasAnimatedBody() const { return GetBody() != nullptr; }

        // Qué se ve, para la franja y la descripción UIA.
        [[nodiscard]] virtual FString DescribeScene() const = 0;
        // Texto del estado. bLive = true (franja y F7): con posición, velocidad y baliza más cercana,
        // que cambian sin parar. false (descripción UIA): solo lo que cambia por eventos (agachado,
        // junto a una baliza), para que la descripción nunca quede desfasada ni cambie continuamente.
        [[nodiscard]] virtual FString BuildStatusText(bool bLive = true) const = 0;
        void AnnounceStatus();
        // Qué hay que hacer y con qué teclas, para releerlo en el menú de pausa. Vacío si no hay nada que contar.
        [[nodiscard]] virtual FString GetInstructions() const { return {}; }
        virtual void AnnounceSonar() = 0;
        // Lo último anunciado, para mostrarlo en la franja: quien no usa lector también tiene que enterarse.
        // Vacío si no ha habido nada.
        [[nodiscard]] const FString& GetLastMessage() const noexcept { return LastMessage; }
        [[nodiscard]] virtual int32 GetBeaconCount() const = 0;
        [[nodiscard]] virtual int32 GetVisitedBeaconCount() const = 0;

        void CenterView();
        void ToggleMouseLook();
        // Para el menú (12A), que ya dice él el cambio.
        void SetMouseLookEnabled(bool bEnabled);
        [[nodiscard]] bool IsMouseLookEnabled() const;
        // Velocidad, cámara y ayuda de puntería (12D).
        virtual void SetAccessibility(const FGameAccessibilitySettings& Settings) { Accessibility = Settings; }

        // Se emite cuando cambia algo que dice BuildStatusText de forma relevante (estado del
        // personaje o baliza cercana), nunca por tiempo: la descripción UIA no debe cambiar sin parar.
        TMulticastDelegate<> OnStatusChanged;

    protected:
        static constexpr const char* StepPath = "generado:paso";

        [[nodiscard]] virtual UWorld* GetWorld() const = 0;
        // Mitad del lado del suelo que se dibuja. 0: no hay suelo.
        [[nodiscard]] virtual float GetGroundHalfExtent() const = 0;
        [[nodiscard]] virtual bool IsFirstPerson() const { return false; }

        [[nodiscard]] ACharacter* GetCharacter() const;
        [[nodiscard]] APlayerController* GetPlayer() const;
        [[nodiscard]] USkeletalMeshComponent* GetBody() const; // nulo si su malla no se pudo leer
        void Announce(const FString& Message, ECue Cue = ECue::None, const char* Group = "Faro.Juego");
        // Las mismas órdenes en el menú de la ventana: así se hacen también solo con el ratón.
        void AddMenuCommands(FWindow& Window);
        // Preferencias del sistema y si el jugador tiene el control. false: en pausa, el mundo no avanza.
        bool BeginTick(bool bPaused);
        bool BuildCharacterMesh(Renderer::FMeshScene& Scene, FString& OutError);
        // La animación la elige UAnimationComponent; aquí solo se pasa a palabras.
        void UpdateStatusFromAnimation();

        const FInputDemo* Input = nullptr;
        FGameAccessibilitySettings Accessibility;
        FAnnounceFunction AnnounceFunction;
        FString LastMessage;
    };
}
