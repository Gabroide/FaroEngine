// GraphDebugger.h — FGraphDebugger: puntos de ruptura, paso a paso y observación de valores.
//
// Hay uno por proceso, porque un punto de ruptura vale para todos los objetos de una clase de grafo.
// Solo es la API; la interfaz llega en etapas posteriores.
//
// Se detiene justo antes de que un nodo de ejecución actúe, con sus entradas ya calculadas, para que se
// pueda consultar con qué valores va a trabajar. Los nodos puros no se detienen: forman parte del nodo
// que los necesita.
//
// Durante la pausa, cualquier evento de cualquier grafo se pone en cola y se ejecuta, en orden, al
// continuar. Quien muestre el depurador debe además dejar de avanzar el mundo (UWorld::Tick).
#pragma once

#include <deque>
#include <memory>
#include <set>

#include "Graph/GraphVM.h"

namespace Faro::Scripting
{
    struct FGraphStackEntry
    {
        FName Event;
        int32 Node = 0;
    };

    struct FGraphWatch
    {
        FName Name;
        FGraphValue Value;
    };

    class FGraphDebugger
    {
    public:
        [[nodiscard]] static FGraphDebugger& Get();

        // --- Puntos de ruptura --------------------------------------------------------------------
        // Falso si el nodo no existe o es puro.
        bool SetBreakpoint(const FGraph& Graph, int32 Node);
        bool RemoveBreakpoint(const FGraph& Graph, int32 Node);
        [[nodiscard]] bool HasBreakpoint(const FGraph& Graph, int32 Node) const;
        void ClearBreakpoints();

        // --- Control ------------------------------------------------------------------------------
        // Sin efecto (falso) si no está en pausa.
        bool Continue();
        bool StepInto(); // Hasta el siguiente nodo, aunque esté dentro de un evento llamado.
        bool StepOver(); // Hasta el siguiente nodo sin entrar en los eventos llamados.
        bool StepOut();  // Hasta volver al evento que llamó a este.
        // Abandona la ejecución en pausa, quita los puntos de ruptura y sigue con lo pendiente.
        void Detach();

        // --- Observación (solo en pausa) ----------------------------------------------------------
        [[nodiscard]] bool IsPaused() const noexcept { return bPaused; }
        [[nodiscard]] int32 GetPausedNode() const noexcept { return bPaused ? PausedNode : 0; }
        [[nodiscard]] uint64 GetPausedGraph() const noexcept;
        [[nodiscard]] FGraphInstance* GetPausedInstance() const noexcept { return Paused.Instance.get(); }
        // El primero es el evento en curso; después, quien lo llamó.
        [[nodiscard]] TArray<FGraphStackEntry> GetCallStack() const;
        // Las variables del grafo. Para cambiarlas: GetPausedInstance()->SetVariable.
        [[nodiscard]] TArray<FGraphWatch> GetVariables() const;
        // Último valor calculado de un pin en el evento en curso. Falso si no lleva datos o no se usa.
        [[nodiscard]] bool GetInputValue(const FGraphPinRef& Input, FGraphValue& OutValue) const;
        [[nodiscard]] bool GetOutputValue(const FGraphPinRef& Output, FGraphValue& OutValue) const;

        TMulticastDelegate<> OnPaused;
        TMulticastDelegate<> OnResumed;

    private:
        friend class FGraphInstance;

        enum class EStep : uint8
        {
            None,
            Into,
            Over,
            Out,
        };
        struct FSuspended
        {
            std::shared_ptr<FGraphInstance> Instance;
            FGraphThread Thread;
        };

        // --- Para FGraphInstance ------------------------------------------------------------------
        [[nodiscard]] uint64 NewThreadId() noexcept { return ++LastThreadId; }
        [[nodiscard]] bool ShouldPause(uint64 GraphId, int32 Node, const FGraphThread& Thread) const;
        void Pause(std::shared_ptr<FGraphInstance> Instance, FGraphThread Thread, int32 Node);
        void Defer(std::shared_ptr<FGraphInstance> Instance, FGraphThread Thread);
        void OnThreadFinished(uint64 ThreadId);
        void OnInstanceStopped(const FGraphInstance& Instance);

        bool Resume(EStep NewStep);
        void RunDeferred();
        [[nodiscard]] bool ReadRegister(const std::map<FGraphPinRef, int32>& Registers, const FGraphPinRef& Pin, FGraphValue& OutValue) const;

        std::set<std::pair<uint64, int32>> Breakpoints; // Grafo y nodo.
        FSuspended Paused;
        std::deque<FSuspended> Deferred;
        int32 PausedNode = 0;
        bool bPaused = false;

        EStep Step = EStep::None;
        uint64 StepThread = 0;
        size_t StepDepth = 0;
        uint64 LastThreadId = 0;
    };
}
