// Camera.h — cámaras en perspectiva y ortográfica, y control en órbita.
//
// Convenciones del motor: X delante, Y derecha, Z arriba (mano izquierda), ángulos en grados.
// Yaw gira alrededor de Z (positivo hacia +Y) y Pitch levanta la mirada (positivo hacia +Z),
// como FRotator. La matriz de vista lleva el mundo a los ejes de Direct3D (x derecha, y arriba,
// z hacia dentro de la pantalla); la proyección deja la profundidad en 0..1.
//
// FOrbitCamera es el control habitual de un visor de modelos: la cámara gira alrededor de un
// punto (el centro de la malla) a una distancia. Es el mismo movimiento con flechas, con
// Re Pág/Av Pág o con el ratón (arrastrar y rueda): el editor solo traduce la entrada a estas
// llamadas, así teclado y ratón hacen exactamente lo mismo.
#pragma once

#include "Math/FaroMath.h"

namespace Faro::Renderer
{
    enum class ECameraProjection : uint8
    {
        Perspective,
        Orthographic,
    };

    struct FCamera
    {
        FVector3 Position{0.0f};
        float Yaw = 0.0f;   // grados
        float Pitch = 0.0f; // grados, limitado a ±89 para no voltear la vista en los polos
        ECameraProjection Projection = ECameraProjection::Perspective;
        float FieldOfViewY = 60.0f; // grados (perspectiva)
        float OrthoHeight = 200.0f; // alto visible en unidades del mundo (ortográfica)
        float NearZ = 1.0f;
        float FarZ = 10000.0f;

        [[nodiscard]] FVector3 GetForward() const noexcept;
        [[nodiscard]] FVector3 GetRight() const noexcept;
        [[nodiscard]] FVector3 GetUp() const noexcept;

        [[nodiscard]] FMatrix44 GetViewMatrix() const noexcept;
        [[nodiscard]] FMatrix44 GetProjectionMatrix(float Aspect) const noexcept;
        [[nodiscard]] FMatrix44 GetViewProjection(float Aspect) const noexcept { return GetViewMatrix() * GetProjectionMatrix(Aspect); }

        // Orienta la cámara hacia un punto sin moverla.
        void LookAt(const FVector3& Target) noexcept;

        [[nodiscard]] static FMatrix44 MakeLookTo(const FVector3& Position, const FVector3& Forward) noexcept;
        [[nodiscard]] static FMatrix44 MakePerspective(float FovYDegrees, float Aspect, float NearZ, float FarZ) noexcept;
        [[nodiscard]] static FMatrix44 MakeOrthographic(float Width, float Height, float NearZ, float FarZ) noexcept;
    };

    struct FOrbitCamera
    {
        FVector3 Target{0.0f};
        float Distance = 500.0f;
        float Yaw = 180.0f; // 180 = la cámara delante del modelo (en +X) mirando hacia -X
        float Pitch = 15.0f;
        float MinDistance = 1.0f;
        float MaxDistance = 100000.0f;

        void Orbit(float DeltaYawDegrees, float DeltaPitchDegrees) noexcept;
        // Factor < 1 acerca, > 1 aleja (multiplicativo: el mismo gesto se nota igual cerca y lejos).
        void Zoom(float Factor) noexcept;
        // Encuadra una esfera: distancia para que quepa entera con el campo de visión dado.
        void Frame(const FVector3& Center, float Radius, float FovYDegrees) noexcept;
        // Coloca la cámara (posición, orientación, planos y alto ortográfico coherentes).
        void Apply(FCamera& Camera) const noexcept;
    };

    // Vistas predefinidas del viewport (04C), como en Unreal. Superior, Frontal y Lateral son
    // ortográficas y alineadas con los ejes del MUNDO (no con el objeto, que puede girar):
    //   - Perspectiva: tres cuartos desde delante a la derecha, algo elevada (= restablecer).
    //   - Superior: desde arriba (+Z) mirando hacia abajo, con +X hacia arriba en pantalla.
    //   - Frontal: desde delante (+X) mirando hacia -X.
    //   - Lateral: desde la derecha (+Y) mirando hacia -Y.
    // Free = la cámara se movió y ya no coincide con ninguna.
    enum class EViewPreset : uint8
    {
        Free,
        Perspective,
        Top,
        Front,
        Side,
        // 06B: las tres caras opuestas (Alt+5..7 en el editor).
        Bottom,
        Back,
        LeftSide,
    };

    struct FViewPresetPose
    {
        float Yaw = 0.0f;   // de la órbita
        float Pitch = 0.0f; // de la órbita (elevación)
        ECameraProjection Projection = ECameraProjection::Perspective;
    };

    // Ángulos y proyección de una vista (Free devuelve la de Perspectiva).
    [[nodiscard]] FViewPresetPose GetViewPresetPose(EViewPreset Preset) noexcept;
    // Qué vista coincide con la órbita y proyección actuales (Free si ninguna).
    [[nodiscard]] EViewPreset DetectViewPreset(const FOrbitCamera& Orbit, ECameraProjection Projection) noexcept;
}
