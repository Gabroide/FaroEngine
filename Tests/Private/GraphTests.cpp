// GraphTests.cpp — grafos: modelo, compilador, máquina virtual, depurador y clases de grafo.
#include <algorithm>

#include "Components/ShapeComponents.h"
#include "Delegates/DynamicDelegate.h"
#include "GameFramework/World.h"
#include "Graph/GraphClass.h"
#include "Graph/GraphDebugger.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Physics;
using namespace Faro::Scripting;

namespace GraphTestTypes
{
    // Puerta con una zona delante. No sabe cuándo abrirse: eso lo decide el grafo.
    class AGraphTestDoor : public AActor
    {
        FARO_CLASS(AGraphTestDoor, AActor)
    public:
        AGraphTestDoor()
        {
            Zone = CreateDefaultSubobject<UBoxComponent>("Zona");
            Zone->BoxExtent = FVector3(100);
            Zone->CollisionProfile = ECollisionProfile::Trigger;
        }
        FARO_FUNCTION("Puerta", Open, .Params({"Angle"}))
        void Open(float Angle)
        {
            OpenAngle = Angle;
            ++TimesOpened;
        }
        FARO_FUNCTION("Puerta", Close)
        void Close() { OpenAngle = 0.0f; }
        FARO_FUNCTION("Puerta", IsOpen)
        bool IsOpen() const { return OpenAngle > 0.0f; }

        FARO_PROPERTY("Puerta", float, OpenAngle, .Range(0, 180)) = 0.0f;
        FARO_PROPERTY("Puerta", int32, Serial, .ReadOnly()) = 7;
        UBoxComponent* Zone = nullptr;
        int32 TimesOpened = 0;
    };
    FARO_IMPLEMENT_CLASS(AGraphTestDoor);

    // Objeto sin mundo que apunta los números que recibe, para comprobar el orden.
    class UGraphTestLog : public UObject
    {
        FARO_CLASS(UGraphTestLog, UObject)
    public:
        FARO_FUNCTION("Prueba", Write, .Params({"Number"}))
        void Write(int32 Number) { Numbers.push_back(Number); }
        FARO_FUNCTION("Prueba", Count)
        int32 Count() const { return static_cast<int32>(Numbers.size()); }
        FARO_FUNCTION("Prueba", Add, .Params({"A", "B"}))
        int32 Add(int32 A, int32 B) const { return A + B; }
        FARO_FUNCTION("Prueba", Notify)
        void Notify() { OnNotify.Broadcast(); }
        FARO_FUNCTION("Prueba", Remember, .Params({"Number"}))
        double Remember(double Number) { return Number; }

        TArray<int32> Numbers;
        TMulticastDelegate<> OnNotify;
    };
    FARO_IMPLEMENT_CLASS(UGraphTestLog);
}
using namespace GraphTestTypes;

namespace
{
    FGraphValue Int(int64 Value) { return FGraphValue(FValue(Value)); }
    FGraphValue Num(double Value) { return FGraphValue(FValue(Value)); }

    struct FPlayWorld
    {
        UWorld* World = UWorld::CreateWorld("MundoGrafos");
        FPlayWorld() { World->BeginPlay(); }
        ~FPlayWorld()
        {
            FGraphDebugger::Get().Detach();
            World->DestroyWorld();
            FGarbageCollector::Collect();
        }
        void Run(float Seconds)
        {
            for (int32 Frame = 0; Frame < static_cast<int32>(Seconds * 60.0f + 0.5f); ++Frame)
            {
                World->Tick(1.0f / 60.0f);
            }
        }
        UGraphClass* NewClass(FName Parent)
        {
            UGraphClass* Class = NewObject<UGraphClass>(World->GetPersistentLevel());
            Class->Graph = FGraph(Parent);
            return Class;
        }
    };

    // Grafo sobre UGraphTestLog con un evento "Go" ya creado.
    struct FLogGraph
    {
        FGraph Graph{"UGraphTestLog"};
        int32 Go = Graph.AddCustomEvent("Go");
        UGraphTestLog* Log = NewObject<UGraphTestLog>();
        std::shared_ptr<FGraphInstance> Instance;

