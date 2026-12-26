// GraphVM.cpp — intérprete del bytecode de los grafos (ver GraphVM.h y GraphProgram.h).
#include "Graph/GraphVM.h"

#include "GameFramework/World.h"
#include "Graph/GraphDebugger.h"
#include "Reflection/ObjectRef.h"
#include "Reflection/Registry.h"

namespace Faro::Scripting
{
    std::shared_ptr<FGraphInstance> FGraphInstance::Create(FGraphProgramPtr Program, UObject* Self)
    {
        const UClass* Parent = Program != nullptr ? FReflectionRegistry::FindClass(Program->ParentClassName) : nullptr;
        if (Parent == nullptr || !IsValid(Self) || !Self->IsA(*Parent))
        {
            return nullptr;
        }
        return std::make_shared<FGraphInstance>(FPrivate{}, std::move(Program), Self);
    }

    FGraphInstance::FGraphInstance(FPrivate, FGraphProgramPtr InProgram, UObject* InSelf) : Program(std::move(InProgram)), Self(InSelf)
    {
        for (const FGraphVariable& Variable : Program->Variables)
        {
            Variables.push_back(Variable.Default);
        }
    }

    bool FGraphInstance::GetVariable(FName Name, FGraphValue& OutValue) const
    {
        const int32 Index = Program->FindVariable(Name);
        if (Index >= 0)
        {
            OutValue = Variables[static_cast<size_t>(Index)];
        }
        return Index >= 0;
    }

    bool FGraphInstance::SetVariable(FName Name, FGraphValue Value)
    {
        const int32 Index = Program->FindVariable(Name);
        if (Index < 0)
        {
            return false;
        }
        const FGraphType& Type = Program->Variables[static_cast<size_t>(Index)].Type;
        const UObject* Object = Value.AsObject();
        if (!Value.ConvertTo(Type.Kind) || (Object != nullptr && !CanAssign(FGraphType::Object(Object->GetClass().GetName()), Type)))
        {
            return false;
        }
        Variables[static_cast<size_t>(Index)] = std::move(Value);
        return true;
    }

    void FGraphInstance::Stop()
    {
        bStopped = true;
        Delays.clear(); // Los temporizadores que queden no encontrarán su espera.
        FGraphDebugger::Get().OnInstanceStopped(*this);
    }

    void FGraphInstance::Report(int32 Node, FString Text)
    {
        const UObject* Object = Self.Get(true);
        FARO_LOG(LogGraph, Error, "Error en el grafo de {}, nodo {}: {}", Object != nullptr ? Object->GetName() : FName(), Node, Text);
        OnRuntimeError.Broadcast({Node, std::move(Text)});
    }

    FGraphFrame FGraphInstance::MakeFrame(int32 Event) const
    {
        FGraphFrame Frame;
        Frame.Event = Event;
        Frame.Pc = Program->Events[static_cast<size_t>(Event)].Address;
        Frame.Registers = Program->Registers;
        return Frame;
    }

    bool FGraphInstance::RunEvent(FName Name, std::span<const FGraphValue> Arguments)
    {
        const int32 Index = Program->FindEvent(Name);
        if (bStopped || Index < 0)
        {
            return false;
        }
        const FGraphEventEntry& Event = Program->Events[static_cast<size_t>(Index)];
        if (Arguments.size() != Event.ParameterRegisters.size())
        {
            return false;
        }
        FGraphThread Thread;
        Thread.Frames.push_back(MakeFrame(Index));
        for (size_t Argument = 0; Argument < Arguments.size(); ++Argument)
        {
            FGraphValue Value = Arguments[Argument];
            if (!Value.ConvertTo(Event.ParameterTypes[Argument].Kind))
            {
                return false;
            }
            Thread.Frames.back().Registers[static_cast<size_t>(Event.ParameterRegisters[Argument])] = std::move(Value);
        }
        Run(std::move(Thread));
        return true;
    }

    void FGraphInstance::Run(FGraphThread Thread)
    {
        // Una función de C++ puede destruir al actor y, con él, a su último dueño.
        const std::shared_ptr<FGraphInstance> KeepAlive = shared_from_this();
        if (bStopped)
        {
            return;
        }
        FGraphDebugger& Debugger = FGraphDebugger::Get();
        if (Thread.Id == 0)
        {
            Thread.Id = Debugger.NewThreadId();
        }
        if (Debugger.IsPaused())
        {
            Debugger.Defer(KeepAlive, std::move(Thread)); // Todo espera su turno, en orden.
            return;
        }
        if (RunDepth >= MaxNestedRuns)
        {
            Report(Program->Events[static_cast<size_t>(Thread.Frames.back().Event)].Node,
                   FARO_TEXT("Grafo", "DemasiadosAnidados", "El evento se provoca a sí mismo sin parar.").ToString());
            return;
        }
        const uint64 ThreadId = Thread.Id;
        ++RunDepth;
        const ERunResult Result = Execute(Thread);
        --RunDepth;
        if (Result == ERunResult::Finished)
        {
            Debugger.OnThreadFinished(ThreadId);
        }
    }

