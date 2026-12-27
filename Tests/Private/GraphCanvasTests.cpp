// GraphCanvasTests.cpp — lienzo de grafos (11C): ratón, buscador de nodos, deshacer y guardado.
#include <algorithm>

#include "Components/ShapeComponents.h"
#include "Graph/GraphCanvas.h"
#include "Graph/GraphAsset.h"
#include "Graph/GraphClass.h"
#include "Graph/GraphText.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;
using namespace Faro::Physics;
using namespace Faro::Scripting;

namespace CanvasTestTypes
{
    class ACanvasTestDoor : public AActor
    {
        FARO_CLASS(ACanvasTestDoor, AActor)
    public:
        ACanvasTestDoor()
        {
            Zone = CreateDefaultSubobject<UBoxComponent>("Zona");
            Zone->BoxExtent = FVector3(100);
            Zone->CollisionProfile = ECollisionProfile::Trigger;
        }
        FARO_FUNCTION("Puerta", OpenDoor, .Params({"Angle"}))
        void OpenDoor(float Angle) { OpenAngle = Angle; }
        FARO_FUNCTION("Puerta", CloseDoor)
        void CloseDoor() { OpenAngle = 0.0f; }

        FARO_PROPERTY("Puerta", float, OpenAngle) = 0.0f;
        UBoxComponent* Zone = nullptr;
    };
    FARO_IMPLEMENT_CLASS(ACanvasTestDoor);
}
using namespace CanvasTestTypes;

namespace
{
    using EKind = FGraphGestureResult::EKind;

    // Todo lo que hace una persona con el ratón: pulsar, mover, soltar y elegir en la lista del buscador.
    struct FMouse
    {
        FGraphCanvas Canvas;

        explicit FMouse(FName Parent = "ACanvasTestDoor")
        {
            FGraphDocument Document;
            Document.Graph = FGraph(Parent);
            Canvas.SetViewSize({1200, 800});
            Canvas.SetDocument(std::move(Document));
        }
        FGraphGestureResult Click(const FVector2& At, bool bToggle = false)
        {
            const FGraphGestureResult Down = Canvas.MouseDown(At, bToggle);
            const FGraphGestureResult Up = Canvas.MouseUp(At);
            return Down.Kind != EKind::None ? Down : Up;
        }
        FGraphGestureResult Drag(const FVector2& From, const FVector2& To)
        {
            Canvas.MouseDown(From, false);
            Canvas.MouseMove((From + To) * 0.5f);
            return Canvas.MouseUp(To);
        }
        FVector2 PinAt(int32 Node, const char* Name, bool bOutput)
        {
            const FGraphPinLayout* const Pin = Canvas.FindPinLayout({{Node, Name}, bOutput});
            FARO_EXPECT(Pin != nullptr);
            return Pin != nullptr ? Canvas.ToScreen(Pin->Center) : FVector2();
        }
        FVector2 HeaderOf(int32 Node)
        {
            const FGraphRect Rect = Canvas.FindLayout(Node)->Rect;
            return Canvas.ToScreen({Rect.X + 40.0f, Rect.Y + 10.0f});
        }
        // Buscador: la primera entrada con esa función o evento entre las que se ofrecen.
        int32 Pick(const FVector2& Position, FName Member, const FGraphPinEnd* From = nullptr)
        {
            const TArray<FGraphCatalogEntry> Entries = MakeGraphCatalog(Canvas.GetGraph(), From);
            const auto Found = std::ranges::find_if(Entries, [Member](const FGraphCatalogEntry& Entry)
                                                    { return Entry.Member == Member || (Entry.Kind == EGraphNodeKind::Event && GetEventName(Entry.Event) == Member); });
            return Found != Entries.end() ? Canvas.AddNode(*Found, Position, From) : 0;
        }
    };
}

