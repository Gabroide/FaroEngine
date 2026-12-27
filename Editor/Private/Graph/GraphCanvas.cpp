// GraphCanvas.cpp — ver GraphCanvas.h.
#include "Graph/GraphCanvas.h"

#include <algorithm>
#include <cmath>

#include "Graph/GraphTree.h"
#include "Reflection/Registry.h"
#include "Reflection/Struct.h"

namespace Faro::Editor
{
    using namespace Faro::Scripting;

    namespace
    {
        constexpr float TextInset = 14.0f;       // del borde del nodo a la etiqueta de un pin
        constexpr float ColumnGap = 24.0f;       // entre entradas y salidas
        constexpr float ValuePadding = 12.0f;
        constexpr float MinValueWidth = 36.0f;
        constexpr float MaxValueWidth = 170.0f;
        constexpr float MinNodeWidth = 130.0f;
        constexpr float CommentPadding = 20.0f;
        constexpr float MinCommentSize = 80.0f;
        // En píxeles de pantalla: lo que se pulsa no puede encoger con el zoom. 24 × 24 es el mínimo de WCAG 2.2.
        constexpr float HitRadius = 12.0f;
        constexpr float WireHitDistance = 7.0f;
        constexpr float DragThreshold = 4.0f;
        constexpr float RevealMargin = 48.0f; // con sitio para la flecha que señala el nodo en pausa

        float Snap(float Value) { return std::round(Value / FGraphCanvas::GridStep) * FGraphCanvas::GridStep; }

        float Distance(const FVector2& A, const FVector2& B) { return std::hypot(A.X - B.X, A.Y - B.Y); }

        FVector2 EvaluateWire(const FGraphCanvas::FWireCurve& Curve, float T)
        {
            const float U = 1.0f - T;
            return Curve.Points[0] * (U * U * U) + Curve.Points[1] * (3.0f * U * U * T) + Curve.Points[2] * (3.0f * U * T * T) + Curve.Points[3] * (T * T * T);
        }

        float DistanceToSegment(const FVector2& Point, const FVector2& A, const FVector2& B)
        {
            const FVector2 Along = B - A;
            const float LengthSquared = FVector2::Dot(Along, Along);
            const float T = LengthSquared > 0.0f ? std::clamp(FVector2::Dot(Point - A, Along) / LengthSquared, 0.0f, 1.0f) : 0.0f;
            return Distance(Point, A + Along * T);
        }

        FGraphRect Union(const FGraphRect& A, const FGraphRect& B)
        {
            const float X = std::min(A.X, B.X);
            const float Y = std::min(A.Y, B.Y);
            return {X, Y, std::max(A.Right(), B.Right()) - X, std::max(A.Bottom(), B.Bottom()) - Y};
        }

        FGraphRect FromCorners(const FVector2& A, const FVector2& B)
        {
            return {std::min(A.X, B.X), std::min(A.Y, B.Y), std::abs(A.X - B.X), std::abs(A.Y - B.Y)};
        }
    }

    FString DescribeGraphValue(const FGraphValue& Value)
    {
        if (Value.GetType() == EGraphType::Bool)
        {
            return (Value.AsBool() ? FARO_TEXT("Grafo", "Valor.Si", "Sí") : FARO_TEXT("Grafo", "Valor.No", "No")).ToString();
        }
        const FString Text = Value.ToString();
        return Text.IsEmpty() ? FARO_TEXT("Grafo", "Valor.Vacio", "vacío").ToString() : Text;
    }

    FGraphCanvas::FGraphCanvas()
    {
        // Ancho aproximado hasta que haya una fuente de verdad: basta para las pruebas.
        MeasureText = [](const FString& Text) { return static_cast<float>(Text.CharCount()) * 6.5f; };
    }

    // --- Documento --------------------------------------------------------------------------------

    void FGraphCanvas::SetDocument(FGraphDocument NewDocument)
    {
        Gesture = EGesture::None;
        LockReason = FString();
        Document = std::move(NewDocument);
        State = SavedState = ++LastState;
        UndoSteps.clear();
        RedoSteps.clear();
        ClearSelection();
        Cursor.reset();
        Zoom = 1.0f;
        Frame();
    }

    void FGraphCanvas::SetLock(FString Reason)
    {
        CancelGesture(); // un cable a medias ya no se podría terminar
        LockReason = std::move(Reason);
    }

    bool FGraphCanvas::ReplaceDocument(const FString& Label, FGraphDocument NewDocument)
    {
        // Lo que se guardaría en disco es todo lo que cuenta: si es igual, no hay cambio.
        if (WriteGraphPayload(NewDocument) == WriteGraphPayload(Document))
        {
            return false;
        }
        return Edit(Label,
                    [&]
                    {
                        Document = std::move(NewDocument);
                        LayoutState = 0;
                        return true;
                    });
    }

    void FGraphCanvas::PushStep(FGraphDocument Before, uint64 BeforeState, const FString& Label)
    {
        UndoSteps.push_back({std::move(Before), BeforeState, Label});
        if (UndoSteps.size() > MaxUndoSteps)
        {
            UndoSteps.erase(UndoSteps.begin());
        }
        RedoSteps.clear();
        State = ++LastState;
        SanitizeSelection();
    }

    bool FGraphCanvas::Edit(const FString& Label, const std::function<bool()>& Change, bool bMerge)
    {
        if (IsGesturing() || IsLocked())
        {
            return false;
        }
        FGraphDocument Before = Document;
        if (!Change())
        {
            Document = std::move(Before);
            return false;
        }
        if (bMerge && RedoSteps.empty() && !UndoSteps.empty() && UndoSteps.back().Label == Label)
        {
            State = ++LastState;
            SanitizeSelection();
            return true;
        }
        PushStep(std::move(Before), State, Label);
        return true;
    }

    bool FGraphCanvas::Step(TArray<FStep>& From, TArray<FStep>& To)
    {
        if (From.empty() || IsGesturing() || IsLocked())
        {
            return false;
        }
        FStep Target = std::move(From.back());
        From.pop_back();
        To.push_back({std::move(Document), State, Target.Label});
        Document = std::move(Target.Document);
        State = Target.State;
        LayoutState = 0;
        SanitizeSelection();
        SelectRestored(To.back().Document);
        return true;
    }

    // Lo que vuelve al deshacer o rehacer queda elegido: es donde quien lo ha pedido quiere seguir.
    void FGraphCanvas::SelectRestored(const FGraphDocument& Before)
    {
        std::vector<FGraphItem> Restored;
        for (const FGraphNode& Node : Document.Graph.GetNodes())
        {
            if (Before.Graph.FindNode(Node.Id) == nullptr)
            {
                Restored.push_back({Node.Id, false});
            }
        }
        for (const FGraphComment& Comment : Document.Comments)
        {
            if (std::ranges::find(Before.Comments, Comment.Id, &FGraphComment::Id) == Before.Comments.end())
            {
                Restored.push_back({Comment.Id, true});
            }
        }
        for (size_t Index = 0; Index < Restored.size(); ++Index)
        {
            const FGraphItem& Item = Restored[Index];
            Item.bComment ? SelectComment(Item.Id, Index > 0) : SelectNode(Item.Id, Index > 0);
        }
    }

