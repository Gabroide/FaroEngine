// InputDevice.cpp — Raw Input, WM_CHAR y XInput.
#include "InputDevice.h"

#include <windows.h>
#include <Xinput.h>

#include <cmath>

#include "PlatformLog.h"
#include "PlatformTime.h"
#include "Window.h"

// XInput 1.4 viene con Windows 10/11: no hace falta redistribuir nada.
#pragma comment(lib, "xinput.lib")

namespace Faro
{
    namespace
    {
        // Página y usos HID genéricos de escritorio: ratón (2) y teclado (6).
        constexpr USHORT HidUsagePageGeneric = 0x01;
        constexpr USHORT HidUsageMouse = 0x02;
        constexpr USHORT HidUsageKeyboard = 0x06;

        // Tiempo entre sondeos de un hueco de mando vacío.
        constexpr double GamepadProbeInterval = 1.0;

        // Índice local (0..0x15) de una tecla de mando dentro de FGamepadSlot::Values.
        constexpr uint16 GamepadLocal(FKey Key) { return static_cast<uint16>(Key.Code - 0x0200); }

        float NormalizeThumb(SHORT Value)
        {
            // -32768..32767 a -1..1, simétrico.
            return Value < 0 ? static_cast<float>(Value) / 32768.0f : static_cast<float>(Value) / 32767.0f;
        }
    }

    FInputDevice::~FInputDevice()
    {
        Detach();
    }

    bool FInputDevice::Attach(FWindow& InWindow)
    {
        if (!AttachNative(InWindow.GetNativeHandle()))
        {
            return false;
        }
        Window = &InWindow;
        MessageHandle = Window->OnMessage.Add(
            [this](uint32 Message, uintptr_t WParam, intptr_t LParam) { HandleMessage(Message, WParam, LParam); });
        return true;
    }

    bool FInputDevice::AttachNative(void* NativeWindow)
    {
        Detach();
        HWND Hwnd = static_cast<HWND>(NativeWindow);

        // Sin RIDEV_NOLEGACY ni RIDEV_INPUTSINK: los mensajes clásicos siguen llegando (atajos
        // del sistema y de los lectores de pantalla intactos) y solo se recibe con foco.
        RAWINPUTDEVICE Devices[2] = {
            {HidUsagePageGeneric, HidUsageMouse, 0, Hwnd},
            {HidUsagePageGeneric, HidUsageKeyboard, 0, Hwnd},
        };
        if (!RegisterRawInputDevices(Devices, 2, sizeof(RAWINPUTDEVICE)))
        {
            FARO_LOG(LogPlatform, Error, "No se pudo registrar la entrada directa (Raw Input). Código de error {}.", GetLastError());
            return false;
        }

        AttachedHwnd = Hwnd;
        bHasFocus = GetForegroundWindow() == Hwnd || GetFocus() == Hwnd;
        // Primer sondeo inmediato de todos los mandos, para anunciar los ya conectados.
        for (FGamepadSlot& Slot : Gamepads)
        {
            Slot.NextProbeTime = 0.0;
        }
        return true;
    }

    void FInputDevice::Detach()
    {
        if (AttachedHwnd == nullptr)
        {
            return;
        }
        if (Window != nullptr)
        {
            Window->OnMessage.Remove(MessageHandle);
            MessageHandle.Reset();
        }
        // Quitar el registro: RIDEV_REMOVE exige hwndTarget nulo.
        RAWINPUTDEVICE Devices[2] = {
            {HidUsagePageGeneric, HidUsageMouse, RIDEV_REMOVE, nullptr},
            {HidUsagePageGeneric, HidUsageKeyboard, RIDEV_REMOVE, nullptr},
        };
        RegisterRawInputDevices(Devices, 2, sizeof(RAWINPUTDEVICE));
        Window = nullptr;
        AttachedHwnd = nullptr;
    }