FARO_TEST(GraphCanvas, DoorIsBuiltWithTheMouseOnly)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    // Menú contextual, añadir nodo.
    const int32 Enter = Mouse.Pick({0, 0}, "BeginOverlap");
    const int32 Leave = Mouse.Pick({0, 300}, "EndOverlap");
    FARO_EXPECT(Enter != 0 && Leave != 0);

    // Arrastrar desde un pin y soltar en vacío: el buscador solo ofrece lo que encaja, y lo deja conectado.
    const FGraphGestureResult Dropped = Mouse.Drag(Mouse.PinAt(Enter, "Then", true), Canvas.ToScreen({400, 20}));
    FARO_EXPECT(Dropped.Kind == EKind::Search);
    const int32 Open = Mouse.Pick(Dropped.Position, "OpenDoor", &Dropped.Pin);
    FARO_EXPECT(Open != 0 && Canvas.GetGraph().FindConnectionFrom({Enter, "Then"}) != nullptr);

    // El valor: un clic en su recuadro lo abre para cambiarlo.
    const FGraphPinLayout* const Angle = Canvas.FindPinLayout({{Open, "Angle"}, false});
    FARO_EXPECT(Angle != nullptr && Angle->bEditable);
    const FGraphGestureResult Value = Mouse.Click(Canvas.ToScreen(Angle->ValueRect.Center()));
    FARO_EXPECT(Value.Kind == EKind::EditValue && Value.Pin.Pin.Pin == FName("Angle"));
    FARO_EXPECT(Canvas.SetPinValue(Value.Pin, FGraphValue(FValue(90.0))));

    // Conectar sin arrastrar: un clic en cada pin.
    const int32 Close = Mouse.Pick({400, 300}, "CloseDoor");
    FARO_EXPECT(Mouse.Click(Mouse.PinAt(Leave, "Then", true)).Kind == EKind::WireStarted);
    FARO_EXPECT(Mouse.Click(Mouse.PinAt(Close, "Exec", false)).Kind == EKind::Connected);

    // Lo hecho con el ratón funciona al jugar, después de guardarlo y volver a abrirlo.
    FGraphDocument Loaded;
    FString Error;
    FARO_EXPECT(ReadGraphPayload(WriteGraphPayload(Canvas.GetDocument()), Loaded, Error));
    UWorld* const World = UWorld::CreateWorld("MundoLienzo");
    World->BeginPlay();
    UGraphClass* const Class = NewObject<UGraphClass>(World->GetPersistentLevel());
    Class->Graph = Loaded.Graph;
    FARO_EXPECT(Class->Compile().Succeeded());
    auto* const Door = Cast<ACanvasTestDoor>(SpawnGraphActor(*World, *Class));
    FARO_EXPECT(Door != nullptr);
    if (Door != nullptr)
    {
        AActor* const Visitor = World->SpawnActorDeferred<AActor>({1000, 0, 0});
        auto* const Body = Visitor->CreateDefaultSubobject<UBoxComponent>("Cuerpo");
        Visitor->SetActorLocation({1000, 0, 0});
        Body->BoxExtent = FVector3(25);
        Body->BodyType = EBodyType::Kinematic;
        Body->CollisionProfile = ECollisionProfile::Pawn;
        World->FinishSpawning(Visitor);
        const auto Walk = [&](const FVector3& To)
        {
            Visitor->SetActorLocation(To);
            for (int32 Frame = 0; Frame < 5; ++Frame)
            {
                World->Tick(1.0f / 60.0f);
            }
        };
        Walk({1000, 0, 0});
        FARO_EXPECT_NEAR(Door->OpenAngle, 0.0f);
        Walk({0, 0, 0});
        FARO_EXPECT_NEAR(Door->OpenAngle, 90.0f);
        Walk({1000, 0, 0});
        FARO_EXPECT_NEAR(Door->OpenAngle, 0.0f);
    }
    World->DestroyWorld();
    FGarbageCollector::Collect();
}

