// SceneDescription.h — la escena del viewport contada en voz alta (etapa 06C), parte pura.
//
// Para editar sin ver hace falta saber DÓNDE está cada cosa respecto a uno mismo, no solo sus
// coordenadas: "3 metros a la izquierda y 1 por encima" se entiende al momento; "X 150, Y -300,
// Z 100" obliga a hacer cuentas. Aquí se decide qué se dice:
//   - la dirección y la distancia de un actor respecto a la CÁMARA (delante/detrás, derecha/
//     izquierda, encima/debajo, siempre en ese orden para que el oído sepa qué viene);
//   - la descripción de la escena (Ctrl+Mayús+D): cuántos actores hay, el más cercano y la lista
//     por distancia;
//   - la descripción de la selección (Ctrl+Mayús+I): tipo, transformación, tamaño, componentes y
//     con quién se solapa;
//   - la señal espacial: cómo debe sonar un actor (paneo, tono, volumen) según dónde está.
// Sin ventanas, GPU ni actores: el panel copia los datos en FSceneActorInfo y lo prueba Tests.
#pragma once

#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "String/FaroString.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    // Ejes de la cámara (normalizados) y su posición: lo que hace falta para decir "a la izquierda".
    struct FSceneCamera
    {
        FVector3 Position = FVector3::Zero;
        FVector3 Forward = {1.0f, 0.0f, 0.0f};
        FVector3 Right = {0.0f, 1.0f, 0.0f};
        FVector3 Up = {0.0f, 0.0f, 1.0f};
    };

    struct FSceneActorInfo
    {
        FString Name;
        FString TypeName;              // "actor"
        FTransform Transform;          // posición, rotación y escala del actor
        FWorldBox Box;                 // caja en el mundo (de su malla)
        TArray<FString> Components;    // "Malla (malla estática)"
        TArray<FString> Collisions;    // "Caja de colisión, 100 por…, bloquea al jugador"
        bool bSelected = false;
    };

    // Dos cajas se solapan si se meten una en otra más de Tolerance cm en los tres ejes. Tocarse
    // (un actor apoyado en otro con Mayús+Fin) no es solaparse.
    inline constexpr float OverlapToleranceCm = 0.5f;
    [[nodiscard]] bool BoxesOverlap(const FWorldBox& A, const FWorldBox& B, float Tolerance = OverlapToleranceCm) noexcept;
    [[nodiscard]] FVector3 GetBoxCenter(const FWorldBox& Box) noexcept;

    // Nombres de los actores que se solapan con All[Index], en el orden de All.
    [[nodiscard]] TArray<FString> FindOverlappingNames(const TArray<FSceneActorInfo>& All, size_t Index);

    // "Faro_1", "Faro_1 y Faro_2", "Faro_1, Faro_2 y Faro_3".
    [[nodiscard]] FString JoinWithAnd(const TArray<FString>& Items);

    // "3,2 metros", "1 metro", "40 centímetros". Desde 1 m se usan metros con una décima.
    [[nodiscard]] FString DescribeDistance(float Centimeters);

    // Desplazamiento (en el mundo) visto desde la cámara: "3 metros a la izquierda y 1 por
    // encima". La unidad se dice una vez, con el primer componente; los que se redondean a
    // cero se omiten. Todo cero: "en la posición de la cámara".
    [[nodiscard]] FString DescribeOffset(const FVector3& Offset, const FSceneCamera& Camera);

    // "a 3,2 metros: 3 metros delante y 1 a la izquierda" (desde la cámara al centro de la caja).
    [[nodiscard]] FString DescribeRelativeToCamera(const FWorldBox& Box, const FSceneCamera& Camera);

    // Ctrl+Mayús+D. MaxListed: cuántos actores se nombran (los demás se cuentan).
    [[nodiscard]] FString DescribeScene(const TArray<FSceneActorInfo>& All, const FSceneCamera& Camera, size_t MaxListed = 8);

    // Ctrl+Mayús+I. Selected: índices en All, el último es el principal (como FEditorSelection).
    [[nodiscard]] FString DescribeSelectionDetails(const TArray<FSceneActorInfo>& All, const TArray<size_t>& Selected,
                                                   const FSceneCamera& Camera);

    // Ayuda UIA de un actor (lo que el lector lee con su descripción): dirección y posición.
    [[nodiscard]] FString DescribeActorForAccessibility(const FSceneActorInfo& Actor, const FSceneCamera& Camera);

    // Tras mover: "Se solapa con Faro_3." si hay solapes nuevos o distintos; "Ya no se solapa
    // con ningún actor." si dejaron de existir; vacío si nada cambió.
    [[nodiscard]] FString DescribeOverlapChange(const TArray<FString>& Before, const TArray<FString>& After);

    // Cómo suena un actor según dónde está respecto a la cámara (señal espacial opcional).
    struct FSpatialCue
    {
        float Pan = 0.0f;   // -1 izquierda … 1 derecha
        float Pitch = 1.0f; // factor de frecuencia: > 1 por encima, < 1 por debajo
        float Gain = 1.0f;  // 0 … 1: más bajo cuanto más lejos y si está detrás
    };
    [[nodiscard]] FSpatialCue ComputeSpatialCue(const FVector3& Offset, const FSceneCamera& Camera) noexcept;
}
