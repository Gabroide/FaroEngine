// InputKeys.cpp — nombres estables y legibles de las teclas.
//
// No se usa GetKeyNameTextW para el nombre estable: depende de la distribución de teclado y
// del idioma del sistema, y un remapeo guardado dejaría de encontrarse al cambiarlos.
#include "InputKeys.h"

#include <array>
#include <charconv>

namespace Faro
{
    namespace
    {
        struct FKeyNameEntry
        {
            uint16 Code;
            std::string_view Name;
            std::string_view DisplayName;
        };

        // Teclas sin una regla general (letras, dígitos, F1..F24 y teclado numérico se generan).
        constexpr std::array KeyNames = {
            FKeyNameEntry{0x08, "BackSpace", "Retroceso"},
            FKeyNameEntry{0x09, "Tab", "Tabulador"},
            FKeyNameEntry{0x0D, "Enter", "Intro"},
            FKeyNameEntry{0x10, "Shift", "Mayúsculas"},
            FKeyNameEntry{0x11, "Control", "Control"},
            FKeyNameEntry{0x12, "Alt", "Alt"},
            FKeyNameEntry{0x13, "Pause", "Pausa"},
            FKeyNameEntry{0x14, "CapsLock", "Bloqueo de mayúsculas"},
            FKeyNameEntry{0x1B, "Escape", "Escape"},
            FKeyNameEntry{0x20, "SpaceBar", "Barra espaciadora"},
            FKeyNameEntry{0x21, "PageUp", "Retroceder página"},
            FKeyNameEntry{0x22, "PageDown", "Avanzar página"},
            FKeyNameEntry{0x23, "End", "Fin"},
            FKeyNameEntry{0x24, "Home", "Inicio"},
            FKeyNameEntry{0x25, "Left", "Flecha izquierda"},
            FKeyNameEntry{0x26, "Up", "Flecha arriba"},
            FKeyNameEntry{0x27, "Right", "Flecha derecha"},
            FKeyNameEntry{0x28, "Down", "Flecha abajo"},
            FKeyNameEntry{0x2C, "PrintScreen", "Imprimir pantalla"},
            FKeyNameEntry{0x2D, "Insert", "Insertar"},
            FKeyNameEntry{0x2E, "Delete", "Suprimir"},
            FKeyNameEntry{0x5B, "LeftWindows", "Windows izquierda"},
            FKeyNameEntry{0x5C, "RightWindows", "Windows derecha"},
            FKeyNameEntry{0x5D, "Menu", "Tecla de menú contextual"},
            FKeyNameEntry{0x6A, "NumpadMultiply", "Multiplicar del teclado numérico"},
            FKeyNameEntry{0x6B, "NumpadAdd", "Sumar del teclado numérico"},
            FKeyNameEntry{0x6D, "NumpadSubtract", "Restar del teclado numérico"},
            FKeyNameEntry{0x6E, "NumpadDecimal", "Decimal del teclado numérico"},
            FKeyNameEntry{0x6F, "NumpadDivide", "Dividir del teclado numérico"},
            FKeyNameEntry{0x90, "NumLock", "Bloqueo numérico"},
            FKeyNameEntry{0x91, "ScrollLock", "Bloqueo de desplazamiento"},
            FKeyNameEntry{0xA0, "LeftShift", "Mayúsculas izquierda"},
            FKeyNameEntry{0xA1, "RightShift", "Mayúsculas derecha"},
            FKeyNameEntry{0xA2, "LeftControl", "Control izquierda"},
            FKeyNameEntry{0xA3, "RightControl", "Control derecha"},
            FKeyNameEntry{0xA4, "LeftAlt", "Alt izquierda"},
            FKeyNameEntry{0xA5, "RightAlt", "Alt derecha"},
            // Teclas OEM: el nombre estable es el carácter de la distribución estadounidense
            // (referencia habitual); el legible describe la posición, no el carácter, porque
            // el carácter cambia con la distribución (en español, 0xC0 es la eñe).
            FKeyNameEntry{0xBA, "Oem1", "Tecla OEM 1 (a la derecha de la L)"},
            FKeyNameEntry{0xBB, "OemPlus", "Más"},
            FKeyNameEntry{0xBC, "OemComma", "Coma"},
            FKeyNameEntry{0xBD, "OemMinus", "Menos"},
            FKeyNameEntry{0xBE, "OemPeriod", "Punto"},
            FKeyNameEntry{0xBF, "Oem2", "Tecla OEM 2"},
            FKeyNameEntry{0xC0, "Oem3", "Tecla OEM 3"},
            FKeyNameEntry{0xDB, "Oem4", "Tecla OEM 4"},
            FKeyNameEntry{0xDC, "Oem5", "Tecla OEM 5"},
            FKeyNameEntry{0xDD, "Oem6", "Tecla OEM 6"},
            FKeyNameEntry{0xDE, "Oem7", "Tecla OEM 7"},
            FKeyNameEntry{0xE2, "Oem102", "Tecla menor que"},

            FKeyNameEntry{0x0100, "LeftMouseButton", "Botón izquierdo del ratón"},
            FKeyNameEntry{0x0101, "RightMouseButton", "Botón derecho del ratón"},
            FKeyNameEntry{0x0102, "MiddleMouseButton", "Botón central del ratón"},
            FKeyNameEntry{0x0103, "ThumbMouseButton", "Botón lateral trasero del ratón"},
            FKeyNameEntry{0x0104, "ThumbMouseButton2", "Botón lateral delantero del ratón"},
            FKeyNameEntry{0x0105, "MouseWheelUp", "Rueda del ratón hacia delante"},
            FKeyNameEntry{0x0106, "MouseWheelDown", "Rueda del ratón hacia atrás"},
            FKeyNameEntry{0x0107, "MouseWheelAxis", "Eje de la rueda del ratón"},
            FKeyNameEntry{0x0108, "MouseX", "Movimiento horizontal del ratón"},
            FKeyNameEntry{0x0109, "MouseY", "Movimiento vertical del ratón"},

            FKeyNameEntry{0x0200, "Gamepad_DPad_Up", "Cruceta arriba"},
            FKeyNameEntry{0x0201, "Gamepad_DPad_Down", "Cruceta abajo"},
            FKeyNameEntry{0x0202, "Gamepad_DPad_Left", "Cruceta izquierda"},
            FKeyNameEntry{0x0203, "Gamepad_DPad_Right", "Cruceta derecha"},
            FKeyNameEntry{0x0204, "Gamepad_Start", "Botón Menú del mando"},
            FKeyNameEntry{0x0205, "Gamepad_Back", "Botón Vista del mando"},
            FKeyNameEntry{0x0206, "Gamepad_LeftThumbstick", "Pulsar palanca izquierda"},
            FKeyNameEntry{0x0207, "Gamepad_RightThumbstick", "Pulsar palanca derecha"},
            FKeyNameEntry{0x0208, "Gamepad_LeftShoulder", "Botón superior izquierdo del mando"},
            FKeyNameEntry{0x0209, "Gamepad_RightShoulder", "Botón superior derecho del mando"},
            FKeyNameEntry{0x020C, "Gamepad_A", "Botón A del mando"},
            FKeyNameEntry{0x020D, "Gamepad_B", "Botón B del mando"},
            FKeyNameEntry{0x020E, "Gamepad_X", "Botón X del mando"},
            FKeyNameEntry{0x020F, "Gamepad_Y", "Botón Y del mando"},
            FKeyNameEntry{0x0210, "Gamepad_LeftTrigger", "Gatillo izquierdo"},
            FKeyNameEntry{0x0211, "Gamepad_RightTrigger", "Gatillo derecho"},
            FKeyNameEntry{0x0212, "Gamepad_LeftX", "Palanca izquierda, eje horizontal"},
            FKeyNameEntry{0x0213, "Gamepad_LeftY", "Palanca izquierda, eje vertical"},
            FKeyNameEntry{0x0214, "Gamepad_RightX", "Palanca derecha, eje horizontal"},
            FKeyNameEntry{0x0215, "Gamepad_RightY", "Palanca derecha, eje vertical"},
        };

