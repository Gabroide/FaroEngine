// GraphCatalog.h — qué nodos se pueden añadir a un grafo (etapa 11C). Lógica pura, sin ventanas.
//
// Para saber si un nodo cabe, y con qué pin encajaría, se crea de prueba en una copia del grafo. Así las
// reglas están en un solo sitio (FGraph) y el buscador nunca ofrece algo que luego se rechace.
#pragma once

#include <string_view>

#include "Containers/Array.h"
#include "Graph/Graph.h"

namespace Faro::Editor
{
    struct FGraphCatalogEntry
    {
        Scripting::EGraphNodeKind Kind = Scripting::EGraphNodeKind::Branch;
        Scripting::EGraphEvent Event = Scripting::EGraphEvent::BeginPlay; // Kind == Event
        FName ClassName;                                                 // Kind == CallFunction
        FName Member;                                                    // función, variable o evento personalizado
        int32 NumOutputs = 2;                                            // Kind == Sequence
        FString Name;     // «Llamar a Abrir»
        FString Category; // «Eventos», «Variables», o la clase que tiene la función
    };

    // Un pin y a qué lado del nodo está: los nombres solo son únicos entre las entradas o entre las salidas.
    struct FGraphPinEnd
    {
        Scripting::FGraphPinRef Pin;
        bool bOutput = false;
        friend bool operator==(const FGraphPinEnd&, const FGraphPinEnd&) = default;
    };

    [[nodiscard]] const Scripting::FGraphPin* FindPin(const Scripting::FGraph& Graph, const FGraphPinEnd& End);

    // Nodos que se pueden crear ahora: primero la lógica, los eventos y las variables, luego las funciones de
    // la clase del grafo y al final las de las demás clases. Con From, solo los que se pueden conectar a él.
    [[nodiscard]] TArray<FGraphCatalogEntry> MakeGraphCatalog(const Scripting::FGraph& Graph, const FGraphPinEnd* From = nullptr);
    // Índices de las entradas que coinciden con lo escrito, de mejor a peor. Sin texto, todas en su orden.
    [[nodiscard]] TArray<int32> SearchGraphCatalog(const TArray<FGraphCatalogEntry>& Entries, std::string_view Query);

    // Id del nodo nuevo, o 0.
    int32 CreateGraphNode(Scripting::FGraph& Graph, const FGraphCatalogEntry& Entry, FString* OutError = nullptr);
    // El primer pin del nodo al que se puede conectar From.
    [[nodiscard]] bool FindCompatiblePin(const Scripting::FGraph& Graph, const FGraphPinEnd& From, int32 Node, FName& OutPin);
    // ¿Se pueden conectar, sea cual sea la salida? Si no, OutError dice por qué.
    [[nodiscard]] bool CanConnectPins(const Scripting::FGraph& Graph, const FGraphPinEnd& A, const FGraphPinEnd& B, FString* OutError = nullptr);
    // Un nombre libre: «MiEvento1», «MiEvento2»... Así nadie está obligado a escribir uno.
    [[nodiscard]] FName MakeFreeGraphName(const Scripting::FGraph& Graph, std::string_view Base);
}