    int32 FGraphCanvas::AddNode(const FGraphCatalogEntry& Entry, const FVector2& Position, const FGraphPinEnd* From, FString* OutError)
    {
        // Copia: puede ser el pin actual, que cambia al elegir el nodo nuevo.
        const std::optional<FGraphPinEnd> Start = From != nullptr ? std::optional(*From) : std::nullopt;
        int32 NewNode = 0;
        const bool bAdded = Edit(FormatText(FARO_TEXT("Grafo", "Paso.Anadir", "Añadir {}"), Entry.Name),
                                 [&]
                                 {
                                     NewNode = CreateGraphNode(Document.Graph, Entry, OutError);
                                     if (NewNode == 0)
                                     {
                                         return false;
                                     }
                                     Document.Positions[NewNode] = {Snap(Position.X), Snap(Position.Y)};
                                     FName Pin;
                                     if (Start && FindCompatiblePin(Document.Graph, *Start, NewNode, Pin))
                                     {
                                         const FGraphPinRef Other{NewNode, Pin};
                                         Document.Graph.Connect(Start->bOutput ? Start->Pin : Other, Start->bOutput ? Other : Start->Pin);
                                         // A la izquierda del pin si es una entrada: que el cable no dé la vuelta.
                                         if (!Start->bOutput)
                                         {
                                             Document.Positions[NewNode].X -= Snap(MakeNodeLayout(*Document.Graph.FindNode(NewNode)).Rect.Width);
                                         }
                                     }
                                     return true;
                                 });
        if (!bAdded)
        {
            return 0;
        }
        SelectNode(NewNode);
        return NewNode;
    }

    int32 FGraphCanvas::InsertNode(const FGraphCatalogEntry& Entry, const FVector2& Position, const FGraphPinEnd& From, FString* OutError)
    {
        const FGraphPinRef Start = From.Pin; // copia: puede ser el pin actual
        int32 NewNode = 0;
        const bool bAdded = Edit(FormatText(FARO_TEXT("Grafo", "Paso.Anadir", "Añadir {}"), Entry.Name),
                                 [&]
                                 {
                                     NewNode = CreateGraphNode(Document.Graph, Entry, OutError);
                                     FName Input;
                                     if (NewNode == 0 || !FindCompatiblePin(Document.Graph, {Start, true}, NewNode, Input))
                                     {
                                         return false;
                                     }
                                     Document.Positions[NewNode] = {Snap(Position.X), Snap(Position.Y)};
                                     const FGraphConnection* const Old = Document.Graph.FindConnectionFrom(Start);
                                     const std::optional<FGraphPinRef> Next = Old != nullptr ? std::optional(Old->To) : std::nullopt;
                                     if (!Document.Graph.Connect(Start, {NewNode, Input}, OutError)) // sustituye al cable que había
                                     {
                                         return false;
                                     }
                                     const std::optional<FGraphPinEnd> Output = FindContinuationPin(Document.Graph, NewNode, std::nullopt);
                                     return !Next || !Output || Document.Graph.Connect(Output->Pin, *Next, OutError);
                                 });
        if (!bAdded)
        {
            return 0;
        }
        SelectNode(NewNode);
        return NewNode;
    }

    bool FGraphCanvas::Connect(const FGraphPinEnd& A, const FGraphPinEnd& B, FString* OutError)
    {
        if (!CanConnectPins(Document.Graph, A, B, OutError))
        {
            return false;
        }
        return Edit(FARO_TEXT("Grafo", "Paso.Conectar", "Conectar").ToString(),
                    [&] { return Document.Graph.Connect(A.bOutput ? A.Pin : B.Pin, A.bOutput ? B.Pin : A.Pin, OutError); });
    }

    int32 FGraphCanvas::Disconnect()
    {
        TArray<FGraphConnection> Wires;
        if (SelectedWire)
        {
            Wires.push_back(*SelectedWire);
        }
        else if (CurrentPin)
        {
            for (const FGraphConnection& Connection : Document.Graph.GetConnections())
            {
                if ((CurrentPin->bOutput ? Connection.From : Connection.To) == CurrentPin->Pin)
                {
                    Wires.push_back(Connection);
                }
            }
        }
        const bool bDone = !Wires.empty() && Edit(FARO_TEXT("Grafo", "Paso.Desconectar", "Desconectar").ToString(),
                                                  [&]
                                                  {
                                                      for (const FGraphConnection& Wire : Wires)
                                                      {
                                                          Document.Graph.Disconnect(Wire.From, Wire.To);
                                                      }
                                                      return true;
                                                  });
        return bDone ? static_cast<int32>(Wires.size()) : 0;
    }

    int32 FGraphCanvas::DeleteSelection()
    {
        // El cursor pasa al vecino: sin él, el foco del teclado y del lector se quedaría en ninguna parte.
        const TArray<FGraphItem> Order = GetItemOrder();
        std::optional<FGraphItem> Neighbour;
        bool bPassed = false;
        for (const FGraphItem& Item : Order)
        {
            const bool bDoomed = IsSelected(Item);
            if (!bDoomed)
            {
                Neighbour = Item; // el anterior, si después no hay ninguno
                if (bPassed)
                {
                    break;
                }
            }
            bPassed = bPassed || bDoomed;
        }
        int32 Count = 0;
        Edit(FARO_TEXT("Grafo", "Paso.Eliminar", "Eliminar").ToString(),
             [&]
             {
                 for (const int32 Node : SelectedNodes)
                 {
                     Count += Document.Graph.RemoveNode(Node) ? 1 : 0;
                     Document.Positions.erase(Node);
                 }
                 Count += static_cast<int32>(std::erase_if(Document.Comments, [this](const FGraphComment& Comment) { return SelectedComments.contains(Comment.Id); }));
                 if (SelectedWire)
                 {
                     Count += Document.Graph.Disconnect(SelectedWire->From, SelectedWire->To) ? 1 : 0;
                 }
                 return Count > 0;
             });
        if (Count > 0 && !Cursor)
        {
            Cursor = Neighbour;
        }
        return Count;
    }

    bool FGraphCanvas::SetPinValue(const FGraphPinEnd& Pin, const FGraphValue& Value, FString* OutError)
    {
        return !Pin.bOutput && Edit(FARO_TEXT("Grafo", "Paso.Valor", "Cambiar un valor").ToString(),
                                    [&] { return Document.Graph.SetPinDefault(Pin.Pin, Value, OutError); });
    }

    int32 FGraphCanvas::AddCustomEvent(FName Name, const TArray<FGraphParameter>& Parameters, FString* OutError)
    {
        const FVector2 Position = FindFreePosition();
        int32 NewNode = 0;
        const bool bAdded = Edit(FormatText(FARO_TEXT("Grafo", "Paso.Anadir", "Añadir {}"), Name),
                                 [&]
                                 {
                                     NewNode = Document.Graph.AddCustomEvent(Name, Parameters, OutError);
                                     Document.Positions[NewNode] = {Snap(Position.X), Snap(Position.Y)};
                                     return NewNode != 0;
                                 });
        if (!bAdded)
        {
            return 0;
        }
        SelectNode(NewNode);
        return NewNode;
    }

