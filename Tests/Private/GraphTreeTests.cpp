// GraphTreeTests.cpp — árbol del grafo y sesión de prueba con depurador (11D).
#include <algorithm>

#include "Components/ShapeComponents.h"
#include "Graph/GraphSession.h"
#include "Graph/GraphTree.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;
using namespace Faro::Physics;
using namespace Faro::Scripting;

namespace TreeTestTypes
{
    class ATreeTestDoor : public AActor
    {
        FARO_CLASS(ATreeTestDoor, AActor)
    public:
        ATreeTestDoor() { Zone = CreateDefaultSubobject<UBoxComponent>("Zona"); }
        FARO_FUNCTION("Puerta", OpenDoor, .Params({"Angle"}))
        void OpenDoor(float Angle) { OpenAngle = Angle; }
        FARO_FUNCTION("Puerta", CloseDoor)
        void CloseDoor() { OpenAngle = 0.0f; }
        FARO_FUNCTION("Puerta", IsDoorOpen)
        bool IsDoorOpen() const { return OpenAngle > 0.0f; }

        FARO_PROPERTY("Puerta", float, OpenAngle) = 0.0f;
        UBoxComponent* Zone = nullptr;
    };
    FARO_IMPLEMENT_CLASS(ATreeTestDoor);
}
using namespace TreeTestTypes;

namespace
{
    // Lo que hace una persona con el árbol: moverse a una fila y dar órdenes sobre lo elegido.
    struct FKeyboard
    {
        FGraphCanvas Canvas;
        FGraphMarks Marks;

        FKeyboard()
        {
            FGraphDocument Document;
            Document.Graph = FGraph("ATreeTestDoor");
            Canvas.SetDocument(std::move(Document));
        }
        TArray<FGraphTreeRow> Rows() const { return BuildGraphTree(Canvas, Marks); }
        int32 Find(EGraphRowKind Kind, int32 Id, FName Pin = {}) const
        {
            const TArray<FGraphTreeRow> All = Rows();
            const auto Row = std::ranges::find_if(All, [&](const FGraphTreeRow& Item)
                                                  { return Item.Ref.Kind == Kind && Item.Ref.Id == Id && (Pin.IsNone() || Item.Ref.Pin.Pin.Pin == Pin); });
            return Row != All.end() ? static_cast<int32>(Row - All.begin()) : INDEX_NONE;
        }
        int32 DepthOf(int32 Node) const
        {
            const int32 Row = Find(EGraphRowKind::Node, Node);
            return Row != INDEX_NONE ? Rows()[static_cast<size_t>(Row)].Depth : -1;
        }
        void GoTo(EGraphRowKind Kind, int32 Id, FName Pin = {})
        {
            const int32 Row = Find(Kind, Id, Pin);
            FARO_EXPECT(Row != INDEX_NONE);
            if (Row != INDEX_NONE)
            {
                ApplyTreeRow(Rows()[static_cast<size_t>(Row)], Canvas);
                FARO_EXPECT(IsTreeRowSelected(Rows()[static_cast<size_t>(Row)], Canvas));
            }
        }
        // Ctrl+Intro y elegir en la lista.
        int32 AddAfter(EGraphNodeKind Kind, FName Member = {})
        {
            const std::optional<FGraphPinEnd> From = FindContinuationPin(Canvas.GetGraph(), Canvas.GetMainNode(), Canvas.GetCurrentPin());
            const TArray<FGraphCatalogEntry> Entries = MakeGraphCatalog(Canvas.GetGraph(), From ? &*From : nullptr);
            const auto Entry = std::ranges::find_if(Entries, [&](const FGraphCatalogEntry& Item)
                                                    { return Item.Kind == Kind && (Member.IsNone() || Item.Member == Member || GetEventName(Item.Event) == Member); });
            FARO_EXPECT(Entry != Entries.end());
            return Entry == Entries.end() ? 0 : From ? Canvas.InsertNode(*Entry, {}, *From) : Canvas.AddNode(*Entry, {});
        }
    };
}

