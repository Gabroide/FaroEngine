// GraphCompiler.cpp — comprobación del grafo y generación de bytecode (ver GraphCompiler.h).
//
// El código de cada nodo de ejecución se genera una sola vez y las conexiones de ejecución son saltos,
// de modo que dos eventos pueden compartir nodos. El orden dentro de un nodo es siempre: calcular sus
// entradas, Statement, hacer lo suyo y saltar al siguiente.
#include "Graph/GraphCompiler.h"

#include <algorithm>
#include <set>

#include "Assert.h"
#include "Reflection/Registry.h"

namespace Faro::Scripting
{
    int32 FGraphProgram::FindEvent(FName Name) const
    {
        const auto It = std::ranges::find(Events, Name, &FGraphEventEntry::Name);
        return It != Events.end() ? static_cast<int32>(It - Events.begin()) : -1;
    }

    int32 FGraphProgram::FindVariable(FName Name) const
    {
        const auto It = std::ranges::find(Variables, Name, &FGraphVariable::Name);
        return It != Variables.end() ? static_cast<int32>(It - Variables.begin()) : -1;
    }

    namespace
    {
        class FCompiler
        {
        public:
            explicit FCompiler(const FGraph& InGraph) : Graph(InGraph) {}

            FGraphCompileResult Run()
            {
                Validate();
                if (!bHasErrors)
                {
                    DeclareEvents();
                    while (!Pending.empty())
                    {
                        const int32 NodeId = Pending.back();
                        Pending.pop_back();
                        if (!Addresses.contains(NodeId))
                        {
                            EmitNode(*Graph.FindNode(NodeId));
                        }
                    }
                    ResolveJumps();
                    WarnAboutUnusedNodes();
                }
                FGraphCompileResult Result;
                if (!bHasErrors)
                {
                    Result.Program = std::make_shared<const FGraphProgram>(std::move(Program));
                }
                Result.Messages = std::move(Messages);
                return Result;
            }

        private:
            void AddError(int32 Node, FName Pin, FString Text)
            {
                bHasErrors = true;
                Messages.push_back({true, Node, Pin, std::move(Text)});
            }

            // --- Comprobaciones ---------------------------------------------------------------------

            void Validate()
            {
                Program.GraphId = Graph.GetId();
                Program.ParentClassName = Graph.GetParentClassName();
                Program.Variables = Graph.GetVariables();
                const UClass* Parent = FReflectionRegistry::FindClass(Program.ParentClassName);
                if (Parent == nullptr || !Parent->IsChildOf(UObject::StaticClass()))
                {
                    AddError(0, {}, FormatText(FARO_TEXT("Grafo", "SinClasePadre", "No existe la clase {}, de la que hereda el grafo."), Program.ParentClassName));
                    return;
                }
                for (const FGraphNode& Node : Graph.GetNodes())
                {
                    FString Error;
                    if (!Graph.IsNodeUpToDate(Node, &Error))
                    {
                        AddError(Node.Id, {}, std::move(Error));
                    }
                }
                for (const FGraphConnection& Connection : Graph.GetConnections())
                {
                    FString Error;
                    if (!Graph.CanConnect(Connection.From, Connection.To, &Error))
                    {
                        AddError(Connection.To.Node, Connection.To.Pin, std::move(Error));
                    }
                }
            }

            // ¿Se ha ejecutado Source cuando se ejecuta Target?
            bool ExecReaches(int32 Source, int32 Target) const
            {
                std::set<int32> Visited;
                TArray<int32> Open{Source};
                while (!Open.empty())
                {
                    const int32 Current = Open.back();
                    Open.pop_back();
                    if (Current == Target)
                    {
                        return true;
                    }
                    if (!Visited.insert(Current).second)
                    {
                        continue;
                    }
                    for (const FGraphPin& Pin : Graph.FindNode(Current)->Outputs)
                    {
                        const FGraphConnection* Next = Pin.Type.IsExec() ? Graph.FindConnectionFrom({Current, Pin.Name}) : nullptr;
                        if (Next != nullptr)
                        {
                            Open.push_back(Next->To.Node);
                        }
                    }
                }
                return false;
            }