FARO_TEST(GraphCanvas, CatalogOffersOnlyWhatFits)
{
    FMouse Mouse;
    const int32 Enter = Mouse.Pick({0, 0}, "BeginOverlap");
    const auto Has = [](const TArray<FGraphCatalogEntry>& Entries, EGraphNodeKind Kind, FName Member)
    { return std::ranges::any_of(Entries, [&](const FGraphCatalogEntry& Entry) { return Entry.Kind == Kind && Entry.Member == Member; }); };

    const TArray<FGraphCatalogEntry> All = MakeGraphCatalog(Mouse.Canvas.GetGraph());
    FARO_EXPECT(Has(All, EGraphNodeKind::CallFunction, "OpenDoor") && Has(All, EGraphNodeKind::SetVariable, "OpenAngle"));
    // Ese evento ya está, y solo puede estar una vez.
    FARO_EXPECT(std::ranges::none_of(All, [](const FGraphCatalogEntry& Entry) { return Entry.Kind == EGraphNodeKind::Event && Entry.Event == EGraphEvent::BeginOverlap; }));

    const FGraphPinEnd Actor{{Enter, "OtherActor"}, true};
    const TArray<FGraphCatalogEntry> ForActor = MakeGraphCatalog(Mouse.Canvas.GetGraph(), &Actor);
    FARO_EXPECT(Has(ForActor, EGraphNodeKind::CallFunction, "Destroy"));
    FARO_EXPECT(!Has(ForActor, EGraphNodeKind::CallFunction, "OpenDoor")); // «el otro» puede no ser una puerta
    for (const FGraphCatalogEntry& Entry : ForActor)
    {
        FGraph Trial = Mouse.Canvas.GetGraph();
        FName Pin;
        const int32 Node = CreateGraphNode(Trial, Entry);
        FARO_EXPECT(Node != 0 && FindCompatiblePin(Trial, Actor, Node, Pin));
    }
    const TArray<int32> Found = SearchGraphCatalog(All, "opendoor");
    FARO_EXPECT(!Found.empty() && All[static_cast<size_t>(Found.front())].Member == FName("OpenDoor"));
    FARO_EXPECT(SearchGraphCatalog(All, "").size() == All.size() && SearchGraphCatalog(All, "zzzzqqq").empty());
}

FARO_TEST(GraphCanvas, WiresExplainWhyTheyAreRejected)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const int32 Enter = Mouse.Pick({0, 0}, "BeginOverlap");
    const int32 Open = Mouse.Pick({500, 0}, "OpenDoor");
    const FGraphGestureResult Wrong = Mouse.Drag(Mouse.PinAt(Enter, "OtherActor", true), Mouse.PinAt(Open, "Angle", false));
    FARO_EXPECT(Wrong.Kind == EKind::Rejected && !Wrong.Message.IsEmpty());
    const FGraphGestureResult SameSide = Mouse.Drag(Mouse.PinAt(Enter, "Then", true), Mouse.PinAt(Open, "Then", true));
    FARO_EXPECT(SameSide.Kind == EKind::Rejected && !SameSide.Message.IsEmpty());
    FARO_EXPECT(Canvas.GetGraph().GetConnections().empty());
    // En el título del nodo: se busca el pin que encaja. Y vale empezar por la entrada.
    FARO_EXPECT(Mouse.Drag(Mouse.PinAt(Enter, "Then", true), Mouse.HeaderOf(Open)).Kind == EKind::Connected);
    FARO_EXPECT(Canvas.Undo() && Canvas.GetGraph().GetConnections().empty());
    FARO_EXPECT(Mouse.Drag(Mouse.PinAt(Open, "Exec", false), Mouse.PinAt(Enter, "Then", true)).Kind == EKind::Connected);
    // Un clic en el cable lo elige, y se puede quitar.
    const FVector2 Middle = (Mouse.PinAt(Enter, "Then", true) + Mouse.PinAt(Open, "Exec", false)) * 0.5f;
    Mouse.Click(Middle);
    FARO_EXPECT(Canvas.GetSelectedWire().has_value());
    FARO_EXPECT(Canvas.Disconnect() == 1 && Canvas.GetGraph().GetConnections().empty() && !Canvas.GetSelectedWire());
    // Esc a medio cable no deja rastro.
    Mouse.Click(Mouse.PinAt(Enter, "Then", true));
    FARO_EXPECT(Canvas.GetPendingWire() != nullptr && Canvas.CancelGesture() && Canvas.GetPendingWire() == nullptr);
}

