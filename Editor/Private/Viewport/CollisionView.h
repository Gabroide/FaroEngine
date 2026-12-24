// CollisionView.h — las formas de colisión en el editor (etapa 09C): dibujarlas, contarlas con palabras,
// añadirlas y quitarlas.
//
// Una forma de colisión no se ve al jugar, pero decide por dónde se pasa. El contorno y la frase dan la misma
// información, y ninguna depende del color: el TRAZO dice qué le pasa al jugador (continuo, lo bloquea;
// a rayas, lo detecta sin bloquearlo; con puntos, lo ignora).
// Sin ventanas ni GPU: lo prueba Tests.
#pragma once

#include "Components/ShapeComponents.h"
#include "Viewport/Gizmo.h"

namespace Faro::Editor
{
    enum class ECollisionShapeKind : uint8
    {
        Box,
        Sphere,
        Capsule,
    };

    // "Caja de colisión, 100 por 100 por 50 centímetros, bloquea al jugador". Medidas en el mundo, con la
    // escala aplicada, en el orden fondo, ancho y alto.
    [[nodiscard]] FString DescribeCollision(const UPrimitiveComponent& Component);

    struct FCollisionSegment
    {
        FVector3 A;
        FVector3 B;
    };
    // Contorno en el mundo, ya partido en rayas o puntos si no bloquea. Vacío si las medidas no son válidas.
    [[nodiscard]] TArray<FCollisionSegment> BuildCollisionOutline(const UPrimitiveComponent& Component);
    void AddCollisionOutline(const FViewportView& View, const UPrimitiveComponent& Component, float Pixels, float OutlinePixels,
                             const FLinearColor& Color, const FLinearColor& Outline, TArray<Renderer::FOverlayVertex>& Out);

    // Añade una forma del tamaño de la caja cuyas esquinas se dan en el mundo (la de su malla).
    UPrimitiveComponent* AddCollision(AActor& Actor, ECollisionShapeKind Kind, const FVector3 Corners[8]);
    // Quita todas menos la que sea raíz del actor: sin ella perdería su posición. Devuelve cuántas.
    int32 RemoveCollision(AActor& Actor);
    [[nodiscard]] bool HasRemovableCollision(const AActor& Actor);
    void CopyCollision(const AActor& Source, AActor& Target);
    // Copia un componente de otro actor, con su nombre y sus valores, y lo engancha a la raíz de Target.
    void CopyComponent(const USceneComponent& Original, AActor& Target);
}
