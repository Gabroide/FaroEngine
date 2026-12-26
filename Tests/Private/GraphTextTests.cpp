// GraphTextTests.cpp — el grafo como texto: ida y vuelta, errores y nodos que conservan su sitio (11E).
#include <algorithm>
#include <limits>

#include "GameFramework/Actor.h"
#include "Graph/GraphCompiler.h"
#include "Graph/GraphText.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Scripting;

namespace TextTestTypes
{
    class ATextTestDoor : public AActor
    {
        FARO_CLASS(ATextTestDoor, AActor)
    public:
        FARO_FUNCTION("Puerta", OpenDoor, .Params({"Angle"}))
        void OpenDoor(float Angle) { OpenAngle = Angle; }
        FARO_FUNCTION("Puerta", CloseDoor)
        void CloseDoor() { OpenAngle = 0.0f; }
        FARO_FUNCTION("Puerta", IsDoorOpen)
        bool IsDoorOpen() const { return OpenAngle > 0.0f; }
        FARO_FUNCTION("Puerta", Push, .Params({"Direction", "Label"}))
        bool Push(FVector3 Direction, FString Label) { return Direction.X > 0.0f && !Label.IsEmpty(); }

        FARO_PROPERTY("Puerta", float, OpenAngle) = 0.0f;
    };
    FARO_IMPLEMENT_CLASS(ATextTestDoor);

    class ATextTestLamp : public AActor
    {
        FARO_CLASS(ATextTestLamp, AActor)
    public:
        FARO_FUNCTION("Lámpara", SwitchOn)
        void SwitchOn() {}
    };
    FARO_IMPLEMENT_CLASS(ATextTestLamp);
}
using namespace TextTestTypes;

namespace
{
    FGraphDocument MakeEmpty()
    {
        FGraphDocument Document;
        Document.Graph = FGraph("ATextTestDoor");
        return Document;
    }

    // El texto se puede leer; si no, enseña por qué.
    FGraphDocument Read(const FString& Text, const FGraphDocument& Base)
    {
        FGraphTextResult Result = ReadGraphText(Text.View(), Base);
        for (const FGraphTextError& Error : Result.Errors)
        {
            FARO_LOG(LogGraph, Error, "Línea {}, columna {}: {}", Error.Line, Error.Column, Error.Text);
        }
        FARO_EXPECT(Result.Succeeded());
        return std::move(Result.Document);
    }

    // Escribir y volver a leer deja exactamente el mismo asset.
    void ExpectLossless(const FGraphDocument& Document)
    {
        const FGraphText Text = WriteGraphText(Document);
        const FGraphDocument Back = Read(Text.Text, Document);
        FARO_EXPECT(WriteGraphPayload(Back) == WriteGraphPayload(Document));
        // Y sin el grafo de partida, uno que se escribe igual salvo por los números de las etiquetas.
        FGraphDocument Fresh = Read(Text.Text, MakeEmpty());
        FARO_EXPECT(Fresh.Graph.GetNodes().size() == Document.Graph.GetNodes().size());
        FARO_EXPECT(Fresh.Graph.GetConnections().size() == Document.Graph.GetConnections().size());
    }

    int32 FindNode(const FGraph& Graph, EGraphNodeKind Kind, FName Member = {}, int32 Skip = 0)
    {
        for (const FGraphNode& Node : Graph.GetNodes())
        {
            if (Node.Kind == Kind && (Member.IsNone() || Node.Member == Member) && Skip-- == 0)
            {
                return Node.Id;
            }
        }
        return 0;
    }