            void WarnAboutUnusedNodes()
            {
                for (const FGraphNode& Node : Graph.GetNodes())
                {
                    if (!Node.IsPure() && !Addresses.contains(Node.Id))
                    {
                        Messages.push_back({false, Node.Id, {}, FormatText(FARO_TEXT("Grafo", "NoSeEjecuta", "{} no se ejecutará: ningún evento llega hasta ahí."),
                                                                          Graph.DescribeNode(Node.Id))});
                    }
                }
            }

            // --- Utilidades de emisión --------------------------------------------------------------

            int32 Here() const { return static_cast<int32>(Program.Code.size()); }

            int32 Emit(EGraphOp Op, int32 Node, int32 A = 0, int32 B = 0, int32 C = 0)
            {
                Program.Code.push_back({Op, Node, A, B, C});
                return Here() - 1;
            }

            int32 NewRegister(FGraphValue Initial)
            {
                Program.Registers.push_back(std::move(Initial));
                return static_cast<int32>(Program.Registers.size()) - 1;
            }

            int32 AddName(FName Name)
            {
                Program.Names.push_back(Name);
                return static_cast<int32>(Program.Names.size()) - 1;
            }

            int32 GetOutputRegister(const FGraphNode& Node, FName PinName)
            {
                const auto [It, bNew] = Program.OutputRegisters.try_emplace({Node.Id, PinName}, -1);
                if (bNew)
                {
                    It->second = NewRegister(FGraphValue::MakeDefault(Node.FindOutput(PinName)->Type.Kind));
                }
                return It->second;
            }

            // Sigue la salida de ejecución o, si no lleva a ningún sitio, termina la cadena.
            void EmitExecOutput(const FGraphNode& Node, FName PinName)
            {
                if (const FGraphConnection* Connection = Graph.FindConnectionFrom({Node.Id, PinName}))
                {
                    JumpsToNodes.push_back({Emit(EGraphOp::Jump, Node.Id), Connection->To.Node});
                    Pending.push_back(Connection->To.Node);
                }
                else
                {
                    Emit(EGraphOp::PopFlow, Node.Id);
                }
            }

            void ResolveJumps()
            {
                for (const auto& [Instruction, Node] : JumpsToNodes)
                {
                    Program.Code[static_cast<size_t>(Instruction)].A = Addresses.at(Node);
                }
            }

            // --- Datos ------------------------------------------------------------------------------

            // Consumer es el nodo de ejecución para el que se calcula. Devuelve el registro del valor.
            int32 EmitInput(const FGraphNode& Node, const FGraphPin& Pin, const FGraphNode& Consumer)
            {
                const FGraphPinRef Input{Node.Id, Pin.Name};
                const FGraphConnection* Connection = Graph.FindConnectionTo(Input);
                int32 Register = -1;
                if (Connection == nullptr)
                {
                    Register = NewRegister(Pin.Default);
                    if (Node.Kind == EGraphNodeKind::CallFunction && Pin.Name == FName("Target"))
                    {
                        if (CanAssign(FGraphType::Object(Program.ParentClassName), Pin.Type))
                        {
                            Emit(EGraphOp::LoadSelf, Node.Id, Register);
                        }
                        else
                        {
                            AddError(Node.Id, Pin.Name, FormatText(FARO_TEXT("Grafo", "FaltaObjeto", "{} necesita que se conecte un {}."),
                                                                   Graph.DescribeNode(Node.Id), Pin.Type.Describe()));
                        }
                    }
                }
                else
                {
                    const FGraphNode& Source = *Graph.FindNode(Connection->From.Node);
                    Register = GetOutputRegister(Source, Connection->From.Pin);
                    if (Source.IsPure())
                    {
                        EmitPureNode(Source, Consumer);
                    }
                    else if (!ExecReaches(Source.Id, Consumer.Id))
                    {
                        AddError(Node.Id, Pin.Name, FormatText(FARO_TEXT("Grafo", "ValorPosterior", "{} usa un valor de {}, que no se ejecuta antes."),
                                                               Graph.DescribeNode(Node.Id), Graph.DescribeNode(Source.Id)));
                    }
                    if (Pin.Type.Kind == EGraphType::Number && Source.FindOutput(Connection->From.Pin)->Type.Kind == EGraphType::Integer)
                    {
                        const int32 Converted = NewRegister(Pin.Default);
                        Emit(EGraphOp::ToNumber, Node.Id, Converted, Register);
                        Register = Converted;
                    }
                }
                Program.InputRegisters[Input] = Register;
                return Register;
            }

