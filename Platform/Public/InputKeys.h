// InputKeys.h — identificador único de cada tecla, botón o eje de cualquier dispositivo.
//
// FKey es solo un número de 16 bits, dividido en rangos por dispositivo:
//  - 0x0001..0x00FF  teclado: el código de tecla virtual de Windows (VK_*). Así no hace falta
//                     una tabla de traducción y cualquier tecla del teclado es asignable.
//  - 0x0100..0x01FF  ratón: botones, rueda y movimiento relativo.
//  - 0x0200..0x02FF  mando XInput: botones (en el orden de los bits de XInput) y ejes.
//
// Cada tecla tiene dos nombres:
//  - Nombre estable ("SpaceBar", "Gamepad_A"): es el que se guarda en la configuración. No
//    depende del idioma ni de la distribución de teclado, así un remapeo guardado sigue siendo
//    válido al cambiar de idioma.
//  - Nombre para mostrar en español ("Barra espaciadora", "Botón A del mando"): pensado para
//    leerse en voz alta (lector de pantalla) y para la futura UI de remapeo.
#pragma once

#include <string_view>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro
{
    enum class EKeyDevice : uint8
    {
        None,
        Keyboard,
        Mouse,
        Gamepad,
    };

    struct FKey
    {
        uint16 Code = 0;

        constexpr FKey() = default;
        constexpr explicit FKey(uint16 InCode) : Code(InCode) {}

        [[nodiscard]] constexpr bool IsValid() const noexcept { return Code != 0 && Code < 0x0300; }
        [[nodiscard]] constexpr EKeyDevice GetDevice() const noexcept
        {
            return Code == 0 ? EKeyDevice::None
                 : Code < 0x0100 ? EKeyDevice::Keyboard
                 : Code < 0x0200 ? EKeyDevice::Mouse
                 : Code < 0x0300 ? EKeyDevice::Gamepad
                                 : EKeyDevice::None;
        }

        // Un eje da valores continuos (gatillos, palancas, movimiento del ratón); el resto son
        // botones (0 o 1).
        [[nodiscard]] bool IsAxis() const noexcept;

        // Ejes relativos: su valor es lo acumulado en el fotograma y vuelve a 0 en el siguiente
        // (movimiento del ratón y rueda).
        [[nodiscard]] bool IsRelative() const noexcept;

        // Nombre estable para guardar (ASCII, sin espacios).
        [[nodiscard]] FString GetName() const;
        // Nombre legible en español.
        [[nodiscard]] FString GetDisplayName() const;
        // Inverso de GetName. Devuelve una tecla no válida si el nombre no existe.
        [[nodiscard]] static FKey FromName(std::string_view Name);

        friend constexpr bool operator==(FKey A, FKey B) noexcept = default;
    };

    // Número total de códigos: sirve para dimensionar tablas indexadas por FKey::Code.
    inline constexpr uint16 KeyCodeCount = 0x0300;

    namespace EKeys
    {
        // Teclado: unas pocas con nombre propio por comodidad; cualquier otra es FKey(VK_...).
        inline constexpr FKey BackSpace{0x08};
        inline constexpr FKey Tab{0x09};
        inline constexpr FKey Enter{0x0D};
        inline constexpr FKey Escape{0x1B};
        inline constexpr FKey SpaceBar{0x20};
        inline constexpr FKey Left{0x25};
        inline constexpr FKey Up{0x26};
        inline constexpr FKey Right{0x27};
        inline constexpr FKey Down{0x28};
        inline constexpr FKey LeftShift{0xA0};
        inline constexpr FKey RightShift{0xA1};
        inline constexpr FKey LeftControl{0xA2};
        inline constexpr FKey RightControl{0xA3};
        // Letras y números: su VK coincide con el carácter ASCII en mayúscula.
        [[nodiscard]] constexpr FKey Letter(char Upper) { return FKey(static_cast<uint16>(Upper)); }
        [[nodiscard]] constexpr FKey Digit(int32 Value) { return FKey(static_cast<uint16>('0' + Value)); }
        [[nodiscard]] constexpr FKey Function(int32 Number) { return FKey(static_cast<uint16>(0x70 + Number - 1)); } // F1 = 0x70

        // Ratón.
        inline constexpr FKey MouseLeft{0x0100};
        inline constexpr FKey MouseRight{0x0101};
        inline constexpr FKey MouseMiddle{0x0102};
        inline constexpr FKey MouseX1{0x0103};
        inline constexpr FKey MouseX2{0x0104};
        inline constexpr FKey MouseWheelUp{0x0105};   // pulso de un fotograma por cada muesca
        inline constexpr FKey MouseWheelDown{0x0106};
        inline constexpr FKey MouseWheelAxis{0x0107}; // muescas acumuladas (positivo = hacia delante)
        inline constexpr FKey MouseX{0x0108};         // píxeles de movimiento relativo
        inline constexpr FKey MouseY{0x0109};         // positivo = hacia abajo (como la pantalla)

        // Mando: botones 0x0200 + número de bit de XInput (wButtons).
        inline constexpr FKey GamepadDPadUp{0x0200};
        inline constexpr FKey GamepadDPadDown{0x0201};
        inline constexpr FKey GamepadDPadLeft{0x0202};
        inline constexpr FKey GamepadDPadRight{0x0203};
        inline constexpr FKey GamepadStart{0x0204};
        inline constexpr FKey GamepadBack{0x0205};
        inline constexpr FKey GamepadLeftThumb{0x0206};
        inline constexpr FKey GamepadRightThumb{0x0207};
        inline constexpr FKey GamepadLeftShoulder{0x0208};
        inline constexpr FKey GamepadRightShoulder{0x0209};
        inline constexpr FKey GamepadA{0x020C};
        inline constexpr FKey GamepadB{0x020D};
        inline constexpr FKey GamepadX{0x020E};
        inline constexpr FKey GamepadY{0x020F};
        // Ejes del mando, normalizados: gatillos 0..1, palancas -1..1 (Y positivo = arriba).
        inline constexpr FKey GamepadLeftTrigger{0x0210};
        inline constexpr FKey GamepadRightTrigger{0x0211};
        inline constexpr FKey GamepadLeftX{0x0212};
        inline constexpr FKey GamepadLeftY{0x0213};
        inline constexpr FKey GamepadRightX{0x0214};
        inline constexpr FKey GamepadRightY{0x0215};
    }
}

template <>
struct std::hash<Faro::FKey>
{
    size_t operator()(Faro::FKey Key) const noexcept { return std::hash<uint16>{}(Key.Code); }
};
