// AccessibleSplitter.h — separador entre paneles, manejable con ratón, teclado y lector de pantalla.
//
// Win32 no trae un control "splitter": es una franja que se pinta a mano, así que para un lector
// de pantalla no existiría. Este control:
//  - Es una ventana hija con WS_TABSTOP: se llega con Tab y se mueve con las flechas (Re Pág/Av Pág
//    en pasos grandes, Inicio/Fin a los extremos). El foco se ve: la franja entera (≥ 3 px) se
//    pinta con el color de resaltado del sistema, que respeta alto contraste.
//  - Con ratón se arrastra; Esc durante el arrastre devuelve el valor inicial.
//  - Expone un proveedor UIA con el patrón RangeValue: NVDA, JAWS y Narrador leen nombre, rol
//    ("control deslizante", porque UIA no tiene rol de separador ajustable) y valor, y pueden
//    fijarlo directamente.
//
// El valor es el tamaño en DIP de la zona que el separador dimensiona. El control no decide el
// tamaño: pide uno nuevo con OnValueRequested y el dueño (que conoce los límites reales) responde
// con SetRange. Así ratón, teclado y UIA pasan por la misma regla.
#pragma once

#include <functional>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::AccessibilityKit
{
    class FSplitterProvider;

    enum class ESplitterOrientation : uint8
    {
        Vertical,   // franja vertical: se mueve a izquierda y derecha
        Horizontal, // franja horizontal: se mueve arriba y abajo
    };

    struct FSplitterDesc
    {
        void* Parent = nullptr; // HWND
        int32 ControlId = 0;
        ESplitterOrientation Orientation = ESplitterOrientation::Vertical;
        FString Name;
        FString HelpText;
    };

    class FAccessibleSplitter
    {
    public:
        FAccessibleSplitter() = default;
        ~FAccessibleSplitter();

        FAccessibleSplitter(const FAccessibleSplitter&) = delete;
        FAccessibleSplitter& operator=(const FAccessibleSplitter&) = delete;

        bool Create(const FSplitterDesc& Desc);
        void Destroy();
        [[nodiscard]] void* GetHandle() const noexcept { return Hwnd; }

        void SetName(const FString& Name);
        void SetHelpText(const FString& HelpText);
        // true si mover la franja hacia la derecha/abajo REDUCE el valor (dimensiona lo de después).
        void SetInverted(bool bInverted) noexcept { bIsInverted = bInverted; }
        void SetSteps(float SmallStepDip, float LargeStepDip) noexcept;
        // Fija límites y valor actual; si el valor cambió, lo notifica por UIA.
        void SetRange(float MinValue, float MaxValue, float Value);
        [[nodiscard]] float GetValue() const noexcept;

        // El usuario pide un valor (ya dentro de [Min, Max]). Se llama siempre en el hilo de la ventana.
        std::function<void(float RequestedValue)> OnValueRequested;

        // Uso interno del procedimiento de ventana.
        intptr_t HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam);

    private:
        void RequestValue(float Value);
        [[nodiscard]] float GetDpiScale() const;
        void Paint();

        void* Hwnd = nullptr;
        FSplitterProvider* Provider = nullptr;
        ESplitterOrientation Orientation = ESplitterOrientation::Vertical;
        bool bIsInverted = false;
        bool bDragging = false;
        bool bHot = false;
        int32 DragStartScreen = 0;
        float DragStartValue = 0.0f;
    };
}