    // Todos los tipos de nodo, un bucle hacia atrás, dos caminos que se juntan, un valor compartido y nodos sueltos.
    FGraphDocument MakeEverything()
    {
        FGraphDocument Document = MakeEmpty();
        FGraph& Graph = Document.Graph;
        FARO_EXPECT(Graph.AddVariable("Veces", EGraphType::Integer, FGraphValue(FValue(int64{-3}))));
        FARO_EXPECT(Graph.AddVariable("si", EGraphType::Bool));
        FARO_EXPECT(Graph.AddVariable("Mi puerta 'azul'", FGraphType::Object("AActor")));
        FARO_EXPECT(Graph.AddVariable("Lugar", EGraphType::Vector, FGraphValue(FValue(FVector3{0.1f, -2.5f, 1.0e20f}))));
        FARO_EXPECT(Graph.AddVariable("Tono", EGraphType::Color, FGraphValue(FValue(FLinearColor{0.25f, 0.5f, 1.0f, 1.0f}))));
        FARO_EXPECT(Graph.AddVariable("Frase", EGraphType::Text, FGraphValue(FValue(FText::AsCultureInvariant("Dijo \"ñu\"\n\ty \\ se fue")))));
        const int32 Begin = Graph.AddEvent(EGraphEvent::BeginPlay);
        const int32 Hit = Graph.AddEvent(EGraphEvent::Hit);
        const int32 Custom = Graph.AddCustomEvent("Avisar", {{"Fuerza", EGraphType::Number}, {"Quien", FGraphType::Object("AActor")}});
        const int32 Sequence = Graph.AddSequence(3);
        const int32 Loop = Graph.AddForLoop();
        const int32 Branch = Graph.AddBranch();
        const int32 Delay = Graph.AddDelay();
        const int32 Open = Graph.AddFunctionCall("ATextTestDoor", "OpenDoor");
        const int32 Push = Graph.AddFunctionCall("ATextTestDoor", "Push");
        const int32 Lamp = Graph.AddFunctionCall("ATextTestLamp", "SwitchOn");
        const int32 Raise = Graph.AddEventCall("Avisar");
        const int32 SetTimes = Graph.AddSetVariable("Veces");
        const int32 SetFlag = Graph.AddSetVariable("si");
        const int32 GetTimes = Graph.AddGetVariable("Veces");
        const int32 GetFlag = Graph.AddGetVariable("si");
        const int32 IsOpen = Graph.AddFunctionCall("ATextTestDoor", "IsDoorOpen");
        const int32 Lost = Graph.AddFunctionCall("ATextTestDoor", "CloseDoor");
        const int32 LostWait = Graph.AddDelay();
        FARO_EXPECT(Graph.AddGetVariable("OpenAngle") != 0); // Nadie lo usa.
        for (const auto& [From, Output, To, Input] : std::initializer_list<std::tuple<int32, const char*, int32, const char*>>{
                 {Begin, "Then", Sequence, "Exec"},   {Sequence, "Then0", Loop, "Exec"},   {Sequence, "Then2", Branch, "Exec"}, {Loop, "Body", SetTimes, "Exec"},
                 {Loop, "Index", SetTimes, "Value"},  {Loop, "Completed", Open, "Exec"},   {GetTimes, "Value", Loop, "Last"},   {GetTimes, "Value", Open, "Angle"},
                 {IsOpen, "Result", Branch, "Condition"}, {Branch, "True", Open, "Exec"},  {Branch, "False", Delay, "Exec"},    {Delay, "Then", Branch, "Exec"},
                 {Hit, "Then", Push, "Exec"},         {Hit, "Normal", Push, "Direction"},  {Push, "Then", SetFlag, "Exec"},     {Push, "Result", SetFlag, "Value"},
                 {SetFlag, "Then", Raise, "Exec"},    {Hit, "OtherActor", Raise, "Quien"}, {Custom, "Then", Lamp, "Exec"},      {Lost, "Then", LostWait, "Exec"},
                 {LostWait, "Then", Lost, "Exec"}})
        {
            FString Error;
            FARO_EXPECT(Graph.Connect({From, Output}, {To, Input}, &Error));
        }
        FARO_EXPECT(GetFlag != 0);
        FARO_EXPECT(Graph.SetPinDefault({Push, "Label"}, FGraphValue(FValue(FString("¡Eh! \x01 'tú'")))));
        FARO_EXPECT(Graph.SetPinDefault({Raise, "Fuerza"}, FGraphValue(FValue(0.1 + 0.2))));
        FARO_EXPECT(Graph.SetPinDefault({Open, "Angle"}, FGraphValue(FValue(90.0)))); // Tapado por el cable: también se conserva.
        FARO_EXPECT(Graph.SetPinDefault({LostWait, "Seconds"}, FGraphValue(FValue(-std::numeric_limits<double>::infinity()))));
        float X = 0.0f;
        for (const FGraphNode& Node : Graph.GetNodes())
        {
            Document.Positions[Node.Id] = {X += 300.0f, X * 0.5f};
        }
        Document.Comments = {{4, "Abrir la puerta", {10, 20}, {300, 200}}, {7, "Abrir la puerta", {500, 20}, {100, 90}}, {9, "Otro \"más\"", {0, 900}, {100, 90}}};
        Document.LastCommentId = 9;
        return Document;
    }