FARO_TEST(GraphTree, FollowsExecutionAndNestsOnlyWhereItSplits)
{
    FKeyboard Keys;
    FGraphCanvas& Canvas = Keys.Canvas;
    FARO_EXPECT(Keys.Rows().empty());
    const int32 Enter = Keys.AddAfter(EGraphNodeKind::Event, "BeginOverlap");
    const int32 Wait = Keys.AddAfter(EGraphNodeKind::Delay);
    const int32 Choice = Keys.AddAfter(EGraphNodeKind::Branch);
    const int32 Close = Keys.AddAfter(EGraphNodeKind::CallFunction, "CloseDoor"); // por «Si se cumple»
    FARO_EXPECT(Canvas.GetGraph().FindConnectionFrom({Choice, "True"}) != nullptr);
    FARO_EXPECT(Keys.DepthOf(Enter) == 0 && Keys.DepthOf(Wait) == 1 && Keys.DepthOf(Choice) == 1 && Keys.DepthOf(Close) == 3);

    // Un valor cuelga de la entrada que lo usa, y la segunda vez es una fila que lleva a él.
    Keys.GoTo(EGraphRowKind::Pin, Choice, "Condition");
    const FGraphPinEnd Condition{{Choice, "Condition"}, false};
    const TArray<FGraphCatalogEntry> Sources = MakeGraphCatalog(Canvas.GetGraph(), &Condition);
    const auto IsOpen = std::ranges::find(Sources, FName("IsDoorOpen"), &FGraphCatalogEntry::Member);
    FARO_EXPECT(IsOpen != Sources.end());
    const int32 Query = Canvas.AddNode(*IsOpen, {}, &Condition);
    FARO_EXPECT(Keys.DepthOf(Query) == 3);
    FARO_EXPECT(Keys.Find(EGraphRowKind::Node, Query) > Keys.Find(EGraphRowKind::Pin, Choice, "Condition"));

    // Un bucle no cuelga el árbol.
    FARO_EXPECT(Canvas.Connect({{Close, "Then"}, true}, {{Wait, "Exec"}, false}));
    const int32 Back = Keys.Find(EGraphRowKind::Reference, Wait);
    FARO_EXPECT(Back != INDEX_NONE && Keys.Find(EGraphRowKind::Node, Wait) < Back);
    // Estar en la fila que lleva al nodo cuenta como tenerlo elegido, pero al buscarlo se va al de verdad.
    Keys.GoTo(EGraphRowKind::Reference, Wait);
    FARO_EXPECT(FindTreeRow(Keys.Rows(), Canvas) == Keys.Find(EGraphRowKind::Node, Wait));

    // Sin el evento, todo sigue en el árbol, en su grupo. Cada nodo sale una sola vez.
    Canvas.SelectNode(Enter);
    FARO_EXPECT(Canvas.DeleteSelection() > 0);
    const TArray<FGraphTreeRow> Rows = Keys.Rows();
    FARO_EXPECT(Rows.front().Ref.Kind == EGraphRowKind::Group);
    for (const FGraphNode& Node : Canvas.GetGraph().GetNodes())
    {
        FARO_EXPECT(std::ranges::count_if(Rows, [&](const FGraphTreeRow& Row) { return Row.Ref.Kind == EGraphRowKind::Node && Row.Ref.Id == Node.Id; }) == 1);
    }
}

FARO_TEST(GraphTree, InsertsInTheMiddleInOneStep)
{
    FKeyboard Keys;
    FGraphCanvas& Canvas = Keys.Canvas;
    const int32 Begin = Keys.AddAfter(EGraphNodeKind::Event, "BeginPlay");
    const int32 Close = Keys.AddAfter(EGraphNodeKind::CallFunction, "CloseDoor");
    Keys.GoTo(EGraphRowKind::Node, Begin);
    const int32 Loop = Keys.AddAfter(EGraphNodeKind::ForLoop);
    const FGraphConnection* const First = Canvas.GetGraph().FindConnectionFrom({Begin, "Then"});
    const FGraphConnection* const Next = Canvas.GetGraph().FindConnectionFrom({Loop, "Completed"}); // tras el bucle, no en cada vuelta
    FARO_EXPECT(First != nullptr && First->To.Node == Loop);
    FARO_EXPECT(Next != nullptr && Next->To.Node == Close);
    FARO_EXPECT(Canvas.Undo());
    const FGraphConnection* const Restored = Canvas.GetGraph().FindConnectionFrom({Begin, "Then"});
    FARO_EXPECT(Canvas.GetGraph().GetNodes().size() == 2 && Restored != nullptr && Restored->To.Node == Close);
}

