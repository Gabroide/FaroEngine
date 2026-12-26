// Graph.cpp — modelo de los grafos: creación de nodos y validación de conexiones (ver Graph.h).
#include "Graph/Graph.h"

#include <algorithm>
#include <array>
#include <atomic>

#include "Assert.h"
#include "Reflection/Registry.h"

namespace Faro::Scripting
{
    namespace
    {
        struct FEventInfo
        {
            EGraphEvent Event;
            const char* Name;
            const char* Source;
        };
        constexpr std::array<FEventInfo, 6> EventInfos{{
            {EGraphEvent::BeginPlay, "BeginPlay", "Al empezar a jugar"},
            {EGraphEvent::Tick, "Tick", "En cada fotograma"},
            {EGraphEvent::EndPlay, "EndPlay", "Al terminar de jugar"},
            {EGraphEvent::BeginOverlap, "BeginOverlap", "Al entrar algo en la zona"},
            {EGraphEvent::EndOverlap, "EndOverlap", "Al salir algo de la zona"},
            {EGraphEvent::Hit, "Hit", "Al chocar"},
        }};

        const FEventInfo* FindEventInfo(FName Name)
        {
            const auto It = std::ranges::find_if(EventInfos, [Name](const FEventInfo& Info) { return Name == FName(Info.Name); });
            return It != EventInfos.end() ? &*It : nullptr;
        }

        FText EventText(const FEventInfo& Info)
        {
            return FARO_TEXT("Grafo", FString("Evento.") + Info.Name, Info.Source);
        }

        // Pines fijos: su nombre legible sale de los textos traducibles.
        FGraphPin MakePin(const char* Name, const FGraphType& Type, const char* Source)
        {
            return {Name, Type, FARO_TEXT("Grafo", FString("Pin.") + Name, Source), FGraphValue::MakeDefault(Type.Kind)};
        }
        FGraphPin ExecInput() { return MakePin("Exec", EGraphType::Exec, "Ejecutar"); }
        FGraphPin ExecOutput() { return MakePin("Then", EGraphType::Exec, "Después"); }

        FText SequenceStepText(int32 Index)
        {
            return FText::AsCultureInvariant(FormatText(FARO_TEXT("Grafo", "Pin.Paso", "Paso {}"), Index + 1));
        }

        // Un parámetro llamado "Target" o "Exec" chocaría con los pines del propio nodo.
        FName MakeUniquePinName(const TArray<FGraphPin>& Pins, FName Wanted)
        {
            const auto IsUsed = [&Pins](FName Name)
            { return std::ranges::any_of(Pins, [Name](const FGraphPin& Pin) { return Pin.Name == Name; }); };
            FName Result = Wanted;
            for (int32 Suffix = 2; IsUsed(Result); ++Suffix)
            {
                Result = FName(FString::Printf("{}_{}", Wanted, Suffix));
            }
            return Result;
        }

        const FGraphPin* FindPin(const TArray<FGraphPin>& Pins, FName Name)
        {
            const auto It = std::ranges::find(Pins, Name, &FGraphPin::Name);
            return It != Pins.end() ? &*It : nullptr;
        }

        bool Fail(FString* OutError, FString Message)
        {
            if (OutError != nullptr)
            {
                *OutError = std::move(Message);
            }
            return false;
        }

        FText FunctionText(const FFunction* Function, FName Name)
        {
            return Function != nullptr ? Function->GetDisplayName() : FText::AsCultureInvariant(Name.ToString());
        }
    }

    FName GetEventName(EGraphEvent Event)
    {
        return EventInfos[static_cast<size_t>(Event)].Name;
    }

    // --- FGraphNode -------------------------------------------------------------------------------

    const FGraphPin* FGraphNode::FindInput(FName PinName) const
    {
        return FindPin(Inputs, PinName);
    }

    const FGraphPin* FGraphNode::FindOutput(FName PinName) const
    {
        return FindPin(Outputs, PinName);
    }

    bool FGraphNode::IsPure() const
    {
        const auto IsExec = [](const FGraphPin& Pin) { return Pin.Type.IsExec(); };
        return std::ranges::none_of(Inputs, IsExec) && std::ranges::none_of(Outputs, IsExec);
    }