    FString Edit(const FGraphDocument& Document, std::string_view From, std::string_view To)
    {
        const FString Text = WriteGraphText(Document).Text;
        FARO_EXPECT(Text.Contains(From));
        return Text.Replace(From, To);
    }
}

FARO_TEST(GraphText, WritesReadablePseudocode)
{
    const FString Source = "grafo de ATextTestDoor\n"
                           "\n"
                           "variable Veces: entero = 0\n"
                           "\n"
                           "evento BeginOverlap\n"
                           "    si IsDoorOpen() en BeginOverlap.OwnComponent entonces\n"
                           "        CloseDoor()\n"
                           "    si no\n"
                           "        OpenDoor(Angle: 90)\n"
                           "        Veces = 1\n"
                           "    fin\n"
                           "fin\n";
    // Un componente no es una puerta: el tipo se comprueba y se señala dónde.
    const FGraphTextResult Wrong = ReadGraphText(Source.View(), MakeEmpty());
    FARO_EXPECT(Wrong.Errors.size() == 1 && Wrong.Errors.front().Line == 6 && Wrong.Errors.front().Column == 24);
    const FString Good = Source.Replace(" en BeginOverlap.OwnComponent", "");
    const FGraphDocument Document = Read(Good, MakeEmpty());
    FARO_EXPECT(WriteGraphText(Document).Text == Good);
    FARO_EXPECT(CompileGraph(Document.Graph).Succeeded());
    // Sin tildes, sin sangría, en mayúsculas, sin nombres de datos y con «sino» es el mismo grafo.
    const FString Loose = "variable Veces: ENTERO\nEvento BeginOverlap\nSi IsDoorOpen() Entonces\nCloseDoor()\nsino\nOpenDoor(90)\r\nVeces=1\nfin\nfin";
    FARO_EXPECT(WriteGraphText(Read(Loose, MakeEmpty())).Text == Good);
}

FARO_TEST(GraphText, RoundTripLosesNothing)
{
    ExpectLossless(MakeEmpty());
    ExpectLossless(MakeEverything());
}

