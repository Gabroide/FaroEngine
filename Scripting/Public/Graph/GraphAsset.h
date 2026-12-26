// GraphAsset.h — un grafo con lo que necesita su vista, y su forma en disco (asset de tipo Graph).
//
// FGraph no sabe de posiciones: aquí se guardan aparte, por Id de nodo. Así el compilador y el juego usan
// el mismo asset sin mirar nada de lo que solo sirve para dibujarlo.
//
// Los nodos se guardan con sus pines. Si una función de C++ desaparece o cambia, el grafo se abre igual,
// con el nodo tal y como estaba, y el compilador lo señala: reconstruirlos al cargar perdería conexiones.
#pragma once

#include <map>
#include <span>
#include <vector>

#include "Graph/Graph.h"
#include "Math/Vector2.h"

namespace Faro::Scripting
{
    // Texto en un recuadro que agrupa los nodos que tiene dentro.
    struct FGraphComment
    {
        int32 Id = 0; // No se reutiliza.
        FString Text;
        FVector2 Position;
        FVector2 Size;
    };

    struct FGraphDocument
    {
        FGraph Graph;
        std::map<int32, FVector2> Positions; // Esquina superior izquierda de cada nodo.
        TArray<FGraphComment> Comments;
        int32 LastCommentId = 0;
    };

    [[nodiscard]] std::vector<uint8> WriteGraphPayload(const FGraphDocument& Document);
    // Falso si los datos están dañados; Out no cambia.
    bool ReadGraphPayload(std::span<const uint8> Bytes, FGraphDocument& Out, FString& OutError);
}