    bool FGraphCanvas::AddVariable(FName Name, const FGraphType& Type, FString* OutError)
    {
        return Edit(FormatText(FARO_TEXT("Grafo", "Paso.Variable", "Crear la variable {}"), Name),
                    [&]
                    {
                        // Un evento y una variable con el mismo nombre se leerían igual.
                        if (Document.Graph.FindEvent(Name) != nullptr)
                        {
                            if (OutError != nullptr)
                            {
                                *OutError = FormatText(FARO_TEXT("Grafo", "NombreEnUso", "Ya existe algo llamado {}, o el nombre está vacío."), Name);
                            }
                            return false;
                        }
                        return Document.Graph.AddVariable(Name, Type, {}, OutError);
                    });
    }

    bool FGraphCanvas::RemoveVariable(FName Name)
    {
        return Edit(FormatText(FARO_TEXT("Grafo", "Paso.QuitarVariable", "Quitar la variable {}"), Name), [&] { return Document.Graph.RemoveVariable(Name); });
    }

    int32 FGraphCanvas::AddComment(const FString& Text, const FVector2& Position)
    {
        FGraphComment Comment;
        Comment.Text = Text;
        Comment.Position = {Snap(Position.X), Snap(Position.Y)};
        Comment.Size = {260.0f, 140.0f};
        std::optional<FGraphRect> Around;
        for (const int32 Node : SelectedNodes)
        {
            if (const FGraphNodeLayout* const Item = FindLayout(Node))
            {
                Around = Around ? Union(*Around, Item->Rect) : Item->Rect;
            }
        }
        if (Around)
        {
            Comment.Position = {Around->X - CommentPadding, Around->Y - CommentPadding - CommentTitleHeight};
            Comment.Size = {Around->Width + CommentPadding * 2.0f, Around->Height + CommentPadding * 2.0f + CommentTitleHeight};
        }
        const bool bAdded = Edit(FARO_TEXT("Grafo", "Paso.Comentario", "Añadir un comentario").ToString(),
                                 [&]
                                 {
                                     Comment.Id = ++Document.LastCommentId;
                                     Document.Comments.push_back(Comment);
                                     return true;
                                 });
        if (!bAdded)
        {
            return 0;
        }
        SelectComment(Comment.Id);
        return Comment.Id;
    }

    bool FGraphCanvas::SetCommentText(int32 Id, const FString& Text)
    {
        return Edit(FARO_TEXT("Grafo", "Paso.TextoComentario", "Cambiar un comentario").ToString(),
                    [&]
                    {
                        const auto Found = std::ranges::find(Document.Comments, Id, &FGraphComment::Id);
                        if (Found == Document.Comments.end() || Found->Text == Text)
                        {
                            return false;
                        }
                        Found->Text = Text;
                        return true;
                    });
    }

    void FGraphCanvas::GatherMoving(std::set<int32>& OutNodes, std::set<int32>& OutComments) const
    {
        OutNodes = SelectedNodes;
        OutComments = SelectedComments;
        for (const int32 Id : SelectedComments)
        {
            const FGraphComment* const Comment = FindComment(Id);
            if (Comment == nullptr)
            {
                continue;
            }
            const FGraphRect Rect = GetCommentRect(*Comment);
            for (const FGraphNodeLayout& Node : GetLayout())
            {
                if (Rect.Contains(Node.Rect))
                {
                    OutNodes.insert(Node.Id);
                }
            }
            for (const FGraphComment& Other : Document.Comments)
            {
                if (Rect.Contains(GetCommentRect(Other)))
                {
                    OutComments.insert(Other.Id);
                }
            }
        }
    }

    void FGraphCanvas::ApplyMove(const FGraphDocument& Start, const FVector2& Delta)
    {
        std::set<int32> Nodes;
        std::set<int32> Comments;
        GatherMoving(Nodes, Comments);
        for (const int32 Node : Nodes)
        {
            const auto Found = Start.Positions.find(Node);
            Document.Positions[Node] = (Found != Start.Positions.end() ? Found->second : FVector2()) + Delta;
        }
        for (FGraphComment& Comment : Document.Comments)
        {
            const auto Found = std::ranges::find(Start.Comments, Comment.Id, &FGraphComment::Id);
            if (Comments.contains(Comment.Id) && Found != Start.Comments.end())
            {
                Comment.Position = Found->Position + Delta;
            }
        }
        LayoutState = 0;
    }

    bool FGraphCanvas::MoveSelection(const FVector2& Delta, bool bMerge)
    {
        if (SelectedNodes.empty() && SelectedComments.empty())
        {
            return false;
        }
        const FGraphDocument Start = Document;
        return Edit(FARO_TEXT("Grafo", "Paso.Mover", "Mover").ToString(),
                    [&]
                    {
                        ApplyMove(Start, Delta);
                        return true;
                    },
                    bMerge);
    }

    bool FGraphCanvas::ResizeComment(const FVector2& Delta, bool bMerge)
    {
        const FGraphComment* const Current = SelectedComments.size() == 1 ? FindComment(*SelectedComments.begin()) : nullptr;
        if (Current == nullptr)
        {
            return false;
        }
        const int32 Id = Current->Id;
        const FVector2 Size{std::max(Current->Size.X + Delta.X, MinCommentSize), std::max(Current->Size.Y + Delta.Y, MinCommentSize)};
        if (Size.X == Current->Size.X && Size.Y == Current->Size.Y)
        {
            return false;
        }
        return Edit(FARO_TEXT("Grafo", "Paso.Tamano", "Cambiar el tamaño de un comentario").ToString(),
                    [&]
                    {
                        std::ranges::find(Document.Comments, Id, &FGraphComment::Id)->Size = Size;
                        return true;
                    },
                    bMerge);
    }

    // --- Selección --------------------------------------------------------------------------------

    void FGraphCanvas::SanitizeSelection()
    {
        std::erase_if(SelectedNodes, [this](int32 Id) { return Document.Graph.FindNode(Id) == nullptr; });
        std::erase_if(SelectedComments, [this](int32 Id) { return FindComment(Id) == nullptr; });
        if (SelectedWire && std::ranges::find(Document.Graph.GetConnections(), *SelectedWire) == Document.Graph.GetConnections().end())
        {
            SelectedWire.reset();
        }
        if (CurrentPin && FindPin(Document.Graph, *CurrentPin) == nullptr)
        {
            CurrentPin.reset();
        }
        if (Cursor && (Cursor->bComment ? FindComment(Cursor->Id) == nullptr : Document.Graph.FindNode(Cursor->Id) == nullptr))
        {
            Cursor.reset();
        }
    }

    // El cursor se queda: las flechas siguen desde donde se estaba.
    void FGraphCanvas::ClearSelection()
    {
        SelectedNodes.clear();
        SelectedComments.clear();
        SelectedWire.reset();
        CurrentPin.reset();
        MainNode = 0;
    }