FARO_TEST(GraphText, EditsKeepTheOtherNodes)
{
    FGraphDocument Document = Read("evento BeginPlay\nOpenDoor(1)\nOpenDoor(2)\nOpenDoor(3)\nfin\nevento Tick\nCloseDoor()\nfin", MakeEmpty());
    const int32 First = FindNode(Document.Graph, EGraphNodeKind::CallFunction, "OpenDoor", 0);
    const int32 Second = FindNode(Document.Graph, EGraphNodeKind::CallFunction, "OpenDoor", 1);
    const int32 Third = FindNode(Document.Graph, EGraphNodeKind::CallFunction, "OpenDoor", 2);
    const int32 Close = FindNode(Document.Graph, EGraphNodeKind::CallFunction, "CloseDoor");
    Document.Positions[Third] = {1234, 567};

    // Quitar el primero de tres iguales: los otros dos siguen siendo los mismos.
    const FGraphDocument Removed = Read(Edit(Document, "    OpenDoor(Angle: 1)\n", ""), Document);
    FARO_EXPECT(Removed.Graph.FindNode(First) == nullptr && Removed.Graph.FindNode(Second) != nullptr);
    FARO_EXPECT(Removed.Positions.at(Third) == FVector2(1234, 567));

    // Cambiar un valor no crea un nodo.
    const FGraphDocument Changed = Read(Edit(Document, "Angle: 2", "Angle: 45.5"), Document);
    FARO_EXPECT(Changed.Graph.FindNode(Second)->FindInput("Angle")->Default.AsNumber() == 45.5);

    // Meter uno en medio: el nuevo tiene sitio propio y no tapa a nadie.
    const FGraphDocument Inserted = Read(Edit(Document, "    OpenDoor(Angle: 2)\n", "    OpenDoor(Angle: 2)\n    esperar 0.5\n"), Document);
    const int32 Wait = FindNode(Inserted.Graph, EGraphNodeKind::Delay);
    FARO_EXPECT(Inserted.Graph.GetNodes().size() == Document.Graph.GetNodes().size() + 1 && Inserted.Positions.contains(Wait));
    FARO_EXPECT(Inserted.Graph.FindConnectionFrom({Second, "Then"})->To.Node == Wait && Inserted.Graph.FindConnectionFrom({Wait, "Then"})->To.Node == Third);
    for (const auto& [Id, Position] : Inserted.Positions)
    {
        FARO_EXPECT(Id == Wait || !(Position == Inserted.Positions.at(Wait)));
    }

    // Llevar un nodo a otro evento lo conserva.
    const FString Moved = Edit(Document, "    CloseDoor()\n", "").Replace("    OpenDoor(Angle: 1)\n", "    CloseDoor()\n    OpenDoor(Angle: 1)\n");
    FARO_EXPECT(Read(Moved, Document).Graph.FindNode(Close) != nullptr);

    // Cambiar a qué se llama lo crea de nuevo, pero en el mismo sitio.
    const FGraphDocument Renamed = Read(Edit(Document, "OpenDoor(Angle: 3)", "Push(vector(1, 2, 3), \"a\")"), Document);
    FARO_EXPECT(Renamed.Positions.at(FindNode(Renamed.Graph, EGraphNodeKind::CallFunction, "Push")) == FVector2(1234, 567));
}

FARO_TEST(GraphText, DeclarationsUpdateTheirUses)
{
    const FGraphDocument Document = MakeEverything();
    const int32 Custom = FindNode(Document.Graph, EGraphNodeKind::CustomEvent);
    const FVector2 Place = Document.Positions.at(Custom);
    const FGraphDocument Changed = Read(Edit(Document, "Avisar(Fuerza: decimal, ", "Avisar(Fuerza: decimal, Motivo: texto, "), Document);
    const FGraphNode* const Event = Changed.Graph.FindEvent("Avisar");
    FARO_EXPECT(Event != nullptr && Event->FindOutput("Motivo") != nullptr && Changed.Positions.at(Event->Id) == Place);
    const FGraphNode* const Raise = Changed.Graph.FindNode(FindNode(Changed.Graph, EGraphNodeKind::CallEvent));
    FARO_EXPECT(Raise != nullptr && Raise->FindInput("Motivo") != nullptr && Raise->FindInput("Fuerza")->Default.AsNumber() == 0.1 + 0.2);

    // Los comentarios se emparejan por su texto, y uno cambiado conserva su recuadro.
    const FGraphDocument Commented = Read(Edit(Document, "comentario \"Otro \\\"más\\\"\"", "comentario \"Distinto\"\ncomentario \"Nuevo\""), Document);
    FARO_EXPECT(Commented.Comments.size() == 4 && Commented.Comments[2].Id == 9 && Commented.Comments[2].Text == "Distinto");
    FARO_EXPECT(Commented.Comments[3].Id == 10 && Commented.Comments[3].Size.X > 0.0f);
}