    // --- FGraph -----------------------------------------------------------------------------------

    FGraph::FGraph(FName InParentClassName) : ParentClassName(InParentClassName)
    {
        static std::atomic<uint64> LastId{0};
        Id = ++LastId;
    }

    bool FGraph::AddVariable(FName Name, const FGraphType& Type, const FGraphValue& Default, FString* OutError)
    {
        const UClass* Parent = FReflectionRegistry::FindClass(ParentClassName);
        if (Name.IsNone() || FindVariable(Name) != nullptr || (Parent != nullptr && Parent->FindProperty(Name) != nullptr))
        {
            return Fail(OutError, FormatText(FARO_TEXT("Grafo", "NombreEnUso", "Ya existe algo llamado {}, o el nombre está vacío."), Name));
        }
        FGraphVariable Variable{Name, Type, Default};
        if (Default.GetType() == EGraphType::Exec)
        {
            Variable.Default = FGraphValue::MakeDefault(Type.Kind);
        }
        if (Type.IsExec() || !Variable.Default.ConvertTo(Type.Kind))
        {
            return Fail(OutError, FormatText(FARO_TEXT("Grafo", "ValorInicial", "El valor inicial de {} debe ser: {}."), Name, Type.Describe()));
        }
        Variables.push_back(std::move(Variable));
        return true;
    }

    bool FGraph::RemoveVariable(FName Name)
    {
        return std::erase_if(Variables, [Name](const FGraphVariable& Variable) { return Variable.Name == Name; }) > 0;
    }

    const FGraphVariable* FGraph::FindVariable(FName Name) const
    {
        const auto It = std::ranges::find(Variables, Name, &FGraphVariable::Name);
        return It != Variables.end() ? &*It : nullptr;
    }

