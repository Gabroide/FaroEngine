// ModalDialog.h — lo común a los diálogos modales del editor (etapa 10).
//
// Ventana con nombre accesible, colores del tema, marco de foco, F1 con la ayuda, Intro y Esc. Cada diálogo
// deriva de aquí y solo pone sus controles y lo que hacen. Los anteriores tienen aún su propia copia de esto.
#pragma once

#include <windows.h>

#include <algorithm>
#include <memory>

#include "AccessibleWindowRoot.h"
#include "Announcer.h"
#include "String/Text.h"

namespace Faro::Editor
{
    class FModalDialog
    {
    public:
        FModalDialog() = default;
        virtual ~FModalDialog() = default;
        FModalDialog(const FModalDialog&) = delete;
        FModalDialog& operator=(const FModalDialog&) = delete;

    protected:
        // true si se cerró aceptando. Help: lo que enseña F1.
        bool Run(HWND Owner, HFONT InFont, const FString& InTitle, const FString& Help);

        virtual void CreateControls() = 0; // orden de creación = orden de Tab
        virtual SIZE LayoutControls() = 0; // coloca todo y devuelve el tamaño del interior
        virtual void OnCommand(int Id, int Code) = 0; // IDOK e IDCANCEL, si no se tratan, cierran
        virtual void OnScroll(HWND /*Control*/, int /*Code*/) {}
        virtual void OnNotify(const NMHDR& /*Header*/) {}
        // Antes de que la reciba el control. true = consumida.
        virtual bool OnKey(HWND /*Control*/, UINT /*Key*/, bool /*bAlt*/, bool /*bRepeat*/) { return false; }

        void Close(bool bAccept);
        // Descripción UIA del diálogo: lo que el lector dice detrás del título al abrirlo. Desde CreateControls.
        void SetDescription(const FString& Text) const;
        HWND CreateControl(const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text) const;
        HWND CreateLabel(const FText& Text) const;
        // Texto de varias líneas que se puede recorrer con el teclado y releer, sin poder cambiarlo.
        HWND CreateReadOnlyText(int Id, const FText& AccessibleName) const;
        HWND CreateButton(int Id, const FText& Text, bool bDefault = false) const;
        // Un control que se desactiva con el foco puesto lo dejaría en ninguna parte: pasa a Fallback.
        void SetEnabled(HWND Control, bool bEnabled, HWND Fallback) const;
        void Say(const FString& Text, AccessibilityKit::EAnnounceCue Cue = AccessibilityKit::EAnnounceCue::None) const;
        // Al volver de otro diálogo: el lector lee el foco que vuelve y taparía lo que se dijera a la vez.
        void SayLater(const FString& Text, AccessibilityKit::EAnnounceCue Cue = AccessibilityKit::EAnnounceCue::None);

        void ForgetLater() const; // lo pendiente de decir ya no vale: hay algo más nuevo

        // Vuelve a colocarlo todo: algo ha cambiado de tamaño con el diálogo ya abierto.
        void Relayout();
        // Medidas, con la fuente del diálogo.
        [[nodiscard]] int GetMaxClientWidth() const; // lo que cabe en la pantalla
        [[nodiscard]] int GetMaxClientHeight() const;
        // Otra letra con el diálogo abierto (la acaba de cambiar): la llevan los controles y se recoloca todo.
        void ChangeFont(HFONT NewFont);
        // Un texto que hay que ver ahora (un error), sin perder de vista el control con el foco.
        void RevealWithFocus(HWND Control);
        [[nodiscard]] int MeasureWrapped(HWND Control, int Width) const; // alto del texto partido en líneas de ese ancho
        [[nodiscard]] int MeasureText(HWND Control) const;
        [[nodiscard]] int MeasureButton(HWND Button) const { return std::max(Px(90.0f), MeasureText(Button) + Px(28.0f)); }
        [[nodiscard]] int GetLineHeight() const;
        [[nodiscard]] int GetRowHeight() const { return GetLineHeight() + Px(10.0f); }
        [[nodiscard]] int GetMargin() const;
        [[nodiscard]] int GetGap() const;
        [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }

        HWND Window = nullptr;
        HFONT Font = nullptr;
        float DpiScale = 1.0f;

    private:
        static LRESULT CALLBACK WindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);
        LRESULT HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam);
        void Resize(bool bCenter);
        // Si no cabe en la pantalla (texto grande, 200 %), barra de desplazamiento que sigue al foco.
        void ScrollTo(int Position);
        void ScrollToFocus();

        std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;
        FString LaterText;
        AccessibilityKit::EAnnounceCue LaterCue = AccessibilityKit::EAnnounceCue::None;
        int ScrollRange = 0; // lo que queda fuera de la ventana; 0 = todo cabe
        int ScrollPosition = 0;
        bool bDone = false;
        bool bAccepted = false;
    };
}