        FLogGraph() { Log->AddToRoot(); }
        ~FLogGraph()
        {
            FGraphDebugger::Get().Detach();
            Log->RemoveFromRoot();
            FGarbageCollector::Collect();
        }
        int32 Write(int64 Number)
        {
            const int32 Node = Graph.AddFunctionCall("UGraphTestLog", "Write");
            FARO_EXPECT(Graph.SetPinDefault({Node, "Number"}, Int(Number)));
            return Node;
        }
        void Link(int32 From, FName Pin, int32 To, FName Input = "Exec")
        {
            FString Error;
            if (!Graph.Connect({From, Pin}, {To, Input}, &Error))
            {
                Faro::Tests::ReportFailure(__FILE__, __LINE__, Error.ToStdString());
            }
        }
        bool Start()
        {
            const FGraphCompileResult Result = CompileGraph(Graph);
            for (const FGraphCompileMessage& Message : Result.Messages)
            {
                Faro::Tests::ReportFailure(__FILE__, __LINE__, Message.Text.ToStdString());
            }
            Instance = FGraphInstance::Create(Result.Program, Log);
            return Instance != nullptr;
        }
        bool Run() { return (Instance != nullptr || Start()) && Instance->RunEvent("Go"); }
        bool Wrote(const TArray<int32>& Expected) const { return Log->Numbers == Expected; }
    };

    bool HasError(const FGraphCompileResult& Result, int32 Node, FName Pin = {})
    {
        return !Result.Succeeded() && std::ranges::any_of(Result.Messages, [&](const FGraphCompileMessage& Message)
                                                          { return Message.bIsError && Message.Node == Node && Message.Pin == Pin && !Message.Text.IsEmpty(); });
    }
}

// --- El criterio de aceptación --------------------------------------------------------------------

FARO_TEST(Graph, DoorOpensWhenSomethingEntersTheTrigger)
{
    FPlayWorld Play;
    UGraphClass* Class = Play.NewClass("AGraphTestDoor");
    FGraph& Graph = Class->Graph;
    // Al entrar: si no está abierta, abrir. Al salir: esperar un segundo y cerrar.
    const int32 Enter = Graph.AddEvent(EGraphEvent::BeginOverlap);
    const int32 IsOpen = Graph.AddFunctionCall("AGraphTestDoor", "IsOpen");
    const int32 Branch = Graph.AddBranch();
    const int32 Remember = Graph.AddSetVariable("Visitor");
    FARO_EXPECT(Remember == 0); // Aún no existe la variable.
    FARO_EXPECT(Graph.AddVariable("Visitor", FGraphType::Object("AActor")));
    const int32 SetVisitor = Graph.AddSetVariable("Visitor");
    const int32 Open = Graph.AddFunctionCall("AGraphTestDoor", "Open");
    FARO_EXPECT(Graph.SetPinDefault({Open, "Angle"}, Int(90)));
    FARO_EXPECT(Graph.Connect({Enter, "Then"}, {Branch, "Exec"}));
    FARO_EXPECT(Graph.Connect({IsOpen, "Result"}, {Branch, "Condition"}));
    FARO_EXPECT(Graph.Connect({Branch, "False"}, {SetVisitor, "Exec"}));
    FARO_EXPECT(Graph.Connect({Enter, "OtherActor"}, {SetVisitor, "Value"}));
    FARO_EXPECT(Graph.Connect({SetVisitor, "Then"}, {Open, "Exec"}));
    const int32 Leave = Graph.AddEvent(EGraphEvent::EndOverlap);
    const int32 Delay = Graph.AddDelay();
    FARO_EXPECT(Graph.SetPinDefault({Delay, "Seconds"}, Num(1.0)));
    const int32 Close = Graph.AddFunctionCall("AGraphTestDoor", "Close");
    FARO_EXPECT(Graph.Connect({Leave, "Then"}, {Delay, "Exec"}));
    FARO_EXPECT(Graph.Connect({Delay, "Then"}, {Close, "Exec"}));
    FARO_EXPECT(Class->Compile().Succeeded());

    auto* Door = Cast<AGraphTestDoor>(SpawnGraphActor(*Play.World, *Class));
    FARO_EXPECT(Door != nullptr && FindGraphClass(*Door) == Class);
    if (Door == nullptr)
    {
        return;
    }
    // Un cuerpo cinemático que camina hasta la zona, con la física de verdad.
    AActor* Walker = Play.World->SpawnActorDeferred<AActor>({-500, 0, 0});
    auto* Body = Walker->CreateDefaultSubobject<UBoxComponent>("Cuerpo");
    Walker->SetActorLocation({-500, 0, 0});
    Body->BoxExtent = FVector3(25);
    Body->BodyType = EBodyType::Kinematic;
    Body->CollisionProfile = ECollisionProfile::Pawn;
    Play.World->FinishSpawning(Walker);

    Play.Run(0.5f);
    FARO_EXPECT(!Door->IsOpen());
    for (float X = -500; X < 0; X += 10)
    {
        Walker->SetActorLocation({X, 0, 0});
        Play.Run(1.0f / 60.0f);
    }
    FARO_EXPECT_NEAR(Door->OpenAngle, 90.0f);
    FARO_EXPECT(Door->TimesOpened == 1);
    FGraphInstance* Instance = Door->FindComponentByClass<UGraphComponent>()->GetInstance();
    FGraphValue Visitor;
    FARO_EXPECT(Instance->GetVariable("Visitor", Visitor) && Visitor.AsObject() == Walker);

    Walker->SetActorLocation({-500, 0, 0});
    Play.Run(0.5f);
    FARO_EXPECT(Door->IsOpen() && Instance->GetNumPendingDelays() == 1);
    Play.Run(0.7f);
    FARO_EXPECT(!Door->IsOpen() && Instance->GetNumPendingDelays() == 0);
    // La variable no mantiene vivo a quien entró.
    Walker->Destroy();
    FARO_EXPECT(Instance->GetVariable("Visitor", Visitor) && Visitor.AsObject() == nullptr);
}