FARO_TEST(GraphTree, DescribesFlowPinsAndMarks)
{
    FKeyboard Keys;
    FGraphCanvas& Canvas = Keys.Canvas;
    const int32 Begin = Keys.AddAfter(EGraphNodeKind::Event, "BeginPlay");
    const int32 Open = Keys.AddAfter(EGraphNodeKind::CallFunction, "OpenDoor");
    FARO_EXPECT(Canvas.SetPinValue({{Open, "Angle"}, false}, FGraphValue(FValue(90.0))));
    const FString Text = DescribeNodeFlow(Canvas, Open, true);
    FARO_EXPECT(Text.View().find(Canvas.GetGraph().DescribeNode(Begin).View()) != std::string_view::npos);
    FARO_EXPECT(Text.View().find("90") != std::string_view::npos);
    FARO_EXPECT(DescribeNodeFlow(Canvas, 999, true).IsEmpty());

    const FString Plain = Keys.Rows()[static_cast<size_t>(Keys.Find(EGraphRowKind::Node, Open))].Text;
    Keys.Marks.Breakpoints = {Open};
    Keys.Marks.Paused = Open;
    const FString Marked = Keys.Rows()[static_cast<size_t>(Keys.Find(EGraphRowKind::Node, Open))].Text;
    FARO_EXPECT(Marked.View().starts_with(Plain.View()) && Marked.View().size() > Plain.View().size());

    // Lista de compatibles: sin lo ya conectado, y lo que ofrece se puede conectar.
    const FGraphPinEnd Then{{Begin, "Then"}, true};
    FARO_EXPECT(FindConnectedPins(Canvas.GetGraph(), Then) == TArray<FGraphPinEnd>({{{Open, "Exec"}, false}}));
    FARO_EXPECT(FindConnectablePins(Canvas, Then).empty());
    Canvas.ClearSelection();
    const int32 Leave = Keys.AddAfter(EGraphNodeKind::Event, "EndOverlap");
    const TArray<FGraphPinEnd> Free = FindConnectablePins(Canvas, {{Leave, "Then"}, true});
    FARO_EXPECT(Free == TArray<FGraphPinEnd>({{{Open, "Exec"}, false}}));
    FARO_EXPECT(Canvas.Connect({{Leave, "Then"}, true}, Free.front()));
}

