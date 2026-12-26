// GraphVM.h — FGraphInstance: la ejecución de un programa de grafo sobre un objeto concreto.
//
// Hay una instancia por objeto; guarda sus variables y sus esperas pendientes. El programa se comparte.
//
// ESPERAS (Delay): no detienen nada. Se guarda una copia de los valores del evento, se programa un
// temporizador del mundo y la cadena termina ahí: lo que venga detrás en un Sequence o en un ForLoop
// sigue en el acto. Cada espera es independiente; un bucle con una espera dentro programa una por
// vuelta, y cada una recuerda su propio Index.
//
// ERRORES: una llamada a un objeto que ya no existe, o un grafo que no termina nunca, detiene esa
// ejecución (no el juego), se registra y se avisa por OnRuntimeError.
//
// DEPURACIÓN: si el depurador se detiene, la ejecución se guarda en FGraphDebugger y RunEvent vuelve.
// El hilo no se bloquea, así que el editor sigue respondiendo (y siendo accesible) durante la pausa.
#pragma once

#include <map>
#include <memory>
#include <span>

#include "Delegate.h"
#include "Graph/GraphProgram.h"

namespace Faro::Scripting
{
    // Una ejecución de un evento: la del propio evento o la de uno personalizado al que se ha llamado.
    struct FGraphFrame
    {
        int32 Event = -1; // Índice en FGraphProgram::Events.
        int32 Pc = 0;     // Siguiente instrucción.
        TArray<FGraphValue> Registers;
        TArray<int32> Flow; // Direcciones de PushFlow.
    };

    struct FGraphThread
    {
        uint64 Id = 0;
        TArray<FGraphFrame> Frames; // El último es el que se ejecuta.
        int32 NumExecuted = 0;
    };

    struct FGraphRuntimeError
    {
        int32 Node = 0;
        FString Text;
    };

    class FGraphInstance : public std::enable_shared_from_this<FGraphInstance>
    {
        struct FPrivate // Obliga a usar Create: hace falta un shared_ptr para sobrevivir a una llamada.
        {
        };

    public:
        static constexpr int32 MaxInstructions = 1'000'000; // Por ejecución, sin contar las esperas.
        static constexpr int32 MaxCallDepth = 128;
        static constexpr int32 MaxNestedRuns = 32; // Grafo -> C++ -> delegado -> el mismo grafo...

        // Self debe ser de la clase padre del programa. nullptr si no lo es.
        [[nodiscard]] static std::shared_ptr<FGraphInstance> Create(FGraphProgramPtr Program, UObject* Self);
        FGraphInstance(FPrivate, FGraphProgramPtr InProgram, UObject* InSelf);

        [[nodiscard]] const FGraphProgram& GetProgram() const noexcept { return *Program; }
        [[nodiscard]] UObject* GetSelf() const { return Self.Get(); }
        [[nodiscard]] bool HasEvent(FName Name) const { return Program->FindEvent(Name) >= 0; }

        // Ejecuta un evento. Falso si no existe, si los argumentos no encajan o si la instancia está parada.
        bool RunEvent(FName Name, std::span<const FGraphValue> Arguments = {});

        // Variables del grafo (las propiedades de C++ se leen por reflexión).
        [[nodiscard]] bool GetVariable(FName Name, FGraphValue& OutValue) const;
        bool SetVariable(FName Name, FGraphValue Value);

        // Olvida las esperas y no ejecuta nada más.
        void Stop();
        [[nodiscard]] bool IsStopped() const noexcept { return bStopped; }
        [[nodiscard]] int32 GetNumPendingDelays() const noexcept { return static_cast<int32>(Delays.size()); }

        TMulticastDelegate<const FGraphRuntimeError&> OnRuntimeError;

        // Sigue una ejecución (nueva, reanudada tras una espera o tras una pausa del depurador).
        void Run(FGraphThread Thread);

    private:
        enum class ERunResult : uint8
        {
            Finished,
            Suspended, // La tiene el depurador.
        };
        ERunResult Execute(FGraphThread& Thread);
        void Report(int32 Node, FString Text);
        [[nodiscard]] FGraphFrame MakeFrame(int32 Event) const;
        // Los tres devuelven falso (ya registrado) si hay que abandonar la ejecución.
        bool CallFunction(const FGraphInstruction& Instruction, FGraphFrame& Frame);
        bool AccessProperty(const FGraphInstruction& Instruction, FGraphFrame& Frame);
        bool ScheduleDelay(const FGraphInstruction& Instruction, const FGraphFrame& Frame);
        void ResumeDelay(uint64 DelayId);

        FGraphProgramPtr Program;
        TWeakObjectPtr<UObject> Self;
        TArray<FGraphValue> Variables;
        std::map<uint64, FGraphFrame> Delays;
        uint64 LastDelayId = 0;
        int32 RunDepth = 0;
        bool bStopped = false;
    };
}