// --- Modelo ---------------------------------------------------------------------------------------

FARO_TEST(Graph, ConnectionsAreValidated)
{
    FGraph Graph("AGraphTestDoor");
    const int32 Tick = Graph.AddEvent(EGraphEvent::Tick);
    const int32 Branch = Graph.AddBranch();
    const int32 Loop = Graph.AddForLoop();
    const int32 Delay = Graph.AddDelay();
    FString Error;
    FARO_EXPECT(!Graph.CanConnect({Tick, "DeltaSeconds"}, {Branch, "Condition"}, &Error) && !Error.IsEmpty());
    FARO_EXPECT(!Graph.CanConnect({Tick, "Then"}, {Branch, "Condition"}));
    FARO_EXPECT(!Graph.CanConnect({Tick, "NoExiste"}, {Branch, "Exec"}));
    FARO_EXPECT(!Graph.CanConnect({Branch, "Exec"}, {Tick, "Then"})); // Al revés.
    FARO_EXPECT(!Graph.CanConnect({Loop, "Body"}, {Loop, "Exec"}));
    FARO_EXPECT(!Graph.CanConnect({Tick, "DeltaSeconds"}, {Loop, "First"})); // Decimal a entero.
    FARO_EXPECT(Graph.CanConnect({Loop, "Index"}, {Delay, "Seconds"}));      // Entero a decimal.
    // Una salida de ejecución solo lleva a un sitio; una entrada admite varias.
    FARO_EXPECT(Graph.Connect({Tick, "Then"}, {Branch, "Exec"}) && Graph.Connect({Tick, "Then"}, {Loop, "Exec"}));
    FARO_EXPECT(Graph.GetConnections().size() == 1);
    FARO_EXPECT(Graph.Connect({Branch, "True"}, {Loop, "Exec"}) && Graph.GetConnections().size() == 2);
    FARO_EXPECT(Graph.RemoveNode(Loop) && Graph.GetConnections().empty());

    // Un evento solo cabe una vez, y los nombres no se repiten ni en la clase de C++.
    FARO_EXPECT(Graph.AddEvent(EGraphEvent::Tick, &Error) == 0 && !Error.IsEmpty());
    FARO_EXPECT(Graph.AddCustomEvent("Open") == 0 && Graph.AddCustomEvent("Tick") == 0);
    FARO_EXPECT(!Graph.AddVariable("OpenAngle", EGraphType::Number));
    FARO_EXPECT(!Graph.AddVariable("Lives", EGraphType::Integer, FGraphValue(FValue(true))));
    FARO_EXPECT(Graph.AddSetVariable("Serial") == 0); // Solo lectura.
    FARO_EXPECT(Graph.AddGetVariable("Serial") != 0);
    FARO_EXPECT(Graph.AddFunctionCall("AGraphTestDoor", "NoExiste") == 0);
    FARO_EXPECT(!Graph.SetPinDefault({Branch, "Condition"}, Int(1)));
}

FARO_TEST(Graph, DataCyclesAreRejected)
{
    FGraph Graph("UGraphTestLog");
    const int32 First = Graph.AddFunctionCall("UGraphTestLog", "Add");
    const int32 Second = Graph.AddFunctionCall("UGraphTestLog", "Add");
    FARO_EXPECT(Graph.FindNode(First)->IsPure());
    FARO_EXPECT(Graph.Connect({First, "Result"}, {Second, "A"}));
    FString Error;
    FARO_EXPECT(!Graph.Connect({Second, "Result"}, {First, "A"}, &Error) && !Error.IsEmpty());
}

// --- Compilador -----------------------------------------------------------------------------------

