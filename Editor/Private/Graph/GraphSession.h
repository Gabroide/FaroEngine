// GraphSession.h — probar un grafo dentro del editor y depurarlo (etapa 11D). Sin ventanas.
//
// El editor aún no sabe jugar el nivel, así que la prueba tiene su propio mundo: un actor con el grafo y un
// visitante que hace de «el otro actor» en las zonas y los choques. El nivel abierto no se toca.
//
// Los eventos se lanzan a mano. El tiempo pasa con Tick (las esperas cuentan), y se detiene en cada pausa.
//
// Nadie avisa a nadie desde dentro de una ejecución: tras cada orden y cada Tick, TakeReport dice lo que ha
// pasado. Así el panel nunca cambia nada mientras el grafo está a medias.
#pragma once

#include <memory>
#include <set>

#include "Delegate.h"
#include "Graph/GraphClass.h"
#include "Graph/GraphDebugger.h"

namespace Faro::Editor
{
    // Algo con nombre y su valor, para la lista de variables.
    struct FGraphWatchRow
    {
        FString Name;
        FString Value;
        friend bool operator==(const FGraphWatchRow&, const FGraphWatchRow&) = default;
    };

    class FGraphSession
    {
    public:
        FGraphSession() = default;
        ~FGraphSession() { Stop(); }
        FGraphSession(const FGraphSession&) = delete;
        FGraphSession& operator=(const FGraphSession&) = delete;

        // --- Puntos de ruptura --------------------------------------------------------------------
        // Valen también sin la prueba en marcha. Falso si el nodo solo calcula un valor: ahí no se para.
        bool ToggleBreakpoint(const Scripting::FGraph& Graph, int32 Node);
        [[nodiscard]] const std::set<int32>& GetBreakpoints() const noexcept { return Breakpoints; }
        void ClearBreakpoints();

        // --- Prueba -------------------------------------------------------------------------------
        // El grafo tiene que compilar. Lanza el evento «Al empezar a jugar», si lo hay.
        bool Start(const Scripting::FGraph& Graph, FString& OutError);
        void Stop();
        [[nodiscard]] bool IsRunning() const noexcept { return World != nullptr; }
        [[nodiscard]] bool IsPaused() const;
        [[nodiscard]] int32 GetPausedNode() const;
        // ¿Es Graph el que se está probando? Mover nodos no lo cambia.
        [[nodiscard]] bool IsCurrent(const Scripting::FGraph& Graph) const;

        // Los que se pueden lanzar: todos menos el de empezar y el de cada fotograma, que van solos.
        [[nodiscard]] TArray<FName> GetEvents() const;
        // Con el visitante como el otro actor y valores de serie en lo demás. Falso en pausa.
        bool Launch(FName Event);
        // Con los datos que se le den, como si lo lanzara el juego: de Arguments toma los que pida el evento.
        bool RunEvent(FName Event, std::span<const Scripting::FGraphValue> Arguments);
        bool Continue();
        bool StepOver();
        void Tick(float DeltaSeconds);

        // --- Resultado ----------------------------------------------------------------------------
        struct FReport
        {
            bool bPaused = false;   // se ha detenido en un nodo desde la última vez
            bool bFinished = false; // ha terminado el evento, o lo que seguía a una espera
            FName Event;            // el que ha terminado; vacío si era una espera
            int32 NumDelays = 0;    // esperas que siguen pendientes
            TArray<FGraphWatchRow> Changes;
            TArray<Scripting::FGraphRuntimeError> Errors;
        };
        [[nodiscard]] FReport TakeReport();
        [[nodiscard]] bool HasReport() const noexcept { return Report.bPaused || Report.bFinished || !Report.Errors.empty(); }
        // En pausa, lo que va a usar el nodo; siempre, las variables y las propiedades del actor.
        [[nodiscard]] TArray<FGraphWatchRow> GetPausedValues(const Scripting::FGraph& Graph) const;
        [[nodiscard]] TArray<FGraphWatchRow> GetVariables() const;
        [[nodiscard]] AActor* GetActor() const { return Actor.Get(); }

    private:
        // Qué ha cambiado desde la última vez que se miró.
        [[nodiscard]] TArray<FGraphWatchRow> TakeChanges();
        void FinishIfDone();

        std::set<int32> Breakpoints;
        UWorld* World = nullptr;
        TWeakObjectPtr<AActor> Actor;
        TWeakObjectPtr<AActor> Visitor;
        std::shared_ptr<Scripting::FGraphInstance> Instance;
        Scripting::FGraph Tested;
        TArray<uint8> TestedBytes; // para saber si el grafo ha cambiado
        TArray<FGraphWatchRow> Known;
        FName Current; // evento en curso
        bool bBusy = false;
        FDelegateHandle PausedHandle;
        FReport Report;
    };
}