FARO_TEST(GraphCanvas, MovingSelectingAndUndoing)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const int32 A = Mouse.Pick({0, 0}, "BeginOverlap");
    const int32 B = Mouse.Pick({400, 0}, "OpenDoor");
    Canvas.MarkSaved();
    const FVector2 Header = Mouse.HeaderOf(A);
    FARO_EXPECT(Mouse.Drag(Header, Header + FVector2(53, 98)).Kind == EKind::Moved);
    FARO_EXPECT_NEAR(Canvas.FindLayout(A)->Rect.X, 50.0f); // a la rejilla
    FARO_EXPECT_NEAR(Canvas.FindLayout(A)->Rect.Y, 100.0f);
    FARO_EXPECT_NEAR(Canvas.FindLayout(B)->Rect.X, 400.0f);
    FARO_EXPECT(Canvas.IsModified() && Canvas.Undo() && !Canvas.IsModified());
    FARO_EXPECT_NEAR(Canvas.FindLayout(A)->Rect.X, 0.0f);
    FARO_EXPECT(Canvas.Redo() && Canvas.IsModified() && Canvas.Undo());

    // Cancelar un arrastre devuelve todo a su sitio, sin paso en el historial.
    const FString Label = Canvas.GetUndoLabel();
    Canvas.MouseDown(Header, false);
    Canvas.MouseMove(Header + FVector2(200, 200));
    FARO_EXPECT(Canvas.CancelGesture() && Canvas.GetUndoLabel() == Label);
    FARO_EXPECT_NEAR(Canvas.FindLayout(A)->Rect.X, 0.0f);

    // Recuadro, y Ctrl+clic para quitar uno.
    FARO_EXPECT(Mouse.Drag(Canvas.ToScreen({-30, -30}), Canvas.ToScreen({450, 60})).Kind == EKind::Selection);
    FARO_EXPECT(Canvas.GetSelectedNodes().size() == 2);
    Mouse.Click(Mouse.HeaderOf(A), true);
    FARO_EXPECT(Canvas.GetSelectedNodes() == std::set<int32>{B});

    // Un comentario rodea lo elegido y lo lleva consigo.
    const int32 Comment = Canvas.AddComment("Abrir", {0, 0});
    const FGraphRect Around = FGraphCanvas::GetCommentRect(*Canvas.FindComment(Comment));
    FARO_EXPECT(Around.Contains(Canvas.FindLayout(B)->Rect));
    const FVector2 Title = Canvas.ToScreen({Around.X + 20, Around.Y + 10});
    Mouse.Drag(Title, Title + FVector2(0, 100));
    FARO_EXPECT_NEAR(Canvas.FindLayout(B)->Rect.Y, 100.0f);
    FARO_EXPECT_NEAR(Canvas.FindLayout(A)->Rect.Y, 0.0f);
    FARO_EXPECT(Mouse.Canvas.DoubleClick(Title + FVector2(0, 100)).Kind == EKind::EditComment);

    // Mantener una flecha es un solo paso.
    Canvas.SelectNode(A);
    Canvas.MoveSelection({10, 0}, false);
    Canvas.MoveSelection({10, 0}, true);
    FARO_EXPECT_NEAR(Canvas.FindLayout(A)->Rect.X, 20.0f);
    FARO_EXPECT(Canvas.Undo());
    FARO_EXPECT_NEAR(Canvas.FindLayout(A)->Rect.X, 0.0f);

    Canvas.SelectAll();
    FARO_EXPECT(Canvas.DeleteSelection() == 3 && Canvas.GetGraph().GetNodes().empty() && !Canvas.HasSelection());
    FARO_EXPECT(Canvas.Undo() && Canvas.GetGraph().GetNodes().size() == 2 && Canvas.GetDocument().Comments.size() == 1);
}

