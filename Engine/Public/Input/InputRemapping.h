// InputRemapping.h — cambiar una tecla pulsando la nueva (12D). Lógica pura: ni ventana ni voz.
//
//   Start   → dice qué hay que pulsar. Se espera a que se suelte todo: la tecla que lo pidió no vale.
//   Update  → una vez por fotograma. Devuelve qué ha pasado, con la frase para decirlo.
//
// Vale cualquier dispositivo: quien juega solo con el ratón puede poner en él lo que era del teclado.
//
// Si la tecla ya hace otra cosa se INTERCAMBIAN, y se dice. Rechazarla obligaría a buscar una tecla libre para
// hacer sitio, y dejar las dos con la misma haría que una de las acciones dejara de funcionar.
#pragma once

#include <functional>

#include "Input/InputConfig.h"

namespace Faro
{
    struct FRemapTarget
    {
        static constexpr int32 SameDevice = -1; // la primera ranura del dispositivo de la tecla nueva
        FName Context;
        FName Action;
        int32 Slot = 0;
    };

    enum class ERemapResult : uint8
    {
        None,      // sigue esperando
        Rejected,  // esa tecla no vale; sigue esperando otra
        Assigned,
        Cancelled, // también si se acaba el tiempo
    };

    struct FRemapEvent
    {
        ERemapResult Result = ERemapResult::None;
        FString Message;
    };

    // Qué hacer con una pulsación antes de mirar si sirve.
    enum class ERemapPress : uint8
    {
        Use,
        Ignore, // no es para el juego: un clic en la barra de título
        Cancel, // un clic en el botón Cancelar
    };

    // Botones, teclas y gatillos apretados. Las palancas no cuentan: una que no vuelve del todo al centro no se «suelta» nunca.
    [[nodiscard]] bool IsAnyButtonDown(const FInputState& State);
    // Control calla al lector, e Insertar y Bloq Mayús son sus teclas: quien lo usa las aprieta sin querer decirle nada al juego.
    [[nodiscard]] bool IsScreenReaderKey(FKey Key);

    class FInputRemapSession
    {
    public:
        // Segundos sin pulsar nada; cada intento lo reinicia. Largo a propósito: hay que oír la instrucción entera y llegar
        // a la tecla. Existe para que un cambio pedido sin querer no se quede esperando para siempre.
        static constexpr double Timeout = 60.0;

        FInputRemapSession(FInputMapper& InMapper, const FInputConfig& InConfig) : Mapper(InMapper), Config(InConfig) {}

        // Para el ratón, que no tiene una tecla de cancelar: la pantalla dice dónde ha caído el clic. Vacía = todo vale.
        std::function<ERemapPress(FKey Key)> Filter;

        // La instrucción para el jugador. Vacía si esa asignación no se puede cambiar.
        [[nodiscard]] FString Start(const FRemapTarget& InTarget, double Now);
        [[nodiscard]] FRemapEvent Update(const FInputState& State, double Now);
        void Cancel() { bActive = false; }
        [[nodiscard]] bool IsActive() const noexcept { return bActive; }

    private:
        [[nodiscard]] FRemapEvent Assign(FKey Key);
        [[nodiscard]] FRemapEvent Reject(FKey Key, const FString& Reason) const;

        FInputMapper& Mapper;
        const FInputConfig& Config;
        FRemapTarget Target;
        double Deadline = 0.0;
        bool bActive = false;
        bool bArmed = false; // ya se soltó todo
    };
}
