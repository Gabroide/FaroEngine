// Graph.h — FGraph: el modelo de un grafo visual (nodos, pines, conexiones y variables).
//
// Es solo la descripción: no se ejecuta. CompileGraph (GraphCompiler.h) la convierte en un programa
// y FGraphInstance (GraphVM.h) lo ejecuta. Tampoco sabe nada de posiciones ni de dibujo: la vista
// (11C) se apoya en este modelo, y todo lo que rechaza lo explica con una frase que se puede anunciar.
//
//   FGraph Grafo("APuerta");
//   const int32 Entrar = Grafo.AddEvent(EGraphEvent::BeginOverlap);
//   const int32 Abrir = Grafo.AddFunctionCall("APuerta", "Abrir");
//   Grafo.Connect({Entrar, "Then"}, {Abrir, "Exec"});
//
// Hay dos clases de nodos:
//  - Los que tienen pines de ejecución se ejecutan cuando les llega el turno.
//  - Los "puros" (leer una variable, llamar a una función const que devuelve algo) no los tienen: se
//    calculan cada vez que un nodo de ejecución necesita su valor, así que siempre está al día.
//
// Nombres de pin (únicos entre las entradas de un nodo, y entre las salidas):
//   Exec, Then        ejecución: entrada y salida
//   Target, Result    objeto al que se llama y valor devuelto
//   Value             leer y escribir una variable
//   Condition, True, False                        Branch
//   Then0, Then1...                               Sequence
//   First, Last, Body, Index, Completed           ForLoop (Last incluido)
//   Seconds                                       Delay
//   los parámetros de una función o de un evento llevan el suyo
#pragma once

#include "Containers/Array.h"
#include "Graph/GraphTypes.h"

namespace Faro
{
    class FMemoryReader;
    class FMemoryWriter;
}

namespace Faro::Scripting
{
    enum class EGraphNodeKind : uint8
    {
        Event,       // Lo dispara el motor (EGraphEvent).
        CustomEvent, // Lo dispara el juego por su nombre: C++, un delegado dinámico u otro nodo.
        CallFunction,
        CallEvent, // Ejecuta un evento personalizado del propio grafo.
        GetVariable,
        SetVariable,
        Branch,
        Sequence,
        ForLoop,
        Delay,
    };

    enum class EGraphEvent : uint8
    {
        BeginPlay,
        Tick,         // DeltaSeconds
        EndPlay,      // Reason
        BeginOverlap, // OtherActor, OwnComponent, OtherComponent
        EndOverlap,   // Los mismos
        Hit,          // Los mismos y Location, Normal
    };
    // El nombre con el que se guarda en el nodo y se dispara ("BeginPlay").
    [[nodiscard]] FName GetEventName(EGraphEvent Event);

    struct FGraphPin
    {
        FName Name;
        FGraphType Type;
        FText DisplayName;
        // Valor de una entrada de datos sin conectar.
        FGraphValue Default;
    };

    // Parámetro de un evento personalizado.
    struct FGraphParameter
    {
        FName Name;
        FGraphType Type;
    };

    struct FGraphNode
    {
        int32 Id = 0; // No se reutiliza. 0 = ninguno.
        EGraphNodeKind Kind = EGraphNodeKind::Branch;
        FName Member;    // Evento, función o variable.
        FName ClassName; // Clase que declara la función (CallFunction).
        TArray<FGraphPin> Inputs;
        TArray<FGraphPin> Outputs;

        [[nodiscard]] const FGraphPin* FindInput(FName PinName) const;
        [[nodiscard]] const FGraphPin* FindOutput(FName PinName) const;
        [[nodiscard]] bool IsEvent() const noexcept { return Kind == EGraphNodeKind::Event || Kind == EGraphNodeKind::CustomEvent; }
        // Sin pines de ejecución.
        [[nodiscard]] bool IsPure() const;
    };

    struct FGraphPinRef
    {
        int32 Node = 0;
        FName Pin;
        friend bool operator==(const FGraphPinRef&, const FGraphPinRef&) = default;
        friend auto operator<=>(const FGraphPinRef&, const FGraphPinRef&) = default;
    };

    struct FGraphConnection
    {
        FGraphPinRef From; // Una salida.
        FGraphPinRef To;   // Una entrada.
        friend bool operator==(const FGraphConnection&, const FGraphConnection&) = default;
    };

    struct FGraphVariable
    {
        FName Name;
        FGraphType Type;
        FGraphValue Default;
    };

    class FGraph
    {
    public:
        // Clase C++ de la que hereda el grafo: sus funciones y propiedades reflejadas están disponibles.
        explicit FGraph(FName InParentClassName = "AActor");

        // Identifica al grafo en el depurador; se conserva al copiarlo y al recompilarlo.
        [[nodiscard]] uint64 GetId() const noexcept { return Id; }
        [[nodiscard]] FName GetParentClassName() const noexcept { return ParentClassName; }

