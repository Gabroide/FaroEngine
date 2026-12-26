// GraphProgram.h — FGraphProgram: un grafo ya compilado, listo para que lo ejecute FGraphInstance.
//
// Es bytecode para una máquina de registros: cada pin de datos tiene una casilla numerada (registro) y
// cada instrucción dice qué casillas lee y escribe. El valor escrito a mano en una entrada sin conectar
// es simplemente el valor inicial de su registro, así que no hace falta una instrucción para cargarlo.
//
// Todo lo externo (funciones, propiedades, clases) se guarda por nombre y se busca al ejecutar. Cuesta
// una búsqueda por llamada, pero el programa sigue valiendo tras recargar el módulo de juego (11A).
//
// EL FLUJO: cuando una cadena de nodos se acaba, PopFlow salta a la última dirección apilada con
// PushFlow. Así Sequence y ForLoop recuperan el control sin que los nodos de dentro sepan nada de
// ellos. Con la pila vacía, el evento ha terminado.
#pragma once

#include <map>
#include <memory>

#include "Containers/Array.h"
#include "Graph/Graph.h"
#include "Graph/GraphTypes.h"

namespace Faro::Scripting
{
    enum class EGraphOp : uint8
    {
        Statement,     // Empieza un nodo de ejecución, con sus entradas ya calculadas. Aquí se detiene el depurador.
        Move,          // A = B
        ToNumber,      // A = decimal(B)
        LoadSelf,      // A = el objeto del grafo
        LoadVariable,  // A = Variables[B]
        StoreVariable, // Variables[A] = B
        LoadProperty,  // A = propiedad Names[B] del objeto del grafo
        StoreProperty, // propiedad Names[A] = B
        Less,          // A = B < C
        LessOrEqual,   // A = B <= C
        Increment,     // A = A + 1
        Jump,          // va a A
        JumpIfFalse,   // si A es falso, va a B
        PushFlow,      // apila la dirección A
        PopFlow,       // fin de la cadena
        CallFunction,  // CallSites[A]
        CallEvent,     // CallSites[A], evento Events[B]
        Delay,         // programa la continuación dentro de A segundos y termina la cadena
    };

    struct FGraphInstruction
    {
        EGraphOp Op = EGraphOp::PopFlow;
        int32 Node = 0; // A qué nodo pertenece: para el depurador y los mensajes de error.
        int32 A = 0;
        int32 B = 0;
        int32 C = 0;
    };

    struct FGraphCallSite
    {
        FName Function;
        int32 Target = -1;       // Registros.
        TArray<int32> Arguments;
        int32 Result = -1;       // -1: no devuelve nada.
    };

    struct FGraphEventEntry
    {
        FName Name;
        int32 Node = 0;
        int32 Address = 0;
        TArray<FGraphType> ParameterTypes;
        TArray<int32> ParameterRegisters;
    };

    struct FGraphProgram
    {
        uint64 GraphId = 0;
        FName ParentClassName;
        TArray<FGraphInstruction> Code;
        TArray<FName> Names;
        TArray<FGraphCallSite> CallSites;
        TArray<FGraphEventEntry> Events;
        TArray<FGraphVariable> Variables;
        TArray<FGraphValue> Registers; // Valores iniciales.
        // En qué registro está cada pin, para que el depurador pueda leerlo.
        std::map<FGraphPinRef, int32> InputRegisters;
        std::map<FGraphPinRef, int32> OutputRegisters;

        // -1 si no existe.
        [[nodiscard]] int32 FindEvent(FName Name) const;
        [[nodiscard]] int32 FindVariable(FName Name) const;
    };

    using FGraphProgramPtr = std::shared_ptr<const FGraphProgram>;
}
