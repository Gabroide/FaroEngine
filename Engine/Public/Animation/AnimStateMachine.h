// AnimStateMachine.h — qué animación suena en cada momento (etapa 13B). Lógica pura, sin malla ni mundo.
//
// Una máquina de estados son DATOS: estados (qué suena), transiciones (cuándo se cambia) y avisos (qué pasa
// en un instante de un clip, como apoyar el pie). FAnimStateMachineInstance la ejecuta para UN personaje:
// cien personajes comparten los datos y cada uno tiene su estado.
//
// El juego no dice «reproduce Andar»: dice «voy a 150 cm/s», y la máquina decide. Así quien anima puede
// cambiar el resultado en el editor sin tocar el código del movimiento.
//
//  - Un estado con UNA muestra reproduce ese clip. Con varias es un blend space 1D: cada muestra está en un
//    valor de un parámetro (Andar en 150, Correr en 420) y se mezclan las dos vecinas del valor actual.
//  - Las transiciones se miran en su orden: gana la primera que se cumple. Todas sus condiciones deben
//    cumplirse; para un «o» se ponen dos transiciones entre los mismos estados.
//
// ACCESIBILIDAD: todo se sabe contar con palabras (Describe…). Es lo que leen el árbol, el lienzo y los
// anuncios de la prueba del editor: una máquina de estados se entiende sin ver el dibujo.
#pragma once

#include <map>
#include <memory>
#include <span>
#include <vector>

#include "Assets/AssetMesh.h"
#include "Containers/Array.h"
#include "Guid.h"
#include "Json/Json.h"
#include "Math/Vector2.h"
#include "String/Name.h"
#include "String/Text.h"

namespace Faro
{
    // Los que rellena solo UAnimationComponent a partir del movimiento, si la máquina los tiene.
    namespace AnimParameters
    {
        inline constexpr const char* Speed = "Velocidad";                 // horizontal, cm/s
        inline constexpr const char* VerticalSpeed = "VelocidadVertical"; // cm/s, positiva al subir
        inline constexpr const char* InAir = "EnElAire";
        inline constexpr const char* Crouched = "Agachado";
    }

    // Un sí o no se guarda como 1 o 0: así un solo mapa de valores sirve para los dos.
    struct FAnimParameter
    {
        FName Name;
        bool bFlag = false; // sí o no; si no, un número
        float Default = 0.0f;
        friend bool operator==(const FAnimParameter&, const FAnimParameter&) = default;
    };

    struct FAnimSample
    {
        FString Clip;
        float Position = 0.0f; // valor del parámetro en el que solo suena este clip
        friend bool operator==(const FAnimSample&, const FAnimSample&) = default;
    };

    struct FAnimState
    {
        int32 Id = 0; // no se reutiliza ni se comparte con las transiciones
        FString Name;
        TArray<FAnimSample> Samples; // se ordenan por posición al leer y al editar
        FName Parameter;             // el que recorre las muestras y, con bMatchRate, marca el ritmo
        float PlayRate = 1.0f;
        bool bLoop = true;
        // El paso se acelera o se frena con el parámetro (valor / posición de la muestra): los pies no patinan.
        bool bMatchRate = false;
        // Un adorno, como respirar: se queda quieto para quien pide menos movimiento.
        bool bDecorative = false;
        FVector2 Position; // en el lienzo del editor; el juego no la mira
        friend bool operator==(const FAnimState&, const FAnimState&) = default;
    };

    enum class EAnimCompare : uint8
    {
        Greater,
        Less,
        IsTrue,
        IsFalse,
    };

    struct FAnimCondition
    {
        FName Parameter;
        EAnimCompare Compare = EAnimCompare::Greater;
        float Value = 0.0f; // solo Greater y Less
        friend bool operator==(const FAnimCondition&, const FAnimCondition&) = default;
    };

    struct FAnimTransition
    {
        int32 Id = 0;
        int32 From = 0;
        int32 To = 0;
        TArray<FAnimCondition> Conditions;
        bool bWhenFinished = false; // además, el clip (sin bucle) ha llegado al final
        float Duration = 0.2f;      // segundos de fundido
        // El clip nuevo empieza en la misma fase que el viejo: de andar a correr sigue el mismo pie.
        bool bKeepPhase = false;
        friend bool operator==(const FAnimTransition&, const FAnimTransition&) = default;
    };

    // Algo que pasa en un instante de un clip. Va con el clip y no con el estado: el pie se apoya en el mismo
    // sitio de «Andar» lo use quien lo use.
    struct FAnimNotify
    {
        int32 Id = 0;
        FName Name;         // el evento del grafo del actor que se llama igual se ejecuta solo
        FString Clip;
        float Phase = 0.0f; // 0 = principio del clip, 1 = final
        FString Sound;      // sonido o Sound Cue; vacío = ninguno
        float Volume = 1.0f;
        FString Subtitle;   // lo que se oye, por escrito, para quien no lo oye
        friend bool operator==(const FAnimNotify&, const FAnimNotify&) = default;
    };

    struct FAnimStateMachine
    {
        FString MeshPath; // de qué malla son los clips: el editor los ofrece en una lista
        int32 EntryState = 0;
        TArray<FAnimParameter> Parameters;
        TArray<FAnimState> States;
        TArray<FAnimTransition> Transitions; // en orden de prioridad
        TArray<FAnimNotify> Notifies;
        int32 LastId = 0;