FARO_TEST(GraphText, KeepsNodesWhoseFunctionIsGone)
{
    // Una clase que ya no está compilada: el nodo se guardó con sus pines y no se puede volver a crear.
    FGraphDocument Document = Read("evento BeginPlay\nATextTestLamp::SwitchOn()\nCloseDoor()\nfin", MakeEmpty());
    std::vector<uint8> Bytes = WriteGraphPayload(Document);
    const std::string_view Old = "SwitchOn";
    const auto Found = std::search(Bytes.begin(), Bytes.end(), Old.begin(), Old.end());
    FARO_EXPECT(Found != Bytes.end());
    *Found = 'X';
    FString Error;
    FARO_EXPECT(ReadGraphPayload(Bytes, Document, Error));
    const FString Text = WriteGraphText(Document).Text;
    FARO_EXPECT(Text.Contains("ATextTestLamp::XwitchOn()"));
    FARO_EXPECT(WriteGraphPayload(Read(Text, Document)) == WriteGraphPayload(Document));
    // Otro nodo igual sí es un error.
    FARO_EXPECT(ReadGraphText(Text.Replace("    CloseDoor()", "    ATextTestLamp::XwitchOn()").View(), Document).Errors.size() == 1);
}

FARO_TEST(GraphText, ReportsEveryErrorWithItsPlace)
{
    struct FCase
    {
        const char* Text;
        int32 Line;
        int32 Column;
    };
    for (const FCase& Case : std::initializer_list<FCase>{
             {"evento BeginPlay\n  OpenDoor(Angle: \"ñ\")\nfin", 2, 19},
             {"evento BeginPlay\n  OpenDoor(Angulo: 3)\nfin", 2, 12},
             {"evento BeginPlay\n  OpenDoor(3, 4)\nfin", 2, 15},
             {"evento BeginPlay\n  OpenDoor(3\nfin", 2, 13},
             {"evento BeginPlay\n  Volar()\nfin", 2, 3},
             {"evento BeginPlay\n  Nada = 3\nfin", 2, 3},
             {"evento BeginPlay\n  ir a @nadie\nfin", 2, 8},
             {"evento BeginPlay\n  @a esperar 1\n  CloseDoor()\n  ir a @a\n  CloseDoor()\nfin", 5, 3},
             {"evento BeginPlay\n  si no entonces\n  fin\n  CloseDoor()\nfin", 4, 3},
             {"evento BeginPlay\n  si IsDoorOpen()\n  fin\nfin", 2, 18},
             {"evento BeginPlay\n  secuencia\n    paso\n  fin\nfin", 2, 3},
             {"evento BeginPlay\n  IsDoorOpen()\nfin", 2, 3},
             {"evento BeginPlay\n  si Push() entonces\n  fin\nfin", 2, 6},
             {"evento BeginPlay\n  \"hola\nfin", 2, 3},
             {"evento BeginPlay\n  CloseDoor() // nota\nfin", 2, 15},
             {"evento BeginPlay\n  CloseDoor()", 1, 1},
             {"evento BeginPlay\n  CloseDoor()\nevento Tick\nfin", 1, 1},
             {"evento BeginPlay\nfin\nevento BeginPlay\nfin", 3, 8},
             {"CloseDoor()", 1, 1},
             {"fin", 1, 1},
             {"variable a: entero = 1.5", 1, 10},
             {"variable a: cosa", 1, 13},
             {"valor @a = 3", 1, 12},
             {"valor @a = @b\n", 1, 12},
             {"grafo de AActor", 1, 10},
             {"evento Mio(A: decimal)\nVolando = Mio.A\nfin", 2, 1},
             {"evento Mio(A: decimal)\nOpenDoor(Mio.B)\nfin", 2, 10},
         })
    {
        const FGraphTextResult Result = ReadGraphText(Case.Text, MakeEmpty());
        const bool bExpected = Result.Errors.size() == 1 && Result.Errors.front().Line == Case.Line && Result.Errors.front().Column == Case.Column;
        if (!bExpected)
        {
            FARO_LOG(LogGraph, Error, "Caso: {}", Case.Text);
            for (const FGraphTextError& Error : Result.Errors)
            {
                FARO_LOG(LogGraph, Error, "  {}:{} {}", Error.Line, Error.Column, Error.Text);
            }
        }
        FARO_EXPECT(bExpected);
    }
    // Varios a la vez, en orden, y sin protestar por la variable cuya declaración ya está señalada.
    const FGraphTextResult Many = ReadGraphText("variable Veces entero\nevento BeginPlay\nVeces = 1\nesperar\nVolar()\nfin\nvalor @a = Veces\n", MakeEmpty());
    FARO_EXPECT(Many.Errors.size() == 3);
    FARO_EXPECT(Many.Errors.size() == 3 && Many.Errors[0].Line == 1 && Many.Errors[1].Line == 4 && Many.Errors[2].Line == 5);
}