        // --- Variables ----------------------------------------------------------------------------
        // Sin valor inicial se usa el de su tipo. Falso si el nombre ya existe (también en la clase
        // C++) o si el valor no es del tipo.
        bool AddVariable(FName Name, const FGraphType& Type, const FGraphValue& Default = {}, FString* OutError = nullptr);
        // Los nodos que la usaban quedan, y el compilador los señala.
        bool RemoveVariable(FName Name);
        [[nodiscard]] const FGraphVariable* FindVariable(FName Name) const;
        [[nodiscard]] const TArray<FGraphVariable>& GetVariables() const noexcept { return Variables; }

        // --- Nodos --------------------------------------------------------------------------------
        // Devuelven el Id del nodo, o 0 si no se puede crear (OutError dice por qué).
        // Cada evento puede estar una sola vez en el grafo.
        int32 AddEvent(EGraphEvent Event, FString* OutError = nullptr);
        int32 AddCustomEvent(FName Name, const TArray<FGraphParameter>& Parameters = {}, FString* OutError = nullptr);
        int32 AddFunctionCall(FName ClassName, FName FunctionName, FString* OutError = nullptr);
        int32 AddEventCall(FName EventName, FString* OutError = nullptr);
        // Una variable del grafo o una propiedad reflejada de la clase C++.
        int32 AddGetVariable(FName Name, FString* OutError = nullptr);
        int32 AddSetVariable(FName Name, FString* OutError = nullptr);
        int32 AddBranch();
        int32 AddSequence(int32 NumOutputs = 2); // Entre 2 y MaxSequenceOutputs.
        int32 AddForLoop();
        int32 AddDelay();
        // También quita sus conexiones.
        bool RemoveNode(int32 NodeId);
        [[nodiscard]] const FGraphNode* FindNode(int32 NodeId) const;
        [[nodiscard]] const FGraphNode* FindEvent(FName EventName) const;
        [[nodiscard]] const TArray<FGraphNode>& GetNodes() const noexcept { return Nodes; }

        // Valor de una entrada sin conectar. Los objetos no tienen: solo se conectan.
        bool SetPinDefault(const FGraphPinRef& Input, FGraphValue Value, FString* OutError = nullptr);

        // --- Conexiones ---------------------------------------------------------------------------
        [[nodiscard]] bool CanConnect(const FGraphPinRef& From, const FGraphPinRef& To, FString* OutError = nullptr) const;
        // Una entrada de datos y una salida de ejecución solo admiten una conexión: la nueva sustituye
        // a la anterior.
        bool Connect(const FGraphPinRef& From, const FGraphPinRef& To, FString* OutError = nullptr);
        bool Disconnect(const FGraphPinRef& From, const FGraphPinRef& To);
        [[nodiscard]] const TArray<FGraphConnection>& GetConnections() const noexcept { return Connections; }
        // La conexión que llega a una entrada de datos o sale de una salida de ejecución.
        [[nodiscard]] const FGraphConnection* FindConnectionTo(const FGraphPinRef& Input) const;
        [[nodiscard]] const FGraphConnection* FindConnectionFrom(const FGraphPinRef& Output) const;

        // --- Descripción --------------------------------------------------------------------------
        // "Llamar a Abrir", "Evento Al empezar a jugar"...
        [[nodiscard]] FString DescribeNode(int32 NodeId) const;
        // Comprueba que lo que usa el nodo sigue existiendo con los mismos pines: una función de C++
        // puede cambiar al recargar el módulo de juego.
        [[nodiscard]] bool IsNodeUpToDate(const FGraphNode& Node, FString* OutError = nullptr) const;

        static constexpr int32 MaxSequenceOutputs = 16;

        // --- Disco (GraphAsset.h) -----------------------------------------------------------------
        void Write(FMemoryWriter& Writer) const;
        // Sobre un grafo recién creado. Si devuelve falso (datos dañados), hay que descartarlo.
        bool Read(FMemoryReader& Reader);

    private:
        // Rellena los pines a partir de Kind, Member y ClassName.
        bool BuildPins(FGraphNode& Node, FString& OutError) const;
        int32 AddNode(FGraphNode Node, FString* OutError);
        // ¿Tiene los pines y nombres que el resto del código da por hechos? Para lo leído del disco.
        [[nodiscard]] static bool IsWellFormed(const FGraphNode& Node);
        // Los nombres legibles se guardan en el idioma de quien guardó: se vuelven a pedir.
        void RefreshPinNames();
        // ¿Depende el valor del nodo puro Node, directa o indirectamente, de Dependency?
        [[nodiscard]] bool DependsOn(int32 Node, int32 Dependency) const;

        uint64 Id;
        FName ParentClassName;
        TArray<FGraphNode> Nodes;
        TArray<FGraphConnection> Connections;
        TArray<FGraphVariable> Variables;
        int32 LastNodeId = 0;
    };
}