        [[nodiscard]] const FAnimState* FindState(int32 Id) const noexcept;
        [[nodiscard]] FAnimState* FindState(int32 Id) noexcept;
        [[nodiscard]] const FAnimState* FindStateByName(std::string_view Name) const noexcept;
        [[nodiscard]] const FAnimTransition* FindTransition(int32 Id) const noexcept;
        [[nodiscard]] FAnimTransition* FindTransition(int32 Id) noexcept;
        [[nodiscard]] const FAnimNotify* FindNotify(int32 Id) const noexcept;
        [[nodiscard]] FAnimNotify* FindNotify(int32 Id) noexcept;
        [[nodiscard]] const FAnimParameter* FindParameter(FName Name) const noexcept;
        // Con los cuatro parámetros del movimiento y ningún estado.
        [[nodiscard]] static FAnimStateMachine MakeEmpty();
        // Reposo, Andar (que se mezcla con correr según la velocidad), Correr y Saltar, para Personaje.gltf.
        // Es la del personaje del Runtime y el ejemplo del que se puede partir en el editor.
        // StepSound: lo que suena al apoyar cada pie; vacío = solo avisa.
        [[nodiscard]] static FAnimStateMachine MakeCharacterSample(const FString& StepSound = FString());
        friend bool operator==(const FAnimStateMachine&, const FAnimStateMachine&) = default;
    };

    // --- Con palabras ---------------------------------------------------------------------------
    // «0,25»: con coma y sin ceros de más.
    [[nodiscard]] FString FormatAnimNumber(float Value);
    // «Velocidad mayor que 10», «EnElAire es sí»
    [[nodiscard]] FString DescribeAnimCondition(const FAnimCondition& Condition);
    // «si Velocidad es mayor que 10 y EnElAire es no», «cuando termina el clip», «siempre»
    [[nodiscard]] FString DescribeAnimConditions(const FAnimTransition& Transition);
    // «De Andar a Correr, si…, fundido de 0,2 segundos.»
    [[nodiscard]] FString DescribeAnimTransition(const FAnimStateMachine& Machine, const FAnimTransition& Transition);
    // «Reproduce Reposo, en bucle.» o «Mezcla según Velocidad: Andar en 150, Correr en 420.»
    [[nodiscard]] FString DescribeAnimState(const FAnimStateMachine& Machine, const FAnimState& State);
    // «Paso, en el 25 % de Andar, suena /Game/Paso.»
    [[nodiscard]] FString DescribeAnimNotify(const FAnimNotify& Notify);

    // --- Comprobación ---------------------------------------------------------------------------
    struct FAnimProblem
    {
        int32 Item = 0; // estado, transición o aviso; 0 = la máquina entera
        bool bError = true;
        FString Message;
    };
    // Clips: los de la malla; vacío = no se sabe, y no se comprueban los nombres.
    [[nodiscard]] TArray<FAnimProblem> CheckAnimStateMachine(const FAnimStateMachine& Machine, const TArray<FString>& Clips = {});

    // --- Disco (JSON, como las interfaces) --------------------------------------------------------
    [[nodiscard]] std::vector<uint8> WriteAnimPayload(const FAnimStateMachine& Machine);
    // Out no cambia si falla.
    bool ReadAnimPayload(std::span<const uint8> Bytes, FAnimStateMachine& Out, FString& OutError);

    // Lee una máquina de los assets, vengan del registro o de lo cocinado. Nulo, y el motivo, si no se puede.
    [[nodiscard]] std::shared_ptr<const FAnimStateMachine> LoadAnimStateMachine(const FGuid& Id, const FAssetLoader& Loader, FString& OutError);

    // --- Ejecución ------------------------------------------------------------------------------
    // Qué debe sonar ahora. B vacío = solo A.
    struct FAnimBlend
    {
        FString A;
        FString B;
        float Weight = 0.0f;
        float Rate = 1.0f;
    };
    // La mezcla de un estado para un valor de su parámetro.
    [[nodiscard]] FAnimBlend EvaluateAnimState(const FAnimState& State, float Value);

    // ¿Pasa la reproducción por Phase al ir de Start a End? End puede pasar de 1: es la vuelta del bucle.
    // El principio cuenta y el final no, para que dos fotogramas seguidos no avisen dos veces.
    [[nodiscard]] bool CrossesAnimPhase(float Start, float End, float Phase, bool bLoop) noexcept;

    class FAnimStateMachineInstance
    {
    public:
        // Empieza en el estado inicial, con los parámetros en su valor inicial.
        void SetMachine(std::shared_ptr<const FAnimStateMachine> InMachine);
        [[nodiscard]] const FAnimStateMachine* GetMachine() const noexcept { return Machine.get(); }
        void Restart();

        // Falso si la máquina no tiene ese parámetro.
        bool SetValue(FName Parameter, float Value);
        [[nodiscard]] float GetValue(FName Parameter) const;

        // Cambia de estado como mucho una vez por llamada: dos transiciones que se devuelven la pelota no
        // cuelgan el juego. Devuelve la transición seguida, o nullptr.
        // bFinished: el clip del estado actual ha llegado al final. bSmooth: el valor del blend space se
        // persigue en vez de saltar (sin ello, frenar en seco cambia la pose de golpe).
        const FAnimTransition* Update(float DeltaSeconds, bool bFinished, bool bSmooth = true);
        // La primera transición que se cumpliría ahora.
        [[nodiscard]] const FAnimTransition* FindReadyTransition(bool bFinished) const;

        [[nodiscard]] const FAnimState* GetState() const noexcept { return Machine != nullptr ? Machine->FindState(StateId) : nullptr; }
        [[nodiscard]] FAnimBlend GetBlend() const;
        [[nodiscard]] float GetTimeInState() const noexcept { return TimeInState; }

    private:
        std::shared_ptr<const FAnimStateMachine> Machine;
        std::map<FName, float> Values;
        int32 StateId = 0;
        float BlendValue = 0.0f;
        float TimeInState = 0.0f;
    };
}
