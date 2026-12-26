// GraphCompiler.h — convierte un FGraph en un FGraphProgram.
//
// Solo hay programa si no hay errores. Cada mensaje indica el nodo (y el pin si procede) para que el
// editor pueda llevar el foco hasta él, y su texto se entiende leído en voz alta sin ver el grafo.
#pragma once

#include "Graph/GraphProgram.h"

namespace Faro::Scripting
{
    struct FGraphCompileMessage
    {
        bool bIsError = true; // Si no, es un aviso.
        int32 Node = 0;       // 0: afecta a todo el grafo.
        FName Pin;
        FString Text;
    };

    struct FGraphCompileResult
    {
        FGraphProgramPtr Program; // nullptr si hay errores.
        TArray<FGraphCompileMessage> Messages;

        [[nodiscard]] bool Succeeded() const noexcept { return Program != nullptr; }
    };

    [[nodiscard]] FGraphCompileResult CompileGraph(const FGraph& Graph);
}
