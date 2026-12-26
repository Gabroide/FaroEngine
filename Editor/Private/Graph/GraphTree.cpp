// GraphTree.cpp — ver GraphTree.h.
#include "Graph/GraphTree.h"

#include <algorithm>

namespace Faro::Editor
{
    using namespace Faro::Scripting;

    namespace
    {
        constexpr int32 LooseGroup = 1;
        constexpr int32 CommentGroup = 2;

        int32 CountExecOutputs(const FGraphNode& Node)
        {
            return static_cast<int32>(std::ranges::count_if(Node.Outputs, [](const FGraphPin& Pin) { return Pin.Type.IsExec(); }));
        }

        // Al nivel de un árbol no le hace falta el punto final.
        FString WithoutPeriod(const FString& Text)
        {
            std::string_view View = Text.View();
            if (View.ends_with('.'))
            {
                View.remove_suffix(1);
            }
            return FString(View);
        }

        class FTreeBuilder
        {
        public:
            FTreeBuilder(const FGraphCanvas& InCanvas, const FGraphMarks& InMarks) : Canvas(InCanvas), Marks(InMarks), Graph(InCanvas.GetGraph()) {}

            TArray<FGraphTreeRow> Build()
            {
                for (const FGraphNode& Node : Graph.GetNodes())
                {
                    if (Node.IsEvent())
                    {
                        AddNode(Node, 0);
                        if (const FGraphConnection* const Next = Graph.FindConnectionFrom({Node.Id, "Then"}))
                        {
                            AddChain(Next->To.Node, 1, {Next->From, true});
                        }
                    }
                }
                AddLoose();
                if (!Canvas.GetDocument().Comments.empty())
                {
                    AddGroup(CommentGroup, FARO_TEXT("Grafo", "Arbol.Comentarios", "Comentarios"));
                    for (const FGraphComment& Comment : Canvas.GetDocument().Comments)
                    {
                        Rows.push_back({{EGraphRowKind::Comment, Comment.Id, {}}, 1, FormatText(FARO_TEXT("Grafo", "Desc.Comentario", "Comentario: {}"), Comment.Text)});
                    }
                }
                return std::move(Rows);
            }

        private:
            void AddGroup(int32 Id, const FText& Name) { Rows.push_back({{EGraphRowKind::Group, Id, {}}, 0, Name.ToString(), true}); }

            void AddReference(int32 Node, int32 Depth, const FGraphPinEnd& From)
            {
                Rows.push_back({{EGraphRowKind::Reference, Node, From}, Depth,
                                FormatText(FARO_TEXT("Grafo", "Arbol.Referencia", "Va a {}, que ya está en el árbol"), Graph.DescribeNode(Node))});
            }

            // Id y lo que se ejecuta después, uno detrás de otro.
            void AddChain(int32 Id, int32 Depth, FGraphPinEnd From)
            {
                for (;;)
                {
                    if (Visited.contains(Id))
                    {
                        AddReference(Id, Depth, From);
                        return;
                    }
                    const FGraphNode& Node = *Graph.FindNode(Id);
                    AddNode(Node, Depth);
                    if (CountExecOutputs(Node) != 1)
                    {
                        return; // cada salida ya lleva debajo lo suyo
                    }
                    const auto Output = std::ranges::find_if(Node.Outputs, [](const FGraphPin& Pin) { return Pin.Type.IsExec(); });
                    const FGraphConnection* const Next = Graph.FindConnectionFrom({Id, Output->Name});
                    if (Next == nullptr)
                    {
                        return;
                    }
                    From = {Next->From, true};
                    Id = Next->To.Node;
                }
            }

