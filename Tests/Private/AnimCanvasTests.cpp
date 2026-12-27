// AnimCanvasTests.cpp — el editor de máquinas de estados sin ventanas (etapa 13B): lienzo, árbol y prueba.
#include "Animation/AnimCanvas.h"
#include "Animation/AnimSession.h"
#include "Animation/AnimTree.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    [[nodiscard]] FAnimCanvas MakeSample()
    {
        FAnimCanvas Canvas;
        Canvas.SetViewSize({1200.0f, 800.0f});
        Canvas.SetMachine(FAnimStateMachine::MakeCharacterSample("/Game/Paso"));
        return Canvas;
    }
    [[nodiscard]] int32 IdOf(const FAnimCanvas& Canvas, const char* Name) { return Canvas.GetMachine().FindStateByName(Name)->Id; }
    [[nodiscard]] FVector2 ScreenOf(const FAnimCanvas& Canvas, const char* Name)
    {
        return Canvas.ToScreen(FAnimCanvas::GetStateRect(*Canvas.GetMachine().FindStateByName(Name)).Center());
    }
    [[nodiscard]] FVector2 ConnectorOf(const FAnimCanvas& Canvas, const char* Name)
    {
        return Canvas.ToScreen(FAnimCanvas::GetConnectorRect(*Canvas.GetMachine().FindStateByName(Name)).Center());
    }
}

FARO_TEST(AnimCanvas, DragMovesAndUndoes)
{
    FAnimCanvas Canvas = MakeSample();
    const FVector2 Before = Canvas.GetMachine().FindStateByName("Andar")->Position;
    const FVector2 Start = ScreenOf(Canvas, "Andar") - FVector2{60.0f, 0.0f};
    FARO_EXPECT(Canvas.MouseDown(Start).Kind == EAnimGesture::Selected);
    FARO_EXPECT(Canvas.MouseUp(Start + FVector2{2.0f, 1.0f}).Kind == EAnimGesture::None); // un temblor no mueve
    FARO_EXPECT(!Canvas.IsModified());
    Canvas.MouseDown(Start);
    Canvas.MouseMove(Start + FVector2{30.0f, 10.0f});
    FARO_EXPECT(Canvas.MouseUp(Start + FVector2{50.0f, 20.0f}).Kind == EAnimGesture::Moved);
    const FVector2 After = Canvas.GetMachine().FindStateByName("Andar")->Position;
    FARO_EXPECT(After.X == Before.X + 50.0f && After.Y == Before.Y + 20.0f && Canvas.IsModified());
    FARO_EXPECT(Canvas.Undo() && Canvas.GetMachine().FindStateByName("Andar")->Position == Before && !Canvas.IsModified());
    FARO_EXPECT(Canvas.Redo() && Canvas.GetMachine().FindStateByName("Andar")->Position == After);

    // Esc a medias lo deja como estaba.
    const FVector2 Again = ScreenOf(Canvas, "Andar") - FVector2{60.0f, 0.0f};
    Canvas.MouseDown(Again);
    Canvas.MouseMove(Again + FVector2{90.0f, 0.0f});
    FARO_EXPECT(Canvas.CancelGesture() && Canvas.GetMachine().FindStateByName("Andar")->Position == After);
}

FARO_TEST(AnimCanvas, ConnectWithClicksOrDrag)
{
    FAnimCanvas Canvas = MakeSample();
    const int32 From = IdOf(Canvas, "Saltar");
    const int32 To = IdOf(Canvas, "Correr");
    // Dos clics, sin mantener nada pulsado.
    FARO_EXPECT(Canvas.MouseDown(ConnectorOf(Canvas, "Saltar")).Kind == EAnimGesture::WireStarted);
    FARO_EXPECT(Canvas.MouseUp(ConnectorOf(Canvas, "Saltar")).Kind == EAnimGesture::None && Canvas.GetPendingWire() == From);
    FAnimGestureResult Result = Canvas.MouseDown(ScreenOf(Canvas, "Correr"));
    FARO_EXPECT(Result.Kind == EAnimGesture::Connect && Result.From == From && Result.To == To && Canvas.GetPendingWire() == 0);
    // Arrastrando.
    Canvas.MouseDown(ConnectorOf(Canvas, "Saltar"));
    Result = Canvas.MouseUp(ScreenOf(Canvas, "Correr"));
    FARO_EXPECT(Result.Kind == EAnimGesture::Connect && Result.To == To);
    FString Error;
    const size_t Count = Canvas.GetMachine().Transitions.size();
    FARO_EXPECT(!Canvas.SaveTransition(Canvas.MakeTransition(From, From), Error) && !Error.IsEmpty());
    FARO_EXPECT(Canvas.SaveTransition(Canvas.MakeTransition(From, To), Error) && Canvas.GetMachine().Transitions.size() == Count + 1);
    FARO_EXPECT(Canvas.GetSelection().Kind == EAnimItem::Transition);
}