            void EmitPureNode(const FGraphNode& Node, const FGraphNode& Consumer)
            {
                // Si varias entradas del mismo nodo dependen de él, se calcula una sola vez.
                if (!Evaluated.insert(Node.Id).second)
                {
                    return;
                }
                if (Node.Kind == EGraphNodeKind::CallFunction)
                {
                    EmitCallFunction(Node, Consumer);
                    return;
                }
                check(Node.Kind == EGraphNodeKind::GetVariable);
                const int32 Register = GetOutputRegister(Node, "Value");
                const int32 Variable = Program.FindVariable(Node.Member);
                if (Variable >= 0)
                {
                    Emit(EGraphOp::LoadVariable, Node.Id, Register, Variable);
                }
                else
                {
                    Emit(EGraphOp::LoadProperty, Node.Id, Register, AddName(Node.Member));
                }
            }

            int32 AddCallSite(const FGraphNode& Node, const FGraphNode& Consumer)
            {
                FGraphCallSite Site;
                Site.Function = Node.Member;
                for (const FGraphPin& Pin : Node.Inputs)
                {
                    if (Pin.Type.IsExec())
                    {
                        continue;
                    }
                    const int32 Register = EmitInput(Node, Pin, Consumer);
                    if (Node.Kind == EGraphNodeKind::CallFunction && Pin.Name == FName("Target"))
                    {
                        Site.Target = Register;
                    }
                    else
                    {
                        Site.Arguments.push_back(Register);
                    }
                }
                if (Node.FindOutput("Result") != nullptr)
                {
                    Site.Result = GetOutputRegister(Node, "Result");
                }
                Program.CallSites.push_back(std::move(Site));
                return static_cast<int32>(Program.CallSites.size()) - 1;
            }

            void EmitCallFunction(const FGraphNode& Node, const FGraphNode& Consumer)
            {
                const int32 Site = AddCallSite(Node, Consumer);
                if (!Node.IsPure())
                {
                    Emit(EGraphOp::Statement, Node.Id);
                }
                Emit(EGraphOp::CallFunction, Node.Id, Site);
            }

            // --- Ejecución --------------------------------------------------------------------------

            void DeclareEvents()
            {
                // Todos antes que el código: CallEvent se refiere a ellos por su posición.
                for (const FGraphNode& Node : Graph.GetNodes())
                {
                    if (!Node.IsEvent())
                    {
                        continue;
                    }
                    FGraphEventEntry Entry;
                    Entry.Name = Node.Member;
                    Entry.Node = Node.Id;
                    for (const FGraphPin& Pin : Node.Outputs)
                    {
                        if (!Pin.Type.IsExec())
                        {
                            Entry.ParameterTypes.push_back(Pin.Type);
                            Entry.ParameterRegisters.push_back(GetOutputRegister(Node, Pin.Name));
                        }
                    }
                    Program.Events.push_back(std::move(Entry));
                    Pending.push_back(Node.Id);
                }
            }

