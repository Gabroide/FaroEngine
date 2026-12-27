// AnimSession.h — probar una máquina de estados dentro del editor, sin malla ni nivel (etapa 13B).
//
// Quien prueba hace de juego: pone la velocidad o «está en el aire» y la máquina decide, con el mismo código
// que en una partida (FAnimStateMachineInstance). El tiempo pasa con Tick: los saltos terminan y los avisos
// llegan en su momento, según lo que dura cada clip.
//
// Lo que ocurre se cuenta con palabras, así que la prueba se sigue igual sin ver el lienzo.
#pragma once

#include <map>
#include <memory>

#include "Animation/AnimStateMachine.h"

namespace Faro::Editor
{
    class FAnimSession
    {
    public:
        // Durations: segundos de cada clip; el que falte dura uno.
        void Start(const FAnimStateMachine& InMachine, std::map<FString, float> InDurations);
        void Stop();
        [[nodiscard]] bool IsRunning() const noexcept { return Machine != nullptr; }
        void Tick(float DeltaSeconds);

        [[nodiscard]] const TArray<FAnimParameter>& GetParameters() const { return Machine->Parameters; } // solo en marcha
        [[nodiscard]] float GetValue(FName Parameter) const { return Instance.GetValue(Parameter); }
        bool SetValue(FName Parameter, float Value) { return Instance.SetValue(Parameter, Value); }
        // Subir (1) o bajar (-1) un paso. En un sí o no: sí o no. Falso si ya estaba así.
        bool StepValue(FName Parameter, int32 Direction);
        [[nodiscard]] float GetStep(FName Parameter) const;
        [[nodiscard]] FString DescribeValue(FName Parameter) const; // «Velocidad: 150», «EnElAire: sí»

        [[nodiscard]] int32 GetStateId() const { return Instance.GetState() != nullptr ? Instance.GetState()->Id : 0; }
        [[nodiscard]] float GetPhase() const noexcept { return Phase; }
        [[nodiscard]] FString Describe() const; // «Andar, 60 %, y Correr, 40 %.»

        // Lo ocurrido desde la última vez. Con varios cambios de estado seguidos, el último.
        [[nodiscard]] FString TakeStateMessage() { return std::exchange(StateMessage, FString()); }
        [[nodiscard]] TArray<FAnimNotify> TakeNotifies() { return std::exchange(Notifies, {}); }

    private:
        [[nodiscard]] float GetDuration(const FString& Clip) const;

        std::shared_ptr<const FAnimStateMachine> Machine;
        FAnimStateMachineInstance Instance;
        std::map<FString, float> Durations;
        float Phase = 0.0f;
        FString StateMessage;
        TArray<FAnimNotify> Notifies;
    };
}