    FGraphInstance::ERunResult FGraphInstance::Execute(FGraphThread& Thread)
    {
        FGraphDebugger& Debugger = FGraphDebugger::Get();
        while (!Thread.Frames.empty())
        {
            FGraphFrame& Frame = Thread.Frames.back();
            const FGraphInstruction& Instruction = Program->Code[static_cast<size_t>(Frame.Pc++)];
            const auto Register = [&Frame](int32 Index) -> FGraphValue& { return Frame.Registers[static_cast<size_t>(Index)]; };

            if (++Thread.NumExecuted > MaxInstructions)
            {
                Report(Instruction.Node, FARO_TEXT("Grafo", "BucleInfinito", "El grafo lleva demasiado tiempo sin terminar. Es probable que haya un bucle infinito.").ToString());
                return ERunResult::Finished;
            }

            switch (Instruction.Op)
            {
            case EGraphOp::Statement:
                // Pc ya apunta a la instrucción siguiente: al reanudar no se vuelve a parar aquí.
                if (Debugger.IsPaused())
                {
                    // Otra ejecución, provocada por la función de C++ que acaba de llamar esta, está en pausa.
                    Debugger.Defer(shared_from_this(), std::move(Thread));
                    return ERunResult::Suspended;
                }
                if (Debugger.ShouldPause(Program->GraphId, Instruction.Node, Thread))
                {
                    Debugger.Pause(shared_from_this(), std::move(Thread), Instruction.Node);
                    return ERunResult::Suspended;
                }
                break;
            case EGraphOp::Move: Register(Instruction.A) = Register(Instruction.B); break;
            case EGraphOp::ToNumber: Register(Instruction.A) = FGraphValue(FValue(Register(Instruction.B).AsNumber())); break;
            case EGraphOp::LoadSelf: Register(Instruction.A) = FGraphValue::FromObject(Self.Get()); break;
            case EGraphOp::LoadVariable: Register(Instruction.A) = Variables[static_cast<size_t>(Instruction.B)]; break;
            case EGraphOp::StoreVariable: Variables[static_cast<size_t>(Instruction.A)] = Register(Instruction.B); break;
            case EGraphOp::LoadProperty:
            case EGraphOp::StoreProperty:
                if (!AccessProperty(Instruction, Frame))
                {
                    return ERunResult::Finished;
                }
                break;
            case EGraphOp::Less:
                Register(Instruction.A) = FGraphValue(FValue(Register(Instruction.B).AsInteger() < Register(Instruction.C).AsInteger()));
                break;
            case EGraphOp::LessOrEqual:
                Register(Instruction.A) = FGraphValue(FValue(Register(Instruction.B).AsInteger() <= Register(Instruction.C).AsInteger()));
                break;
            case EGraphOp::Increment: Register(Instruction.A) = FGraphValue(FValue(Register(Instruction.A).AsInteger() + 1)); break;
            case EGraphOp::Jump: Frame.Pc = Instruction.A; break;
            case EGraphOp::JumpIfFalse:
                if (!Register(Instruction.A).AsBool())
                {
                    Frame.Pc = Instruction.B;
                }
                break;
            case EGraphOp::PushFlow: Frame.Flow.push_back(Instruction.A); break;
            case EGraphOp::Delay:
                if (!ScheduleDelay(Instruction, Frame))
                {
                    return ERunResult::Finished;
                }
                [[fallthrough]]; // La cadena termina aquí; el resto lo hará la continuación.
            case EGraphOp::PopFlow:
                if (Frame.Flow.empty())
                {
                    Thread.Frames.pop_back();
                }
                else
                {
                    Frame.Pc = Frame.Flow.back();
                    Frame.Flow.pop_back();
                }
                break;
            case EGraphOp::CallFunction:
                if (!CallFunction(Instruction, Frame))
                {
                    return ERunResult::Finished;
                }
                break;
            case EGraphOp::CallEvent:
            {
                if (Thread.Frames.size() >= static_cast<size_t>(MaxCallDepth))
                {
                    Report(Instruction.Node, FARO_TEXT("Grafo", "DemasiadosAnidados", "El evento se provoca a sí mismo sin parar.").ToString());
                    return ERunResult::Finished;
                }
                const FGraphCallSite& Site = Program->CallSites[static_cast<size_t>(Instruction.A)];
                FGraphFrame Called = MakeFrame(Instruction.B);
                const TArray<int32>& Parameters = Program->Events[static_cast<size_t>(Instruction.B)].ParameterRegisters;
                for (size_t Index = 0; Index < Parameters.size(); ++Index)
                {
                    Called.Registers[static_cast<size_t>(Parameters[Index])] = Register(Site.Arguments[Index]);
                }
                Thread.Frames.push_back(std::move(Called)); // Frame deja de ser válido.
                break;
            }
            }
        }
        return ERunResult::Finished;
    }

