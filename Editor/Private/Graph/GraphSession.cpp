// GraphSession.cpp — ver GraphSession.h.
#include "Graph/GraphSession.h"

#include <algorithm>
#include <utility>

#include "Components/ShapeComponents.h"
#include "Graph/GraphCanvas.h"
#include "Object/GarbageCollector.h"
#include "Reflection/ObjectRef.h"
#include "Serialization/MemoryArchive.h"

namespace Faro::Editor
{
    using namespace Faro::Scripting;

    namespace
    {
        // Lejos del actor: el visitante solo debe entrar en una zona cuando se lanza el evento.
        const FVector3 VisitorLocation(100000.0f, 0.0f, 0.0f);

        TArray<uint8> ToBytes(const FGraph& Graph)
        {
            FMemoryWriter Writer;
            Graph.Write(Writer);
            return Writer.TakeBuffer();
        }
    }

    // --- Puntos de ruptura ------------------------------------------------------------------------

    bool FGraphSession::ToggleBreakpoint(const FGraph& Graph, int32 Node)
    {
        const FGraphNode* const Found = Graph.FindNode(Node);
        if (Found == nullptr || Found->IsPure())
        {
            return false;
        }
        const bool bAdd = !Breakpoints.contains(Node);
        bAdd ? static_cast<void>(Breakpoints.insert(Node)) : static_cast<void>(Breakpoints.erase(Node));
        if (IsRunning())
        {
            bAdd ? FGraphDebugger::Get().SetBreakpoint(Tested, Node) : FGraphDebugger::Get().RemoveBreakpoint(Tested, Node);
        }
        return true;
    }

    void FGraphSession::ClearBreakpoints()
    {
        Breakpoints.clear();
        if (IsRunning())
        {
            FGraphDebugger::Get().ClearBreakpoints();
        }
    }

    // --- Prueba -----------------------------------------------------------------------------------

    bool FGraphSession::Start(const FGraph& Graph, FString& OutError)
    {
        Stop();
        World = UWorld::CreateWorld("PruebaDeGrafo");
        auto* const Class = NewObject<UGraphClass>(World->GetPersistentLevel());
        Class->Graph = Graph;
        AActor* Spawned = nullptr;
        if (const FGraphCompileResult Result = Class->Compile(); !Result.Succeeded())
        {
            const auto Problem = std::ranges::find_if(Result.Messages, &FGraphCompileMessage::bIsError);
            OutError = Problem != Result.Messages.end() ? Problem->Text : FString();
        }
        else if (Spawned = SpawnGraphActorDeferred(*World, *Class); Spawned == nullptr)
        {
            OutError = FARO_TEXT("Grafo", "Prueba.SinActor", "No se puede crear un actor de la clase del grafo.").ToString();
        }
        if (Spawned == nullptr)
        {
            Stop();
            return false;
        }

        Actor = Spawned;
        Instance = Spawned->FindComponentByClass<UGraphComponent>()->GetInstance()->shared_from_this();
        Tested = Graph;
        TestedBytes = ToBytes(Graph);
        // El visitante, con un cuerpo: hay eventos que además dan el componente que ha entrado.
        AActor* const Other = World->SpawnActorDeferred<AActor>(VisitorLocation);
        Other->CreateDefaultSubobject<UBoxComponent>("Cuerpo");
        Other->SetActorLocation(VisitorLocation);
        Visitor = Other;

        FGraphDebugger& Debugger = FGraphDebugger::Get();
        for (const int32 Node : Breakpoints)
        {
            Debugger.SetBreakpoint(Tested, Node); // falso si ya no existe: al deshacer el borrado vuelve a valer
        }
        PausedHandle = Debugger.OnPaused.Add([this] { Report.bPaused = true; });
        Instance->OnRuntimeError.Add([this](const FGraphRuntimeError& Error) { Report.Errors.push_back(Error); });
        Known = GetVariables();
        const FName Begin = GetEventName(EGraphEvent::BeginPlay);
        bBusy = Instance->HasEvent(Begin);
        Current = Begin;
        World->FinishSpawning(Other);
        World->FinishSpawning(Spawned);
        World->BeginPlay();
        FinishIfDone();
        return true;
    }

    void FGraphSession::Stop()
    {
        if (World == nullptr)
        {
            return;
        }
        FGraphDebugger& Debugger = FGraphDebugger::Get();
        Debugger.OnPaused.Remove(PausedHandle);
        if (Instance != nullptr)
        {
            Instance->Stop(); // lo primero: parar no debe ejecutar lo que quedaba pendiente
        }
        Debugger.Detach();
        Instance.reset();
        World->DestroyWorld();
        World = nullptr;
        Actor = nullptr;
        Visitor = nullptr;
        FGarbageCollector::Collect();
        Known.clear();
        TestedBytes.clear();
        Report = {};
        bBusy = false;
    }

