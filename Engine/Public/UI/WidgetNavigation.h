// WidgetNavigation.h — FWidgetNavigator: foco, teclado, mando y ratón de una pantalla de widgets, y sus
// pasadas de colocación y dibujo.
//
// UN SOLO FOCO para los tres dispositivos: se puede empezar con el mando y seguir con el ratón o el teclado
// sin que nada salte. Pasar el ratón por encima resalta, pero no mueve el foco; pulsar, sí.
//
// Reparto de cada acción: primero el widget con el foco (un deslizador usa izquierda y derecha) y, si no la
// quiere, la navegación. Tabulador recorre en el orden del árbol y da la vuelta; las flechas van al más
// cercano en esa dirección y, arriba y abajo, si no hay ninguno, al anterior o al siguiente: nada queda
// fuera de alcance y no hay trampas de foco.
//
// La repetición de tecla usa el retardo y el ritmo que eligió el jugador (FInputAccessibilityOptions), también
// para la cruceta y la palanca.
#pragma once

#include <functional>

#include "Delegate.h"
#include "Input/InputMapping.h"
#include "InputState.h"
#include "UI/Widget.h"

namespace Faro
{
    class UScrollBox;

    struct FWidgetKeyBinding
    {
        FKey Key;
        EWidgetAction Action = EWidgetAction::None;
        bool bShift = false; // solo importa en el teclado
    };

    // El ratón en píxeles de la vista. bInside falso: está fuera o tapado por otra ventana, y pulsar no cuenta.
    struct FWidgetPointer
    {
        FVector2 Position;
        bool bInside = false;
    };

    class FWidgetNavigator
    {
    public:
        FWidgetNavigator();

        // No la mantiene viva: el dueño la pone en la raíz del recolector. Registra un aviso por cada
        // widget sin nombre. Deja el foco en el primero.
        void SetRoot(UWidget* NewRoot);
        [[nodiscard]] UWidget* GetRoot() const { return Root.Get(); }

        [[nodiscard]] UWidget* GetFocus() const { return Focus.Get(); }
        // Falso si no puede recibirlo.
        bool SetFocus(UWidget* Widget);
        void FocusFirst();

        // Lee la entrada de un fotograma. Now: segundos del mismo reloj que los eventos.
        void Update(const FInputState& State, const FWidgetPointer& Pointer, double Now, const FInputAccessibilityOptions& Options);

        // Lo mismo por piezas: lo usan Update, las pruebas y, más adelante, la tecnología de apoyo.
        bool DoAction(EWidgetAction Action);
        void PointerMove(FVector2 Position);
        void PointerDown(FVector2 Position);
        void PointerUp(FVector2 Position);
        void Wheel(FVector2 Position, float Notches);
        // Un cambio que pide la tecnología de apoyo: lleva el foco al widget, como haría un clic, hace Change y avisa
        // del valor nuevo. Falso si ahora no puede recibir el foco. Change puede cerrar la pantalla.
        bool PerformOn(UWidget& Widget, const std::function<void()>& Change);

        // Lo que se ve del widget: su rectángulo recortado por los ScrollBox que lo contienen.
        [[nodiscard]] static FWidgetRect GetVisibleRect(const UWidget& Widget);

        void Layout(const FWidgetContext& Context);
        void Paint(const FWidgetContext& Context, Renderer::FUIDrawList& Out) const;

        // Teclas de la interfaz. Se pueden cambiar; la pantalla para hacerlo llegará con el kit de opciones.
        TArray<FWidgetKeyBinding> Bindings;

        TMulticastDelegate<UWidget*> OnFocusChanged;
        // Cambió el valor o el estado del widget con el foco: solo lo que ha cambiado, listo para decirse.
        TMulticastDelegate<const FString&> OnFocusedValueChanged;
        // Cancelar que nadie ha usado: normalmente, cerrar la pantalla.
        TMulticastDelegate<> OnCancel;

    private:
        [[nodiscard]] TArray<UWidget*> GatherFocusable() const;
        [[nodiscard]] UWidget* FindInDirection(EWidgetAction Direction) const;
        // El enfocable o la barra de desplazamiento bajo el punto.
        [[nodiscard]] UWidget* HitTest(FVector2 Position) const;
        [[nodiscard]] UScrollBox* FindScrollBoxAt(FVector2 Position) const;
        // El ScrollBox del widget con el foco o, si no está en ninguno, el primero que se pueda desplazar.
        [[nodiscard]] UScrollBox* GetActiveScrollBox() const;
        bool MoveSequential(int32 Direction);
        void ValidateFocus();
        // Falso si el desplazamiento lo ha sacado de la vista (menos de la mitad visible).
        [[nodiscard]] bool IsFocusInView() const;
        void ReportValueChange();
        void RememberValue();
        [[nodiscard]] EWidgetAction ReadStick(const FInputState& State);

        TWeakObjectPtr<UWidget> Root;
        TWeakObjectPtr<UWidget> Focus;
        TWeakObjectPtr<UWidget> Hovered;
        TWeakObjectPtr<UWidget> Pressed;
        FVector2 LastPointer;
        bool bPopupPressed = false; // la pulsación empezó en una lista desplegada
        bool bScrollPending = false; // enseñar el foco en la próxima colocación
        FVector2 LastViewSize;
        float LastTextSize = 0.0f;
        TWeakObjectPtr<UWidget> LastScrollBox; // el que contiene el foco, y su alto en la última colocación
        float LastScrollHeight = 0.0f;
        FString LastValue;
        FString LastState;

        FKey HeldKey; // la que se está repitiendo
        EWidgetAction HeldAction = EWidgetAction::None;
        double NextRepeat = 0.0;
        EWidgetAction StickAction = EWidgetAction::None;
        double NextStickRepeat = 0.0;
        bool bStickReady = false; // tras abrir una pantalla, la palanca no cuenta hasta pasar por el centro
        double LastUpdate = 0.0;
    };
}