FARO_TEST(GraphCanvas, ZoomKeepsThePointUnderTheMouse)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const int32 Node = Mouse.Pick({0, 0}, "OpenDoor");
    Canvas.SetBaseScale(1.5f); // letra grande: crece todo, no solo el texto
    const FVector2 Anchor{300, 200};
    const FVector2 Before = Canvas.ToCanvas(Anchor);
    Canvas.SetZoom(0.3f, Anchor);
    const FVector2 After = Canvas.ToCanvas(Anchor);
    FARO_EXPECT_NEAR(After.X, Before.X);
    FARO_EXPECT_NEAR(After.Y, Before.Y);
    Canvas.SetZoom(100.0f, Anchor);
    FARO_EXPECT_NEAR(Canvas.GetZoom(), FGraphCanvas::MaxZoom);
    // Muy alejado, un pin sigue siendo un blanco de al menos 24 píxeles.
    Canvas.SetZoom(FGraphCanvas::MinZoom, Anchor);
    FARO_EXPECT(Canvas.HitTest(Mouse.PinAt(Node, "Exec", false) - FVector2(11, 0)).Kind == EGraphHit::Pin);
    Canvas.Pan({5000, 5000});
    Canvas.SelectNode(Node);
    Canvas.RevealSelection();
    const FVector2 Corner = Canvas.ToScreen({Canvas.FindLayout(Node)->Rect.X, Canvas.FindLayout(Node)->Rect.Y});
    FARO_EXPECT(Corner.X >= 0 && Corner.Y >= 0 && Corner.X < 1200 && Corner.Y < 800);
    Canvas.ClearSelection();
    Canvas.Frame();
    FARO_EXPECT(Canvas.GetZoom() <= 1.0f);
}

FARO_TEST(GraphCanvas, KeyboardReachesEveryPin)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const int32 Open = Mouse.Pick({400, 0}, "OpenDoor");
    const int32 Enter = Mouse.Pick({0, 0}, "BeginOverlap");
    Canvas.ClearSelection();
    FARO_EXPECT(Canvas.StepNode(1) && Canvas.GetMainNode() == Enter); // de izquierda a derecha, no por orden de creación
    FARO_EXPECT(!Canvas.StepNode(-1));
    FARO_EXPECT(Canvas.StepPin(1) && Canvas.GetCurrentPin()->Pin.Pin == FName("Then"));
    FARO_EXPECT(Canvas.StartWire());
    FARO_EXPECT(Canvas.StepNode(1) && Canvas.GetMainNode() == Open);
    FARO_EXPECT(Canvas.StepPin(1) && Canvas.GetPendingWire() != nullptr);
    FARO_EXPECT(Canvas.FinishWire(*Canvas.GetCurrentPin()).Kind == EKind::Connected);
    int32 Pins = 1;
    while (Canvas.StepPin(1))
    {
        FARO_EXPECT(!Canvas.DescribePin(*Canvas.GetCurrentPin()).IsEmpty());
        ++Pins;
    }
    FARO_EXPECT(Pins == 4); // Ejecutar, Objeto, Ángulo y Después
}

FARO_TEST(GraphCanvas, PayloadKeepsEverything)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const std::pair<const char*, EGraphType> Types[] = {{"Si", EGraphType::Bool},     {"Entero", EGraphType::Integer}, {"Decimal", EGraphType::Number},
                                                        {"Cadena", EGraphType::String}, {"Nombre", EGraphType::Name},    {"Texto", EGraphType::Text},
                                                        {"Lugar", EGraphType::Vector}, {"Giro", EGraphType::Rotator},   {"Color", EGraphType::Color}};
    const FGraphValue Values[] = {FValue(true),
                                  FValue(int64{-7}),
                                  FValue(2.5),
                                  FValue(FString("ñandú")),
                                  FValue(FName("Clave")),
                                  FValue(FText::AsCultureInvariant("Hola")),
                                  FValue(FVector3(1, 2, 3)),
                                  FValue(FRotator(4, 5, 6)),
                                  FValue(FLinearColor(0.1f, 0.2f, 0.3f, 0.4f))};
    for (size_t Index = 0; Index < std::size(Types); ++Index)
    {
        FARO_EXPECT(Canvas.AddVariable(Types[Index].first, Types[Index].second));
        const FGraphCatalogEntry Entry{.Kind = EGraphNodeKind::SetVariable, .Member = Types[Index].first};
        const int32 Node = Canvas.AddNode(Entry, {0, 100.0f * static_cast<float>(Index)});
        FARO_EXPECT(Canvas.SetPinValue({{Node, "Value"}, false}, Values[Index]));
    }
    FARO_EXPECT(!Canvas.AddVariable("Si", EGraphType::Bool));
    Canvas.AddComment("Nota", {0, 0});
    const int32 Enter = Mouse.Pick({900, 0}, "BeginOverlap");
    FARO_EXPECT(Canvas.Connect({{Enter, "Then"}, true}, {{1, "Exec"}, false}));

    const std::vector<uint8> Bytes = WriteGraphPayload(Canvas.GetDocument());
    FGraphDocument Loaded;
    FString Error;
    FARO_EXPECT(ReadGraphPayload(Bytes, Loaded, Error));
    FARO_EXPECT(WriteGraphPayload(Loaded) == Bytes);
    FARO_EXPECT(Loaded.Graph.GetNodes().size() == 10 && Loaded.Graph.GetConnections().size() == 1 && Loaded.Comments.size() == 1);
    for (size_t Index = 0; Index < std::size(Values); ++Index)
    {
        FARO_EXPECT(Loaded.Graph.GetNodes()[Index].FindInput("Value")->Default.ToString() == Values[Index].ToString());
    }
    // Truncado en cualquier punto: se rechaza sin tocar lo que había.
    for (size_t Size = 0; Size < Bytes.size(); ++Size)
    {
        FARO_EXPECT(!ReadGraphPayload(std::span(Bytes).first(Size), Loaded, Error));
    }
    FARO_EXPECT(Loaded.Graph.GetNodes().size() == 10 && !Error.IsEmpty());
}