FARO_TEST(GraphText, FindsTheNodeUnderTheCaret)
{
    const FGraphDocument Document = Read("evento BeginPlay\nsi IsDoorOpen() entonces\nCloseDoor()\nfin\nfin", MakeEmpty());
    const FGraphText Text = WriteGraphText(Document);
    const auto At = [&](std::string_view Part, int64 Extra = 0) { return FindNodeInText(Text.Text.View(), Text.Spans, Text.Text.Find(Part) + Extra); };
    FARO_EXPECT(FindNodeInText(Text.Text.View(), Text.Spans, 0) == 0);
    FARO_EXPECT(At("evento") == FindNode(Document.Graph, EGraphNodeKind::Event));
    FARO_EXPECT(At("    si") == FindNode(Document.Graph, EGraphNodeKind::Branch));
    FARO_EXPECT(At("IsDoorOpen", 3) == FindNode(Document.Graph, EGraphNodeKind::CallFunction, "IsDoorOpen"));
    FARO_EXPECT(At("CloseDoor", 9) == FindNode(Document.Graph, EGraphNodeKind::CallFunction, "CloseDoor"));
}

FARO_TEST(GraphText, ReadsTheExamplesOfTheGuide)
{
    // Los de docs/GRAFOS-TEXTO.md. Si aquí hay que cambiar algo, allí también.
    const FGraphDocument Door = Read("grafo de ATextTestDoor\n\nvariable Veces: entero = 0\n\nevento BeginOverlap\n    Veces = 3\n    si IsDoorOpen() entonces\n"
                                     "        CloseDoor()\n    si no\n        OpenDoor(Angle: 90)\n        esperar 2\n        CloseDoor()\n    fin\nfin\n\n"
                                     "comentario \"Se abre al acercarse y se cierra sola\"\n",
                                     MakeEmpty());
    FARO_EXPECT(Door.Graph.GetNodes().size() == 8 && Door.Comments.size() == 1);
    ExpectLossless(Door);

    const FGraphDocument Rest = Read("variable 'Mi puerta': lógico\nvariable OtraPuerta: objeto ATextTestDoor = ninguno\nvariable Quien: objeto AActor\n"
                                     "valor @abierta = IsDoorOpen()\n"
                                     "evento Avisar(Fuerza: decimal)\n'Mi puerta' = SÍ\nCloseDoor() en OtraPuerta\n@otra_vez esperar 1\nCloseDoor()\nir a @otra_vez\nfin\n"
                                     "evento BeginOverlap\nQuien = BeginOverlap.OtherActor\n@empujar Push(vector(1, 2.5, 3), \"a\\t\\x01\")\n'Mi puerta' = @empujar.Result\n"
                                     "secuencia\npaso\nsi @abierta entonces\nlanzar Avisar(-infinito)\nsino\n'Mi puerta' = @abierta\nfin\npaso\n"
                                     "@bucle repetir desde 1 hasta 5\nOpenDoor(@bucle.Index)\nfin\nATextTestLamp::SwitchOn() en ninguno\nfin\nfin\n"
                                     "suelto\nCloseDoor()\nfin\n",
                                     MakeEmpty());
    ExpectLossless(Rest);
}
