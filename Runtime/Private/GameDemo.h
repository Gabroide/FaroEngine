// GameDemo.h — nivel de prueba de la etapa 05C dentro del Runtime: un personaje en tercera
// persona (ACharacter) controlado con teclado, ratón o mando a través del Input Mapping de 02B
// (FInputDemo), en una explanada con cuatro balizas que sirven de referencia.
//
// El nivel se construye en código (todavía no hay editor de niveles):
//  - Un APlayerStart en el origen mirando al norte (+X).
//  - Cuatro balizas (faros de 2,75 m) a 10 m en los puntos cardinales: Norte (+X), Este (+Y),
//    Sur (−X) y Oeste (−Y). El personaje mide 1,8 m: se distingue por la forma,
//    el tamaño y porque se mueve, no solo por el color.
//  - El personaje (13A) es una malla con esqueleto. Una máquina de estados (13B) elige si espera, anda, corre
//    o salta según su movimiento, y cada pie suena al apoyarse: de oído se sabe si se avanza y a qué ritmo.
//  - Obstáculos (09C): al noreste, una escalera, una plataforma y una rampa; al suroeste, una pared; al
//    sureste, una zona que avisa al entrar y al salir. Las balizas también cierran el paso.
//  - Efectos (13C): al noroeste, un brasero encendido y un yunque que suelta chispas. Cierran el paso y el sonar los
//    nombra: que hay fuego no se sabe solo por verlo.
//  - Sonido (10): cada baliza pita desde su sitio, con un tono propio, y suena una música de fondo suave.
//  - Un área caminable de 30 × 30 m con borde invisible.
//
// ACCESIBILIDAD (para jugar sin ver la pantalla):
//  - Agacharse, levantarse, chocar con el borde, centrar la cámara y llegar junto a una baliza se
//    anuncian (con señal sonora en el borde: es un aviso, no solo un texto).
//  - Los avisos de borde y baliza se espacian (como mucho uno cada 2 s).
//  - F7, LB del mando o el menú de la ventana leen el estado: posición, estado del personaje y la baliza más
//    cercana con su distancia y dirección RELATIVA a la cámara ("delante a la izquierda").
//  - F8, la cruceta arriba o el menú dicen qué hay alrededor (USonarComponent): paredes, escalones, rampas,
//    con distancia y dirección. Al chocar se dice con qué.
//  - El mismo texto está en la franja de estado y en la descripción UIA de la ventana.
//  - F5 (o Start) pausa también el juego, no solo las animaciones.
//  - Solo ratón: el menú de la ventana (clic en el icono) tiene "Leer estado", "Centrar la cámara"
//    y "Mirar con el ratón", que lo desactiva (temblor, o para llegar al menú sin girar la vista).
//  - Con "reducir animaciones" el brazo de la cámara no tiene retardo (sigue al personaje sin
//    deslizarse), lo que reduce el mareo.
#pragma once

#include <functional>
#include <memory>

#include "Accessibility/GameAccessibilitySettings.h"
#include "Containers/Array.h"
#include "Delegate.h"
#include "Math/Vector3.h"
#include "ParticleRenderer.h"
#include "String/FaroString.h"

namespace Faro
{
    class FInputDemo;
    class FWindow;
    class UWorld;
    class APlayerController;
    class ACharacter;
    class USequenceComponent;
    class USkeletalMeshComponent;
    struct FLevelSequence;
    struct FAnimStateMachine;
    struct FParticleSystem;
    namespace Renderer
    {
        class FMeshScene;
    }

    class FGameDemo
    {
    public:
        enum class ECue : uint8
        {
            None,
            Warning,
            Success,
            Info
        };
        // Grupo: un aviso solo sustituye a los pendientes de su mismo grupo. Así, chocar mientras se anda no
        // borra la respuesta que el jugador acaba de pedir.
        using FAnnounceFunction = std::function<void(const FString& Message, ECue Cue, const char* Group)>;

        FGameDemo() = default;
        ~FGameDemo();
        FGameDemo(const FGameDemo&) = delete;
        FGameDemo& operator=(const FGameDemo&) = delete;

        bool Initialize(FWindow& Window, const FInputDemo& Input, FAnnounceFunction InAnnounce);
        void Shutdown();

        // Una vez por fotograma, después de leer la entrada. Paused: F5 (el mundo no avanza).
        void Tick(double DeltaSeconds, bool bPaused);
        // Pasa la cámara del personaje y las mallas del mundo a la escena 3D. Devuelve las partículas, que dibuja el viewport.
        [[nodiscard]] TArray<Renderer::FParticleSprite> UpdateScene(Renderer::FMeshScene& Scene) const;

