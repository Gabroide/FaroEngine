// GraphText.h — el grafo como pseudocódigo que se puede leer, editar y devolver (etapa 11E).
//
// La sintaxis está en docs/GRAFOS-TEXTO.md. Ida y vuelta sin pérdidas:
//  - WriteGraphText escribe todo lo que hace el grafo; lo que solo es dibujo (dónde está cada nodo) no.
//  - ReadGraphText no crea un grafo desde cero: empareja cada nodo del texto con el que ya había y cambia
//    solo lo distinto. Los nodos conservan así su Id y, con él, su sitio y su punto de ruptura.
//
// Un texto con errores no produce ningún grafo, pero se dan todos los errores, no solo el primero.
#pragma once

#include "Graph/GraphAsset.h"

namespace Faro::Scripting
{
    // Dónde empieza cada nodo en el texto (en bytes), en el orden en que aparecen.
    struct FGraphTextSpan
    {
        int32 Node = 0;
        int64 Offset = 0;
    };

    struct FGraphText
    {
        FString Text; // Líneas separadas por \n.
        TArray<FGraphTextSpan> Spans;
    };

    struct FGraphTextError
    {
        int64 Offset = 0; // En bytes.
        int64 Length = 0;
        int32 Line = 1; // Línea y columna, en caracteres y desde 1: lo que se le dice a una persona.
        int32 Column = 1;
        FString Text;
    };

    struct FGraphTextResult
    {
        FGraphDocument Document; // Solo vale si no hay errores.
        TArray<FGraphTextSpan> Spans;
        TArray<FGraphTextError> Errors; // En el orden del texto.

        [[nodiscard]] bool Succeeded() const noexcept { return Errors.empty(); }
    };

    [[nodiscard]] FGraphText WriteGraphText(const FGraphDocument& Document);
    // Base: el grafo del que salió el texto.
    [[nodiscard]] FGraphTextResult ReadGraphText(std::string_view Text, const FGraphDocument& Base);

    // El nodo que hay en esa posición del texto: el último que empieza antes en su línea o, si la línea no
    // tiene ninguno, el anterior. 0 si no hay.
    [[nodiscard]] int32 FindNodeInText(std::string_view Text, const TArray<FGraphTextSpan>& Spans, int64 Offset);
}
