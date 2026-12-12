// ViewportView.h — la cámara del viewport y su tamaño en píxeles, con las conversiones entre
// el mundo y la pantalla que necesitan la selección y los gizmos (etapa 06A).
//
// Es pura (sin ventanas ni GPU): así los gizmos se prueban con una cámara inventada. Píxeles con
// origen arriba a la izquierda, y hacia abajo, como los del ratón en Win32.
#pragma once

#include "Camera.h"
#include "Math/FaroMath.h"

namespace Faro::Editor
{
    struct FViewportView
    {
        Renderer::FCamera Camera;
        float Width = 1.0f;
        float Height = 1.0f;

        [[nodiscard]] float GetAspect() const noexcept { return Height > 0.0f ? Width / Height : 1.0f; }
        [[nodiscard]] FMatrix44 GetViewProjection() const noexcept { return Camera.GetViewProjection(GetAspect()); }
        [[nodiscard]] bool IsOrthographic() const noexcept { return Camera.Projection == Renderer::ECameraProjection::Orthographic; }

        // Punto del mundo → píxel. false si queda detrás de la cámara (no tiene píxel).
        [[nodiscard]] bool Project(const FVector3& World, FVector2& OutPixel) const noexcept
        {
            const FVector4 Clip = GetViewProjection().TransformVector4({World, 1.0f});
            if (Clip.W <= 1.e-4f)
            {
                return false;
            }
            OutPixel = {(Clip.X / Clip.W * 0.5f + 0.5f) * Width, (0.5f - Clip.Y / Clip.W * 0.5f) * Height};
            return true;
        }

        // Píxel → rayo del mundo que pasa por él (origen y dirección normalizada). En perspectiva
        // todos salen de la cámara; en ortográfica son paralelos y salen del plano de la cámara.
        void ScreenRay(const FVector2& Pixel, FVector3& OutOrigin, FVector3& OutDirection) const noexcept
        {
            const float NdcX = 2.0f * Pixel.X / Width - 1.0f;
            const float NdcY = 1.0f - 2.0f * Pixel.Y / Height;
            if (IsOrthographic())
            {
                const float HalfHeight = Camera.OrthoHeight * 0.5f;
                OutOrigin = Camera.Position + Camera.GetRight() * (NdcX * HalfHeight * GetAspect()) + Camera.GetUp() * (NdcY * HalfHeight);
                OutDirection = Camera.GetForward();
                return;
            }
            const float TanY = FMath::Tan(FMath::DegreesToRadians(Camera.FieldOfViewY) * 0.5f);
            OutOrigin = Camera.Position;
            OutDirection =
                (Camera.GetForward() + Camera.GetRight() * (NdcX * TanY * GetAspect()) + Camera.GetUp() * (NdcY * TanY)).GetSafeNormal();
        }

        // Cuántas unidades del mundo mide un píxel a la profundidad de At. Sirve para que los
        // gizmos y las líneas midan siempre lo mismo en pantalla, cerca o lejos.
        [[nodiscard]] float WorldPerPixel(const FVector3& At) const noexcept
        {
            if (IsOrthographic())
            {
                return Camera.OrthoHeight / FMath::Max(Height, 1.0f);
            }
            const float Depth = FMath::Max(FVector3::Dot(At - Camera.Position, Camera.GetForward()), Camera.NearZ);
            const float TanY = FMath::Tan(FMath::DegreesToRadians(Camera.FieldOfViewY) * 0.5f);
            return 2.0f * Depth * TanY / FMath::Max(Height, 1.0f);
        }

        // Dirección desde At hacia el ojo (en ortográfica, la opuesta a la mirada).
        [[nodiscard]] FVector3 DirectionToViewer(const FVector3& At) const noexcept
        {
            if (IsOrthographic())
            {
                return -Camera.GetForward();
            }
            const FVector3 ToEye = (Camera.Position - At).GetSafeNormal();
            return ToEye.IsNearlyZero() ? -Camera.GetForward() : ToEye;
        }
    };
}