    bool FGraph::BuildPins(FGraphNode& Node, FString& OutError) const
    {
        const UClass* Parent = FReflectionRegistry::FindClass(ParentClassName);
        switch (Node.Kind)
        {
        case EGraphNodeKind::Event:
        {
            const FEventInfo* Info = FindEventInfo(Node.Member);
            check(Info != nullptr);
            Node.Outputs.push_back(ExecOutput());
            if (Info->Event == EGraphEvent::Tick)
            {
                Node.Outputs.push_back(MakePin("DeltaSeconds", EGraphType::Number, "Segundos transcurridos"));
            }
            else if (Info->Event == EGraphEvent::EndPlay)
            {
                Node.Outputs.push_back(MakePin("Reason", EGraphType::Integer, "Motivo"));
            }
            else if (Info->Event != EGraphEvent::BeginPlay)
            {
                Node.Outputs.push_back(MakePin("OtherActor", FGraphType::Object("AActor"), "El otro actor"));
                Node.Outputs.push_back(MakePin("OwnComponent", FGraphType::Object("UPrimitiveComponent"), "Componente propio"));
                Node.Outputs.push_back(MakePin("OtherComponent", FGraphType::Object("UPrimitiveComponent"), "El otro componente"));
                if (Info->Event == EGraphEvent::Hit)
                {
                    Node.Outputs.push_back(MakePin("Location", EGraphType::Vector, "Lugar"));
                    Node.Outputs.push_back(MakePin("Normal", EGraphType::Vector, "Dirección de la superficie"));
                }
            }
            return true;
        }
        case EGraphNodeKind::CustomEvent:
            return true; // Sus pines los da AddCustomEvent: son la definición, no una copia.
        case EGraphNodeKind::CallEvent:
        {
            const FGraphNode* Event = FindEvent(Node.Member);
            if (Event == nullptr || Event->Kind != EGraphNodeKind::CustomEvent)
            {
                return Fail(&OutError, FormatText(FARO_TEXT("Grafo", "SinEvento", "El grafo no tiene un evento personalizado llamado {}."), Node.Member));
            }
            Node.Inputs.push_back(ExecInput());
            for (const FGraphPin& Pin : Event->Outputs)
            {
                if (!Pin.Type.IsExec())
                {
                    Node.Inputs.push_back(Pin);
                }
            }
            Node.Outputs.push_back(ExecOutput());
            return true;
        }
        case EGraphNodeKind::CallFunction:
        {
            const UClass* Class = FReflectionRegistry::FindClass(Node.ClassName);
            const FFunction* Function = Class != nullptr ? Class->FindFunction(Node.Member) : nullptr;
            if (Function == nullptr)
            {
                return Fail(&OutError, FormatText(FARO_TEXT("Grafo", "SinFuncion", "La clase {} no tiene una función llamada {}."), Node.ClassName, Node.Member));
            }
            // Una función const que devuelve algo solo consulta: no necesita un lugar en el orden.
            if (!Function->IsConst() || !Function->HasReturnValue())
            {
                Node.Inputs.push_back(ExecInput());
                Node.Outputs.push_back(ExecOutput());
            }
            Node.Inputs.push_back(MakePin("Target", FGraphType::Object(Node.ClassName), "Objeto"));
            FGraphType Type;
            for (int32 Index = 0; Index < Function->GetParameterCount(); ++Index)
            {
                const auto& Names = Function->GetMeta().ParameterNames;
                const FName Name = static_cast<size_t>(Index) < Names.size() ? Names[static_cast<size_t>(Index)]
                                                                             : FName(FString::Printf("Parameter{}", Index + 1));
                verify(ToGraphType(Function->GetParameterTypes()[static_cast<size_t>(Index)], Type)); // FARO_FUNCTION no admite otros.
                Node.Inputs.push_back({MakeUniquePinName(Node.Inputs, Name), Type, Function->GetParameterDisplayName(Index),
                                       FGraphValue::MakeDefault(Type.Kind)});
            }
            if (Function->HasReturnValue())
            {
                if (!ToGraphType(Function->GetReturnType(), Type))
                {
                    return Fail(&OutError, FormatText(FARO_TEXT("Grafo", "TipoNoAdmitido", "Un grafo no puede usar {}: es de un tipo que no admite."), Node.Member));
                }
                Node.Outputs.push_back(MakePin("Result", Type, "Resultado"));
            }
            return true;
        }
        case EGraphNodeKind::GetVariable:
        case EGraphNodeKind::SetVariable:
        {
            FGraphType Type;
            FText DisplayName = FText::AsCultureInvariant(Node.Member.ToString());
            const bool bWrite = Node.Kind == EGraphNodeKind::SetVariable;
            if (const FGraphVariable* Variable = FindVariable(Node.Member))
            {
                Type = Variable->Type;
            }
            else
            {
                const FProperty* Property = Parent != nullptr ? Parent->FindProperty(Node.Member) : nullptr;
                if (Property == nullptr)
                {
                    return Fail(&OutError, FormatText(FARO_TEXT("Grafo", "SinVariable", "No existe una variable llamada {}."), Node.Member));
                }
                if (!ToGraphType(Property->GetType(), Type))
                {
                    return Fail(&OutError, FormatText(FARO_TEXT("Grafo", "TipoNoAdmitido", "Un grafo no puede usar {}: es de un tipo que no admite."), Node.Member));
                }
                if (bWrite && Property->IsReadOnly())
                {
                    return Fail(&OutError, FormatText(FARO_TEXT("Grafo", "SoloLectura", "{} es de solo lectura."), Node.Member));
                }
                DisplayName = Property->GetDisplayName();
            }
            const FGraphPin Value{"Value", Type, DisplayName, FGraphValue::MakeDefault(Type.Kind)};
            if (bWrite)
            {
                Node.Inputs = {ExecInput(), Value};
                Node.Outputs = {ExecOutput()};
            }
            else
            {
                Node.Outputs = {Value};
            }
            return true;
        }
        case EGraphNodeKind::Branch:
            Node.Inputs = {ExecInput(), MakePin("Condition", EGraphType::Bool, "Condición")};
            Node.Outputs = {MakePin("True", EGraphType::Exec, "Si se cumple"), MakePin("False", EGraphType::Exec, "Si no se cumple")};
            return true;
        case EGraphNodeKind::Sequence:
            return true; // Los da AddSequence.
        case EGraphNodeKind::ForLoop:
            Node.Inputs = {ExecInput(), MakePin("First", EGraphType::Integer, "Primer número"), MakePin("Last", EGraphType::Integer, "Último número")};
            Node.Outputs = {MakePin("Body", EGraphType::Exec, "En cada vuelta"), MakePin("Index", EGraphType::Integer, "Número actual"),
                            MakePin("Completed", EGraphType::Exec, "Al terminar")};
            return true;
        case EGraphNodeKind::Delay:
            Node.Inputs = {ExecInput(), MakePin("Seconds", EGraphType::Number, "Segundos")};
            Node.Outputs = {ExecOutput()};
            return true;
        }
        return false;
    }