    bool FGraphSession::IsPaused() const { return IsRunning() && FGraphDebugger::Get().IsPaused(); }

    int32 FGraphSession::GetPausedNode() const { return IsRunning() ? FGraphDebugger::Get().GetPausedNode() : 0; }

    bool FGraphSession::IsCurrent(const FGraph& Graph) const { return IsRunning() && ToBytes(Graph) == TestedBytes; }

    TArray<FName> FGraphSession::GetEvents() const
    {
        TArray<FName> Result;
        if (IsRunning())
        {
            for (const FGraphEventEntry& Event : Instance->GetProgram().Events)
            {
                if (Event.Name != GetEventName(EGraphEvent::BeginPlay) && Event.Name != GetEventName(EGraphEvent::Tick))
                {
                    Result.push_back(Event.Name);
                }
            }
        }
        return Result;
    }

    bool FGraphSession::Launch(FName Event)
    {
        const int32 Index = IsRunning() && !IsPaused() ? Instance->GetProgram().FindEvent(Event) : -1;
        if (Index < 0)
        {
            return false;
        }
        const AActor* const Own = Actor.Get();
        const AActor* const Other = Visitor.Get();
        UPrimitiveComponent* const OtherBody = Other != nullptr ? Other->FindComponentByClass<UPrimitiveComponent>() : nullptr;
        UPrimitiveComponent* const OwnBody = Own != nullptr ? Own->FindComponentByClass<UPrimitiveComponent>() : nullptr;
        const FGraphNode* const Node = Tested.FindEvent(Event);
        TArray<FGraphValue> Arguments;
        const TArray<FGraphType>& Types = Instance->GetProgram().Events[static_cast<size_t>(Index)].ParameterTypes;
        for (size_t Parameter = 0; Parameter < Types.size(); ++Parameter)
        {
            const FGraphType& Type = Types[Parameter];
            if (Type.Kind != EGraphType::Object)
            {
                Arguments.push_back(FGraphValue::MakeDefault(Type.Kind));
                continue;
            }
            // Quien mejor encaje: el componente propio, el del visitante o el visitante.
            const bool bOwn = Node != nullptr && std::ranges::any_of(Node->Outputs, [](const FGraphPin& Pin) { return Pin.Name == FName("OwnComponent"); }) &&
                              Parameter == 1;
            UObject* Chosen = nullptr;
            for (UObject* const Candidate : {static_cast<UObject*>(bOwn ? OwnBody : nullptr), static_cast<UObject*>(OtherBody), static_cast<UObject*>(Visitor.Get())})
            {
                if (Chosen == nullptr && Candidate != nullptr && CanAssign(FGraphType::Object(Candidate->GetClass().GetName()), Type))
                {
                    Chosen = Candidate;
                }
            }
            Arguments.push_back(FGraphValue::FromObject(Chosen));
        }
        Current = Event;
        bBusy = true;
        if (!Instance->RunEvent(Event, Arguments))
        {
            bBusy = false;
            return false;
        }
        FinishIfDone();
        return true;
    }

    bool FGraphSession::RunEvent(FName Event, std::span<const FGraphValue> Arguments)
    {
        const int32 Index = IsRunning() && !IsPaused() ? Instance->GetProgram().FindEvent(Event) : -1;
        if (Index < 0)
        {
            return false;
        }
        const size_t Wanted = Instance->GetProgram().Events[static_cast<size_t>(Index)].ParameterTypes.size();
        Current = Event;
        bBusy = true;
        if (Wanted > Arguments.size() || !Instance->RunEvent(Event, Arguments.first(Wanted)))
        {
            bBusy = false;
            return false;
        }
        FinishIfDone();
        return true;
    }

    bool FGraphSession::Continue()
    {
        const bool bResumed = IsPaused() && FGraphDebugger::Get().Continue();
        FinishIfDone();
        return bResumed;
    }

    bool FGraphSession::StepOver()
    {
        const bool bResumed = IsPaused() && FGraphDebugger::Get().StepOver();
        FinishIfDone();
        return bResumed;
    }