FARO_TEST(AnimCanvas, EveryTransitionCanBeClicked)
{
    const FAnimCanvas Canvas = MakeSample();
    const TArray<FAnimWire> Wires = Canvas.GetWires();
    FARO_EXPECT(Wires.size() == Canvas.GetMachine().Transitions.size());
    for (const FAnimWire& Wire : Wires)
    {
        FARO_EXPECT(Canvas.HitTest(Wire.Label.Center()) == (FAnimRef{EAnimItem::Transition, Wire.Id, {}}));
    }
}

FARO_TEST(AnimCanvas, KeyboardWalksStatesAndTransitions)
{
    FAnimCanvas Canvas = MakeSample();
    FARO_EXPECT(Canvas.IsSelected(EAnimItem::State, Canvas.GetMachine().EntryState)); // al abrir ya se está en algún sitio
    FARO_EXPECT(!Canvas.StepState(-1));
    const int32 Idle = Canvas.GetSelection().Id;
    FARO_EXPECT(Canvas.StepTransition(1) && Canvas.GetSelection().Kind == EAnimItem::Transition && Canvas.GetPriority(Canvas.GetSelection().Id) == 1);
    const int32 Target = Canvas.GetMachine().FindTransition(Canvas.GetSelection().Id)->To;
    FARO_EXPECT(Canvas.StepTransition(-1) && Canvas.IsSelected(EAnimItem::State, Idle));
    FARO_EXPECT(Canvas.StepTransition(1) && Canvas.StepState(1) && Canvas.IsSelected(EAnimItem::State, Target));
    // Recorriendo hacia la derecha se pasa por todos.
    Canvas.Select({EAnimItem::State, Canvas.GetMachine().States.front().Id, {}});
    size_t Seen = 1;
    while (Canvas.StepState(1))
    {
        ++Seen;
    }
    FARO_EXPECT(Seen == Canvas.GetMachine().States.size());
}

FARO_TEST(AnimCanvas, PriorityChangesWhichWins)
{
    FAnimCanvas Canvas = MakeSample();
    const TArray<int32> Before = Canvas.GetTransitionsFrom(IdOf(Canvas, "Andar"));
    FARO_EXPECT(Before.size() >= 2);
    Canvas.Select({EAnimItem::Transition, Before[1], {}});
    FARO_EXPECT(Canvas.MovePriority(-1) && !Canvas.CanMovePriority(-1));
    const TArray<int32> After = Canvas.GetTransitionsFrom(IdOf(Canvas, "Andar"));
    FARO_EXPECT(After[0] == Before[1] && After[1] == Before[0] && Canvas.GetSelection().Id == Before[1]);
}

FARO_TEST(AnimCanvas, EditingValidatesAndKeepsReferences)
{
    FAnimCanvas Canvas = MakeSample();
    FString Error;
    FAnimState State = Canvas.MakeState("Andar");
    FARO_EXPECT(State.Name.View() == "Andar 2"); // no repite el nombre
    for (const FAnimState& Other : Canvas.GetMachine().States)
    {
        FARO_EXPECT(!FAnimCanvas::GetStateRect(State).Intersects(FAnimCanvas::GetStateRect(Other)));
    }
    State.Name = "Andar";
    FARO_EXPECT(!Canvas.SaveState(State, Error) && !Error.IsEmpty() && !Canvas.IsModified());
    State.Name = "Cojear";
    State.Samples = {{"Correr", 300.0f}, {"Andar", 100.0f}};
    FARO_EXPECT(!Canvas.SaveState(State, Error)); // una mezcla necesita un parámetro
    State.Parameter = AnimParameters::Speed;
    FARO_EXPECT(Canvas.SaveState(State, Error) && Canvas.GetMachine().FindStateByName("Cojear")->Samples.front().Clip.View() == "Andar"); // en orden

    FAnimParameter Speed = *Canvas.GetMachine().FindParameter(AnimParameters::Speed);
    Speed.bFlag = true;
    FARO_EXPECT(!Canvas.SaveParameter(AnimParameters::Speed, Speed, Error)); // en uso: el tipo no cambia
    Speed.bFlag = false;
    Speed.Name = "Rapidez";
    FARO_EXPECT(Canvas.SaveParameter(AnimParameters::Speed, Speed, Error));
    FARO_EXPECT(Canvas.GetMachine().FindStateByName("Cojear")->Parameter == FName("Rapidez"));
    for (const FAnimProblem& Problem : CheckAnimStateMachine(Canvas.GetMachine()))
    {
        FARO_EXPECT(!Problem.bError);
    }
    FARO_EXPECT(!Canvas.DeleteSelection(Error) && !Error.IsEmpty()); // el parámetro elegido está en uso

    Canvas.Select({EAnimItem::State, IdOf(Canvas, "Andar"), {}});
    const int32 Walk = Canvas.GetSelection().Id;
    FARO_EXPECT(Canvas.DeleteSelection(Error));
    for (const FAnimTransition& Transition : Canvas.GetMachine().Transitions)
    {
        FARO_EXPECT(Transition.From != Walk && Transition.To != Walk);
    }
    FARO_EXPECT(Canvas.GetSelection().Kind == EAnimItem::State); // el de al lado: no se pierde el sitio
}