            // El nodo, sus pines y lo que cuelga de ellos.
            void AddNode(const FGraphNode& Node, int32 Depth)
            {
                Visited.insert(Node.Id);
                const bool bSplits = CountExecOutputs(Node) > 1;
                const FString State = DescribeMarks(Marks, Node.Id);
                const FString Name = Graph.DescribeNode(Node.Id);
                Rows.push_back({{EGraphRowKind::Node, Node.Id, {}}, Depth, State.IsEmpty() ? Name : FString::Printf("{}, {}", Name, State),
                                bSplits || Node.IsEvent()});
                for (const bool bOutput : {false, true})
                {
                    for (const FGraphPin& Pin : bOutput ? Node.Outputs : Node.Inputs)
                    {
                        const FGraphPinEnd End{{Node.Id, Pin.Name}, bOutput};
                        Rows.push_back({{EGraphRowKind::Pin, Node.Id, End}, Depth + 1, WithoutPeriod(Canvas.DescribePin(End)), true});
                        if (bOutput && Pin.Type.IsExec() && bSplits)
                        {
                            if (const FGraphConnection* const Next = Graph.FindConnectionFrom(End.Pin))
                            {
                                AddChain(Next->To.Node, Depth + 2, End);
                            }
                        }
                        else if (!bOutput && !Pin.Type.IsExec())
                        {
                            AddSource(End, Depth + 2);
                        }
                    }
                }
            }

            // El nodo que calcula el valor de una entrada. Los que además se ejecutan van en su camino.
            void AddSource(const FGraphPinEnd& Input, int32 Depth)
            {
                const FGraphConnection* const Source = Graph.FindConnectionTo(Input.Pin);
                const FGraphNode* const Node = Source != nullptr ? Graph.FindNode(Source->From.Node) : nullptr;
                if (Node == nullptr || !Node->IsPure())
                {
                    return;
                }
                if (!Visited.contains(Node->Id))
                {
                    AddNode(*Node, Depth);
                    return;
                }
                Rows.push_back({{EGraphRowKind::Reference, Node->Id, Input}, Depth,
                                FormatText(FARO_TEXT("Grafo", "Arbol.Valor", "Toma el valor de {}, que ya está en el árbol"), Graph.DescribeNode(Node->Id))});
            }

            // Lo que no cuelga de ningún evento: los principios de camino antes que sus continuaciones, y al
            // final los bucles sueltos, que no tienen principio.
            void AddLoose()
            {
                const auto HasUser = [this](const FGraphNode& Node)
                {
                    return std::ranges::any_of(Graph.GetConnections(),
                                               [&](const FGraphConnection& Connection)
                                               {
                                                   return Node.IsPure() ? Connection.From.Node == Node.Id
                                                                        : Connection.To.Node == Node.Id && Node.FindInput(Connection.To.Pin) != nullptr &&
                                                                              Node.FindInput(Connection.To.Pin)->Type.IsExec();
                                               });
                };
                bool bGroup = false;
                for (const int32 Pass : {0, 1, 2, 3}) // 0: caminos; 1: bucles; 2: valores que nadie usa; 3: el resto
                {
                    for (const FGraphNode& Node : Graph.GetNodes())
                    {
                        if (Visited.contains(Node.Id) || Node.IsPure() != (Pass >= 2) || (Pass % 2 == 0 && HasUser(Node)))
                        {
                            continue;
                        }
                        if (!bGroup)
                        {
                            bGroup = true;
                            AddGroup(LooseGroup, FARO_TEXT("Grafo", "Arbol.Sueltos", "Sin conectar a ningún evento"));
                        }
                        Node.IsPure() ? AddNode(Node, 1) : AddChain(Node.Id, 1, {});
                    }
                }
            }

            const FGraphCanvas& Canvas;
            const FGraphMarks& Marks;
            const FGraph& Graph;
            std::set<int32> Visited;
            TArray<FGraphTreeRow> Rows;
        };
    }

    TArray<FGraphTreeRow> BuildGraphTree(const FGraphCanvas& Canvas, const FGraphMarks& Marks) { return FTreeBuilder(Canvas, Marks).Build(); }