        const FKeyNameEntry* FindEntry(uint16 Code)
        {
            for (const FKeyNameEntry& Entry : KeyNames)
            {
                if (Entry.Code == Code)
                {
                    return &Entry;
                }
            }
            return nullptr;
        }

        // Prefijo del nombre de reserva para cualquier código sin nombre: "Key_0xNN".
        constexpr std::string_view FallbackPrefix = "Key_0x";
    }

    bool FKey::IsAxis() const noexcept
    {
        return (Code >= EKeys::MouseWheelAxis.Code && Code <= EKeys::MouseY.Code) ||
               (Code >= EKeys::GamepadLeftTrigger.Code && Code <= EKeys::GamepadRightY.Code);
    }

    bool FKey::IsRelative() const noexcept
    {
        return Code >= EKeys::MouseWheelUp.Code && Code <= EKeys::MouseY.Code;
    }

    FString FKey::GetName() const
    {
        if (Code >= 'A' && Code <= 'Z')
        {
            return FString(std::string(1, static_cast<char>(Code)));
        }
        if (Code >= '0' && Code <= '9')
        {
            return FString::Printf("Digit{}", Code - '0');
        }
        if (Code >= 0x60 && Code <= 0x69)
        {
            return FString::Printf("Numpad{}", Code - 0x60);
        }
        if (Code >= 0x70 && Code <= 0x87)
        {
            return FString::Printf("F{}", Code - 0x70 + 1);
        }
        if (const FKeyNameEntry* Entry = FindEntry(Code))
        {
            return FString(Entry->Name);
        }
        return IsValid() ? FString::Printf("{}{:X}", FallbackPrefix, Code) : FString("None");
    }

