// Controller.h — AController (la "voluntad" que mueve un pawn) y APlayerController (la de un
// jugador humano: lee la entrada del Input Mapping de la etapa 02B).
//
// POSESIÓN: Possess(Pawn) suelta el pawn anterior (si había) y toma el nuevo; un pawn solo tiene un
// controlador, así que si otro lo controlaba, lo suelta primero. Ambos lados reciben su aviso
// (OnPossess / PossessedBy) para que el código de juego reaccione (por ejemplo, cambiar la cámara).
//
// ENTRADA DEL JUGADOR (APlayerController): el controlador NO posee el FInputMapper: lo crea quien
// conoce el dispositivo (el Runtime, el editor en modo juego o una prueba) y se lo presta con
// SetInputMapper. En cada tick (grupo PrePhysics, antes de mover nada) consulta el valor de estas
// acciones por su nombre:
//    Mover     (2D)  X = derecha, Y = delante, relativo a la cámara.
//    Mirar     (2D)  incremento de este fotograma (ratón): grados = valor · MouseSensitivity.
//    Girar     (2D)  velocidad (palanca o teclas): grados/s = valor · LookRate.
//    Saltar, Agacharse, CentrarCamara (digitales).
// Mirar y Girar van separados porque el ratón da un DESPLAZAMIENTO (no depende del tiempo de
// fotograma) y la palanca una VELOCIDAD (sí depende): sumarlos en una sola acción haría que el
// ratón fuera más lento a 144 FPS que a 30.
// Se consulta el estado en vez de suscribirse a los delegados de la acción: así no hay que
// desuscribirse si el mapper o el controlador desaparecen antes, y "mantener -> conmutar" (02B)
// funciona sin hacer nada, porque ya se refleja en el estado activo de la acción.
#pragma once

#include "Components/CameraComponent.h"
#include "Delegate.h"
#include "GameFramework/Actor.h"
#include "Object/WeakObjectPtr.h"
#include "PropertyUnits.h"

namespace Faro
{
    class APawn;
    class APlayerState;
    class AHUD;
    class FInputMapper;

    class AController : public AActor
    {
        FARO_CLASS(AController, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AController", "controlador"),
                           FARO_TEXT("Tipos", "AController.Description",
                                     "Decide qué hace un pawn: lo maneja un jugador o una inteligencia artificial."))
    public:
        AController();

        FARO_PROPERTY("Control", float, MinPitch,
                      .Units(PropertyUnits::Degrees())
                      .Range(-89.0, 0.0).Tooltip(FARO_TEXT("Controller", "MinPitch.Tooltip", "Inclinación mínima de la vista, en grados (mirar abajo)."))) =
            -70.0f;
        FARO_PROPERTY("Control", float, MaxPitch,
                      .Units(PropertyUnits::Degrees())
                      .Range(0.0, 89.0).Tooltip(FARO_TEXT("Controller", "MaxPitch.Tooltip", "Inclinación máxima de la vista, en grados (mirar arriba)."))) =
            50.0f;

        void Possess(APawn* InPawn);
        void UnPossess();
        [[nodiscard]] APawn* GetPawn() const noexcept { return Pawn; }

        [[nodiscard]] APlayerState* GetPlayerState() const noexcept { return PlayerState; }
        void SetPlayerState(APlayerState* InPlayerState) noexcept { PlayerState = InPlayerState; }

        // Hacia dónde mira (independiente del cuerpo). La inclinación se limita a [MinPitch, MaxPitch]
        // y el giro se mantiene en (-180, 180].
        [[nodiscard]] const FRotator& GetControlRotation() const noexcept { return ControlRotation; }
        void SetControlRotation(const FRotator& NewRotation);
        void AddYawInput(float Degrees);
        void AddPitchInput(float Degrees);

        // Se emite tras cada cambio de pawn (nullptr al soltarlo).
        TMulticastDelegate<APawn*> OnPossessedPawnChanged;

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    protected:
        virtual void OnPossess(APawn* InPawn);
        virtual void OnUnPossess();
        void EndPlay(EEndPlayReason Reason) override;

    private:
        APawn* Pawn = nullptr;
        APlayerState* PlayerState = nullptr;
        FRotator ControlRotation;
    };