    bool IsTreeRowSelected(const FGraphTreeRow& Row, const FGraphCanvas& Canvas)
    {
        switch (Row.Ref.Kind)
        {
        case EGraphRowKind::Pin: return Canvas.GetCurrentPin() == Row.Ref.Pin;
        case EGraphRowKind::Node:
        case EGraphRowKind::Reference: return !Canvas.GetCurrentPin() && Canvas.GetMainNode() == Row.Ref.Id;
        case EGraphRowKind::Comment: return Canvas.GetMainNode() == 0 && Canvas.GetSelectedComments().contains(Row.Ref.Id);
        case EGraphRowKind::Group: return !Canvas.HasSelection();
        }
        return false;
    }

    int32 FindTreeRow(const TArray<FGraphTreeRow>& Rows, const FGraphCanvas& Canvas)
    {
        const auto Found = std::ranges::find_if(
            Rows, [&Canvas](const FGraphTreeRow& Row)
            { return Row.Ref.Kind != EGraphRowKind::Reference && Row.Ref.Kind != EGraphRowKind::Group && IsTreeRowSelected(Row, Canvas); });
        return Found != Rows.end() ? static_cast<int32>(Found - Rows.begin()) : INDEX_NONE;
    }

    void ApplyTreeRow(const FGraphTreeRow& Row, FGraphCanvas& Canvas)
    {
        switch (Row.Ref.Kind)
        {
        case EGraphRowKind::Node:
        case EGraphRowKind::Reference:
            Canvas.ClearSelection(); // SelectNode conserva el pin actual si es del mismo nodo
            Canvas.SelectNode(Row.Ref.Id);
            break;
        case EGraphRowKind::Pin: Canvas.SelectPin(Row.Ref.Pin); break;
        case EGraphRowKind::Comment: Canvas.SelectComment(Row.Ref.Id); break;
        case EGraphRowKind::Group: Canvas.ClearSelection(); break;
        }
    }

    FString DescribeMarks(const FGraphMarks& Marks, int32 Node)
    {
        TArray<FString> Parts;
        if (Marks.Paused == Node && Node != 0)
        {
            Parts.push_back(FARO_TEXT("Grafo", "Marca.Pausa", "en pausa aquí").ToString());
        }
        if (Marks.Breakpoints.contains(Node))
        {
            Parts.push_back(FARO_TEXT("Grafo", "Marca.Ruptura", "punto de ruptura").ToString());
        }
        if (Marks.Faulty.contains(Node))
        {
            Parts.push_back(FARO_TEXT("Grafo", "Marca.Problema", "con un problema").ToString());
        }
        return FString::Join(Parts, ", ");
    }

    FString DescribeNodeFlow(const FGraphCanvas& Canvas, int32 Id, bool bWithName)
    {
        const FGraph& Graph = Canvas.GetGraph();
        const FGraphNode* const Node = Graph.FindNode(Id);
        if (Node == nullptr)
        {
            return {};
        }
        TArray<FString> Parts;
        if (bWithName)
        {
            Parts.push_back(FormatText(FARO_TEXT("Grafo", "Flujo.Nodo", "Nodo {}"), Graph.DescribeNode(Id)));
        }
        if (Node->IsPure())
        {
            Parts.push_back(FARO_TEXT("Grafo", "Flujo.Puro", "se calcula cuando hace falta su valor").ToString());
        }
        else
        {
            // De dónde le llega el turno; un evento no tiene antes, así que se dice lo que sigue.
            TArray<FString> Others;
            const bool bEvent = Node->IsEvent();
            for (const FGraphConnection& Connection : Graph.GetConnections())
            {
                const FGraphPinRef& Own = bEvent ? Connection.From : Connection.To;
                const FGraphPin* const Pin = Own.Node != Id ? nullptr : bEvent ? Node->FindOutput(Own.Pin) : Node->FindInput(Own.Pin);
                if (Pin != nullptr && Pin->Type.IsExec())
                {
                    Others.push_back(Graph.DescribeNode((bEvent ? Connection.To : Connection.From).Node));
                }
            }
            Parts.push_back(Others.empty() ? FARO_TEXT("Grafo", "Flujo.Libre", "ejecución sin conectar").ToString()
                                           : FormatText(FARO_TEXT("Grafo", "Flujo.Conectado", "ejecución conectada a {}"), FString::Join(Others, ", ")));
        }
        if (const FGraphNodeLayout* const Layout = Canvas.FindLayout(Id))
        {
            for (const FGraphPinLayout& Pin : Layout->Pins)
            {
                if (Pin.End.bOutput || Pin.Type == EGraphType::Exec)
                {
                    continue;
                }
                const TArray<FGraphPinEnd> Others = FindConnectedPins(Graph, Pin.End);
                Parts.push_back(!Others.empty() ? FormatText(FARO_TEXT("Grafo", "Flujo.PinConectado", "pin {} conectado a {}"), Pin.Label,
                                                             Canvas.DescribeEnd(Others.front()))
                                : Pin.Value.IsEmpty() ? FormatText(FARO_TEXT("Grafo", "Flujo.PinLibre", "pin {} sin conectar"), Pin.Label)
                                                      : FormatText(FARO_TEXT("Grafo", "Flujo.PinValor", "pin {} sin conectar, valor {}"), Pin.Label, Pin.Value));
            }
        }
        return FString::Printf("{}.", FString::Join(Parts, ", "));
    }