    FString FKey::GetDisplayName() const
    {
        if (Code >= 'A' && Code <= 'Z')
        {
            return FString::Printf("Tecla {}", static_cast<char>(Code));
        }
        if (Code >= '0' && Code <= '9')
        {
            return FString::Printf("Tecla {}", Code - '0');
        }
        if (Code >= 0x60 && Code <= 0x69)
        {
            return FString::Printf("{} del teclado numérico", Code - 0x60);
        }
        if (Code >= 0x70 && Code <= 0x87)
        {
            return FString::Printf("F{}", Code - 0x70 + 1);
        }
        if (const FKeyNameEntry* Entry = FindEntry(Code))
        {
            return FString(Entry->DisplayName);
        }
        return IsValid() ? FString::Printf("Tecla con código {}", Code) : FString("Ninguna");
    }

    FKey FKey::FromName(std::string_view Name)
    {
        if (Name.size() == 1 && Name[0] >= 'A' && Name[0] <= 'Z')
        {
            return FKey(static_cast<uint16>(Name[0]));
        }
        // Prefijo + número decimal o hexadecimal.
        const auto ParseNumber = [Name](std::string_view Prefix, int Base, uint32& OutValue) {
            if (!Name.starts_with(Prefix) || Name.size() == Prefix.size())
            {
                return false;
            }
            const char* Begin = Name.data() + Prefix.size();
            const char* End = Name.data() + Name.size();
            const auto [Pointer, Error] = std::from_chars(Begin, End, OutValue, Base);
            return Error == std::errc{} && Pointer == End;
        };
        uint32 Number = 0;
        if (ParseNumber("Digit", 10, Number) && Number <= 9)
        {
            return FKey(static_cast<uint16>('0' + Number));
        }
        if (ParseNumber("Numpad", 10, Number) && Number <= 9)
        {
            return FKey(static_cast<uint16>(0x60 + Number));
        }
        if (ParseNumber("F", 10, Number) && Number >= 1 && Number <= 24)
        {
            return FKey(static_cast<uint16>(0x70 + Number - 1));
        }
        if (ParseNumber(FallbackPrefix, 16, Number) && Number != 0 && Number < KeyCodeCount)
        {
            return FKey(static_cast<uint16>(Number));
        }
        for (const FKeyNameEntry& Entry : KeyNames)
        {
            if (Entry.Name == Name)
            {
                return FKey(Entry.Code);
            }
        }
        return FKey();
    }
}
