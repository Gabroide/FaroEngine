// SystemSettings.h — preferencias de accesibilidad del sistema y aviso cuando cambian.
//
// Por qué: el usuario puede activar el alto contraste, desactivar las animaciones o agrandar el
// texto mientras el motor está abierto. El motor debe adaptarse en vivo, sin reiniciar.
// FSystemSettings guarda la última lectura y emite OnChanged solo si algo cambió de verdad.
//
// Quién llama a Refresh: FWindow, al recibir WM_SETTINGCHANGE, WM_THEMECHANGED o
// WM_SYSCOLORCHANGE. El resto del motor solo se suscribe a OnChanged.
#pragma once

#include "Delegate.h"
#include "String/FaroString.h"

namespace Faro
{
    struct FSystemAccessibilitySettings
    {
        // Alto contraste activo (SPI_GETHIGHCONTRAST, bandera HCF_HIGHCONTRASTON).
        bool bHighContrast = false;
        // Nombre del tema de alto contraste ("Desierto", "Acuático"...), vacío si no está activo.
        FString HighContrastScheme;
        // "Mostrar animaciones en Windows" desactivado (SPI_GETCLIENTAREAANIMATION == FALSE).
        bool bReduceMotion = false;
        // Configuración > Accesibilidad > Tamaño del texto, en tanto por uno (1.0 a 2.25).
        float TextScale = 1.0f;

        friend bool operator==(const FSystemAccessibilitySettings&, const FSystemAccessibilitySettings&) = default;
    };

    class FSystemSettings
    {
    public:
        [[nodiscard]] static FSystemSettings& Get();

        [[nodiscard]] const FSystemAccessibilitySettings& GetAccessibility() const noexcept { return Current; }
        [[nodiscard]] bool IsHighContrast() const noexcept { return Current.bHighContrast; }
        [[nodiscard]] bool ShouldReduceMotion() const noexcept { return Current.bReduceMotion; }
        [[nodiscard]] float GetTextScale() const noexcept { return Current.TextScale; }

        // Relee el sistema. Si algo cambió, emite OnChanged(anterior, nuevo) y devuelve true.
        bool Refresh();

        // Lee los valores del sistema sin tocar el estado (útil para pruebas y diagnósticos).
        [[nodiscard]] static FSystemAccessibilitySettings Query();

        // Describe el estado como una frase legible en voz alta (para registros y anuncios).
        [[nodiscard]] static FString Describe(const FSystemAccessibilitySettings& Settings);

        TMulticastDelegate<const FSystemAccessibilitySettings& /*Old*/, const FSystemAccessibilitySettings& /*New*/> OnChanged;

    private:
        FSystemSettings();

        FSystemAccessibilitySettings Current;
    };
}
