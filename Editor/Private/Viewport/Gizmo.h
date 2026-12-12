// Gizmo.h — gizmos de mover, rotar y escalar del viewport (etapa 06A).
//
// Tres piezas puras, sin ventanas ni GPU, para poder probarlas:
//   1. HitTestGizmo: qué asa hay bajo el puntero. Se mide en PÍXELES de pantalla (distancia del
//      puntero a la flecha, al anillo o al centro proyectados), así la tolerancia es la misma
//      cerca o lejos y se puede agrandar con la escala del monitor.
//   2. FGizmoDrag: convierte el movimiento del ratón en un cambio (FGizmoDelta) respecto al
//      inicio del arrastre, con ajuste a rejilla. Se calcula siempre desde el inicio y no por
//      incrementos: soltar y volver al punto de partida deja el actor exactamente como estaba.
//   3. BuildGizmoGeometry y compañía: triángulos para FOverlayRenderer. Cada asa tiene FORMA
//      propia (flecha, anillo, cubo) y un contorno oscuro que la separa de cualquier fondo; el
//      color de eje (X rojo, Y verde, Z azul, como en Unreal) es una ayuda más, nunca la única:
//      cada asa lleva la LETRA de su eje (X, Y, Z) dibujada junto a la punta, el asa bajo el puntero
//      engorda y su nombre sale en la barra de estado.
//
// Convenciones: mover y rotar usan ejes del mundo o del actor según el espacio elegido;
// escalar usa siempre los ejes del actor (escalar en ejes del mundo un objeto girado lo
// deformaría de una forma que FTransform no puede representar).
#pragma once

#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "OverlayRenderer.h"
#include "Viewport/ViewportView.h"

namespace Faro::Editor
{
    enum class EGizmoMode : uint8
    {
        Translate,
        Rotate,
        Scale,
    };

    enum class EGizmoSpace : uint8
    {
        World,
        Local,
    };

    // Center: mover en el plano de la pantalla o escalar en los tres ejes a la vez.
    enum class EGizmoAxis : uint8
    {
        None,
        X,
        Y,
        Z,
        Center,
    };

    struct FGizmoSettings
    {
        EGizmoMode Mode = EGizmoMode::Translate;
        EGizmoSpace Space = EGizmoSpace::World;
        bool bSnap = true;
        float TranslateSnap = 10.0f;     // cm
        float RotateSnapDegrees = 15.0f; // grados
        float ScaleSnap = 0.25f;         // escala
        // Medidas en píxeles físicos (quien llama ya las multiplicó por la escala del monitor).
        float SizePixels = 110.0f;   // largo de las flechas, radio de los anillos
        float HitPixels = 12.0f;     // tolerancia para agarrar un asa (24 px de diámetro, WCAG 2.5.8)
        float LinePixels = 3.0f;     // grosor de las asas
        float OutlinePixels = 1.5f;  // contorno a cada lado
    };

    // Cambio respecto al inicio del arrastre. Rotation y Translation se aplican alrededor del
    // pivote (el actor principal); ScaleFactor multiplica la escala de cada actor en sus ejes.
    struct FGizmoDelta
    {
        FVector3 Translation = FVector3::Zero;
        FQuat Rotation = FQuat::Identity;
        float AngleDegrees = 0.0f;
        FVector3 ScaleFactor = FVector3::One;
    };

    // Valor redondeado al múltiplo de Step más cercano (Step <= 0: sin cambio).
    [[nodiscard]] float SnapValue(float Value, float Step) noexcept;

    // Ejes del gizmo en el mundo (normalizados) para un actor con esa rotación.
    void GetGizmoAxes(const FGizmoSettings& Settings, const FQuat& ActorRotation, FVector3 OutAxes[3]) noexcept;

    [[nodiscard]] EGizmoAxis HitTestGizmo(const FGizmoSettings& Settings, const FViewportView& View, const FTransform& Pivot,
                                          const FVector2& Mouse);

