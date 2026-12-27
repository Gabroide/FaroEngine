// InputDevice.h — lee teclado, ratón y mandos y rellena un FInputState.
//
//  - Teclado y ratón por Raw Input (WM_INPUT): da el movimiento relativo real del ratón (sin
//    aceleración ni límite de pantalla, lo que necesita una cámara) y distingue Mayúsculas o
//    Control izquierda y derecha. Se registra SIN RIDEV_NOLEGACY: los mensajes clásicos
//    (WM_KEYDOWN, WM_CHAR) siguen llegando, de modo que F11, Alt+F4, los menús de la ventana y
//    los atajos de los lectores de pantalla funcionan igual que en cualquier aplicación.
//  - Texto por WM_CHAR: respeta distribución, teclas muertas e IME (escribir "ñ" o "á").
//  - Posición absoluta del ratón por WM_MOUSEMOVE (en píxeles del área de cliente).
//  - Mandos XInput (hasta 4) con conexión en caliente. Consultar un mando desconectado es
//    lento, así que los huecos vacíos se revisan solo una vez por segundo.
//
// Al perder el foco se sueltan todas las teclas: si no, una tecla pulsada al cambiar de
// ventana (Alt+Tab, o el lector de pantalla tomando el control) se quedaría "atascada".
// Tampoco se lee el mando sin foco: el jugador puede estar usando otra aplicación.
#pragma once

#include <array>

#include "Delegate.h"
#include "InputState.h"

namespace Faro
{
    class FWindow;

    class FInputDevice
    {
    public:
        static constexpr int32 MaxGamepads = 4;

        FInputDevice() = default;
        ~FInputDevice();

        FInputDevice(const FInputDevice&) = delete;
        FInputDevice& operator=(const FInputDevice&) = delete;

        // Empieza a escuchar los mensajes de la ventana y registra Raw Input para ella.
        bool Attach(FWindow& Window);
        // Con una ventana que no es una FWindow, como la vista de juego del editor (14B): quien la tiene pasa sus mensajes
        // a HandleMessage. Puede ser una ventana hija.
        bool AttachNative(void* Hwnd);
        void HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam);
        void Detach();

        // Lee los mandos. Llamar una vez por fotograma, después de procesar los mensajes.
        void Poll();
        // Cierra el fotograma del estado (eventos, texto y ejes relativos a cero).
        void EndFrame() { State.EndFrame(); }

        [[nodiscard]] const FInputState& GetState() const noexcept { return State; }
        [[nodiscard]] FInputState& GetState() noexcept { return State; }
        [[nodiscard]] bool IsGamepadConnected(int32 Index) const noexcept;
        [[nodiscard]] bool HasFocus() const noexcept { return bHasFocus; }

        // Índice del mando y si se ha conectado (true) o desconectado (false).
        TMulticastDelegate<int32, bool> OnGamepadConnectionChanged;
        // La ventana gana (true) o pierde (false) el foco. Ya se han soltado todas las teclas.
        TMulticastDelegate<bool> OnFocusChanged;

    private:
        void HandleRawInput(intptr_t LParam);
        void PollGamepad(int32 Index, double Now);
        void ClearGamepad(int32 Index);
        void SetFocus(bool bFocused);

        struct FGamepadSlot
        {
            bool bConnected = false;
            double NextProbeTime = 0.0;
            uint32 LastPacket = 0;
            // Valores propios del mando; en el estado se combinan los de todos los mandos.
            std::array<float, 0x16> Values{};
        };

        FInputState State;
        FWindow* Window = nullptr; // nulo si es una ventana ajena
        void* AttachedHwnd = nullptr;
        FDelegateHandle MessageHandle;
        std::array<FGamepadSlot, MaxGamepads> Gamepads{};
        bool bHasFocus = true;
        // Hay un menú de Windows abierto (el de sistema): sus teclas y clics no son del juego.
        bool bInSystemMenu = false;
        // Primera mitad de un carácter UTF-16 fuera del plano básico (emoji...), a la espera de
        // la segunda, que llega en el siguiente WM_CHAR.
        wchar_t PendingHighSurrogate = 0;
        // Última posición absoluta (escritorio remoto) para convertirla en desplazamiento.
        int32 LastAbsoluteX = -1;
        int32 LastAbsoluteY = -1;
    };
}