    void FGraphSession::Tick(float DeltaSeconds)
    {
        if (!IsRunning() || IsPaused())
        {
            return;
        }
        const int32 Before = Instance->GetNumPendingDelays();
        World->Tick(DeltaSeconds);
        if (IsPaused())
        {
            if (!bBusy) // se ha parado en el evento de cada fotograma o después de una espera, no en uno lanzado
            {
                bBusy = true;
                const FName Tick = GetEventName(EGraphEvent::Tick);
                const TArray<FGraphStackEntry> Stack = FGraphDebugger::Get().GetCallStack();
                Current = std::ranges::find(Stack, Tick, &FGraphStackEntry::Event) != Stack.end() ? Tick : FName();
            }
        }
        else if (Instance->GetNumPendingDelays() < Before && !Instance->HasEvent(GetEventName(EGraphEvent::Tick)))
        {
            // Con un evento en cada fotograma no se avisa: serían sesenta avisos por segundo.
            bBusy = true;
            Current = FName();
            FinishIfDone();
        }
    }

    // --- Resultado --------------------------------------------------------------------------------

    void FGraphSession::FinishIfDone()
    {
        if (!bBusy || IsPaused())
        {
            return;
        }
        bBusy = false;
        Report.bFinished = true;
        Report.Event = Current;
        Report.NumDelays = Instance->GetNumPendingDelays();
        Report.Changes = TakeChanges();
    }

    FGraphSession::FReport FGraphSession::TakeReport()
    {
        FReport Result = std::exchange(Report, {});
        Result.bPaused = Result.bPaused && IsPaused(); // ya se ha continuado: no es noticia
        return Result;
    }

    TArray<FGraphWatchRow> FGraphSession::TakeChanges()
    {
        TArray<FGraphWatchRow> Now = GetVariables();
        TArray<FGraphWatchRow> Changes;
        for (const FGraphWatchRow& Row : Now)
        {
            if (std::ranges::find(Known, Row) == Known.end())
            {
                Changes.push_back(Row);
            }
        }
        Known = std::move(Now);
        return Changes;
    }

    TArray<FGraphWatchRow> FGraphSession::GetPausedValues(const FGraph& Graph) const
    {
        TArray<FGraphWatchRow> Result;
        const FGraphNode* const Node = IsPaused() ? Graph.FindNode(GetPausedNode()) : nullptr;
        if (Node == nullptr)
        {
            return Result;
        }
        const FGraphDebugger& Debugger = FGraphDebugger::Get();
        FGraphValue Value;
        for (const FGraphPin& Pin : Node->Inputs)
        {
            if (!Pin.Type.IsExec() && Debugger.GetInputValue({Node->Id, Pin.Name}, Value))
            {
                Result.push_back({Pin.DisplayName.ToString(), DescribeGraphValue(Value)});
            }
        }
        if (Node->IsEvent()) // lo que ha recibido
        {
            for (const FGraphPin& Pin : Node->Outputs)
            {
                if (!Pin.Type.IsExec() && Debugger.GetOutputValue({Node->Id, Pin.Name}, Value))
                {
                    Result.push_back({Pin.DisplayName.ToString(), DescribeGraphValue(Value)});
                }
            }
        }
        return Result;
    }

    TArray<FGraphWatchRow> FGraphSession::GetVariables() const
    {
        TArray<FGraphWatchRow> Result;
        const AActor* const Object = Actor.Get();
        if (!IsRunning() || Object == nullptr)
        {
            return Result;
        }
        for (const FGraphVariable& Variable : Instance->GetProgram().Variables)
        {
            FGraphValue Value;
            if (Instance->GetVariable(Variable.Name, Value))
            {
                Result.push_back({Variable.Name.ToString(), DescribeGraphValue(Value)});
            }
        }
        // Las propiedades del juego; las de AActor son del editor (carpeta, bloqueado...) y solo harían ruido.
        const FObjectRef Ref = FObjectRef::From(*Actor.Get());
        for (const UStruct* Class = &Object->GetClass(); Class != nullptr && Class != &AActor::StaticClass(); Class = Class->GetSuperStruct())
        {
            for (const FProperty& Property : Class->GetOwnProperties())
            {
                FGraphType Type;
                FValue Value;
                if (ToGraphType(Property.GetType(), Type) && Succeeded(Ref.GetPropertyValue(Property.GetName(), Value)))
                {
                    Result.push_back({Property.GetDisplayName().ToString(), DescribeGraphValue(FGraphValue(Value))});
                }
            }
        }
        Result.push_back({FARO_TEXT("Grafo", "Prueba.Lugar", "Posición del actor").ToString(), DescribeGraphValue(FGraphValue(FValue(Object->GetActorLocation())))});
        Result.push_back({FARO_TEXT("Grafo", "Prueba.Giro", "Rotación del actor").ToString(), DescribeGraphValue(FGraphValue(FValue(Object->GetActorRotation())))});
        return Result;
    }
}