    std::optional<FGraphPinEnd> FindContinuationPin(const FGraph& Graph, int32 Id, const std::optional<FGraphPinEnd>& Current)
    {
        const FGraphNode* const Node = Graph.FindNode(Id);
        if (Node == nullptr)
        {
            return std::nullopt;
        }
        const auto IsExecOutput = [Node](FName Name)
        {
            const FGraphPin* const Pin = Node->FindOutput(Name);
            return Pin != nullptr && Pin->Type.IsExec();
        };
        if (Current && Current->bOutput && Current->Pin.Node == Id && IsExecOutput(Current->Pin.Pin))
        {
            return Current;
        }
        if (Node->Kind == EGraphNodeKind::ForLoop)
        {
            return FGraphPinEnd{{Id, "Completed"}, true}; // después del bucle, no dentro
        }
        std::optional<FGraphPinEnd> First;
        for (const FGraphPin& Pin : Node->Outputs)
        {
            if (Pin.Type.IsExec())
            {
                const FGraphPinEnd End{{Id, Pin.Name}, true};
                if (Graph.FindConnectionFrom(End.Pin) == nullptr)
                {
                    return End; // la primera libre
                }
                First = First ? First : End;
            }
        }
        return First;
    }

    TArray<FGraphPinEnd> FindConnectablePins(const FGraphCanvas& Canvas, const FGraphPinEnd& From)
    {
        TArray<FGraphPinEnd> Result;
        const TArray<FGraphPinEnd> Connected = FindConnectedPins(Canvas.GetGraph(), From);
        for (const FGraphItem& Item : Canvas.GetItemOrder())
        {
            const FGraphNode* const Node = Item.bComment ? nullptr : Canvas.GetGraph().FindNode(Item.Id);
            if (Node == nullptr)
            {
                continue;
            }
            for (const FGraphPin& Pin : From.bOutput ? Node->Inputs : Node->Outputs)
            {
                const FGraphPinEnd Other{{Item.Id, Pin.Name}, !From.bOutput};
                if (std::ranges::find(Connected, Other) == Connected.end() && CanConnectPins(Canvas.GetGraph(), From, Other))
                {
                    Result.push_back(Other);
                }
            }
        }
        return Result;
    }

    TArray<FGraphPinEnd> FindConnectedPins(const FGraph& Graph, const FGraphPinEnd& End)
    {
        TArray<FGraphPinEnd> Result;
        for (const FGraphConnection& Connection : Graph.GetConnections())
        {
            if ((End.bOutput ? Connection.From : Connection.To) == End.Pin)
            {
                Result.push_back({End.bOutput ? Connection.To : Connection.From, !End.bOutput});
            }
        }
        return Result;
    }
}