    void FGraphCanvas::SelectNode(int32 Id, bool bAdd)
    {
        if (!bAdd)
        {
            ClearSelection();
        }
        if (Document.Graph.FindNode(Id) != nullptr)
        {
            SelectedNodes.insert(Id);
            MainNode = Id;
            Cursor = FGraphItem{Id, false};
            SelectedWire.reset();
            if (CurrentPin && CurrentPin->Pin.Node != Id)
            {
                CurrentPin.reset();
            }
        }
    }

    void FGraphCanvas::DeselectNode(int32 Id)
    {
        SelectedNodes.erase(Id);
        if (CurrentPin && CurrentPin->Pin.Node == Id)
        {
            CurrentPin.reset();
        }
        if (MainNode == Id)
        {
            MainNode = SelectedNodes.empty() ? 0 : *SelectedNodes.rbegin();
        }
    }

    void FGraphCanvas::SelectComment(int32 Id, bool bAdd)
    {
        if (!bAdd)
        {
            ClearSelection();
        }
        if (FindComment(Id) != nullptr)
        {
            SelectedComments.insert(Id);
            Cursor = FGraphItem{Id, true};
            SelectedWire.reset();
        }
    }

    void FGraphCanvas::DeselectComment(int32 Id) { SelectedComments.erase(Id); }

    void FGraphCanvas::SelectPin(const FGraphPinEnd& Pin)
    {
        if (FindPin(Document.Graph, Pin) != nullptr)
        {
            SelectNode(Pin.Pin.Node);
            CurrentPin = Pin;
        }
    }

    void FGraphCanvas::SelectAll()
    {
        ClearSelection();
        for (const FGraphNode& Node : Document.Graph.GetNodes())
        {
            SelectedNodes.insert(Node.Id);
            MainNode = Node.Id;
        }
        if (!Cursor && MainNode != 0)
        {
            Cursor = FGraphItem{MainNode, false};
        }
        for (const FGraphComment& Comment : Document.Comments)
        {
            SelectedComments.insert(Comment.Id);
        }
    }

    const TArray<FGraphItem>& FGraphCanvas::GetItemOrder() const
    {
        const TArray<FGraphNodeLayout>& Nodes = GetLayout();
        if (OrderState != State)
        {
            ItemOrder.clear();
            for (const FGraphNodeLayout& Node : Nodes)
            {
                ItemOrder.push_back({Node.Id, false});
            }
            for (const FGraphComment& Comment : Document.Comments)
            {
                ItemOrder.push_back({Comment.Id, true});
            }
            std::ranges::sort(ItemOrder,
                              [this](const FGraphItem& A, const FGraphItem& B)
                              {
                                  const FGraphRect First = GetItemRect(A);
                                  const FGraphRect Second = GetItemRect(B);
                                  return std::tie(First.X, First.Y, A.bComment, A.Id) < std::tie(Second.X, Second.Y, B.bComment, B.Id);
                              });
            OrderState = State;
        }
        return ItemOrder;
    }

    FGraphRect FGraphCanvas::GetItemRect(const FGraphItem& Item) const
    {
        if (Item.bComment)
        {
            const FGraphComment* const Comment = FindComment(Item.Id);
            return Comment != nullptr ? GetCommentRect(*Comment) : FGraphRect{};
        }
        const FGraphNodeLayout* const Node = FindLayout(Item.Id);
        return Node != nullptr ? Node->Rect : FGraphRect{};
    }

    bool FGraphCanvas::StepNode(int32 Direction, bool bKeepSelection)
    {
        const TArray<FGraphItem>& Order = GetItemOrder();
        const auto Current = Cursor ? std::ranges::find(Order, *Cursor) : Order.end();
        const auto Count = static_cast<std::ptrdiff_t>(Order.size());
        std::ptrdiff_t Next = Current == Order.end() ? (Direction > 0 ? 0 : Count - 1) : (Current - Order.begin()) + Direction;
        if (Current != Order.end() && !bKeepSelection && !HasSelection())
        {
            Next = Current - Order.begin(); // sin nada elegido, primero lo que hay en el cursor: si no, se saltaría
        }
        // Un cable no puede acabar en un comentario.
        while (Gesture == EGesture::Wire && Next >= 0 && Next < Count && Order[static_cast<size_t>(Next)].bComment)
        {
            Next += Direction;
        }
        if (Next < 0 || Next >= Count)
        {
            return false;
        }
        const FGraphItem Item = Order[static_cast<size_t>(Next)];
        if (bKeepSelection)
        {
            Cursor = Item;
        }
        else
        {
            Item.bComment ? SelectComment(Item.Id) : SelectNode(Item.Id);
        }
        Reveal(GetItemRect(Item));
        return true;
    }

    bool FGraphCanvas::ToggleCursor()
    {
        if (!Cursor)
        {
            return false;
        }
        const FGraphItem Item = *Cursor;
        if (IsSelected(Item))
        {
            Item.bComment ? DeselectComment(Item.Id) : DeselectNode(Item.Id);
        }
        else
        {
            Item.bComment ? SelectComment(Item.Id, true) : SelectNode(Item.Id, true);
        }
        return true;
    }

    bool FGraphCanvas::StepPin(int32 Direction)
    {
        const FGraphNodeLayout* const Node = FindLayout(GetMainNode());
        if (Node == nullptr || Node->Pins.empty())
        {
            return false;
        }
        const auto Current = CurrentPin ? std::ranges::find(Node->Pins, *CurrentPin, &FGraphPinLayout::End) : Node->Pins.end();
        const auto Count = static_cast<std::ptrdiff_t>(Node->Pins.size());
        const std::ptrdiff_t Next = Current == Node->Pins.end() ? (Direction > 0 ? 0 : Count - 1) : (Current - Node->Pins.begin()) + Direction;
        if (Next < 0 || Next >= Count)
        {
            return false;
        }
        SelectPin(FGraphPinEnd(Node->Pins[static_cast<size_t>(Next)].End));
        RevealSelection();
        return true;
    }

    // --- Vista ------------------------------------------------------------------------------------

    void FGraphCanvas::SetTextMeasure(std::function<float(const FString&)> Measure)
    {
        MeasureText = std::move(Measure);
        LayoutState = 0;
    }

    void FGraphCanvas::SetBaseScale(float Scale) { BaseScale = std::max(Scale, 0.1f); }

    void FGraphCanvas::SetZoom(float NewZoom, const FVector2& Anchor)
    {
        const FVector2 Fixed = ToCanvas(Anchor);
        Zoom = std::clamp(NewZoom, MinZoom, MaxZoom);
        Origin = Fixed - Anchor / GetScale();
    }

    void FGraphCanvas::Frame()
    {
        const bool bAll = SelectedNodes.empty() && SelectedComments.empty();
        std::optional<FGraphRect> Bounds;
        const auto Include = [&Bounds](const FGraphRect& Rect) { Bounds = Bounds ? Union(*Bounds, Rect) : Rect; };
        for (const FGraphNodeLayout& Node : GetLayout())
        {
            if (bAll || SelectedNodes.contains(Node.Id))
            {
                Include(Node.Rect);
            }
        }
        for (const FGraphComment& Comment : Document.Comments)
        {
            if (bAll || SelectedComments.contains(Comment.Id))
            {
                Include(GetCommentRect(Comment));
            }
        }
        if (!Bounds)
        {
            Zoom = 1.0f;
            Origin = {-40.0f, -40.0f};
            return;
        }
        const float Margin = RevealMargin * 2.0f;
        const float Fit = std::min(ViewSize.X / (Bounds->Width + Margin), ViewSize.Y / (Bounds->Height + Margin)) / BaseScale;
        Zoom = std::clamp(Fit, MinZoom, 1.0f); // Ampliar por encima del tamaño normal solo si se pide.
        Origin = Bounds->Center() - ViewSize / (GetScale() * 2.0f);
    }