FARO_TEST(Graph, CompilerPointsAtTheProblem)
{
    FGraph Graph("AGraphTestDoor");
    const int32 Begin = Graph.AddEvent(EGraphEvent::BeginPlay);
    // La función es de otra clase y no se ha dicho a qué objeto llamar.
    const int32 Write = Graph.AddFunctionCall("UGraphTestLog", "Write");
    FARO_EXPECT(Graph.Connect({Begin, "Then"}, {Write, "Exec"}));
    FARO_EXPECT(HasError(CompileGraph(Graph), Write, "Target"));

    // Usa un valor de un nodo que no va antes.
    FGraph Order("AGraphTestDoor");
    const int32 Start = Order.AddEvent(EGraphEvent::BeginPlay);
    const int32 Tick = Order.AddEvent(EGraphEvent::Tick);
    const int32 Delay = Order.AddDelay();
    FARO_EXPECT(Order.Connect({Start, "Then"}, {Delay, "Exec"}) && Order.Connect({Tick, "DeltaSeconds"}, {Delay, "Seconds"}));
    FARO_EXPECT(HasError(CompileGraph(Order), Delay, "Seconds"));

    // La variable desapareció después de crear el nodo.
    FGraph Missing("AGraphTestDoor");
    FARO_EXPECT(Missing.AddVariable("Lives", EGraphType::Integer));
    const int32 Get = Missing.AddGetVariable("Lives");
    FARO_EXPECT(CompileGraph(Missing).Succeeded());
    FARO_EXPECT(Missing.RemoveVariable("Lives") && HasError(CompileGraph(Missing), Get));

    FARO_EXPECT(HasError(CompileGraph(FGraph("ANoExiste")), 0));

    // Un nodo suelto es un aviso, no un error.
    FGraph Loose("AGraphTestDoor");
    const int32 Branch = Loose.AddBranch();
    const FGraphCompileResult Result = CompileGraph(Loose);
    FARO_EXPECT(Result.Succeeded() && Result.Messages.size() == 1 && !Result.Messages[0].bIsError && Result.Messages[0].Node == Branch);
}

// --- Máquina virtual ------------------------------------------------------------------------------

FARO_TEST(Graph, SequenceAndLoopRunInOrder)
{
    FLogGraph Test;
    // Sequence: 1) bucle de 1 a 3 que escribe Index + 10 y, al acabar, 100. 2) escribe 200. 3) nada.
    const int32 Sequence = Test.Graph.AddSequence(3);
    const int32 Loop = Test.Graph.AddForLoop();
    FARO_EXPECT(Test.Graph.SetPinDefault({Loop, "First"}, Int(1)) && Test.Graph.SetPinDefault({Loop, "Last"}, Int(3)));
    const int32 Add = Test.Graph.AddFunctionCall("UGraphTestLog", "Add");
    FARO_EXPECT(Test.Graph.SetPinDefault({Add, "B"}, Int(10)));
    const int32 Body = Test.Write(0);
    Test.Link(Test.Go, "Then", Sequence);
    Test.Link(Sequence, "Then0", Loop);
    Test.Link(Sequence, "Then1", Test.Write(200));
    Test.Link(Loop, "Body", Body);
    Test.Link(Loop, "Index", Add, "A");
    Test.Link(Add, "Result", Body, "Number");
    Test.Link(Loop, "Completed", Test.Write(100));
    FARO_EXPECT(Test.Run() && Test.Wrote({11, 12, 13, 100, 200}));
}

FARO_TEST(Graph, LoopLimits)
{
    FLogGraph Test;
    const int32 Loop = Test.Graph.AddForLoop();
    const int32 Body = Test.Write(1);
    Test.Link(Test.Go, "Then", Loop);
    Test.Link(Loop, "Body", Body);
    Test.Link(Loop, "Completed", Test.Write(9));
    FARO_EXPECT(Test.Graph.SetPinDefault({Loop, "First"}, Int(5)) && Test.Graph.SetPinDefault({Loop, "Last"}, Int(4)));
    FARO_EXPECT(Test.Run() && Test.Wrote({9})); // Ninguna vuelta.
    // El mayor entero posible no desborda.
    FARO_EXPECT(Test.Graph.SetPinDefault({Loop, "First"}, Int(INT64_MAX - 1)) && Test.Graph.SetPinDefault({Loop, "Last"}, Int(INT64_MAX)));
    Test.Log->Numbers.clear();
    FARO_EXPECT(Test.Start() && Test.Run() && Test.Wrote({1, 1, 9}));
}

