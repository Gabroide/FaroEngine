// AnimTree.h — la misma máquina de estados que el lienzo, contada como un árbol (etapa 13B). Lógica pura.
//
//   Malla: Meshes/Personaje.gltf
//   Estados: 4
//     Reposo, estado inicial. Reproduce Reposo en bucle.
//       1. A Saltar, si EnElAire es sí
//       2. A Andar, si Velocidad es mayor que 10
//   Parámetros: 4
//     Velocidad: número, empieza en 0.
//   Avisos: 4
//     Paso, en el 25 % de Andar, suena /Game/Paso.
//
// Cada fila se entiende sola: el lector lee una cada vez y no se ve lo de alrededor.
#pragma once

#include <set>

#include "Animation/AnimCanvas.h"

namespace Faro::Editor
{
    enum class EAnimRow : uint8
    {
        Message, // árbol vacío
        Mesh,
        States,
        Parameters,
        Notifies,
        Item, // Ref dice cuál
    };

    struct FAnimTreeRow
    {
        EAnimRow Kind = EAnimRow::Message;
        FAnimRef Ref;
        int32 Depth = 0;
        FString Text;
        [[nodiscard]] bool IsSameAs(const FAnimTreeRow& Other) const noexcept { return Kind == Other.Kind && Ref == Other.Ref && Depth == Other.Depth; }
    };

    // Lo que se señala además de la selección, en el árbol y en el lienzo.
    struct FAnimMarks
    {
        std::set<int32> Faulty; // con problemas en la última comprobación
        int32 Running = 0;      // el estado en marcha durante la prueba
        friend bool operator==(const FAnimMarks&, const FAnimMarks&) = default;
    };

    [[nodiscard]] TArray<FAnimTreeRow> BuildAnimTree(const FAnimCanvas& Canvas, const FAnimMarks& Marks);
    [[nodiscard]] int32 FindAnimRow(const TArray<FAnimTreeRow>& Rows, const FAnimRef& Ref); // INDEX_NONE si no está
    // «en marcha», «con problemas»; vacío si nada
    [[nodiscard]] FString DescribeAnimMarks(const FAnimMarks& Marks, const FAnimRef& Ref);
}
