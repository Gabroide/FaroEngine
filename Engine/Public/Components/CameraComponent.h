// CameraComponent.h — UCameraComponent: un punto de vista desde el que se dibuja la escena.
//
// Mira hacia su eje X (delante) y produce un Renderer::FCamera con GetCameraView. El mundo elige
// la cámara activa (ver GatherWorldRenderScene). Limitación: FCamera no tiene alabeo (roll), así
// que la rotación sobre el eje de visión se ignora; para un horizonte inclinado habrá que
// ampliar FCamera.
#pragma once

#include "Camera.h"
#include "Components/SceneComponent.h"

namespace Faro
{
    FARO_ENUM(ECameraProjectionMode, uint8, Perspective, Orthographic);

    class UCameraComponent : public USceneComponent
    {
        FARO_CLASS(UCameraComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UCameraComponent", "cámara"),
                           FARO_TEXT("Tipos", "UCameraComponent.Description",
                                     "Punto de vista desde el que se dibuja la escena. Mira hacia su eje delantero."))
    public:
        FARO_PROPERTY("Cámara", ECameraProjectionMode, ProjectionMode,
                      .Tooltip(FARO_TEXT("Componente", "ProjectionMode.Tooltip", "Perspectiva (con profundidad) u ortográfica (plana)."))) =
            ECameraProjectionMode::Perspective;
        FARO_PROPERTY("Cámara", float, FieldOfView,
                      .Range(5, 170).Step(1).Tooltip(FARO_TEXT("Componente", "FieldOfView.Tooltip", "Ángulo de visión vertical en grados."))) = 60.0f;
        FARO_PROPERTY("Cámara", float, OrthoHeight,
                      .Min(1).Tooltip(FARO_TEXT("Componente", "OrthoHeight.Tooltip", "Alto visible en centímetros (solo ortográfica)."))) = 200.0f;
        FARO_PROPERTY("Cámara", float, NearClip,
                      .Min(0.01f).Tooltip(FARO_TEXT("Componente", "NearClip.Tooltip", "Distancia mínima visible en centímetros."))) = 1.0f;
        FARO_PROPERTY("Cámara", float, FarClip,
                      .Min(1).Tooltip(FARO_TEXT("Componente", "FarClip.Tooltip", "Distancia máxima visible en centímetros."))) = 10000.0f;

        [[nodiscard]] Renderer::FCamera GetCameraView() const;
    };
}
