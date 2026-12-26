// AccessibleWindowRoot.h — elemento UI Automation mínimo para una ventana dibujada por el motor.
//
// Problema: una ventana que se dibuja a mano (GDI, Direct3D) es una superficie de píxeles; para
// NVDA, JAWS o Narrador está vacía. Esta clase le da a la ventana un proveedor UIA raíz con:
//  - Nombre (lo que el lector dice al enfocar la ventana),
//  - Descripción (texto de estado que se lee con la descripción del objeto, NVDA+Tab),
//  - Announce: notificaciones UIA (UiaRaiseNotificationEvent) para cambios relevantes, que los
//    lectores leen aunque el foco no se mueva.
//
// No depende de Platform: la ventana le reenvía sus mensajes con HandleMessage (WM_GETOBJECT y
// WM_DESTROY). Así cualquier HWND puede usarla, también los paneles futuros del editor.
//
// Uso:
//     FAccessibleWindowRoot Root(Hwnd);
//     Window.SetMessageHook([&](uint32 M, uintptr_t W, intptr_t L, intptr_t& R) { return Root.HandleMessage(M, W, L, R); });
//     Root.SetName("Faro Runtime");  Root.SetDescription("…");  Root.Announce("Pantalla completa activada.");
#pragma once

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::AccessibilityKit
{
    class FWindowProvider;

    // Cómo debe tratar el lector un anuncio respecto a los que ya están en cola.
    enum class EAnnouncePriority : uint8
    {
        // Se lee tras lo que esté diciendo (información).
        Polite,
        // Interrumpe y sustituye anuncios anteriores del mismo tipo (estado que cambia rápido).
        MostRecent,
        // Un peligro: se dice ya, por delante de lo que esté sonando.
        Urgent,
    };

    class FAccessibleWindowRoot
    {
    public:
        explicit FAccessibleWindowRoot(void* WindowHandle);
        ~FAccessibleWindowRoot();

        FAccessibleWindowRoot(const FAccessibleWindowRoot&) = delete;
        FAccessibleWindowRoot& operator=(const FAccessibleWindowRoot&) = delete;

        void SetName(const FString& Name);
        void SetDescription(const FString& Description);

        // Pide al lector de pantalla que lea Text. ActivityId agrupa anuncios del mismo tipo
        // (con MostRecent, uno nuevo sustituye al anterior de la misma actividad).
        void Announce(const FString& Text, EAnnouncePriority Priority = EAnnouncePriority::Polite,
                      const char* ActivityId = "Faro.Estado");

        // Devuelve true si consumió el mensaje (OutResult contiene el resultado).
        bool HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult);

    private:
        void Disconnect();

        void* Hwnd = nullptr;
        FWindowProvider* Provider = nullptr; // objeto COM con recuento de referencias propio
    };
}
