// AccessibleExpander.h — cabecera de sección que se pliega y se despliega (etapa 07A).
//
// Un botón de Win32 puede parecer una cabecera plegable, pero no puede decir si está expandida:
// el lector diría solo "Transformación, botón". Este control expone por UIA el patrón
// ExpandCollapse, así que se oye "Transformación, botón, expandido", y los lectores pueden
// plegarlo y desplegarlo. Además se declara como encabezado de nivel 2.
//
//  - Teclado: Intro o Espacio cambian el estado; derecha despliega e izquierda pliega; arriba y
//    abajo piden ir a la cabecera anterior o siguiente (OnNavigate).
//  - Ratón: un clic cambia el estado.
//
// El control no decide ni dibuja por su cuenta: pide el cambio con OnToggleRequested, el dueño
// responde con SetExpanded, y los colores del tema los pone OnPaint.
#pragma once

#include <functional>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::AccessibilityKit
{
    class FExpanderProvider;

    struct FExpanderPaint
    {
        void* Dc = nullptr; // HDC
        int32 Width = 0;
        int32 Height = 0;
        bool bExpanded = false;
        bool bFocused = false;
        bool bHot = false; // el ratón está encima
    };

    class FAccessibleExpander
    {
    public:
        FAccessibleExpander() = default;
        ~FAccessibleExpander() { Destroy(); }
        FAccessibleExpander(const FAccessibleExpander&) = delete;
        FAccessibleExpander& operator=(const FAccessibleExpander&) = delete;

        bool Create(void* Parent, int32 ControlId, const FString& InName, bool bInExpanded);
        void Destroy();
        [[nodiscard]] void* GetHandle() const noexcept { return Hwnd; }
        [[nodiscard]] const FString& GetName() const noexcept { return Name; }

        // Fija el estado y, si cambió, lo notifica por UIA (el lector lo dice).
        void SetExpanded(bool bNewExpanded);
        [[nodiscard]] bool IsExpanded() const noexcept { return bExpanded; }

        // Se llaman siempre en el hilo de la ventana.
        std::function<void(bool bExpand)> OnToggleRequested;
        std::function<void(int32 Direction)> OnNavigate; // -1 anterior, +1 siguiente
        std::function<void(const FExpanderPaint& Paint)> OnPaint;

        // Uso interno del procedimiento de ventana.
        intptr_t HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam);

    private:
        void RequestToggle(bool bExpand);

        void* Hwnd = nullptr;
        FExpanderProvider* Provider = nullptr;
        FString Name;
        bool bExpanded = true;
        bool bHot = false;
        bool bPressed = false;
    };
}
