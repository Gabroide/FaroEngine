// EditorPanel.h — clase base de los paneles del editor (World Outliner, Details…).
//
// Cada panel es una ventana hija contenedora (WS_EX_CONTROLPARENT, para que Tab recorra sus
// controles) con:
//  - Un elemento UIA raíz (FAccessibleWindowRoot) con el nombre y la descripción del panel: al
//    entrar con F6, el lector anuncia "World Outliner, panel".
//  - Un marco de 3 px con el color de resaltado del sistema cuando contiene el foco (panel
//    activo). Se ve sin depender del foco fino de cada control y respeta alto contraste.
//  - Memoria del último control enfocado, para volver a él al regresar con F6.
#pragma once

#include <memory>

#include "AccessibleWindowRoot.h"
#include "EditorContext.h"
#include "Layout/EditorLayout.h"

namespace Faro::Editor
{
    class FEditorPanel
    {
    public:
        FEditorPanel(EEditorPanelId InId, FEditorContext& InContext) : Id(InId), Context(InContext) {}
        virtual ~FEditorPanel();

        FEditorPanel(const FEditorPanel&) = delete;
        FEditorPanel& operator=(const FEditorPanel&) = delete;

        bool Create(HWND Parent);
        [[nodiscard]] HWND GetHandle() const noexcept { return Hwnd; }
        [[nodiscard]] EEditorPanelId GetId() const noexcept { return Id; }
        [[nodiscard]] FText GetDisplayName() const { return GetPanelDisplayName(Id); }
        // Para qué sirve el panel (la ayuda F1 la muestra; es también su descripción UIA).
        [[nodiscard]] FText GetHelpDescription() const { return GetDescription(); }

        void SetActive(bool bActive);
        [[nodiscard]] bool IsActive() const noexcept { return bIsActive; }

        // Pone el foco en el último control usado del panel o, si no hay, en el primero.
        void FocusContent();
        // Se llama cada vez que el foco llega a un control del panel.
        virtual void RememberFocus(HWND Focused);
        // Esc con el foco en el panel, antes que las órdenes: true si el panel la ha usado (por
        // ejemplo, para descartar lo escrito en un campo). Si no, Esc vuelve al viewport.
        [[nodiscard]] virtual bool HandleEscape() { return false; }
        // Una tecla mientras el panel arrastra algo, tenga quien tenga el foco: true si se la queda.
        [[nodiscard]] virtual bool HandleDragKey(UINT Key)
        {
            (void)Key;
            return false;
        }
        // Con el foco en un cuadro de texto del panel, ¿Ctrl+Z deshace lo escrito en él? Si dice que
        // no (no hay nada escrito sin aplicar), deshace el último cambio del nivel.
        [[nodiscard]] virtual bool OwnsTextUndo(HWND Focused)
        {
            (void)Focused;
            return true;
        }
        [[nodiscard]] bool Contains(HWND Window) const;

        // Tras cambiar fuente o DPI: aplica la fuente a los hijos y recoloca.
        virtual void ApplyFont();
        void Relayout();

        // Ventana procedimiento: reenvía aquí.
        LRESULT HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam);

        // Trabajo por fotograma fuera de los mensajes (el viewport dibuja aquí). Devuelve cuántos
        // milisegundos puede dormir el bucle como máximo: 0 = quiere fotogramas seguidos,
        // INFINITE = nada que hacer hasta el próximo mensaje.
        [[nodiscard]] virtual DWORD Tick(double DeltaSeconds)
        {
            (void)DeltaSeconds;
            return INFINITE;
        }

    protected:
        virtual void OnCreate() = 0;
        // Inner: área útil del panel (sin el marco), en píxeles.
        virtual void OnLayout(const RECT& Inner) = 0;
        // Con poca altura (zona inferior, letra grande) lo de abajo quedaría fuera de la vista. OnLayout dice aquí cuánto
        // alto necesita y, si no lo hay, el panel se desplaza: vuelve a llamar con un área más alta, ya corrida. 0 = no aplica.
        int NeededHeight = 0;
        // Mensajes propios (WM_COMMAND, WM_NOTIFY, WM_TIMER…). bHandled = true si se atendió.
        virtual LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled);
        // Dibujo propio del panel, sobre el fondo y el marco (los controles hijos quedan encima).
        virtual void OnPaint(HDC Dc) { (void)Dc; }
        [[nodiscard]] virtual FText GetDescription() const = 0;

        // Crea un control hijo con nombre accesible (anotación dinámica) y la fuente actual.
        HWND CreateChild(const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int ControlId, const FString& AccessibleName,
                         const FString& Text = FString());
        // Etiqueta visible. Se crea justo antes del control que describe: los lectores la usan
        // como nombre si el control no tiene uno, y el orden de Tab la salta (no es WS_TABSTOP).
        HWND CreateLabel(const FString& Text);

        [[nodiscard]] int Px(float Dip) const { return Context.Px(Dip); }
        // Alto de una línea de texto con la fuente actual, más un margen.
        [[nodiscard]] int GetLineHeight() const;

        EEditorPanelId Id;
        FEditorContext& Context;
        HWND Hwnd = nullptr;

    private:
        [[nodiscard]] RECT GetInnerArea() const;
        void ScrollPanelTo(int Position);
        void RevealControl(HWND Control);
        void RevealFocus();
        bool HandleScroll(UINT Message, WPARAM WParam);

        int PanelScroll = 0;
        int PanelScrollRange = 0;
        bool bSettingScroll = false;
        HWND RevealedFor = nullptr;
        std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> AccessibleRoot;
        HWND LastFocus = nullptr;
        bool bIsActive = false;
    };

    // Fábrica de los paneles (definida en EditorPanels.cpp).
    [[nodiscard]] std::unique_ptr<FEditorPanel> CreateEditorPanel(EEditorPanelId Id, FEditorContext& Context);
}
