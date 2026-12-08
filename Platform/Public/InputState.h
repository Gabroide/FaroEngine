// InputState.h — fotografía del estado de todos los dispositivos de entrada.
//
// Es lógica pura, sin Win32: FInputDevice la rellena con los mensajes de la ventana y XInput,
// y las pruebas la rellenan a mano para simular cualquier combinación de teclado, ratón y mando.
//
// Además del valor actual de cada tecla, guarda las pulsaciones y liberaciones ocurridas
// durante el fotograma. Sin eso, una pulsación muy breve (bajada y subida entre dos
// fotogramas, típica de un conmutador de accesibilidad o de un pulsador) se perdería.
#pragma once

#include <array>
#include <vector>

#include "InputKeys.h"
#include "Math/Vector2.h"
#include "String/FaroString.h"

namespace Faro
{
    struct FKeyEvent
    {
        FKey Key;
        bool bPressed = true; // false = liberada
        double Time = 0.0;    // segundos (FPlatformTime::Seconds o el reloj que use quien la rellene)
        FVector2 MousePosition; // posición del ratón en el momento del evento (para el doble clic)
    };

    class FInputState
    {
    public:
        FInputState() { Values.fill(0.0f); }

        // Valor actual: botones 0 o 1; ejes normalizados; ejes relativos, lo acumulado en el fotograma.
        [[nodiscard]] float GetValue(FKey Key) const noexcept { return Key.IsValid() ? Values[Key.Code] : 0.0f; }
        [[nodiscard]] bool IsDown(FKey Key) const noexcept { return GetValue(Key) != 0.0f; }
        // Pulsada en este fotograma (aunque ya se haya soltado).
        [[nodiscard]] bool WasPressed(FKey Key) const noexcept;

        // Botón pulsado o soltado. Ignora las repeticiones automáticas del sistema: la
        // repetición la decide el motor con las opciones de accesibilidad del jugador.
        void SetButton(FKey Key, bool bDown, double Time);
        // Eje absoluto (palancas, gatillos).
        void SetAxis(FKey Key, float Value);
        // Eje relativo (ratón, rueda): se acumula hasta EndFrame.
        void AddRelative(FKey Key, float Delta);

        void SetMousePosition(FVector2 Position) noexcept { MousePosition = Position; }
        [[nodiscard]] FVector2 GetMousePosition() const noexcept { return MousePosition; }

        // Texto escrito (WM_CHAR) durante el fotograma, en UTF-8. Respeta la distribución de
        // teclado, las teclas muertas y los editores de métodos de entrada (IME).
        void AppendText(std::string_view Utf8) { TypedText.Append(Utf8); }
        [[nodiscard]] const FString& GetTypedText() const noexcept { return TypedText; }

        // Eventos de botón del fotograma, en orden.
        [[nodiscard]] const std::vector<FKeyEvent>& GetEvents() const noexcept { return Events; }

        // Suelta todo (al perder el foco: evita teclas "atascadas" que nunca recibirán su subida).
        void ReleaseAll(double Time);

        // Cierra el fotograma: borra eventos, texto y ejes relativos.
        void EndFrame();

    private:
        std::array<float, KeyCodeCount> Values{};
        std::vector<FKeyEvent> Events;
        FVector2 MousePosition;
        FString TypedText;
    };
}