    class APlayerController : public AController
    {
        FARO_CLASS(APlayerController, AController)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "APlayerController", "controlador de jugador"),
                           FARO_TEXT("Tipos", "APlayerController.Description",
                                     "Convierte la entrada de teclado, ratón y mando de un jugador en órdenes para su pawn."))
    public:
        APlayerController();

        // --- Opciones de la vista (se exponen para la futura pantalla de opciones, 12D) --------
        FARO_PROPERTY("Entrada", float, MouseSensitivity,
                      .Step(0.05)
                      .Range(0.05, 10.0).Tooltip(FARO_TEXT("Controller", "MouseSensitivity.Tooltip", "Grados por unidad de la acción Mirar (ratón)."))) =
            1.5f;
        FARO_PROPERTY("Entrada", float, LookYawRate,
                      .Units(PropertyUnits::DegreesPerSecond()).Step(10)
                      .Range(10.0, 720.0).Tooltip(FARO_TEXT("Controller", "LookYawRate.Tooltip", "Giro horizontal con palanca o teclas, en grados por segundo."))) =
            120.0f;
        FARO_PROPERTY("Entrada", float, LookPitchRate,
                      .Units(PropertyUnits::DegreesPerSecond()).Step(10)
                      .Range(10.0, 720.0).Tooltip(FARO_TEXT("Controller", "LookPitchRate.Tooltip", "Giro vertical con palanca o teclas, en grados por segundo."))) =
            80.0f;
        FARO_PROPERTY("Entrada", bool, bInvertLookY,
                      .Tooltip(FARO_TEXT("Controller", "bInvertLookY.Tooltip", "Invierte el eje vertical de la vista (estilo avión)."))) = false;
        // Mirar con el ratón se puede apagar: el ratón gira la vista siempre que se mueve (también al
        // ir a la barra de título o al menú) y un temblor de la mano la haría girar sin parar.
        FARO_PROPERTY("Entrada", bool, bMouseLookEnabled,
                      .Tooltip(FARO_TEXT("Controller", "bMouseLookEnabled.Tooltip", "Si es falso, mover el ratón no gira la vista."))) = true;
        // Zona muerta por fotograma de la acción Mirar (unidades de la acción): filtra temblores pequeños.
        FARO_PROPERTY("Entrada", float, MouseLookDeadZone,
                      .Step(0.05)
                      .Range(0.0, 5.0).Tooltip(FARO_TEXT("Controller", "MouseLookDeadZone.Tooltip",
                                                         "Movimiento mínimo del ratón por fotograma para girar la vista."))) = 0.15f;
        FARO_PROPERTY("Entrada", float, DefaultViewPitch,
                      .Units(PropertyUnits::Degrees())
                      .Range(-89.0, 89.0).Tooltip(FARO_TEXT("Controller", "DefaultViewPitch.Tooltip", "Inclinación al centrar la cámara, en grados."))) =
            -15.0f;

        // El mapper debe vivir mientras esté asignado (nullptr para quitarlo).
        void SetInputMapper(const FInputMapper* InMapper) noexcept { InputMapper = InMapper; }
        [[nodiscard]] const FInputMapper* GetInputMapper() const noexcept { return InputMapper; }
        // Sin entrada (por ejemplo, mientras se remapea una tecla, en pausa o con un menú abierto).
        // No cambia el estado del personaje (un agachado conmutado se conserva): al volver, se
        // compara con el estado de las acciones y solo se aplica lo que el jugador cambió.
        void SetInputEnabled(bool bEnabled);
        [[nodiscard]] bool IsInputEnabled() const noexcept { return bInputEnabled; }

        // Coloca la vista detrás del pawn con la inclinación por defecto.
        void CenterView();

        [[nodiscard]] AHUD* GetHUD() const noexcept { return HUD; }
        void SetHUD(AHUD* InHUD) noexcept { HUD = InHUD; }

        // Cámara desde la que ve este jugador: la de la cinemática si la hay; si no, la primera activa de su pawn (o nullptr).
        [[nodiscard]] UCameraComponent* GetViewCamera() const;
        // La pone una cinemática (13D); nullptr para devolver la vista. Mientras esté, la entrada no mueve al pawn.
        void SetCinematicCamera(UCameraComponent* Camera);
        [[nodiscard]] UCameraComponent* GetCinematicCamera() const;

        // Se emite al centrar la vista (para anunciarlo).
        TMulticastDelegate<> OnViewCentered;

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    protected:
        void Tick(float DeltaSeconds) override;
        void OnPossess(APawn* InPawn) override;
        // Aplica la entrada de este fotograma al pawn. Virtual: un juego puede añadir sus acciones.
        virtual void ProcessPlayerInput(float DeltaSeconds);

    private:
        const FInputMapper* InputMapper = nullptr;
        AHUD* HUD = nullptr;
        TWeakObjectPtr<UCameraComponent> CinematicCamera;
        bool bInputEnabled = true;
        bool bJumpWasActive = false;
        bool bCrouchWasActive = false;
        bool bCenterWasActive = false;
    };
}