    void FGraphCanvas::Reveal(const FGraphRect& Rect)
    {
        const FVector2 Visible = ViewSize / GetScale();
        const float Margin = RevealMargin; // en unidades del lienzo: crece con la letra, como la flecha
        const auto Adjust = [Margin](float& Start, float Size, float Low, float High)
        {
            if (High + Margin > Start + Size)
            {
                Start = High + Margin - Size;
            }
            // Después: si no cabe entero, se ve el principio.
            if (Low - Margin < Start)
            {
                Start = Low - Margin;
            }
        };
        Adjust(Origin.X, Visible.X, Rect.X, Rect.Right());
        Adjust(Origin.Y, Visible.Y, Rect.Y, Rect.Bottom());
    }

    void FGraphCanvas::RevealCursor()
    {
        const std::optional<FGraphItem> Item = GetCursor();
        if (!Item)
        {
            return;
        }
        if (Item->bComment)
        {
            if (const auto* const Comment = FindComment(Item->Id))
            {
                Reveal(GetCommentRect(*Comment));
            }
        }
        else if (const FGraphNodeLayout* const Node = FindLayout(Item->Id))
        {
            Reveal(Node->Rect);
        }
    }

    void FGraphCanvas::RevealSelection()
    {
        if (const FGraphNodeLayout* const Node = FindLayout(GetMainNode()))
        {
            Reveal(Node->Rect);
        }
        else if (!SelectedComments.empty())
        {
            Reveal(GetCommentRect(*FindComment(*SelectedComments.begin())));
        }
    }

    FVector2 FGraphCanvas::FindFreePosition() const
    {
        const FGraphNodeLayout* const Main = FindLayout(GetMainNode());
        FVector2 Position = Main != nullptr ? FVector2(Main->Rect.Right() + 60.0f, Main->Rect.Y) : ToCanvas(ViewSize * 0.5f);
        FGraphRect Wanted{Position.X, Position.Y, 220.0f, 110.0f};
        // Hacia abajo hasta que no tape a nadie. Cada vuelta deja atrás al menos un nodo: siempre termina.
        for (size_t Tries = 0; Tries <= GetLayout().size(); ++Tries)
        {
            const auto Blocking = std::ranges::find_if(GetLayout(), [&Wanted](const FGraphNodeLayout& Node) { return Node.Rect.Intersects(Wanted); });
            if (Blocking == GetLayout().end())
            {
                break;
            }
            Wanted.Y = Blocking->Rect.Bottom() + GridStep * 2.0f;
        }
        return {Wanted.X, Wanted.Y};
    }

    // --- Contenido --------------------------------------------------------------------------------

    FGraphRect FGraphCanvas::GetCommentRect(const FGraphComment& Comment) noexcept
    {
        return {Comment.Position.X, Comment.Position.Y, Comment.Size.X, Comment.Size.Y};
    }

    const FGraphComment* FGraphCanvas::FindComment(int32 Id) const
    {
        const auto Found = std::ranges::find(Document.Comments, Id, &FGraphComment::Id);
        return Found != Document.Comments.end() ? &*Found : nullptr;
    }

    FGraphNodeLayout FGraphCanvas::MakeNodeLayout(const FGraphNode& Node) const
    {
        const FGraph& Graph = Document.Graph;
        FGraphNodeLayout Result;
        Result.Id = Node.Id;
        Result.Title = Graph.DescribeNode(Node.Id);
        const auto Position = Document.Positions.find(Node.Id);
        Result.Rect.X = Position != Document.Positions.end() ? Position->second.X : 0.0f;
        Result.Rect.Y = Position != Document.Positions.end() ? Position->second.Y : 0.0f;

        float InputWidth = 0.0f;
        float OutputWidth = 0.0f;
        for (const bool bOutput : {false, true})
        {
            float Y = Result.Rect.Y + HeaderHeight;
            for (const FGraphPin& Pin : bOutput ? Node.Outputs : Node.Inputs)
            {
                FGraphPinLayout Item;
                Item.End = {{Node.Id, Pin.Name}, bOutput};
                Item.Type = Pin.Type.Kind;
                Item.Label = Pin.DisplayName.ToString();
                Item.Center = {Result.Rect.X, Y + RowHeight * 0.5f};
                const float LabelWidth = MeasureText(Item.Label) + 2.0f;
                Item.LabelRect = {Result.Rect.X + TextInset, Y, LabelWidth, RowHeight};
                Item.bConnected = std::ranges::any_of(Graph.GetConnections(), [&](const FGraphConnection& Connection)
                                                      { return (bOutput ? Connection.From : Connection.To) == Item.End.Pin; });
                float Width = TextInset + LabelWidth;
                if (!bOutput && !Item.bConnected && !Pin.Type.IsExec())
                {
                    Item.bEditable = Pin.Type.Kind != EGraphType::Object;
                    if (Item.bEditable)
                    {
                        Item.Value = DescribeGraphValue(Pin.Default);
                    }
                    else if (Node.Kind == EGraphNodeKind::CallFunction && Pin.Name == FName("Target") &&
                             CanAssign(FGraphType::Object(Graph.GetParentClassName()), Pin.Type))
                    {
                        Item.Value = FARO_TEXT("Grafo", "Valor.EsteActor", "este actor").ToString();
                    }
                    if (!Item.Value.IsEmpty())
                    {
                        const float ValueWidth = std::clamp(MeasureText(Item.Value) + ValuePadding, MinValueWidth, MaxValueWidth);
                        Item.ValueRect = {Item.LabelRect.Right() + 6.0f, Y + 2.0f, ValueWidth, RowHeight - 4.0f};
                        Width = Item.ValueRect.Right() - Result.Rect.X;
                    }
                }
                (bOutput ? OutputWidth : InputWidth) = std::max(bOutput ? OutputWidth : InputWidth, Width);
                Result.Pins.push_back(std::move(Item));
                Y += RowHeight;
            }
        }
        const float Gap = InputWidth > 0.0f && OutputWidth > 0.0f ? ColumnGap : TextInset;
        Result.Rect.Width = std::max({MinNodeWidth, MeasureText(Result.Title) + TextInset * 2.0f, InputWidth + Gap + OutputWidth});
        Result.Rect.Height = HeaderHeight + RowHeight * static_cast<float>(std::max(Node.Inputs.size(), Node.Outputs.size())) + 6.0f;
        for (FGraphPinLayout& Pin : Result.Pins)
        {
            if (Pin.End.bOutput)
            {
                Pin.Center.X = Result.Rect.Right();
                Pin.LabelRect.X = Result.Rect.Right() - TextInset - Pin.LabelRect.Width;
            }
        }
        return Result;
    }