    int32 FGraph::AddNode(FGraphNode Node, FString* OutError)
    {
        FString Error;
        if (!BuildPins(Node, Error))
        {
            Fail(OutError, std::move(Error));
            return 0;
        }
        Node.Id = ++LastNodeId;
        Nodes.push_back(std::move(Node));
        return LastNodeId;
    }

    int32 FGraph::AddEvent(EGraphEvent Event, FString* OutError)
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::Event;
        Node.Member = GetEventName(Event);
        if (FindEvent(Node.Member) != nullptr)
        {
            Fail(OutError, FormatText(FARO_TEXT("Grafo", "EventoRepetido", "El grafo ya tiene el evento {}."),
                                      EventText(EventInfos[static_cast<size_t>(Event)])));
            return 0;
        }
        return AddNode(std::move(Node), OutError);
    }

    int32 FGraph::AddCustomEvent(FName Name, const TArray<FGraphParameter>& Parameters, FString* OutError)
    {
        // Tampoco puede llamarse como una función de C++: quien llame por el nombre no sabría a cuál.
        const UClass* Parent = FReflectionRegistry::FindClass(ParentClassName);
        if (Name.IsNone() || FindEventInfo(Name) != nullptr || FindEvent(Name) != nullptr ||
            (Parent != nullptr && Parent->FindFunction(Name) != nullptr))
        {
            Fail(OutError, FormatText(FARO_TEXT("Grafo", "NombreEnUso", "Ya existe algo llamado {}, o el nombre está vacío."), Name));
            return 0;
        }
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::CustomEvent;
        Node.Member = Name;
        Node.Outputs.push_back(ExecOutput());
        for (const FGraphParameter& Parameter : Parameters)
        {
            if (Parameter.Type.IsExec())
            {
                Fail(OutError, FormatText(FARO_TEXT("Grafo", "ParametroSinTipo", "El parámetro {} necesita un tipo de dato."), Parameter.Name));
                return 0;
            }
            Node.Outputs.push_back({MakeUniquePinName(Node.Outputs, Parameter.Name), Parameter.Type,
                                    FText::AsCultureInvariant(Parameter.Name.ToString()), FGraphValue::MakeDefault(Parameter.Type.Kind)});
        }
        return AddNode(std::move(Node), OutError);
    }

    int32 FGraph::AddFunctionCall(FName ClassName, FName FunctionName, FString* OutError)
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::CallFunction;
        Node.Member = FunctionName;
        Node.ClassName = ClassName;
        return AddNode(std::move(Node), OutError);
    }

    int32 FGraph::AddEventCall(FName EventName, FString* OutError)
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::CallEvent;
        Node.Member = EventName;
        return AddNode(std::move(Node), OutError);
    }

    int32 FGraph::AddGetVariable(FName Name, FString* OutError)
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::GetVariable;
        Node.Member = Name;
        return AddNode(std::move(Node), OutError);
    }

    int32 FGraph::AddSetVariable(FName Name, FString* OutError)
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::SetVariable;
        Node.Member = Name;
        return AddNode(std::move(Node), OutError);
    }

    int32 FGraph::AddBranch()
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::Branch;
        return AddNode(std::move(Node), nullptr);
    }

    int32 FGraph::AddSequence(int32 NumOutputs)
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::Sequence;
        Node.Inputs.push_back(ExecInput());
        for (int32 Index = 0; Index < std::clamp(NumOutputs, 2, MaxSequenceOutputs); ++Index)
        {
            Node.Outputs.push_back({FName(FString::Printf("Then{}", Index)), EGraphType::Exec, SequenceStepText(Index), {}});
        }
        return AddNode(std::move(Node), nullptr);
    }

    int32 FGraph::AddForLoop()
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::ForLoop;
        return AddNode(std::move(Node), nullptr);
    }

    int32 FGraph::AddDelay()
    {
        FGraphNode Node;
        Node.Kind = EGraphNodeKind::Delay;
        return AddNode(std::move(Node), nullptr);
    }

    bool FGraph::RemoveNode(int32 NodeId)
    {
        std::erase_if(Connections, [NodeId](const FGraphConnection& Connection)
                      { return Connection.From.Node == NodeId || Connection.To.Node == NodeId; });
        return std::erase_if(Nodes, [NodeId](const FGraphNode& Node) { return Node.Id == NodeId; }) > 0;
    }

    const FGraphNode* FGraph::FindNode(int32 NodeId) const
    {
        const auto It = std::ranges::find(Nodes, NodeId, &FGraphNode::Id);
        return It != Nodes.end() ? &*It : nullptr;
    }

    const FGraphNode* FGraph::FindEvent(FName EventName) const
    {
        const auto It = std::ranges::find_if(Nodes, [EventName](const FGraphNode& Node) { return Node.IsEvent() && Node.Member == EventName; });
        return It != Nodes.end() ? &*It : nullptr;
    }

    bool FGraph::SetPinDefault(const FGraphPinRef& Input, FGraphValue Value, FString* OutError)
    {
        const auto Node = std::ranges::find(Nodes, Input.Node, &FGraphNode::Id);
        if (Node != Nodes.end())
        {
            const auto Pin = std::ranges::find(Node->Inputs, Input.Pin, &FGraphPin::Name);
            if (Pin != Node->Inputs.end())
            {
                const EGraphType Kind = Pin->Type.Kind;
                if (Kind == EGraphType::Exec || Kind == EGraphType::Object || !Value.ConvertTo(Kind))
                {
                    return Fail(OutError, FormatText(FARO_TEXT("Grafo", "ValorNoValido", "{} no admite ese valor. Su tipo es: {}."),
                                                     Pin->DisplayName, Pin->Type.Describe()));
                }
                Pin->Default = std::move(Value);
                return true;
            }
        }
        return Fail(OutError, FARO_TEXT("Grafo", "SinPin", "Ese pin no existe.").ToString());
    }

    bool FGraph::IsWellFormed(const FGraphNode& Node)
    {
        switch (Node.Kind)
        {
        case EGraphNodeKind::Event: return FindEventInfo(Node.Member) != nullptr;
        case EGraphNodeKind::GetVariable: return Node.Outputs.size() == 1;
        case EGraphNodeKind::SetVariable: return Node.Inputs.size() == 2 && Node.Outputs.size() == 1;
        case EGraphNodeKind::CustomEvent: return Node.Inputs.empty() && !Node.Outputs.empty() && Node.Outputs.front().Type.IsExec();
        case EGraphNodeKind::Sequence:
        {
            const auto IsExec = [](const FGraphPin& Pin) { return Pin.Type.IsExec(); };
            return Node.Inputs.size() == 1 && Node.Outputs.size() <= static_cast<size_t>(MaxSequenceOutputs) &&
                   std::ranges::all_of(Node.Inputs, IsExec) && std::ranges::all_of(Node.Outputs, IsExec);
        }
        case EGraphNodeKind::CallFunction:
        case EGraphNodeKind::CallEvent: return true; // Pueden cambiar: los comprueba IsNodeUpToDate.
        case EGraphNodeKind::Branch:
        case EGraphNodeKind::ForLoop:
        case EGraphNodeKind::Delay: break;
        }
        // Pines fijos: tienen que ser exactamente los suyos.
        FGraph Empty;
        return Empty.IsNodeUpToDate(Node);
    }

    void FGraph::RefreshPinNames()
    {
        for (FGraphNode& Node : Nodes)
        {
            if (Node.Kind == EGraphNodeKind::Sequence)
            {
                Node.Inputs.front().DisplayName = ExecInput().DisplayName;
                for (size_t Index = 0; Index < Node.Outputs.size(); ++Index)
                {
                    Node.Outputs[Index].DisplayName = SequenceStepText(static_cast<int32>(Index));
                }
                continue;
            }
            if (Node.Kind == EGraphNodeKind::CustomEvent)
            {
                Node.Outputs.front().DisplayName = ExecOutput().DisplayName;
                continue;
            }
            FGraphNode Fresh;
            Fresh.Kind = Node.Kind;
            Fresh.Member = Node.Member;
            Fresh.ClassName = Node.ClassName;
            FString Ignored;
            if (!BuildPins(Fresh, Ignored))
            {
                continue; // Lo que usa ya no existe: se queda con los que tenía.
            }
            for (auto [Pins, Source] : {std::pair{&Node.Inputs, &Fresh.Inputs}, std::pair{&Node.Outputs, &Fresh.Outputs}})
            {
                for (FGraphPin& Pin : *Pins)
                {
                    if (const FGraphPin* const Found = FindPin(*Source, Pin.Name))
                    {
                        Pin.DisplayName = Found->DisplayName;
                    }
                }
            }
        }
    }

    // --- Conexiones -------------------------------------------------------------------------------

    bool FGraph::DependsOn(int32 NodeId, int32 Dependency) const
    {
        if (NodeId == Dependency)
        {
            return true;
        }
        const FGraphNode* Node = FindNode(NodeId);
        if (Node == nullptr || !Node->IsPure())
        {
            return false; // El valor de un nodo de ejecución ya está calculado: no arrastra a los anteriores.
        }
        return std::ranges::any_of(Connections, [&](const FGraphConnection& Connection)
                                   { return Connection.To.Node == NodeId && DependsOn(Connection.From.Node, Dependency); });
    }

    bool FGraph::CanConnect(const FGraphPinRef& From, const FGraphPinRef& To, FString* OutError) const
    {
        const FGraphNode* FromNode = FindNode(From.Node);
        const FGraphNode* ToNode = FindNode(To.Node);
        const FGraphPin* Output = FromNode != nullptr ? FromNode->FindOutput(From.Pin) : nullptr;
        const FGraphPin* Input = ToNode != nullptr ? ToNode->FindInput(To.Pin) : nullptr;
        if (Output == nullptr || Input == nullptr)
        {
            return Fail(OutError, FARO_TEXT("Grafo", "SalidaConEntrada", "Una conexión va de una salida a una entrada, y alguna de las dos no existe.").ToString());
        }
        if (FromNode == ToNode)
        {
            return Fail(OutError, FARO_TEXT("Grafo", "MismoNodo", "Un nodo no se puede conectar consigo mismo.").ToString());
        }
        if (!CanAssign(Output->Type, Input->Type))
        {
            return Fail(OutError, FormatText(FARO_TEXT("Grafo", "TiposDistintos", "No se puede conectar {} ({}) con {} ({})."), Output->DisplayName,
                                             Output->Type.Describe(), Input->DisplayName, Input->Type.Describe()));
        }
        // Un ciclo de ejecución es un bucle y es legítimo; uno de datos puros no tendría valor nunca.
        if (!Output->Type.IsExec() && ToNode->IsPure() && DependsOn(From.Node, To.Node))
        {
            return Fail(OutError, FARO_TEXT("Grafo", "CicloDeDatos", "Esa conexión haría que un valor dependiera de sí mismo.").ToString());
        }
        return true;
    }

    bool FGraph::Connect(const FGraphPinRef& From, const FGraphPinRef& To, FString* OutError)
    {
        if (!CanConnect(From, To, OutError))
        {
            return false;
        }
        const bool bExec = FindNode(From.Node)->FindOutput(From.Pin)->Type.IsExec();
        std::erase_if(Connections, [&](const FGraphConnection& Connection)
                      { return bExec ? Connection.From == From : Connection.To == To; });
        Connections.push_back({From, To});
        return true;
    }

    bool FGraph::Disconnect(const FGraphPinRef& From, const FGraphPinRef& To)
    {
        return std::erase(Connections, FGraphConnection{From, To}) > 0;
    }

    const FGraphConnection* FGraph::FindConnectionTo(const FGraphPinRef& Input) const
    {
        const auto It = std::ranges::find(Connections, Input, &FGraphConnection::To);
        return It != Connections.end() ? &*It : nullptr;
    }

    const FGraphConnection* FGraph::FindConnectionFrom(const FGraphPinRef& Output) const
    {
        const auto It = std::ranges::find(Connections, Output, &FGraphConnection::From);
        return It != Connections.end() ? &*It : nullptr;
    }

    // --- Descripción ------------------------------------------------------------------------------

    FString FGraph::DescribeNode(int32 NodeId) const
    {
        const FGraphNode* Node = FindNode(NodeId);
        if (Node == nullptr)
        {
            return FARO_TEXT("Grafo", "Nodo.Ninguno", "Ningún nodo").ToString();
        }
        switch (Node->Kind)
        {
        case EGraphNodeKind::Event:
            return FormatText(FARO_TEXT("Grafo", "Nodo.Evento", "Evento {}"), EventText(*FindEventInfo(Node->Member)));
        case EGraphNodeKind::CustomEvent: return FormatText(FARO_TEXT("Grafo", "Nodo.Evento", "Evento {}"), Node->Member);
        case EGraphNodeKind::CallEvent: return FormatText(FARO_TEXT("Grafo", "Nodo.LlamarEvento", "Llamar al evento {}"), Node->Member);
        case EGraphNodeKind::CallFunction:
        {
            const UClass* Class = FReflectionRegistry::FindClass(Node->ClassName);
            const FText Name = FunctionText(Class != nullptr ? Class->FindFunction(Node->Member) : nullptr, Node->Member);
            return Node->IsPure() ? FormatText(FARO_TEXT("Grafo", "Nodo.Consultar", "Consultar {}"), Name)
                                  : FormatText(FARO_TEXT("Grafo", "Nodo.Llamar", "Llamar a {}"), Name);
        }
        case EGraphNodeKind::GetVariable:
            return FormatText(FARO_TEXT("Grafo", "Nodo.Leer", "Leer {}"), Node->Outputs.front().DisplayName);
        case EGraphNodeKind::SetVariable:
            return FormatText(FARO_TEXT("Grafo", "Nodo.Cambiar", "Cambiar {}"), Node->Inputs.back().DisplayName);
        case EGraphNodeKind::Branch: return FARO_TEXT("Grafo", "Nodo.Bifurcacion", "Bifurcación").ToString();
        case EGraphNodeKind::Sequence: return FARO_TEXT("Grafo", "Nodo.Secuencia", "Secuencia").ToString();
        case EGraphNodeKind::ForLoop: return FARO_TEXT("Grafo", "Nodo.Bucle", "Bucle con contador").ToString();
        case EGraphNodeKind::Delay: return FARO_TEXT("Grafo", "Nodo.Espera", "Espera").ToString();
        }
        return {};
    }

    bool FGraph::IsNodeUpToDate(const FGraphNode& Node, FString* OutError) const
    {
        if (Node.Kind == EGraphNodeKind::CustomEvent || Node.Kind == EGraphNodeKind::Sequence)
        {
            return true;
        }
        FGraphNode Expected;
        Expected.Kind = Node.Kind;
        Expected.Member = Node.Member;
        Expected.ClassName = Node.ClassName;
        FString Error;
        if (!BuildPins(Expected, Error))
        {
            return Fail(OutError, std::move(Error));
        }
        const auto IsSame = [](const FGraphPin& A, const FGraphPin& B) { return A.Name == B.Name && A.Type == B.Type; };
        if (!std::ranges::equal(Node.Inputs, Expected.Inputs, IsSame) || !std::ranges::equal(Node.Outputs, Expected.Outputs, IsSame))
        {
            return Fail(OutError, FormatText(FARO_TEXT("Grafo", "NodoAnticuado", "{} ha cambiado desde que se creó el nodo. Vuelve a añadirlo."), Node.Member));
        }
        return true;
    }
}
