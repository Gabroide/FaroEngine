// SpringArmComponent.h — USpringArmComponent: un "palo" que mantiene a sus hijos a una distancia.
//
// Se usa para la cámara en tercera persona: el brazo sale del personaje hacia ATRÁS (eje -X) una
// longitud TargetArmLength, y lo que se engancha a él (normalmente un UCameraComponent) queda en
// el EXTREMO del brazo, mirando en la dirección del brazo:
//
//     origen = posición del brazo + TargetOffset (en ejes del mundo)
//     extremo = origen − delante · TargetArmLength + rotación · SocketOffset
//
// Retardo (lag): si se activa, el origen y la rotación del extremo persiguen a los deseados con
// una velocidad (CameraLagSpeed: fracción por segundo), y la cámara se mueve con suavidad en vez de
// pegada al personaje. Se calcula en TickComponent, por eso el brazo hace tick.
//
// ACCESIBILIDAD: el retardo es movimiento que el usuario no pidió y puede marear. Si el anfitrión
// (editor o Runtime) indica que el sistema pide reducir animaciones (SetReduceMotion), el retardo
// se ignora y la cámara va pegada. Pendiente para la etapa de física: comprobar colisiones para
// acortar el brazo cuando hay una pared detrás.
#pragma once

#include "Components/SceneComponent.h"
#include "PropertyUnits.h"

namespace Faro
{
    class USpringArmComponent : public USceneComponent
    {
        FARO_CLASS(USpringArmComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USpringArmComponent", "brazo de cámara"),
                           FARO_TEXT("Tipos", "USpringArmComponent.Description",
                                     "Mantiene a sus hijos, normalmente una cámara, a una distancia detrás del actor, con movimiento suave opcional."))
    public:
        USpringArmComponent();

        FARO_PROPERTY("Brazo", float, TargetArmLength,
                      .Units(PropertyUnits::Centimeters()).Step(10)
                      .Min(0).Tooltip(FARO_TEXT("Componente", "TargetArmLength.Tooltip", "Longitud del brazo en centímetros."))) = 300.0f;
        FARO_PROPERTY("Brazo", FVector3, SocketOffset,
                      .Units(PropertyUnits::Centimeters()).Step(10)
                      .Tooltip(FARO_TEXT("Componente", "SocketOffset.Tooltip", "Desplazamiento del extremo, en los ejes del brazo.")));
        FARO_PROPERTY("Brazo", FVector3, TargetOffset,
                      .Units(PropertyUnits::Centimeters()).Step(10)
                      .Tooltip(FARO_TEXT("Componente", "TargetOffset.Tooltip", "Desplazamiento del origen, en los ejes del mundo.")));
        FARO_PROPERTY("Retardo", bool, bEnableCameraLag,
                      .Tooltip(FARO_TEXT("Componente", "bEnableCameraLag.Tooltip", "Si es verdadero, el extremo sigue al origen con suavidad."))) = false;
        FARO_PROPERTY("Retardo", float, CameraLagSpeed,
                      .Min(0).Tooltip(FARO_TEXT("Componente", "CameraLagSpeed.Tooltip", "Rapidez del seguimiento. Más alto, menos retardo."))) = 10.0f;
        FARO_PROPERTY("Retardo", bool, bEnableCameraRotationLag,
                      .Tooltip(FARO_TEXT("Componente", "bEnableCameraRotationLag.Tooltip", "Si es verdadero, la rotación también sigue con suavidad."))) = false;
        FARO_PROPERTY("Retardo", float, CameraRotationLagSpeed,
                      .Min(0).Tooltip(FARO_TEXT("Componente", "CameraRotationLagSpeed.Tooltip", "Rapidez del seguimiento de la rotación."))) = 10.0f;

        [[nodiscard]] FTransform GetSocketTransform() const override;
        // Dónde quedaría el extremo sin retardo.
        [[nodiscard]] FTransform GetDesiredSocketTransform() const;

        // Lo indica el anfitrión según FSystemSettings::ShouldReduceMotion (global para todos los brazos).
        static void SetReduceMotion(bool bReduce) noexcept;
        [[nodiscard]] static bool ShouldReduceMotion() noexcept;

        // Coloca el extremo en el sitio deseado al instante (tras un teletransporte, por ejemplo).
        void ResetLag();

        // Al editar la longitud o los desplazamientos, los hijos se recolocan en el acto.
        void PostEditChangeProperty(FName PropertyName) override;

    protected:
        void OnRegister() override;
        void TickComponent(float DeltaSeconds) override;

    private:
        [[nodiscard]] bool IsLocationLagActive() const noexcept;
        [[nodiscard]] bool IsRotationLagActive() const noexcept;
        [[nodiscard]] FVector3 GetDesiredOrigin() const;

        FVector3 LaggedOrigin;
        FQuat LaggedRotation = FQuat::Identity;
        bool bLagInitialized = false;
    };
}