    bool FInputDevice::IsGamepadConnected(int32 Index) const noexcept
    {
        return Index >= 0 && Index < MaxGamepads && Gamepads[static_cast<size_t>(Index)].bConnected;
    }

    void FInputDevice::HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam)
    {
        switch (Message)
        {
        case WM_INPUT:
            if (!bInSystemMenu)
            {
                HandleRawInput(LParam);
            }
            break;

        case WM_ENTERMENULOOP:
            // Con un menú de Windows abierto el bucle del juego no avanza, pero Raw Input sigue llegando: sin esto,
            // el Intro que elige una orden del menú pulsaría después algo en el juego. También se descarta lo de
            // este fotograma, que incluye la propia tecla que abrió el menú (Alt+Espacio).
            bInSystemMenu = true;
            State.EndFrame();
            State.ReleaseAll(FPlatformTime::Seconds());
            break;

        case WM_EXITMENULOOP:
            bInSystemMenu = false;
            break;

        case WM_CHAR:
        {
            // UTF-16: los caracteres fuera del plano básico llegan en dos mensajes (sustitutos).
            const wchar_t Unit = static_cast<wchar_t>(WParam);
            const wchar_t High = PendingHighSurrogate;
            PendingHighSurrogate = 0;
            if (Unit >= 0xD800 && Unit <= 0xDBFF)
            {
                PendingHighSurrogate = Unit; // un sustituto alto anterior sin pareja se descarta
                break;
            }
            // Caracteres de control (Tab, Intro, Retroceso, Escape...): son teclas de navegación
            // o edición y se leen como teclas, no como texto.
            if (Unit < 0x20 || Unit == 0x7F)
            {
                break;
            }
            std::wstring Wide;
            if (Unit >= 0xDC00 && Unit <= 0xDFFF)
            {
                if (High == 0)
                {
                    break; // sustituto bajo huérfano: no es texto válido
                }
                Wide.push_back(High);
            }
            Wide.push_back(Unit);
            State.AppendText(FString::FromWide(Wide).View());
            break;
        }

        case WM_MOUSEMOVE:
            State.SetMousePosition(FVector2(static_cast<float>(static_cast<int16>(LOWORD(LParam))),
                                            static_cast<float>(static_cast<int16>(HIWORD(LParam)))));
            break;

        case WM_KILLFOCUS:
            SetFocus(false);
            break;

        case WM_SETFOCUS:
            SetFocus(true);
            break;

        default:
            break;
        }
    }

    void FInputDevice::SetFocus(bool bFocused)
    {
        if (bFocused == bHasFocus)
        {
            return;
        }
        bHasFocus = bFocused;
        if (!bFocused)
        {
            State.ReleaseAll(FPlatformTime::Seconds());
            PendingHighSurrogate = 0;
        }
        OnFocusChanged.Broadcast(bFocused);
    }

    void FInputDevice::HandleRawInput(intptr_t LParam)
    {
        RAWINPUT Raw{};
        UINT Size = sizeof(Raw);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(LParam), RID_INPUT, &Raw, &Size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1))
        {
            return;
        }
        const double Now = FPlatformTime::Seconds();

        if (Raw.header.dwType == RIM_TYPEKEYBOARD)
        {
            const RAWKEYBOARD& Keyboard = Raw.data.keyboard;
            UINT VirtualKey = Keyboard.VKey;
            if (VirtualKey == 0 || VirtualKey >= 0xFF)
            {
                return; // parte de una secuencia de escape (por ejemplo, Pausa): sin tecla propia
            }
            const bool bDown = (Keyboard.Flags & RI_KEY_BREAK) == 0;
            const bool bExtended = (Keyboard.Flags & RI_KEY_E0) != 0;

            // Teclas con versión izquierda y derecha: se guarda la concreta y la genérica
            // (Mayúsculas = cualquiera de las dos), para poder asignar una u otra.
            UINT Specific = 0;
            switch (VirtualKey)
            {
            case VK_SHIFT:
                Specific = MapVirtualKeyW(Keyboard.MakeCode, MAPVK_VSC_TO_VK_EX);
                break;
            case VK_CONTROL:
                Specific = bExtended ? VK_RCONTROL : VK_LCONTROL;
                break;
            case VK_MENU:
                Specific = bExtended ? VK_RMENU : VK_LMENU;
                break;
            default:
                break;
            }
            if (Specific != 0)
            {
                State.SetButton(FKey(static_cast<uint16>(Specific)), bDown, Now);
                const auto Either = [this](UINT Left, UINT Right) {
                    return State.IsDown(FKey(static_cast<uint16>(Left))) || State.IsDown(FKey(static_cast<uint16>(Right)));
                };
                const bool bGenericDown = VirtualKey == VK_SHIFT     ? Either(VK_LSHIFT, VK_RSHIFT)
                                        : VirtualKey == VK_CONTROL ? Either(VK_LCONTROL, VK_RCONTROL)
                                                                   : Either(VK_LMENU, VK_RMENU);
                State.SetButton(FKey(static_cast<uint16>(VirtualKey)), bGenericDown, Now);
            }
            else
            {
                State.SetButton(FKey(static_cast<uint16>(VirtualKey)), bDown, Now);
            }
            return;
        }

        if (Raw.header.dwType == RIM_TYPEMOUSE)
        {
            const RAWMOUSE& Mouse = Raw.data.mouse;
            if ((Mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0)
            {
                // Escritorio remoto y algunas tabletas envían posiciones absolutas (0..65535):
                // se convierten a un desplazamiento en píxeles respecto a la anterior.
                const bool bVirtualDesktop = (Mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
                const int Width = GetSystemMetrics(bVirtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
                const int Height = GetSystemMetrics(bVirtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
                const LONG X = MulDiv(Mouse.lLastX, Width, 65535);
                const LONG Y = MulDiv(Mouse.lLastY, Height, 65535);
                if (LastAbsoluteX >= 0)
                {
                    State.AddRelative(EKeys::MouseX, static_cast<float>(X - LastAbsoluteX));
                    State.AddRelative(EKeys::MouseY, static_cast<float>(Y - LastAbsoluteY));
                }
                LastAbsoluteX = static_cast<int32>(X);
                LastAbsoluteY = static_cast<int32>(Y);
            }
            else
            {
                State.AddRelative(EKeys::MouseX, static_cast<float>(Mouse.lLastX));
                State.AddRelative(EKeys::MouseY, static_cast<float>(Mouse.lLastY));
            }

            struct FButtonFlags
            {
                USHORT Down;
                USHORT Up;
                FKey Key;
            };
            static constexpr FButtonFlags Buttons[] = {
                {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, EKeys::MouseLeft},
                {RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, EKeys::MouseRight},
                {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, EKeys::MouseMiddle},
                {RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, EKeys::MouseX1},
                {RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, EKeys::MouseX2},
            };
            for (const FButtonFlags& Button : Buttons)
            {
                if ((Mouse.usButtonFlags & Button.Down) != 0)
                {
                    State.SetButton(Button.Key, true, Now);
                }
                if ((Mouse.usButtonFlags & Button.Up) != 0)
                {
                    State.SetButton(Button.Key, false, Now);
                }
            }
            if ((Mouse.usButtonFlags & RI_MOUSE_WHEEL) != 0)
            {
                const float Notches = static_cast<float>(static_cast<SHORT>(Mouse.usButtonData)) / WHEEL_DELTA;
                State.AddRelative(EKeys::MouseWheelAxis, Notches);
                if (Notches != 0.0f)
                {
                    State.SetButton(Notches > 0.0f ? EKeys::MouseWheelUp : EKeys::MouseWheelDown, true, Now);
                }
            }
        }
    }

    void FInputDevice::Poll()
    {
        const double Now = FPlatformTime::Seconds();
        for (int32 Index = 0; Index < MaxGamepads; ++Index)
        {
            PollGamepad(Index, Now);
        }

        // Estado combinado: un jugador con varios mandos (por ejemplo, un mando adaptado y uno
        // estándar, como en el "modo copiloto" de Xbox) controla con cualquiera de ellos. Para
        // cada eje gana el de mayor magnitud; un botón está pulsado si lo está en alguno.
        for (uint16 Local = 0; Local < 0x16; ++Local)
        {
            const FKey Key(static_cast<uint16>(0x0200 + Local));
            float Combined = 0.0f;
            for (const FGamepadSlot& Slot : Gamepads)
            {
                if (std::fabs(Slot.Values[Local]) > std::fabs(Combined))
                {
                    Combined = Slot.Values[Local];
                }
            }
            if (Key.IsAxis())
            {
                State.SetAxis(Key, Combined);
            }
            else
            {
                State.SetButton(Key, Combined != 0.0f, Now);
            }
        }
    }

    void FInputDevice::PollGamepad(int32 Index, double Now)
    {
        FGamepadSlot& Slot = Gamepads[static_cast<size_t>(Index)];
        if (!Slot.bConnected && Now < Slot.NextProbeTime)
        {
            return;
        }

        XINPUT_STATE XState{};
        const DWORD Result = XInputGetState(static_cast<DWORD>(Index), &XState);
        const bool bConnected = Result == ERROR_SUCCESS;
        if (bConnected != Slot.bConnected)
        {
            Slot.bConnected = bConnected;
            FARO_LOG(LogPlatform, Log, "Mando {} {}.", Index + 1, bConnected ? "conectado" : "desconectado");
            if (!bConnected)
            {
                ClearGamepad(Index);
            }
            OnGamepadConnectionChanged.Broadcast(Index, bConnected);
        }
        if (!bConnected)
        {
            Slot.NextProbeTime = Now + GamepadProbeInterval;
            return;
        }
        if (!bHasFocus)
        {
            ClearGamepad(Index);
            return;
        }
        if (XState.dwPacketNumber == Slot.LastPacket && Slot.LastPacket != 0)
        {
            return; // sin cambios desde la última lectura
        }
        Slot.LastPacket = XState.dwPacketNumber;

        const XINPUT_GAMEPAD& Pad = XState.Gamepad;
        for (uint16 Bit = 0; Bit < 16; ++Bit)
        {
            if (Bit == 10 || Bit == 11)
            {
                continue; // bits sin botón en XInput
            }
            Slot.Values[Bit] = (Pad.wButtons & (1u << Bit)) != 0 ? 1.0f : 0.0f;
        }
        // Sin zona muerta aquí: la decide cada asignación (modificador DeadZone) y, por tanto,
        // el jugador, que puede necesitar una mayor por temblor o una menor por poca fuerza.
        Slot.Values[GamepadLocal(EKeys::GamepadLeftTrigger)] = static_cast<float>(Pad.bLeftTrigger) / 255.0f;
        Slot.Values[GamepadLocal(EKeys::GamepadRightTrigger)] = static_cast<float>(Pad.bRightTrigger) / 255.0f;
        Slot.Values[GamepadLocal(EKeys::GamepadLeftX)] = NormalizeThumb(Pad.sThumbLX);
        Slot.Values[GamepadLocal(EKeys::GamepadLeftY)] = NormalizeThumb(Pad.sThumbLY);
        Slot.Values[GamepadLocal(EKeys::GamepadRightX)] = NormalizeThumb(Pad.sThumbRX);
        Slot.Values[GamepadLocal(EKeys::GamepadRightY)] = NormalizeThumb(Pad.sThumbRY);
    }

    void FInputDevice::ClearGamepad(int32 Index)
    {
        FGamepadSlot& Slot = Gamepads[static_cast<size_t>(Index)];
        Slot.Values.fill(0.0f);
        Slot.LastPacket = 0;
    }
}