    const TArray<FGraphNodeLayout>& FGraphCanvas::GetLayout() const
    {
        if (LayoutState != State)
        {
            Layout.clear();
            for (const FGraphNode& Node : Document.Graph.GetNodes())
            {
                Layout.push_back(MakeNodeLayout(Node));
            }
            LayoutState = State;
        }
        return Layout;
    }

    const FGraphNodeLayout* FGraphCanvas::FindLayout(int32 NodeId) const
    {
        const TArray<FGraphNodeLayout>& Nodes = GetLayout();
        const auto Found = std::ranges::find(Nodes, NodeId, &FGraphNodeLayout::Id);
        return Found != Nodes.end() ? &*Found : nullptr;
    }

    const FGraphPinLayout* FGraphCanvas::FindPinLayout(const FGraphPinEnd& End) const
    {
        const FGraphNodeLayout* const Node = FindLayout(End.Pin.Node);
        if (Node == nullptr)
        {
            return nullptr;
        }
        const auto Found = std::ranges::find(Node->Pins, End, &FGraphPinLayout::End);
        return Found != Node->Pins.end() ? &*Found : nullptr;
    }

    FGraphCanvas::FWireCurve FGraphCanvas::MakeWire(const FVector2& From, const FVector2& To) noexcept
    {
        const float Pull = std::clamp(std::abs(To.X - From.X) * 0.5f, 30.0f, 160.0f);
        return {{From, {From.X + Pull, From.Y}, {To.X - Pull, To.Y}, To}};
    }

    FGraphHit FGraphCanvas::HitTest(const FVector2& Screen) const
    {
        const FVector2 Point = ToCanvas(Screen);
        const TArray<FGraphNodeLayout>& Nodes = GetLayout();
        FGraphHit Hit;
        // Con el zoom alejado los círculos de dos pines se solapan: gana el más cercano.
        const float Radius = HitRadius * std::max(1.0f, BaseScale); // con más PPP o letra mayor, el blanco crece igual
        float Best = std::max(Radius / GetScale(), PinRadius);
        for (const FGraphNodeLayout& Node : Nodes)
        {
            for (const FGraphPinLayout& Pin : Node.Pins)
            {
                if (const float Away = Distance(Point, Pin.Center); Away <= Best)
                {
                    Best = Away;
                    Hit.Kind = EGraphHit::Pin;
                    Hit.Id = Node.Id;
                    Hit.Pin = Pin.End;
                }
            }
        }
        if (Hit.Kind != EGraphHit::None)
        {
            return Hit;
        }
        for (auto Node = Nodes.rbegin(); Node != Nodes.rend(); ++Node) // el último se dibuja encima
        {
            if (!Node->Rect.Contains(Point))
            {
                continue;
            }
            Hit.Kind = EGraphHit::Node;
            Hit.Id = Node->Id;
            for (const FGraphPinLayout& Pin : Node->Pins)
            {
                // La fila entera, y no solo el recuadro: 24 píxeles de alto con el tamaño normal.
                const FGraphRect Row{Pin.ValueRect.X, Pin.Center.Y - RowHeight * 0.5f, std::max(Pin.ValueRect.Width, Radius * 2.0f / GetScale()), RowHeight};
                if (Pin.bEditable && Row.Contains(Point))
                {
                    Hit.Kind = EGraphHit::Value;
                    Hit.Pin = Pin.End;
                }
                else if (Pin.LabelRect.Contains(Point))
                {
                    Hit.Kind = EGraphHit::Pin; // la etiqueta también vale: es un blanco mucho mayor
                    Hit.Pin = Pin.End;
                }
            }
            return Hit;
        }
        float BestWire = WireHitDistance * std::max(1.0f, BaseScale) / GetScale();
        for (const FGraphConnection& Connection : Document.Graph.GetConnections())
        {
            const FGraphPinLayout* const From = FindPinLayout({Connection.From, true});
            const FGraphPinLayout* const To = FindPinLayout({Connection.To, false});
            if (From == nullptr || To == nullptr)
            {
                continue;
            }
            const FWireCurve Curve = MakeWire(From->Center, To->Center);
            constexpr int32 Segments = 24;
            for (int32 Index = 0; Index < Segments; ++Index)
            {
                const float Away = DistanceToSegment(Point, EvaluateWire(Curve, static_cast<float>(Index) / Segments),
                                                     EvaluateWire(Curve, static_cast<float>(Index + 1) / Segments));
                if (Away <= BestWire)
                {
                    BestWire = Away;
                    Hit.Kind = EGraphHit::Wire;
                    Hit.Wire = Connection;
                }
            }
        }
        if (Hit.Kind != EGraphHit::None)
        {
            return Hit;
        }
        for (auto Comment = Document.Comments.rbegin(); Comment != Document.Comments.rend(); ++Comment)
        {
            const FGraphRect Rect = GetCommentRect(*Comment);
            const float Corner = std::max(CommentCornerSize, Radius * 2.0f / GetScale());
            const bool bCorner = FGraphRect{Rect.Right() - Corner, Rect.Bottom() - Corner, Corner, Corner}.Contains(Point);
            const float Title = std::max(CommentTitleHeight, Radius * 2.0f / GetScale());
            if (bCorner || FGraphRect{Rect.X, Rect.Y, Rect.Width, Title}.Contains(Point))
            {
                Hit.Kind = bCorner ? EGraphHit::CommentCorner : EGraphHit::Comment;
                Hit.Id = Comment->Id;
                return Hit;
            }
        }
        return Hit;
    }

    // --- Descripción ------------------------------------------------------------------------------

    FString FGraphCanvas::DescribeEnd(const FGraphPinEnd& End) const
    {
        const FGraphPin* const Pin = FindPin(Document.Graph, End);
        return Pin == nullptr ? FString()
                              : FormatText(FARO_TEXT("Grafo", "Desc.Extremo", "{} de {}"), Pin->DisplayName, Document.Graph.DescribeNode(End.Pin.Node));
    }

    FString FGraphCanvas::DescribePin(const FGraphPinEnd& End) const
    {
        const FGraphPinLayout* const Pin = FindPinLayout(End);
        const FGraphPin* const Source = FindPin(Document.Graph, End);
        if (Pin == nullptr || Source == nullptr)
        {
            return {};
        }
        TArray<FString> Others;
        for (const FGraphConnection& Connection : Document.Graph.GetConnections())
        {
            if ((End.bOutput ? Connection.From : Connection.To) == End.Pin)
            {
                Others.push_back(DescribeEnd({End.bOutput ? Connection.To : Connection.From, !End.bOutput}));
            }
        }
        const FString Status = !Others.empty() ? FormatText(FARO_TEXT("Grafo", "Desc.Conectado", "conectado con {}"), FString::Join(Others, ", "))
                              : !Pin->Value.IsEmpty() ? FormatText(FARO_TEXT("Grafo", "Desc.Vale", "vale {}"), Pin->Value)
                                                      : FARO_TEXT("Grafo", "Desc.Libre", "sin conectar").ToString();
        return FormatText(End.bOutput ? FARO_TEXT("Grafo", "Desc.Salida", "Salida {}, {}, {}.") : FARO_TEXT("Grafo", "Desc.Entrada", "Entrada {}, {}, {}."),
                          Pin->Label, Source->Type.Describe(), Status);
    }