FARO_TEST(GraphCanvas, KeyboardSelectsAndResizesLikeTheMouse)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const int32 First = Mouse.Pick({0, 0}, "BeginOverlap");
    const int32 Middle = Mouse.Pick({400, 0}, "OpenDoor");
    const int32 Last = Mouse.Pick({800, 0}, "CloseDoor");
    Canvas.ClearSelection();
    const int32 Note = Canvas.AddComment("Nota", {1200, 0});
    Canvas.ClearSelection();

    // Dos nodos sueltos, sin el de en medio.
    while (Canvas.StepNode(-1))
    {
    }
    FARO_EXPECT(Canvas.GetSelectedNodes() == std::set<int32>{First});
    FARO_EXPECT(Canvas.StepNode(1, true) && Canvas.StepNode(1, true));
    FARO_EXPECT(!Canvas.GetSelectedNodes().contains(Middle));
    FARO_EXPECT(Canvas.ToggleCursor());
    FARO_EXPECT((Canvas.GetSelectedNodes() == std::set<int32>{First, Last}));
    FARO_EXPECT(Canvas.ToggleCursor() && Canvas.GetSelectedNodes() == std::set<int32>{First});

    // El comentario también se alcanza, y su tamaño cambia por pasos hasta el mínimo.
    FARO_EXPECT(Canvas.StepNode(1) && Canvas.GetSelectedComments() == std::set<int32>{Note});
    FARO_EXPECT(!Canvas.StepNode(1));
    const FVector2 Before = Canvas.FindComment(Note)->Size;
    FARO_EXPECT(Canvas.ResizeComment({10, 0}, false) && Canvas.FindComment(Note)->Size.X == Before.X + 10.0f);
    FARO_EXPECT(Canvas.Undo() && Canvas.FindComment(Note)->Size.X == Before.X);
    FARO_EXPECT(Canvas.ResizeComment({-5000, -5000}, false) && !Canvas.ResizeComment({-10, 0}, false));

    // Con un cable a medias se saltan los comentarios, y el cable no cuenta como arrastre.
    Canvas.SelectPin({{First, "Then"}, true});
    FARO_EXPECT(Canvas.StartWire() && !Canvas.IsDragging());
    FARO_EXPECT(Canvas.StepNode(1) && Canvas.StepNode(1) && !Canvas.StepNode(1) && Canvas.GetMainNode() == Last);
    Canvas.CancelGesture();

    // Al borrar lo que hay en el cursor, pasa al vecino: el teclado y el lector no se quedan en ninguna parte.
    FARO_EXPECT(Canvas.DeleteSelection() == 1 && !Canvas.HasSelection());
    FARO_EXPECT(Canvas.GetCursor().has_value() && *Canvas.GetCursor() == (FGraphItem{Note, true}));
    // Y al deshacer se vuelve a lo recuperado.
    FARO_EXPECT(Canvas.Undo() && Canvas.GetSelectedNodes() == std::set<int32>{Last});
    FARO_EXPECT(Canvas.GetCursor().has_value() && *Canvas.GetCursor() == (FGraphItem{Last, false}));
    // Sin vecinos, el cursor no señala a algo que ya no existe.
    Canvas.SelectAll();
    FARO_EXPECT(Canvas.DeleteSelection() == 4 && !Canvas.GetCursor().has_value());
}