FARO_TEST(Graph, VariablesAndPropertiesAreReadWhenNeeded)
{
    FPlayWorld Play;
    UGraphClass* Class = Play.NewClass("AGraphTestDoor");
    FGraph& Graph = Class->Graph;
    FARO_EXPECT(Graph.AddVariable("Angle", EGraphType::Number, Int(30)));
    // BeginPlay: OpenAngle (propiedad de C++) = Angle. Tick: mover el actor a donde diga Place.
    const int32 Begin = Graph.AddEvent(EGraphEvent::BeginPlay);
    const int32 SetAngle = Graph.AddSetVariable("OpenAngle");
    const int32 GetAngle = Graph.AddGetVariable("Angle");
    FARO_EXPECT(Graph.Connect({Begin, "Then"}, {SetAngle, "Exec"}) && Graph.Connect({GetAngle, "Value"}, {SetAngle, "Value"}));
    const int32 Move = Graph.AddSetVariable("Location");
    FARO_EXPECT(Graph.SetPinDefault({Move, "Value"}, FGraphValue(FValue(FVector3(1, 2, 3)))));
    FARO_EXPECT(Graph.Connect({SetAngle, "Then"}, {Move, "Exec"}));
    FARO_EXPECT(Class->Compile().Succeeded());

    auto* Default = Cast<AGraphTestDoor>(SpawnGraphActor(*Play.World, *Class));
    FARO_EXPECT_NEAR(Default->OpenAngle, 30.0f);
    FARO_EXPECT_NEAR(Default->Zone->GetComponentLocation(), FVector3(1, 2, 3)); // La raíz se entera.
    // Cada actor tiene sus variables, y se pueden dar antes de empezar. 500 se ajusta al máximo.
    auto* Custom = Cast<AGraphTestDoor>(SpawnGraphActorDeferred(*Play.World, *Class));
    FARO_EXPECT(Custom->FindComponentByClass<UGraphComponent>()->GetInstance()->SetVariable("Angle", Int(500)));
    Play.World->FinishSpawning(Custom);
    FARO_EXPECT_NEAR(Custom->OpenAngle, 180.0f);
    FARO_EXPECT_NEAR(Default->OpenAngle, 30.0f);
}

FARO_TEST(Graph, EachDelayRemembersItsOwnValues)
{
    FPlayWorld Play;
    UGraphClass* Class = Play.NewClass("AGraphTestDoor");
    FGraph& Graph = Class->Graph;
    FARO_EXPECT(Graph.AddVariable("Log", FGraphType::Object("UGraphTestLog")));
    const int32 Go = Graph.AddCustomEvent("Go");
    const int32 Loop = Graph.AddForLoop();
    const int32 Delay = Graph.AddDelay();
    const int32 Write = Graph.AddFunctionCall("UGraphTestLog", "Write");
    const int32 GetLog = Graph.AddGetVariable("Log");
    FARO_EXPECT(Graph.SetPinDefault({Loop, "Last"}, Int(2)));
    FARO_EXPECT(Graph.Connect({Go, "Then"}, {Loop, "Exec"}) && Graph.Connect({Loop, "Body"}, {Delay, "Exec"}));
    FARO_EXPECT(Graph.Connect({Loop, "Index"}, {Delay, "Seconds"}) && Graph.Connect({Delay, "Then"}, {Write, "Exec"}));
    FARO_EXPECT(Graph.Connect({GetLog, "Value"}, {Write, "Target"}) && Graph.Connect({Loop, "Index"}, {Write, "Number"}));
    FARO_EXPECT(Class->Compile().Succeeded());

    UGraphTestLog* Log = NewObject<UGraphTestLog>(Play.World);
    AActor* Actor = SpawnGraphActor(*Play.World, *Class);
    const auto* Component = Actor->FindComponentByClass<UGraphComponent>();
    FARO_EXPECT(!Component->GetInstance()->SetVariable("Log", FGraphValue::FromObject(Actor))); // No es de esa clase.
    FARO_EXPECT(Component->GetInstance()->SetVariable("Log", FGraphValue::FromObject(Log)));
    FARO_EXPECT(Component->GetInstance()->RunEvent("Go") && Component->GetInstance()->GetNumPendingDelays() == 3);
    FARO_EXPECT(Log->Numbers.empty());
    Play.Run(0.1f);
    FARO_EXPECT((Log->Numbers == TArray<int32>{0}));
    Play.Run(1.0f);
    FARO_EXPECT((Log->Numbers == TArray<int32>{0, 1}));
    // Al destruir el actor se olvida lo que quedaba.
    Actor->Destroy();
    Play.Run(2.0f);
    FARO_EXPECT((Log->Numbers == TArray<int32>{0, 1}));
}