            void EmitNode(const FGraphNode& Node)
            {
                Evaluated.clear();
                Addresses[Node.Id] = Here();
                const auto Input = [&](FName PinName) { return EmitInput(Node, *Node.FindInput(PinName), Node); };
                switch (Node.Kind)
                {
                case EGraphNodeKind::Event:
                case EGraphNodeKind::CustomEvent:
                    Program.Events[static_cast<size_t>(Program.FindEvent(Node.Member))].Address = Here();
                    Emit(EGraphOp::Statement, Node.Id);
                    EmitExecOutput(Node, "Then");
                    break;
                case EGraphNodeKind::CallFunction:
                    EmitCallFunction(Node, Node);
                    EmitExecOutput(Node, "Then");
                    break;
                case EGraphNodeKind::CallEvent:
                {
                    const int32 Site = AddCallSite(Node, Node);
                    Emit(EGraphOp::Statement, Node.Id);
                    Emit(EGraphOp::CallEvent, Node.Id, Site, Program.FindEvent(Node.Member));
                    EmitExecOutput(Node, "Then");
                    break;
                }
                case EGraphNodeKind::SetVariable:
                {
                    const int32 Value = Input("Value");
                    const int32 Variable = Program.FindVariable(Node.Member);
                    Emit(EGraphOp::Statement, Node.Id);
                    if (Variable >= 0)
                    {
                        Emit(EGraphOp::StoreVariable, Node.Id, Variable, Value);
                    }
                    else
                    {
                        Emit(EGraphOp::StoreProperty, Node.Id, AddName(Node.Member), Value);
                    }
                    EmitExecOutput(Node, "Then");
                    break;
                }
                case EGraphNodeKind::Branch:
                {
                    const int32 Condition = Input("Condition");
                    Emit(EGraphOp::Statement, Node.Id);
                    const int32 Jump = Emit(EGraphOp::JumpIfFalse, Node.Id, Condition);
                    EmitExecOutput(Node, "True");
                    PatchTarget(Jump);
                    EmitExecOutput(Node, "False");
                    break;
                }
                case EGraphNodeKind::Sequence:
                    Emit(EGraphOp::Statement, Node.Id);
                    for (size_t Index = 0; Index < Node.Outputs.size(); ++Index)
                    {
                        // El último paso no necesita volver aquí.
                        const bool bLast = Index + 1 == Node.Outputs.size();
                        const int32 Push = bLast ? -1 : Emit(EGraphOp::PushFlow, Node.Id);
                        EmitExecOutput(Node, Node.Outputs[Index].Name);
                        if (!bLast)
                        {
                            Program.Code[static_cast<size_t>(Push)].A = Here();
                        }
                    }
                    break;
                case EGraphNodeKind::ForLoop:
                {
                    const int32 First = Input("First");
                    const int32 Last = Input("Last");
                    EmitForLoop(Node, First, Last);
                    break;
                }
                case EGraphNodeKind::Delay:
                {
                    const int32 Seconds = Input("Seconds");
                    Emit(EGraphOp::Statement, Node.Id);
                    Emit(EGraphOp::Delay, Node.Id, Seconds);
                    EmitExecOutput(Node, "Then"); // Aquí empieza la continuación.
                    break;
                }
                case EGraphNodeKind::GetVariable: check(false); break; // Es puro: nadie salta a él.
                }
            }

            // El destino de un JumpIfFalse ya emitido es la instrucción siguiente.
            void PatchTarget(int32 Instruction) { Program.Code[static_cast<size_t>(Instruction)].B = Here(); }

            void EmitForLoop(const FGraphNode& Node, int32 First, int32 LastInput)
            {
                // Se copia el límite: su registro puede cambiar mientras se ejecuta el cuerpo.
                const int32 Index = GetOutputRegister(Node, "Index");
                const int32 Last = NewRegister(FGraphValue::MakeDefault(EGraphType::Integer));
                const int32 Condition = NewRegister(FGraphValue::MakeDefault(EGraphType::Bool));
                Emit(EGraphOp::Statement, Node.Id);
                Emit(EGraphOp::Move, Node.Id, Last, LastInput);
                Emit(EGraphOp::Move, Node.Id, Index, First);
                Emit(EGraphOp::LessOrEqual, Node.Id, Condition, Index, Last);
                const int32 SkipAll = Emit(EGraphOp::JumpIfFalse, Node.Id, Condition);
                const int32 Push = Emit(EGraphOp::PushFlow, Node.Id);
                EmitExecOutput(Node, "Body");
                Program.Code[static_cast<size_t>(Push)].A = Here();
                // Se compara antes de sumar: con el mayor entero posible como límite, sumar primero desbordaría.
                Emit(EGraphOp::Less, Node.Id, Condition, Index, Last);
                const int32 Exit = Emit(EGraphOp::JumpIfFalse, Node.Id, Condition);
                Emit(EGraphOp::Increment, Node.Id, Index);
                Emit(EGraphOp::Jump, Node.Id, Push);
                PatchTarget(SkipAll);
                PatchTarget(Exit);
                EmitExecOutput(Node, "Completed");
            }

            struct FNodeJump
            {
                int32 Instruction;
                int32 Node;
            };

            const FGraph& Graph;
            FGraphProgram Program;
            TArray<FGraphCompileMessage> Messages;
            bool bHasErrors = false;
            TArray<int32> Pending;          // Nodos de ejecución por generar.
            std::map<int32, int32> Addresses; // Nodo -> primera instrucción.
            TArray<FNodeJump> JumpsToNodes;
            std::set<int32> Evaluated; // Nodos puros ya calculados para el nodo de ejecución actual.
        };
    }

    FGraphCompileResult CompileGraph(const FGraph& Graph)
    {
        return FCompiler(Graph).Run();
    }
}