    bool FGraphInstance::CallFunction(const FGraphInstruction& Instruction, FGraphFrame& Frame)
    {
        const FGraphCallSite& Site = Program->CallSites[static_cast<size_t>(Instruction.A)];
        UObject* Target = Frame.Registers[static_cast<size_t>(Site.Target)].AsObject();
        if (Target == nullptr)
        {
            Report(Instruction.Node, FormatText(FARO_TEXT("Grafo", "ObjetoVacio", "No se puede llamar a {}: el objeto no existe o se ha destruido."), Site.Function));
            return false;
        }
        TArray<FValue> Arguments;
        Arguments.reserve(Site.Arguments.size());
        for (const int32 Register : Site.Arguments)
        {
            Arguments.push_back(Frame.Registers[static_cast<size_t>(Register)].GetValue());
        }
        FValue Returned;
        const EReflectionResult Result = FObjectRef::From(*Target).Invoke(Site.Function, Arguments, &Returned);
        if (bStopped || !Self.IsValid())
        {
            return false; // La función ha destruido al propio objeto: no es un error.
        }
        if (!Succeeded(Result))
        {
            Report(Instruction.Node, FormatText(FARO_TEXT("Grafo", "LlamadaFallida", "Ha fallado {}. {}"), Site.Function, GetResultDescription(Result)));
            return false;
        }
        if (Site.Result >= 0)
        {
            Frame.Registers[static_cast<size_t>(Site.Result)] = FGraphValue(Returned);
        }
        return true;
    }

    bool FGraphInstance::AccessProperty(const FGraphInstruction& Instruction, FGraphFrame& Frame)
    {
        UObject* Object = Self.Get();
        if (Object == nullptr)
        {
            return false;
        }
        const FObjectRef Ref = FObjectRef::From(*Object);
        const bool bWrite = Instruction.Op == EGraphOp::StoreProperty;
        const FName Name = Program->Names[static_cast<size_t>(bWrite ? Instruction.A : Instruction.B)];
        EReflectionResult Result = EReflectionResult::Ok;
        if (bWrite)
        {
            Result = Ref.SetPropertyValue(Name, Frame.Registers[static_cast<size_t>(Instruction.B)].GetValue());
            if (Succeeded(Result))
            {
                Object->PostEditChangeProperty(Name); // Mover la raíz, rehacer el cuerpo físico...
            }
        }
        else
        {
            FValue Value;
            Result = Ref.GetPropertyValue(Name, Value);
            if (Succeeded(Result))
            {
                Frame.Registers[static_cast<size_t>(Instruction.A)] = FGraphValue(Value);
            }
        }
        if (!Succeeded(Result))
        {
            Report(Instruction.Node, FormatText(FARO_TEXT("Grafo", "LlamadaFallida", "Ha fallado {}. {}"), Name, GetResultDescription(Result)));
            return false;
        }
        return !bStopped && Self.IsValid();
    }

    bool FGraphInstance::ScheduleDelay(const FGraphInstruction& Instruction, const FGraphFrame& Frame)
    {
        UObject* Object = Self.Get();
        UWorld* World = Object != nullptr ? Object->GetTypedOuter<UWorld>() : nullptr;
        if (World == nullptr)
        {
            Report(Instruction.Node, FARO_TEXT("Grafo", "EsperaSinMundo", "No se puede esperar: el objeto no está en un mundo.").ToString());
            return false;
        }
        FGraphFrame Continuation;
        Continuation.Event = Frame.Event;
        Continuation.Pc = Frame.Pc;
        Continuation.Registers = Frame.Registers;
        const uint64 DelayId = ++LastDelayId;
        Delays.emplace(DelayId, std::move(Continuation));

        FTimerDelegate Callback = FTimerDelegate::CreateLambda(
            [Weak = weak_from_this(), DelayId]
            {
                if (const std::shared_ptr<FGraphInstance> Instance = Weak.lock())
                {
                    Instance->ResumeDelay(DelayId);
                }
            });
        const float Seconds = static_cast<float>(Frame.Registers[static_cast<size_t>(Instruction.A)].AsNumber());
        if (Seconds > 0.0f)
        {
            FTimerHandle Handle;
            World->GetTimerManager().SetTimer(Handle, std::move(Callback), Seconds, false, -1.0f, Object);
        }
        else
        {
            // SetTimer no programa nada con cero; aquí se espera al fotograma siguiente.
            World->GetTimerManager().SetTimerForNextTick(std::move(Callback), Object);
        }
        return true;
    }

    void FGraphInstance::ResumeDelay(uint64 DelayId)
    {
        auto Node = Delays.extract(DelayId);
        if (!Node.empty())
        {
            FGraphThread Thread;
            Thread.Frames.push_back(std::move(Node.mapped()));
            Run(std::move(Thread));
        }
    }
}