FARO_TEST(GraphSession, BuildsAndDebugsTheDoor)
{
    FKeyboard Keys;
    FGraphCanvas& Canvas = Keys.Canvas;
    const int32 Enter = Keys.AddAfter(EGraphNodeKind::Event, "BeginOverlap");
    const int32 Open = Keys.AddAfter(EGraphNodeKind::CallFunction, "OpenDoor");
    Keys.GoTo(EGraphRowKind::Pin, Open, "Angle");
    FARO_EXPECT(Canvas.SetPinValue(*Canvas.GetCurrentPin(), FGraphValue(FValue(90.0))));
    Keys.GoTo(EGraphRowKind::Node, Open);
    const int32 Wait = Keys.AddAfter(EGraphNodeKind::Delay);
    FARO_EXPECT(Canvas.SetPinValue({{Wait, "Seconds"}, false}, FGraphValue(FValue(0.5))));
    const int32 Close = Keys.AddAfter(EGraphNodeKind::CallFunction, "CloseDoor");

    FGraphSession Session;
    FString Error;
    FARO_EXPECT(Session.ToggleBreakpoint(Canvas.GetGraph(), Open));
    FARO_EXPECT(!Session.Launch("BeginOverlap") && !Session.StepOver());
    FARO_EXPECT(Session.Start(Canvas.GetGraph(), Error));
    FARO_EXPECT(Session.IsRunning() && !Session.IsPaused() && Session.GetEvents() == TArray<FName>({"BeginOverlap"}));

    // Se para en el punto de ruptura, con el valor que va a usar y antes de actuar.
    FARO_EXPECT(Session.Launch("BeginOverlap"));
    FARO_EXPECT(Session.IsPaused() && Session.GetPausedNode() == Open);
    FARO_EXPECT(Session.TakeReport().bPaused && !Session.TakeReport().bPaused);
    const TArray<FGraphWatchRow> Values = Session.GetPausedValues(Canvas.GetGraph());
    FARO_EXPECT(std::ranges::any_of(Values, [](const FGraphWatchRow& Row) { return Row.Value == FString("90"); }));
    const auto* const Door = Cast<ATreeTestDoor>(Session.GetActor());
    FARO_EXPECT(Door != nullptr);
    if (Door == nullptr)
    {
        return;
    }
    FARO_EXPECT_NEAR(Door->OpenAngle, 0.0f);
    FARO_EXPECT(!Session.Launch("BeginOverlap")); // en pausa no se lanza nada

    FARO_EXPECT(Session.StepOver());
    FARO_EXPECT(Session.GetPausedNode() == Wait);
    FARO_EXPECT_NEAR(Door->OpenAngle, 90.0f);
    FARO_EXPECT(Session.StepOver()); // la espera termina el camino
    FARO_EXPECT(!Session.IsPaused());
    const FGraphSession::FReport Done = Session.TakeReport();
    FARO_EXPECT(Done.bFinished && Done.Event == FName("BeginOverlap") && Done.NumDelays == 1 && Done.Changes.size() == 1 && Done.Errors.empty());

    // Lo que sigue a la espera también se para, y en pausa el tiempo no corre.
    FARO_EXPECT(Session.ToggleBreakpoint(Canvas.GetGraph(), Close));
    for (int32 Frame = 0; Frame < 60; ++Frame)
    {
        Session.Tick(1.0f / 60.0f);
    }
    FARO_EXPECT(Session.GetPausedNode() == Close);
    FARO_EXPECT_NEAR(Door->OpenAngle, 90.0f);
    FARO_EXPECT(Session.Continue());
    FARO_EXPECT_NEAR(Door->OpenAngle, 0.0f);
    FARO_EXPECT(Session.TakeReport().bFinished);

    // Mover un nodo no cambia el grafo; cambiar un valor, sí.
    Canvas.SelectNode(Enter);
    FARO_EXPECT(Canvas.MoveSelection({50, 0}, false) && Session.IsCurrent(Canvas.GetGraph()));
    FARO_EXPECT(Canvas.SetPinValue({{Open, "Angle"}, false}, FGraphValue(FValue(45.0))) && !Session.IsCurrent(Canvas.GetGraph()));

    // Parar en plena pausa no ejecuta el resto, y los puntos de ruptura se conservan.
    FARO_EXPECT(Session.Launch("BeginOverlap") && Session.IsPaused());
    Session.Stop();
    FARO_EXPECT(!Session.IsRunning() && !FGraphDebugger::Get().IsPaused() && Session.GetBreakpoints().size() == 2);
}

FARO_TEST(GraphSession, RefusesBrokenGraphsAndPureBreakpoints)
{
    FGraph Graph("ATreeTestDoor");
    const int32 Query = Graph.AddFunctionCall("ATreeTestDoor", "IsDoorOpen");
    FGraphSession Session;
    FARO_EXPECT(!Session.ToggleBreakpoint(Graph, Query) && !Session.ToggleBreakpoint(Graph, 999));
    FString Error;
    FARO_EXPECT(!Session.Start(FGraph("AClaseQueNoExiste"), Error));
    FARO_EXPECT(!Error.IsEmpty() && !Session.IsRunning());
}

// Con un evento en cada fotograma, la pausa y el final dicen cuál es: no parecen venir de una espera.
FARO_TEST(GraphSession, NamesTheTickEventWhenItStops)
{
    FKeyboard Keys;
    Keys.AddAfter(EGraphNodeKind::Event, "Tick");
    const int32 Open = Keys.AddAfter(EGraphNodeKind::CallFunction, "OpenDoor");
    FGraphSession Session;
    FString Error;
    FARO_EXPECT(Session.ToggleBreakpoint(Keys.Canvas.GetGraph(), Open));
    FARO_EXPECT(Session.Start(Keys.Canvas.GetGraph(), Error));
    Session.Tick(0.016f);
    FARO_EXPECT(Session.IsPaused() && Session.GetPausedNode() == Open);
    Session.Continue();
    const FGraphSession::FReport Done = Session.TakeReport();
    FARO_EXPECT(Done.bFinished && Done.Event == FName("Tick"));
}