FARO_TEST(Graph, RuntimeErrorsStopOnlyThatRun)
{
    FLogGraph Test;
    FARO_EXPECT(Test.Graph.AddVariable("Other", FGraphType::Object("UGraphTestLog")));
    const int32 GetOther = Test.Graph.AddGetVariable("Other");
    const int32 Before = Test.Write(1);
    const int32 Fails = Test.Write(2);
    Test.Link(Test.Go, "Then", Before);
    Test.Link(Before, "Then", Fails);
    Test.Link(GetOther, "Value", Fails, "Target");
    Test.Link(Fails, "Then", Test.Write(3));
    // Un bucle de ejecución sin salida es legal, pero no puede colgar el motor.
    const int32 Forever = Test.Graph.AddCustomEvent("Forever");
    const int32 A = Test.Graph.AddBranch();
    const int32 B = Test.Graph.AddBranch();
    Test.Link(Forever, "Then", A);
    Test.Link(A, "False", B);
    Test.Link(B, "False", A);
    // Y un evento que se llama a sí mismo tampoco.
    const int32 Recursive = Test.Graph.AddCustomEvent("Recursive");
    const int32 CallAgain = Test.Graph.AddEventCall("Recursive");
    Test.Link(Recursive, "Then", CallAgain);
    // Una espera necesita un mundo.
    const int32 Wait = Test.Graph.AddCustomEvent("Wait");
    const int32 Delay = Test.Graph.AddDelay();
    Test.Link(Wait, "Then", Delay);
    // Ni a través de C++.
    const int32 Ping = Test.Graph.AddCustomEvent("Ping");
    const int32 Notify = Test.Graph.AddFunctionCall("UGraphTestLog", "Notify");
    Test.Link(Ping, "Then", Notify);

    FARO_EXPECT(Test.Start());
    TArray<int32> Errors;
    Test.Instance->OnRuntimeError.Add([&](const FGraphRuntimeError& Error) { Errors.push_back(Error.Node); });
    Test.Log->OnNotify.Add([&] { Test.Instance->RunEvent("Ping"); });
    FARO_EXPECT(Test.Run() && Test.Wrote({1}));
    FARO_EXPECT(Test.Instance->RunEvent("Forever") && Test.Instance->RunEvent("Recursive") && Test.Instance->RunEvent("Wait"));
    FARO_EXPECT(Test.Instance->RunEvent("Ping"));
    FARO_EXPECT(Errors.size() == 5 && Errors[0] == Fails && (Errors[1] == A || Errors[1] == B) && Errors[2] == CallAgain &&
                Errors[3] == Delay && Errors[4] == Ping);
    // Después sigue funcionando.
    FARO_EXPECT(Test.Instance->SetVariable("Other", FGraphValue::FromObject(Test.Log)));
    FARO_EXPECT(Test.Run() && Test.Wrote({1, 1, 2, 3}));
}

FARO_TEST(Graph, DestroyingItselfEndsTheRun)
{
    FPlayWorld Play;
    UGraphClass* Class = Play.NewClass("AGraphTestDoor");
    FGraph& Graph = Class->Graph;
    const int32 Tick = Graph.AddEvent(EGraphEvent::Tick);
    const int32 Destroy = Graph.AddFunctionCall("AActor", "Destroy");
    const int32 Open = Graph.AddFunctionCall("AGraphTestDoor", "Open");
    const int32 End = Graph.AddEvent(EGraphEvent::EndPlay);
    const int32 Close = Graph.AddFunctionCall("AGraphTestDoor", "Open");
    FARO_EXPECT(Graph.SetPinDefault({Close, "Angle"}, Num(45)) && Graph.SetPinDefault({Open, "Angle"}, Num(90)));
    FARO_EXPECT(Graph.Connect({Tick, "Then"}, {Destroy, "Exec"}) && Graph.Connect({Destroy, "Then"}, {Open, "Exec"}));
    FARO_EXPECT(Graph.Connect({End, "Then"}, {Close, "Exec"}));
    FARO_EXPECT(Class->Compile().Succeeded());
    auto* Door = Cast<AGraphTestDoor>(SpawnGraphActor(*Play.World, *Class));
    Play.Run(0.1f);
    FARO_EXPECT(!IsValid(Door));
    FARO_EXPECT_NEAR(Door->OpenAngle, 45.0f); // EndPlay sí; lo que iba detrás de Destroy, no.
    FARO_EXPECT(Door->TimesOpened == 1);
}