    FString FGraphCanvas::DescribePins(int32 NodeId) const
    {
        TArray<FString> Parts;
        if (const FGraphNodeLayout* const Node = FindLayout(NodeId))
        {
            for (const FGraphPinLayout& Pin : Node->Pins)
            {
                Parts.push_back(DescribePin(Pin.End));
            }
        }
        return FString::Join(Parts, " ");
    }

    FString FGraphCanvas::DescribeSelection() const
    {
        if (SelectedWire)
        {
            return FormatText(FARO_TEXT("Grafo", "Desc.Cable", "Cable desde {} hasta {}."), DescribeEnd({SelectedWire->From, true}),
                              DescribeEnd({SelectedWire->To, false}));
        }
        if (CurrentPin && SelectedNodes.size() == 1)
        {
            return DescribePin(*CurrentPin);
        }
        const size_t Count = SelectedNodes.size() + SelectedComments.size();
        if (Count == 0)
        {
            return FARO_TEXT("Grafo", "Desc.Nada", "Nada elegido.").ToString();
        }
        if (Count > 1)
        {
            return FormatText(FARO_TEXT("Grafo", "Desc.Varios", "Elegidos: {} nodos y {} comentarios."), SelectedNodes.size(), SelectedComments.size());
        }
        return SelectedNodes.empty() ? FormatText(FARO_TEXT("Grafo", "Desc.Comentario", "Comentario: {}"), FindComment(*SelectedComments.begin())->Text)
                                     : FString::Printf("{}.", Document.Graph.DescribeNode(*SelectedNodes.begin()));
    }

    FString FGraphCanvas::DescribeGraph() const
    {
        const FGraph& Graph = Document.Graph;
        const UClass* const Parent = FReflectionRegistry::FindClass(Graph.GetParentClassName());
        return FormatText(FARO_TEXT("Grafo", "Desc.Grafo", "Añade comportamiento a: {}. Nodos: {}. Conexiones: {}. Variables: {}. Comentarios: {}."),
                          Parent != nullptr ? Parent->GetDisplayName().ToString() : Graph.GetParentClassName().ToString(), Graph.GetNodes().size(),
                          Graph.GetConnections().size(), Graph.GetVariables().size(), Document.Comments.size());
    }

    // --- Ratón ------------------------------------------------------------------------------------

    std::optional<FGraphRect> FGraphCanvas::GetMarquee() const
    {
        return Gesture == EGesture::Marquee ? std::optional(FromCorners(PressCanvas, MouseCanvas)) : std::nullopt;
    }

    void FGraphCanvas::ClickSelect(const FGraphHit& Hit, bool bToggle)
    {
        switch (Hit.Kind)
        {
        case EGraphHit::Node:
        case EGraphHit::Value:
            if (bToggle && SelectedNodes.contains(Hit.Id))
            {
                DeselectNode(Hit.Id);
            }
            else
            {
                SelectNode(Hit.Id, bToggle);
            }
            break;
        case EGraphHit::Comment:
        case EGraphHit::CommentCorner:
            if (bToggle && SelectedComments.contains(Hit.Id))
            {
                DeselectComment(Hit.Id);
            }
            else
            {
                SelectComment(Hit.Id, bToggle);
            }
            break;
        case EGraphHit::Pin: SelectPin(Hit.Pin); break;
        case EGraphHit::Wire:
            ClearSelection();
            SelectedWire = Hit.Wire;
            break;
        case EGraphHit::None:
            if (!bToggle)
            {
                ClearSelection();
            }
            break;
        }
    }

    FGraphGestureResult FGraphCanvas::MouseDown(const FVector2& Screen, bool bToggle)
    {
        MouseCanvas = ToCanvas(Screen);
        const FGraphHit Hit = HitTest(Screen);
        if (Gesture == EGesture::Wire)
        {
            return DropWire(Hit); // el segundo clic de un cable enganchado
        }
        CancelGesture();
        Gesture = EGesture::Press;
        PressHit = Hit;
        PressScreen = Screen;
        PressCanvas = MouseCanvas;
        bPressToggle = bToggle;
        GestureStart = Document;
        GestureStartState = State;
        return {};
    }

    bool FGraphCanvas::MouseMove(const FVector2& Screen)
    {
        MouseCanvas = ToCanvas(Screen);
        const bool bEdits = PressHit.Kind != EGraphHit::Wire && PressHit.Kind != EGraphHit::None; // lo demás es el recuadro de elegir
        if (Gesture == EGesture::Press && Distance(Screen, PressScreen) >= DragThreshold && !(bEdits && IsLocked()))
        {
            switch (PressHit.Kind)
            {
            case EGraphHit::Pin:
                Gesture = EGesture::Wire;
                WireStart = PressHit.Pin;
                bWireHeld = true;
                break;
            case EGraphHit::Node:
            case EGraphHit::Value:
                if (!SelectedNodes.contains(PressHit.Id))
                {
                    SelectNode(PressHit.Id, bPressToggle);
                }
                Gesture = EGesture::Move;
                break;
            case EGraphHit::Comment:
                if (!SelectedComments.contains(PressHit.Id))
                {
                    SelectComment(PressHit.Id, bPressToggle);
                }
                Gesture = EGesture::Move;
                break;
            case EGraphHit::CommentCorner:
                SelectComment(PressHit.Id);
                Gesture = EGesture::Resize;
                break;
            case EGraphHit::Wire:
            case EGraphHit::None:
                if (!bPressToggle)
                {
                    ClearSelection();
                }
                MarqueeBase = SelectedNodes;
                Gesture = EGesture::Marquee;
                break;
            }
        }
        const FVector2 Moved = MouseCanvas - PressCanvas;
        const FVector2 Delta{Snap(Moved.X), Snap(Moved.Y)};
        switch (Gesture)
        {
        case EGesture::Move:
        {
            // Se parte siempre del documento inicial: así se decide una vez qué hay dentro de cada comentario.
            Document = GestureStart;
            LayoutState = 0;
            ApplyMove(GestureStart, Delta);
            return true;
        }
        case EGesture::Resize:
        {
            const auto Comment = std::ranges::find(Document.Comments, PressHit.Id, &FGraphComment::Id);
            const auto Start = std::ranges::find(GestureStart.Comments, PressHit.Id, &FGraphComment::Id);
            Comment->Size = {std::max(Start->Size.X + Delta.X, MinCommentSize), std::max(Start->Size.Y + Delta.Y, MinCommentSize)};
            return true;
        }
        case EGesture::Marquee:
        {
            SelectedNodes = MarqueeBase;
            const FGraphRect Area = *GetMarquee();
            for (const FGraphNodeLayout& Node : GetLayout())
            {
                if (Area.Intersects(Node.Rect))
                {
                    SelectedNodes.insert(Node.Id);
                    MainNode = Node.Id;
                    Cursor = FGraphItem{Node.Id, false};
                }
            }
            return true;
        }
        case EGesture::Wire: return true;
        case EGesture::None:
        case EGesture::Press: break;
        }
        return false;
    }