FARO_TEST(GraphCanvas, TextIsAppliedInOneStep)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const int32 Event = Mouse.Pick({0, 0}, "BeginOverlap");
    const int32 Open = Mouse.Pick({400, 0}, "OpenDoor");
    Mouse.Drag(Mouse.PinAt(Event, "Then", true), Mouse.PinAt(Open, "Exec", false));
    const TArray<uint8> Before = WriteGraphPayload(Canvas.GetDocument());
    const std::string Text(WriteGraphText(Canvas.GetDocument()).Text.View());

    // Volver sin cambiar nada no deja un paso que deshacer.
    const FString Label = Canvas.GetUndoLabel();
    FARO_EXPECT(!Canvas.ReplaceDocument("Editar el texto", ReadGraphText(Text, Canvas.GetDocument()).Document));
    FARO_EXPECT(Canvas.GetUndoLabel() == Label);

    // Dos cambios en el texto son un solo paso, y los nodos de antes siguen siendo los mismos y en su sitio.
    const std::string Edited = Text.substr(0, Text.rfind("fin")) + "  esperar 2\n  CloseDoor()\nfin\n";
    FGraphTextResult Result = ReadGraphText(Edited, Canvas.GetDocument());
    FARO_EXPECT(Result.Succeeded());
    FARO_EXPECT(Canvas.ReplaceDocument("Editar el texto", std::move(Result.Document)));
    FARO_EXPECT(Canvas.GetGraph().GetNodes().size() == 4);
    FARO_EXPECT(Canvas.GetGraph().FindNode(Open) != nullptr && Canvas.GetUndoLabel() == "Editar el texto");
    const TArray<uint8> After = WriteGraphPayload(Canvas.GetDocument());
    FARO_EXPECT(Canvas.Undo() && WriteGraphPayload(Canvas.GetDocument()) == Before);
    FARO_EXPECT(Canvas.Redo() && WriteGraphPayload(Canvas.GetDocument()) == After);
}

FARO_TEST(GraphCanvas, LockedCanvasCanBeExploredButNotChanged)
{
    FMouse Mouse;
    FGraphCanvas& Canvas = Mouse.Canvas;
    const int32 Event = Mouse.Pick({0, 0}, "BeginOverlap");
    const int32 Open = Mouse.Pick({400, 0}, "OpenDoor");
    const TArray<uint8> Before = WriteGraphPayload(Canvas.GetDocument());
    Canvas.SetLock("Hay un texto con errores.");

    // Ni arrastrar, ni un cable, ni borrar, ni deshacer. Al ratón se le dice por qué.
    const FGraphGestureResult Moved = Mouse.Drag(Mouse.HeaderOf(Open), Mouse.HeaderOf(Open) + FVector2(200, 100));
    FARO_EXPECT(Moved.Kind == EKind::Rejected && Moved.Message == "Hay un texto con errores.");
    FARO_EXPECT(Mouse.Click(Mouse.PinAt(Event, "Then", true)).Kind == EKind::Rejected && Canvas.GetPendingWire() == nullptr);
    FARO_EXPECT(!Canvas.CanUndo() && !Canvas.Undo());
    Canvas.SelectNode(Open);
    (void)Canvas.DeleteSelection();
    FARO_EXPECT(WriteGraphPayload(Canvas.GetDocument()) == Before);

    // Elegir y recorrer sí.
    FARO_EXPECT(Mouse.Click(Mouse.HeaderOf(Event)).Kind == EKind::Selection && Canvas.GetMainNode() == Event);
    FARO_EXPECT(Canvas.StepNode(1) && Canvas.GetMainNode() == Open);

    Canvas.SetLock({});
    FARO_EXPECT(Canvas.CanUndo() && Mouse.Drag(Mouse.HeaderOf(Open), Mouse.HeaderOf(Open) + FVector2(200, 100)).Kind == EKind::Moved);
}