FARO_TEST(Graph, DynamicDelegatesReachCustomEvents)
{
    FPlayWorld Play;
    UGraphClass* Class = Play.NewClass("AGraphTestDoor");
    FGraph& Graph = Class->Graph;
    const int32 Lever = Graph.AddCustomEvent("LeverPulled", {{"Angle", EGraphType::Number}});
    const int32 Open = Graph.AddFunctionCall("AGraphTestDoor", "Open");
    FARO_EXPECT(Graph.Connect({Lever, "Then"}, {Open, "Exec"}) && Graph.Connect({Lever, "Angle"}, {Open, "Angle"}));
    FARO_EXPECT(Class->Compile().Succeeded());
    auto* Door = Cast<AGraphTestDoor>(SpawnGraphActor(*Play.World, *Class));

    TDynamicMulticastDelegate<float> OnLever;
    FARO_EXPECT(OnLever.AddUFunction(Door, "LeverPulled"));
    FARO_EXPECT(!OnLever.AddUFunction(Door, "NoExiste"));
    FARO_EXPECT(OnLever.Broadcast(60.0f) == 1);
    FARO_EXPECT_NEAR(Door->OpenAngle, 60.0f);
    TDynamicDelegate<FString> OnText;
    FARO_EXPECT(!OnText.BindUFunction(Door, "LeverPulled")); // No envía un número.
    TDynamicDelegate<int32> OnNumber;
    FARO_EXPECT(OnNumber.BindUFunction(Door, "LeverPulled") && OnNumber.ExecuteIfBound(20)); // Entero a decimal.
    FARO_EXPECT_NEAR(Door->OpenAngle, 20.0f);
    Door->Destroy();
    FARO_EXPECT(OnLever.Broadcast(10.0f) == 0);
}

FARO_TEST(Graph, ClassKeepsLastGoodProgram)
{
    FPlayWorld Play;
    UGraphClass* Class = Play.NewClass("AGraphTestDoor");
    FARO_EXPECT(SpawnGraphActor(*Play.World, *Class) == nullptr); // Sin compilar.
    FARO_EXPECT(Class->Compile().Succeeded());
    const FGraphProgramPtr Program = Class->GetProgram();
    const int32 Begin = Class->Graph.AddEvent(EGraphEvent::BeginPlay);
    const int32 Write = Class->Graph.AddFunctionCall("UGraphTestLog", "Write");
    FARO_EXPECT(Class->Graph.Connect({Begin, "Then"}, {Write, "Exec"}));
    FARO_EXPECT(!Class->Compile().Succeeded() && Class->GetProgram() == Program);
    AActor* Actor = SpawnGraphActor(*Play.World, *Class);
    FARO_EXPECT(Actor != nullptr && &Actor->GetClass() == &AGraphTestDoor::StaticClass());
    // El actor mantiene viva su clase aunque nadie más la guarde.
    FGarbageCollector::Collect();
    FARO_EXPECT(FindGraphClass(*Actor) == Class);
}

// --- Depurador ------------------------------------------------------------------------------------

FARO_TEST(GraphDebugger, StepsAndWatches)
{
    FLogGraph Test;
    FARO_EXPECT(Test.Graph.AddVariable("Lives", EGraphType::Integer, Int(3)));
    // Go: escribir 1 → llamar a Inner → escribir 2 → escribir 3. Inner: escribir 10 → escribir 11.
    const int32 Inner = Test.Graph.AddCustomEvent("Inner");
    const int32 W10 = Test.Write(10);
    const int32 W11 = Test.Write(11);
    Test.Link(Inner, "Then", W10);
    Test.Link(W10, "Then", W11);
    const int32 W1 = Test.Write(1);
    const int32 Call = Test.Graph.AddEventCall("Inner");
    const int32 GetLives = Test.Graph.AddGetVariable("Lives");
    const int32 W2 = Test.Write(0);
    const int32 W3 = Test.Write(3);
    Test.Link(Test.Go, "Then", W1);
    Test.Link(W1, "Then", Call);
    Test.Link(Call, "Then", W2);
    Test.Link(GetLives, "Value", W2, "Number");
    Test.Link(W2, "Then", W3);

    FGraphDebugger& Debugger = FGraphDebugger::Get();
    FARO_EXPECT(!Debugger.SetBreakpoint(Test.Graph, GetLives)); // Puro.
    FARO_EXPECT(Debugger.SetBreakpoint(Test.Graph, W1) && Debugger.HasBreakpoint(Test.Graph, W1));
    FARO_EXPECT(!Debugger.Continue()); // No hay nada en pausa.

    FARO_EXPECT(Test.Run() && Debugger.IsPaused() && Debugger.GetPausedNode() == W1);
    FARO_EXPECT(Debugger.GetPausedGraph() == Test.Graph.GetId() && Test.Wrote({})); // Aún no ha actuado.
    FGraphValue Value;
    FARO_EXPECT(Debugger.GetInputValue({W1, "Number"}, Value) && Value.AsInteger() == 1);
    FARO_EXPECT(Debugger.StepOver() && Debugger.GetPausedNode() == Call && Test.Wrote({1}));
    FARO_EXPECT(Debugger.StepInto() && Debugger.GetPausedNode() == Inner);
    const TArray<FGraphStackEntry> Stack = Debugger.GetCallStack();
    FARO_EXPECT(Stack.size() == 2 && Stack[0].Event == FName("Inner") && Stack[1].Event == FName("Go") && Stack[1].Node == Call);
    FARO_EXPECT(Debugger.StepInto() && Debugger.GetPausedNode() == W10);
    FARO_EXPECT(Debugger.StepOut() && Debugger.GetPausedNode() == W2 && Test.Wrote({1, 10, 11}));
    const TArray<FGraphWatch> Watches = Debugger.GetVariables();
    FARO_EXPECT(Watches.size() == 1 && Watches[0].Name == FName("Lives") && Watches[0].Value.AsInteger() == 3);
    FARO_EXPECT(Debugger.GetOutputValue({GetLives, "Value"}, Value) && Value.AsInteger() == 3);
    FARO_EXPECT(Debugger.Continue() && !Debugger.IsPaused() && Test.Wrote({1, 10, 11, 3, 3}));

    // Pasar por encima de la llamada no entra en ella.
    Debugger.ClearBreakpoints();
    FARO_EXPECT(Debugger.SetBreakpoint(Test.Graph, Call));
    FARO_EXPECT(Test.Run() && Debugger.StepOver() && Debugger.GetPausedNode() == W2);
    FARO_EXPECT(Debugger.StepOver() && Debugger.GetPausedNode() == W3 && Debugger.StepOver() && !Debugger.IsPaused());
    // El paso pendiente no afecta a la siguiente ejecución.
    Debugger.ClearBreakpoints();
    FARO_EXPECT(Test.Run() && !Debugger.IsPaused());
}