FARO_TEST(AnimCanvas, SavingWithoutChangesLeavesNoStep)
{
    FAnimCanvas Canvas = MakeSample();
    FString Error;
    FARO_EXPECT(Canvas.SaveState(*Canvas.GetMachine().FindStateByName("Andar"), Error) && !Canvas.IsModified() && Canvas.GetUndoLabel().IsEmpty());
    Canvas.MoveSelected({20.0f, 0.0f});
    Canvas.MoveSelected({20.0f, 0.0f});
    FARO_EXPECT(Canvas.Undo() && !Canvas.Undo()); // mover seguido es un solo paso
}

FARO_TEST(AnimTree, TellsEverythingInTheCanvas)
{
    FAnimCanvas Canvas = MakeSample();
    FAnimMarks Marks;
    Marks.Running = IdOf(Canvas, "Andar");
    const TArray<FAnimTreeRow> Rows = BuildAnimTree(Canvas, Marks);
    const FAnimStateMachine& Machine = Canvas.GetMachine();
    FARO_EXPECT(Rows.size() == 4 + Machine.States.size() + Machine.Transitions.size() + Machine.Parameters.size() + Machine.Notifies.size());
    const int32 Walk = FindAnimRow(Rows, {EAnimItem::State, Marks.Running, {}});
    FARO_EXPECT(Walk != INDEX_NONE && Rows[static_cast<size_t>(Walk)].Text.View().starts_with("Andar, en marcha. "));
    for (const FAnimTransition& Transition : Machine.Transitions)
    {
        FARO_EXPECT(FindAnimRow(Rows, {EAnimItem::Transition, Transition.Id, {}}) != INDEX_NONE);
    }
    for (const FAnimTreeRow& Row : Rows)
    {
        FARO_EXPECT(!Row.Text.IsEmpty());
    }
    FARO_EXPECT(FindAnimRow(Rows, {}) == INDEX_NONE);
}

FARO_TEST(AnimSession, SpeedChangesStateAndStepsAreHeard)
{
    FAnimSession Session;
    Session.Start(FAnimStateMachine::MakeCharacterSample("/Game/Paso"), {{"Andar", 1.0f}, {"Correr", 0.6f}, {"Saltar", 0.45f}, {"Reposo", 2.0f}});
    const auto Run = [&](float Seconds)
    {
        for (float Time = 0.0f; Time < Seconds; Time += 1.0f / 60.0f)
        {
            Session.Tick(1.0f / 60.0f);
        }
    };
    Run(0.5f);
    FARO_EXPECT(Session.TakeStateMessage().IsEmpty() && Session.TakeNotifies().empty());
    FARO_EXPECT(Session.GetStep(AnimParameters::Speed) == 50.0f);
    for (int32 Step = 0; Step < 3; ++Step)
    {
        FARO_EXPECT(Session.StepValue(AnimParameters::Speed, 1));
    }
    FARO_EXPECT(Session.DescribeValue(AnimParameters::Speed).View() == "Velocidad: 150");
    Run(2.0f);
    FARO_EXPECT(Session.TakeStateMessage().View().starts_with("Andar: "));
    FARO_EXPECT(Session.TakeNotifies().size() >= 3); // dos pies por vuelta
    FARO_EXPECT(!Session.Describe().IsEmpty());
    FARO_EXPECT(Session.StepValue(AnimParameters::InAir, 1) && !Session.StepValue(AnimParameters::InAir, 1)); // ya estaba en sí
    Run(0.1f);
    FARO_EXPECT(Session.TakeStateMessage().View().starts_with("Saltar: "));
    Session.Stop();
    FARO_EXPECT(!Session.IsRunning() && Session.GetStateId() == 0);
}

FARO_TEST(AnimCanvas, WhileTestingAClickOnlySelects)
{
    using namespace Faro;
    using namespace Faro::Editor;
    FAnimCanvas Canvas;
    Canvas.SetViewSize({1000.0f, 800.0f});
    Canvas.SetMachine(FAnimStateMachine::MakeCharacterSample());
    Canvas.Frame();
    const FAnimState State = Canvas.GetMachine().States[1];
    const uint64 Before = Canvas.GetState();
    const FVector2 Start = Canvas.ToScreen(FAnimCanvas::GetStateRect(State).Center());
    FARO_EXPECT(Canvas.MouseDown(Start, true).Kind == EAnimGesture::Selected);
    Canvas.MouseMove(Start + FVector2{60.0f, 40.0f});
    Canvas.MouseUp(Start + FVector2{60.0f, 40.0f});
    FARO_EXPECT(Canvas.IsSelected(EAnimItem::State, State.Id));
    FARO_EXPECT(Canvas.GetState() == Before);
    // Tampoco empieza una transición en el conector.
    FARO_EXPECT(Canvas.MouseDown(Canvas.ToScreen(FAnimCanvas::GetConnectorRect(State).Center()), true).Kind == EAnimGesture::Selected);
    FARO_EXPECT(Canvas.GetPendingWire() == 0);
}