    FGraphGestureResult FGraphCanvas::MouseUp(const FVector2& Screen)
    {
        using EKind = FGraphGestureResult::EKind;
        MouseMove(Screen);
        const EGesture Finished = Gesture;
        switch (Finished)
        {
        case EGesture::Press:
        {
            Gesture = EGesture::None;
            ClickSelect(PressHit, bPressToggle);
            if (IsLocked())
            {
                const bool bWantsEdit = PressHit.Kind == EGraphHit::Pin || PressHit.Kind == EGraphHit::Value || Distance(Screen, PressScreen) >= DragThreshold;
                return bWantsEdit ? FGraphGestureResult{.Kind = EKind::Rejected, .Message = LockReason} : FGraphGestureResult{.Kind = EKind::Selection};
            }
            if (PressHit.Kind == EGraphHit::Pin)
            {
                Gesture = EGesture::Wire;
                WireStart = PressHit.Pin;
                bWireHeld = false;
                return {.Kind = EKind::WireStarted, .Pin = WireStart};
            }
            if (PressHit.Kind == EGraphHit::Value && !bPressToggle)
            {
                CurrentPin = PressHit.Pin;
                return {.Kind = EKind::EditValue, .Pin = PressHit.Pin};
            }
            return {.Kind = EKind::Selection};
        }
        case EGesture::Move:
        case EGesture::Resize:
        {
            Gesture = EGesture::None;
            const FVector2 Moved = MouseCanvas - PressCanvas;
            if (Snap(Moved.X) == 0.0f && Snap(Moved.Y) == 0.0f)
            {
                Document = std::move(GestureStart);
                LayoutState = 0;
                return {.Kind = EKind::Selection};
            }
            PushStep(std::move(GestureStart), GestureStartState,
                     (Finished == EGesture::Move ? FARO_TEXT("Grafo", "Paso.Mover", "Mover") : FARO_TEXT("Grafo", "Paso.Tamano", "Cambiar el tamaño de un comentario"))
                         .ToString());
            return {.Kind = EKind::Moved};
        }
        case EGesture::Marquee: Gesture = EGesture::None; return {.Kind = EKind::Selection};
        case EGesture::Wire: return bWireHeld ? DropWire(HitTest(Screen)) : FGraphGestureResult{};
        case EGesture::None: break;
        }
        return {};
    }

    FGraphGestureResult FGraphCanvas::DropWire(const FGraphHit& Hit)
    {
        using EKind = FGraphGestureResult::EKind;
        if (Hit.Kind == EGraphHit::Pin || Hit.Kind == EGraphHit::Value)
        {
            return FinishWire(Hit.Pin);
        }
        const FGraphPinEnd Start = WireStart;
        Gesture = EGesture::None;
        if (Hit.Kind == EGraphHit::Node)
        {
            // En el cuerpo del nodo: el primer pin que encaje. No hace falta acertar en un punto de 12 píxeles.
            FName Pin;
            if (Hit.Id != Start.Pin.Node && FindCompatiblePin(Document.Graph, Start, Hit.Id, Pin))
            {
                Gesture = EGesture::Wire;
                return FinishWire({{Hit.Id, Pin}, !Start.bOutput});
            }
            return {.Kind = EKind::Rejected,
                    .Message = Hit.Id == Start.Pin.Node ? FARO_TEXT("Grafo", "MismoNodo", "Un nodo no se puede conectar consigo mismo.").ToString()
                                                        : FormatText(FARO_TEXT("Grafo", "NadaEncaja", "{} no tiene ningún pin que encaje con {}."),
                                                                     Document.Graph.DescribeNode(Hit.Id), DescribeEnd(Start))};
        }
        return {.Kind = EKind::Search, .Position = MouseCanvas, .Pin = Start};
    }

    bool FGraphCanvas::StartWire()
    {
        if (!CurrentPin || IsGesturing() || IsLocked())
        {
            return false;
        }
        Gesture = EGesture::Wire;
        WireStart = *CurrentPin;
        bWireHeld = false;
        const FGraphPinLayout* const Pin = FindPinLayout(WireStart);
        MouseCanvas = Pin != nullptr ? Pin->Center : MouseCanvas;
        return true;
    }

    FGraphGestureResult FGraphCanvas::FinishWire(const FGraphPinEnd& Target)
    {
        using EKind = FGraphGestureResult::EKind;
        if (Gesture != EGesture::Wire)
        {
            return {};
        }
        Gesture = EGesture::None;
        if (Target == WireStart)
        {
            return {.Kind = EKind::Rejected, .Message = FARO_TEXT("Grafo", "CableSuelto", "Conexión cancelada.").ToString()};
        }
        const FGraphPinEnd Start = WireStart;
        FString Error;
        if (!Connect(Start, Target, &Error))
        {
            return {.Kind = EKind::Rejected, .Message = Error};
        }
        SelectPin(Target);
        return {.Kind = EKind::Connected,
                .Message = FormatText(FARO_TEXT("Grafo", "ConectadoCon", "Conectado: {} con {}."), DescribeEnd(Start), DescribeEnd(Target)),
                .Pin = Target};
    }

    FGraphGestureResult FGraphCanvas::DoubleClick(const FVector2& Screen)
    {
        using EKind = FGraphGestureResult::EKind;
        if (IsGesturing())
        {
            return MouseDown(Screen, false);
        }
        const FGraphHit Hit = HitTest(Screen);
        if (Hit.Kind == EGraphHit::Comment)
        {
            SelectComment(Hit.Id);
            return IsLocked() ? FGraphGestureResult{.Kind = EKind::Rejected, .Message = LockReason} : FGraphGestureResult{.Kind = EKind::EditComment, .Id = Hit.Id};
        }
        return MouseDown(Screen, false); // En lo demás, el segundo clic es uno normal.
    }

    void FGraphCanvas::SelectUnderMouse(const FVector2& Screen)
    {
        CancelGesture();
        MouseCanvas = ToCanvas(Screen);
        const FGraphHit Hit = HitTest(Screen);
        if (Hit.Kind == EGraphHit::Value)
        {
            SelectPin(Hit.Pin);
            return;
        }
        const bool bAlready = (Hit.Kind == EGraphHit::Node && SelectedNodes.contains(Hit.Id)) ||
                              (Hit.Kind == EGraphHit::Comment && SelectedComments.contains(Hit.Id));
        if (!bAlready)
        {
            ClickSelect(Hit, false);
        }
        else
        {
            CurrentPin.reset(); // el menú es del nodo, no del pin que se hubiera pulsado antes
        }
    }

    bool FGraphCanvas::CancelGesture()
    {
        const EGesture Cancelled = std::exchange(Gesture, EGesture::None);
        if (Cancelled == EGesture::Move || Cancelled == EGesture::Resize)
        {
            Document = std::move(GestureStart);
            LayoutState = 0;
        }
        return Cancelled != EGesture::None && Cancelled != EGesture::Press;
    }
}