FARO_TEST(GraphDebugger, EventsWaitDuringAPause)
{
    FLogGraph Test;
    const int32 W1 = Test.Write(1);
    Test.Link(Test.Go, "Then", W1);
    const int32 Later = Test.Graph.AddCustomEvent("Later");
    Test.Link(Later, "Then", Test.Write(2));
    FARO_EXPECT(Test.Start());
    FGraphDebugger& Debugger = FGraphDebugger::Get();
    FARO_EXPECT(Debugger.SetBreakpoint(Test.Graph, W1));
    int32 Paused = 0;
    int32 Resumed = 0;
    const FDelegateHandle PausedHandle = Debugger.OnPaused.Add([&] { ++Paused; });
    const FDelegateHandle ResumedHandle = Debugger.OnResumed.Add([&] { ++Resumed; });
    FARO_EXPECT(Test.Run() && Test.Instance->RunEvent("Later") && Test.Run());
    FARO_EXPECT(Test.Wrote({}) && Paused == 1);
    // Continúa el primero, después "Later", y el segundo Go vuelve a parar.
    FARO_EXPECT(Debugger.Continue() && Debugger.IsPaused() && Test.Wrote({1, 2}) && Paused == 2 && Resumed == 1);
    // Parar la instancia suelta la pausa: nadie se queda esperando a un objeto destruido.
    Test.Instance->Stop();
    FARO_EXPECT(!Debugger.IsPaused() && Resumed == 2 && !Debugger.Continue() && !Test.Instance->RunEvent("Go"));
    Debugger.OnPaused.Remove(PausedHandle);
    Debugger.OnResumed.Remove(ResumedHandle);
}

FARO_TEST(GraphDebugger, PauseInsideACppCallSuspendsTheCaller)
{
    FLogGraph Test;
    // Go llama a una función de C++ que provoca Inner, donde está el punto de ruptura.
    const int32 Notify = Test.Graph.AddFunctionCall("UGraphTestLog", "Notify");
    Test.Link(Test.Go, "Then", Notify);
    Test.Link(Notify, "Then", Test.Write(2));
    const int32 Inner = Test.Graph.AddCustomEvent("Inner");
    const int32 W1 = Test.Write(1);
    Test.Link(Inner, "Then", W1);
    FARO_EXPECT(Test.Start());
    Test.Log->OnNotify.Add([&] { Test.Instance->RunEvent("Inner"); });
    FGraphDebugger& Debugger = FGraphDebugger::Get();
    FARO_EXPECT(Debugger.SetBreakpoint(Test.Graph, W1));
    FARO_EXPECT(Test.Run() && Debugger.IsPaused() && Test.Wrote({}));
    FARO_EXPECT(Debugger.Continue() && !Debugger.IsPaused() && Test.Wrote({1, 2}));
}