    class FGizmoDrag
    {
    public:
        // false si el eje no se puede arrastrar en ese modo (Center al rotar).
        bool Begin(const FGizmoSettings& Settings, const FViewportView& View, EGizmoAxis Axis, const FTransform& Pivot,
                   const FVector2& Mouse);
        // Cambio desde Begin. No es const: rotar acumula el ángulo para pasar de media vuelta.
        FGizmoDelta Update(const FViewportView& View, const FVector2& Mouse);
        void End() noexcept { Axis = EGizmoAxis::None; }

        [[nodiscard]] bool IsActive() const noexcept { return Axis != EGizmoAxis::None; }
        [[nodiscard]] EGizmoAxis GetAxis() const noexcept { return Axis; }
        [[nodiscard]] EGizmoMode GetMode() const noexcept { return Settings.Mode; }
        [[nodiscard]] const FTransform& GetStartPivot() const noexcept { return Pivot; }

    private:
        // Parámetro, a lo largo del eje, del punto del eje más cercano al rayo del puntero.
        [[nodiscard]] bool AxisParameter(const FViewportView& View, const FVector2& Mouse, float& OutParameter) const;
        [[nodiscard]] bool PlaneHit(const FViewportView& View, const FVector2& Mouse, const FVector3& Normal, FVector3& OutHit) const;

        FGizmoSettings Settings;
        EGizmoAxis Axis = EGizmoAxis::None;
        FTransform Pivot;
        FVector3 Direction = FVector3::Forward; // eje activo en el mundo
        FVector2 StartMouse;
        float StartParameter = 0.0f;
        FVector3 StartHit = FVector3::Zero;
        FVector3 PlaneNormal = FVector3::Up;
        float GizmoLength = 1.0f;  // largo de la flecha en el mundo al empezar
        bool bScreenFallback = false; // eje casi de punta o anillo de canto: se usa el ratón en pantalla
        FVector3 LastRingVector = FVector3::Zero;
        float AccumulatedRadians = 0.0f;
    };

    // Transformación de un actor que empezaba en Start tras aplicar Delta alrededor de Pivot.
    [[nodiscard]] FTransform ApplyGizmoDelta(const FTransform& Start, const FVector3& PivotLocation, const FGizmoDelta& Delta,
                                             EGizmoMode Mode);

    // --- Geometría para la superposición -------------------------------------------------------
    struct FGizmoColors
    {
        FLinearColor Axis[3] = {{0.86f, 0.16f, 0.16f}, {0.30f, 0.78f, 0.22f}, {0.22f, 0.45f, 0.98f}};
        FLinearColor Center{0.92f, 0.92f, 0.92f};
        FLinearColor Highlight{1.0f, 0.84f, 0.0f};
        FLinearColor Outline{0.0f, 0.0f, 0.0f, 0.9f};
    };

    // Asa resaltada: la que está bajo el puntero o la que se arrastra.
    void BuildGizmoGeometry(const FGizmoSettings& Settings, const FViewportView& View, const FTransform& Pivot, EGizmoAxis Highlight,
                            const FGizmoColors& Colors, TArray<Renderer::FOverlayVertex>& Out);

    // Segmento de Pixels de grosor en pantalla, de cara a la cámara.
    void AddThickLine(const FViewportView& View, const FVector3& A, const FVector3& B, float Pixels, const FLinearColor& Color,
                      TArray<Renderer::FOverlayVertex>& Out);
    // Las 12 aristas de una caja (esquinas en el orden de los bits: bit 0 = X máx., 1 = Y, 2 = Z),
    // con contorno. Marca la selección con una forma, no solo con un color.
    void AddBoxOutline(const FViewportView& View, const FVector3 Corners[8], float Pixels, float OutlinePixels, const FLinearColor& Color,
                       const FLinearColor& Outline, TArray<Renderer::FOverlayVertex>& Out);
    // Rectángulo de pantalla (píxeles) en coordenadas normalizadas, para una tanda con la matriz
    // identidad: relleno tenue y borde.
    void AddScreenRectangle(const FViewportView& View, const FVector2& A, const FVector2& B, float EdgePixels, const FLinearColor& Fill,
                            const FLinearColor& Edge, TArray<Renderer::FOverlayVertex>& Out);
}
