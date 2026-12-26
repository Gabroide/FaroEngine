// GraphDebugger.cpp — depurador de grafos (ver GraphDebugger.h).
#include "Graph/GraphDebugger.h"

#include <utility>

#include "Assert.h"
#include "Object/GarbageCollector.h"

namespace Faro::Scripting
{
    FGraphDebugger& FGraphDebugger::Get()
    {
        static FGraphDebugger Instance;
        return Instance;
    }

    // --- Puntos de ruptura ------------------------------------------------------------------------

    bool FGraphDebugger::SetBreakpoint(const FGraph& Graph, int32 Node)
    {
        const FGraphNode* Found = Graph.FindNode(Node);
        if (Found == nullptr || Found->IsPure())
        {
            return false;
        }
        Breakpoints.insert({Graph.GetId(), Node});
        return true;
    }

    bool FGraphDebugger::RemoveBreakpoint(const FGraph& Graph, int32 Node)
    {
        return Breakpoints.erase({Graph.GetId(), Node}) > 0;
    }

    bool FGraphDebugger::HasBreakpoint(const FGraph& Graph, int32 Node) const
    {
        return Breakpoints.contains({Graph.GetId(), Node});
    }

    void FGraphDebugger::ClearBreakpoints()
    {
        Breakpoints.clear();
    }

    // --- Pausa y reanudación ----------------------------------------------------------------------

    bool FGraphDebugger::ShouldPause(uint64 GraphId, int32 Node, const FGraphThread& Thread) const
    {
        if (!Breakpoints.empty() && Breakpoints.contains({GraphId, Node}))
        {
            return true;
        }
        if (Step == EStep::None || Thread.Id != StepThread)
        {
            return false;
        }
        return Step == EStep::Into || (Step == EStep::Over && Thread.Frames.size() <= StepDepth) ||
               (Step == EStep::Out && Thread.Frames.size() < StepDepth);
    }

    void FGraphDebugger::Pause(std::shared_ptr<FGraphInstance> Instance, FGraphThread Thread, int32 Node)
    {
        Step = EStep::None;
        Paused = {std::move(Instance), std::move(Thread)};
        PausedNode = Node;
        bPaused = true;
        OnPaused.Broadcast(); // Al final: quien escucha ya puede consultar o continuar.
    }

    void FGraphDebugger::Defer(std::shared_ptr<FGraphInstance> Instance, FGraphThread Thread)
    {
        Deferred.push_back({std::move(Instance), std::move(Thread)});
    }

    void FGraphDebugger::OnThreadFinished(uint64 ThreadId)
    {
        if (Step != EStep::None && ThreadId == StepThread)
        {
            Step = EStep::None; // Se acabó el evento antes de llegar a otro nodo.
        }
    }

    void FGraphDebugger::OnInstanceStopped(const FGraphInstance& Instance)
    {
        std::erase_if(Deferred, [&Instance](const FSuspended& Item) { return Item.Instance.get() == &Instance; });
        if (bPaused && Paused.Instance.get() == &Instance)
        {
            const FSuspended KeepAlive = std::exchange(Paused, {});
            bPaused = false;
            OnResumed.Broadcast();
            if (!FGarbageCollector::IsCollecting()) // Un grafo podría crear objetos, y en una recolección no se puede.
            {
                RunDeferred();
            }
        }
    }

    void FGraphDebugger::RunDeferred()
    {
        while (!bPaused && !Deferred.empty())
        {
            FSuspended Next = std::move(Deferred.front());
            Deferred.pop_front();
            Next.Instance->Run(std::move(Next.Thread));
        }
    }

    bool FGraphDebugger::Resume(EStep NewStep)
    {
        if (!bPaused)
        {
            return false;
        }
        FSuspended Current = std::exchange(Paused, {});
        bPaused = false;
        Step = NewStep;
        StepThread = Current.Thread.Id;
        StepDepth = Current.Thread.Frames.size();
        OnResumed.Broadcast();
        Current.Instance->Run(std::move(Current.Thread));
        RunDeferred();
        return true;
    }

    bool FGraphDebugger::Continue()
    {
        return Resume(EStep::None);
    }

    bool FGraphDebugger::StepInto()
    {
        return Resume(EStep::Into);
    }

    bool FGraphDebugger::StepOver()
    {
        return Resume(EStep::Over);
    }

    bool FGraphDebugger::StepOut()
    {
        return Resume(EStep::Out);
    }

    void FGraphDebugger::Detach()
    {
        ClearBreakpoints();
        Step = EStep::None;
        if (bPaused)
        {
            const FSuspended Dropped = std::exchange(Paused, {});
            bPaused = false;
            OnResumed.Broadcast();
            RunDeferred();
        }
    }

    // --- Observación ------------------------------------------------------------------------------

    uint64 FGraphDebugger::GetPausedGraph() const noexcept
    {
        return bPaused ? Paused.Instance->GetProgram().GraphId : 0;
    }

    TArray<FGraphStackEntry> FGraphDebugger::GetCallStack() const
    {
        TArray<FGraphStackEntry> Result;
        if (bPaused)
        {
            const FGraphProgram& Program = Paused.Instance->GetProgram();
            for (auto Frame = Paused.Thread.Frames.rbegin(); Frame != Paused.Thread.Frames.rend(); ++Frame)
            {
                // Pc apunta a la instrucción siguiente; la anterior es del nodo en curso.
                Result.push_back({Program.Events[static_cast<size_t>(Frame->Event)].Name, Program.Code[static_cast<size_t>(Frame->Pc - 1)].Node});
            }
        }
        return Result;
    }

    TArray<FGraphWatch> FGraphDebugger::GetVariables() const
    {
        TArray<FGraphWatch> Result;
        if (bPaused)
        {
            for (const FGraphVariable& Variable : Paused.Instance->GetProgram().Variables)
            {
                FGraphWatch Watch{Variable.Name, {}};
                verify(Paused.Instance->GetVariable(Variable.Name, Watch.Value));
                Result.push_back(std::move(Watch));
            }
        }
        return Result;
    }

    bool FGraphDebugger::ReadRegister(const std::map<FGraphPinRef, int32>& Registers, const FGraphPinRef& Pin, FGraphValue& OutValue) const
    {
        const auto It = Registers.find(Pin);
        if (It == Registers.end())
        {
            return false;
        }
        OutValue = Paused.Thread.Frames.back().Registers[static_cast<size_t>(It->second)];
        return true;
    }

    bool FGraphDebugger::GetInputValue(const FGraphPinRef& Input, FGraphValue& OutValue) const
    {
        return bPaused && ReadRegister(Paused.Instance->GetProgram().InputRegisters, Input, OutValue);
    }

    bool FGraphDebugger::GetOutputValue(const FGraphPinRef& Output, FGraphValue& OutValue) const
    {
        return bPaused && ReadRegister(Paused.Instance->GetProgram().OutputRegisters, Output, OutValue);
    }
}
