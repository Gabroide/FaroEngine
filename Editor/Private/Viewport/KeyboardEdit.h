// KeyboardEdit.h — edición del viewport solo con teclado (etapa 06B), parte pura.
//
// Todo lo que decide QUÉ pasa al pulsar una tecla vive aquí, sin ventanas ni GPU, para poder
// probarlo: en qué orden recorre Tab los actores, cuánto mueve una flecha, dónde cae un actor
// al alinearlo con el suelo o al ajustarlo a la superficie de debajo, cómo se lee un número
// escrito en el diálogo de transformación exacta y cómo se dice el resultado en voz alta.
// El panel Viewport solo traduce órdenes del registro a estas funciones y anuncia el texto.
//
// Reparto de teclas (con el foco en la vista):
//   Flechas arriba/abajo  → eje X (delante/detrás)      Flechas derecha/izquierda → eje Y
//   Re Pág / Av Pág       → eje Z (arriba/abajo)        Ctrl + cualquiera          → paso fino
// En modo mover desplazan, en modo rotar giran alrededor de ese eje y en modo escalar cambian la
// escala en ese eje. Los ejes son los del gizmo (del mundo o del actor), así lo que se ve en
// pantalla y lo que hace el teclado coinciden. El ajuste a rejilla no se aplica aquí: el paso
// ya ES la rejilla del teclado, y el paso fino tiene que poder salir de ella.
#pragma once

#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "String/FaroString.h"
#include "Viewport/Gizmo.h"

namespace Faro
{
    class AActor;
}

namespace Faro::Editor
{
    // Orden en que Tab recorre los actores (se elige en Preferencias).
    enum class ETraversalOrder : uint8
    {
        Distance, // del más cercano a la cámara al más lejano: lo que se ve primero, primero
        Name,     // alfabético con números naturales: Faro_2 antes que Faro_10
    };

    enum class ENudgeAxis : uint8
    {
        X,
        Y,
        Z,
    };

    // Pasos del teclado. El fino es el normal dividido entre FineDivisor.
    struct FNudgeSteps
    {
        float Move = 10.0f;         // cm
        float RotateDegrees = 15.0f; // grados
        float Scale = 0.1f;         // se suma a la escala del eje (1 → 1,1)
        float FineDivisor = 10.0f;
    };

    // Escala mínima de un eje: con 0 la malla desaparecería y no se podría volver a agrandar.
    inline constexpr float MinNudgeScale = 0.01f;

    // Caja alineada con los ejes del mundo.
    struct FWorldBox
    {
        FVector3 Min = FVector3::Zero;
        FVector3 Max = FVector3::Zero;
    };

    // --- Recorrido y búsqueda ---------------------------------------------------------------
    // Comparación "natural": las cifras se comparan como números y las letras sin mayúsculas.
    [[nodiscard]] bool NaturalLess(const FString& A, const FString& B);

    // Actores en el orden de recorrido. Con Distance, los empates se resuelven por nombre.
    [[nodiscard]] TArray<AActor*> SortForTraversal(const TArray<AActor*>& Actors, ETraversalOrder Order, const FVector3& CameraLocation);

    // Siguiente posición del recorrido. Current = INDEX_NONE si no hay ninguno elegido.
    // Devuelve INDEX_NONE al salir por un extremo: entonces Tab deja salir el foco de la vista
    // (sin trampa de foco), igual que en una lista de Windows.
    [[nodiscard]] int32 StepTraversal(int32 Count, int32 Current, bool bForward) noexcept;

    // Nombres que contienen Query (sin distinguir mayúsculas, también con tildes), en orden
    // natural. Query vacía: todos.
    [[nodiscard]] TArray<AActor*> FilterActorsByName(const TArray<AActor*>& Actors, const FString& Query);

    // --- Pasos con flechas -------------------------------------------------------------------
    [[nodiscard]] float GetNudgeAmount(const FNudgeSteps& Steps, EGizmoMode Mode, bool bFine) noexcept;

    // Transformación de un actor tras un paso del teclado. PivotRotation es la del actor
    // principal (da los ejes del gizmo); PivotLocation, su posición (centro de giro).
    [[nodiscard]] FTransform ApplyNudge(const FTransform& Start, const FVector3& PivotLocation, const FQuat& PivotRotation,
                                        const FGizmoSettings& Settings, ENudgeAxis Axis, float SignedAmount);

    // --- Suelo y superficies -----------------------------------------------------------------
    // Cuánto hay que subir (o bajar) en Z para que la base de la caja quede en el suelo (Z = 0).
    [[nodiscard]] float ComputeFloorOffset(const FWorldBox& Box) noexcept;

    // Cuánto hay que mover en Z para que la caja se apoye en la superficie más alta que tiene
    // justo debajo: la tapa de otra caja cuya planta se solapa con la suya y que no está por
    // encima de su base, o el suelo (Z = 0) si no hay ninguna. Es un rayo hacia abajo con el
    // grosor de la planta, contra las cajas de los demás actores.
    [[nodiscard]] float ComputeSurfaceOffset(const FWorldBox& Box, const TArray<FWorldBox>& Others) noexcept;

    // --- Números y textos --------------------------------------------------------------------
    // Lee un número escrito por una persona: admite coma o punto decimal, signo y espacios
    // alrededor. false si no es un número finito (el diálogo lo dice y no cierra).
    [[nodiscard]] bool TryParseEditorNumber(const FString& Text, float& OutValue);

    // Número legible: entero si lo es (a una décima); si no, con un decimal y la coma del idioma.
    [[nodiscard]] FString FormatEditorNumber(float Value);

    // "Faro_3 movido a X 150, Y 0, Z 50 centímetros."
    [[nodiscard]] FString DescribeMovedTo(const FString& Name, const FVector3& Location);
    // "Faro_3 girado. Cabeceo 0, guiñada 45, alabeo 0 grados."
    [[nodiscard]] FString DescribeRotatedTo(const FString& Name, const FRotator& Rotation);
    // "Faro_3 escalado a X 1,5, Y 1, Z 1."
    [[nodiscard]] FString DescribeScaledTo(const FString& Name, const FVector3& Scale);
}