        // Prepara en la escena los obstáculos y el personaje animado. Después de Initialize.
        void LoadMeshes(Renderer::FMeshScene& Scene);
        // false = no se pudo cargar o dibujar, y el personaje sigue siendo un faro pequeño. Hay que decirlo: quien
        // no ve la pantalla no tiene otra forma de saberlo.
        [[nodiscard]] bool HasAnimatedBody() const { return GetBody() != nullptr; }
        // Malla de las balizas (08B): Key es la clave con la que está en la escena y Bottom, la Z más baja de
        // la malla, para que se apoyen en el suelo.
        void SetBeaconMesh(const FString& Key, float Bottom);
        // Cambia la música de fondo por un sonido o un Sound Cue del contenido cocinado. false si no se puede.
        bool SetMusic(const FString& Path);
        // Cambia la máquina de estados del personaje (13B). Falso, y el motivo, si no vale para su malla.
        bool SetStateMachine(std::shared_ptr<const FAnimStateMachine> Machine, FString& OutError);

        // Cambia el fuego del brasero por otro efecto (13C).
        bool SetEffect(std::shared_ptr<const FParticleSystem> Effect);

        // Una cinemática (13D), que empieza en el siguiente fotograma. Nula: la de ejemplo. Sus pistas encuentran los actores de
        // este nivel por su nombre interno (Brasero, Plataforma, CameraActor_1, CameraActor_2...). Falso si no hay nivel.
        bool PlayCinematic(std::shared_ptr<const FLevelSequence> Sequence);

        // Texto del estado. bLive = true (franja y F7): con posición, velocidad y baliza más cercana,
        // que cambian sin parar. false (descripción UIA): solo lo que cambia por eventos (agachado,
        // junto a una baliza), para que la descripción nunca quede desfasada ni cambie continuamente.
        [[nodiscard]] FString BuildStatusText(bool bLive = true) const;
        void AnnounceStatus();
        // Lo último anunciado, para mostrarlo en la franja: quien no usa lector también tiene que enterarse.
        // Vacío si no ha habido nada.
        [[nodiscard]] const FString& GetLastMessage() const noexcept { return LastMessage; }
        void AnnounceSonar();
        void CenterView();
        void ToggleMouseLook();
        // Para el menú (12A), que ya dice él el cambio.
        void SetMouseLookEnabled(bool bEnabled);
        // Velocidad, cámara y ayuda de puntería (12D).
        void SetAccessibility(const FGameAccessibilitySettings& Settings) { Accessibility = Settings; }
        [[nodiscard]] bool IsMouseLookEnabled() const;
        [[nodiscard]] int32 GetBeaconCount() const noexcept { return static_cast<int32>(Beacons.size()); }
        [[nodiscard]] int32 GetVisitedBeaconCount() const;

        // Se emite cuando cambia algo que dice BuildStatusText de forma relevante (estado del
        // personaje o baliza cercana), nunca por tiempo: la descripción UIA no debe cambiar sin parar.
        TMulticastDelegate<> OnStatusChanged;

    private:
        [[nodiscard]] USequenceComponent* GetCinematic() const;
        struct FBeacon
        {
            FString Name;
            FVector3 Location;
            float ToneFrequency = 880.0f; // distinta en cada una: se reconocen sin ir hasta ellas
            bool bVisited = false;
        };

        void BuildLevel();
        void BuildObstacles();
        void BuildMusic();
        void BuildCinematic();
        void BindCharacterEvents();
        void CheckBeaconProximity();
        void ApplyAimAssist(float DeltaSeconds);
        bool BuildCharacterMesh(Renderer::FMeshScene& Scene, FString& OutError);
        // La animación la elige UAnimationComponent; aquí solo se pasa a palabras.
        void UpdateStatusFromAnimation();
        [[nodiscard]] USkeletalMeshComponent* GetBody() const; // nulo si su malla no se pudo leer
        void Announce(const FString& Message, ECue Cue = ECue::None, const char* Group = "Faro.Juego");
        [[nodiscard]] ACharacter* GetCharacter() const;
        [[nodiscard]] APlayerController* GetPlayer() const;
        [[nodiscard]] FString DescribeNearestBeacon() const;

        const FInputDemo* Input = nullptr;
        FGameAccessibilitySettings Accessibility;
        UWorld* World = nullptr;
        FAnnounceFunction AnnounceFunction;
        TArray<FBeacon> Beacons;
        int32 NearBeacon = -1; // índice de la baliza junto a la que está el personaje, o -1
        // Tiempo de juego y del último aviso de borde o baliza: los avisos repetidos se espacian
        // (rozar el borde en zigzag no debe llenar la cola del lector de señales y frases).
        double GameTime = 0.0;
        double LastProximityWarning = -100.0;
        double LastWallWarning = -100.0;
        bool bInRestArea = false;
        bool bCinematicPending = false;
        FString LastMessage;
    };
}
