// Window.h — ventana principal del motor (Win32).
//
// Responsabilidades:
//  - Crear la ventana con un tamaño expresado en píxeles independientes del DPI (DIP: 1 DIP =
//    1 píxel a 96 PPP), para que mida lo mismo en cualquier monitor.
//  - DPI Per-Monitor v2: al pasar a otro monitor o cambiar la escala, Windows manda
//    WM_DPICHANGED con el rectángulo sugerido; se aplica y se emite OnDpiChanged.
//  - Redimensionado (OnResized) y pantalla completa sin bordes en el monitor actual.
//  - Avisar a FSystemSettings cuando cambian las preferencias del sistema.
//
// Accesibilidad: la pantalla completa se alterna con F11 o Alt+Intro, y también desde el menú
// de sistema de la ventana (Alt+Espacio o clic en el icono): así se puede hacer con teclado,
// con ratón y con lector de pantalla, que lee los menús de sistema sin ayuda adicional.
// La entrada del juego la lee FInputDevice (InputDevice.h) a través de OnMessage; aquí solo se
// tratan estos atajos propios de la ventana.
#pragma once

#include <functional>
#include <vector>

#include "Delegate.h"
#include "String/FaroString.h"

namespace Faro
{
    struct FWindowDesc
    {
        FString Title = "Faro";
        // Tamaño del área de cliente en DIP.
        int32 Width = 1280;
        int32 Height = 720;
        bool bResizable = true;
        bool bStartFullscreen = false;
        bool bActivate = true; // falso: aparece sin quitarle el foco a nadie
    };

    class FWindow
    {
    public:
        FWindow() = default;
        ~FWindow();

        FWindow(const FWindow&) = delete;
        FWindow& operator=(const FWindow&) = delete;

        // Asegura DPI Per-Monitor v2 en el proceso aunque el ejecutable no tenga manifiesto.
        // Hay que llamarla antes de crear ninguna ventana; Create ya la llama.
        static void EnsureDpiAwareness();

        bool Create(const FWindowDesc& Desc);
        void Destroy();

        // Procesa todos los mensajes pendientes de las ventanas del hilo. Devuelve false si
        // llegó WM_QUIT (la aplicación debe terminar).
        static bool PumpMessages();

        [[nodiscard]] bool IsOpen() const noexcept { return Handle != nullptr; }
        [[nodiscard]] bool IsMinimized() const noexcept;
        [[nodiscard]] void* GetNativeHandle() const noexcept { return Handle; }

        // Tamaño del área de cliente en píxeles físicos.
        [[nodiscard]] int32 GetClientWidth() const noexcept { return ClientWidth; }
        [[nodiscard]] int32 GetClientHeight() const noexcept { return ClientHeight; }
        // PPP actuales (96 = 100 %) y factor de escala (1.0 = 100 %).
        [[nodiscard]] uint32 GetDpi() const noexcept { return Dpi; }
        [[nodiscard]] float GetDpiScale() const noexcept { return static_cast<float>(Dpi) / 96.0f; }

        void SetTitle(const FString& Title);
        [[nodiscard]] const FString& GetTitle() const noexcept { return Title; }

        void SetFullscreen(bool bFullscreen);
        void ToggleFullscreen() { SetFullscreen(!bIsFullscreen); }
        [[nodiscard]] bool IsFullscreen() const noexcept { return bIsFullscreen; }

        // Eventos. Se emiten en el hilo de la ventana, también durante el bucle modal de
        // redimensionado (por eso OnPaint existe: permite redibujar mientras se arrastra el borde).
        TMulticastDelegate<int32 /*Width*/, int32 /*Height*/> OnResized;
        TMulticastDelegate<uint32 /*Dpi*/> OnDpiChanged;
        TMulticastDelegate<bool /*bFullscreen*/> OnFullscreenChanged;
        TMulticastDelegate<> OnPaint;
        TMulticastDelegate<> OnClosed;
        // Observa cada mensaje (sin poder consumirlo) antes que la ventana. Lo usa FInputDevice
        // para leer la entrada sin que la ventana tenga que saber nada de ella.
        TMulticastDelegate<uint32 /*Message*/, uintptr_t /*WParam*/, intptr_t /*LParam*/> OnMessage;

        // Gancho que ve cada mensaje antes que la ventana. Si devuelve true, el mensaje queda
        // atendido con OutResult. Sirve para que AccessibilityKit responda a WM_GETOBJECT (UI
        // Automation) sin que Platform dependa de él.
        using FMessageHook = std::function<bool(uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult)>;
        void SetMessageHook(FMessageHook Hook) { MessageHook = std::move(Hook); }

        // Añade una orden al menú de sistema de la ventana (clic en el icono o Alt+Espacio).
        // Así una acción que solo tenía atajo de teclado también se puede hacer con el ratón, y
        // los lectores de pantalla leen el menú sin ayuda adicional. Hasta que exista el sistema
        // de Comandos, es la vía para cumplir "todo con teclado y todo con ratón".
        bool AddSystemMenuCommand(const FString& Label, std::function<void()> Callback);

        // Uso interno: el procedimiento de ventana (en Window.cpp) reenvía aquí cada mensaje.
        // Es público solo para no exponer tipos de <windows.h> en esta cabecera.
        intptr_t HandleMessage(void* NativeHandle, uint32 Message, uintptr_t WParam, intptr_t LParam);

    private:
        void UpdateClientSize();
        void AddSystemMenuItems();

        FMessageHook MessageHook;
        struct FSystemMenuCommand
        {
            uint32 Id = 0;
            std::function<void()> Callback;
        };
        std::vector<FSystemMenuCommand> SystemMenuCommands;
        void* Handle = nullptr; // HWND; void* para no arrastrar <windows.h> a quien incluya esto
        FString Title;
        int32 ClientWidth = 0;
        int32 ClientHeight = 0;
        uint32 Dpi = 96;
        bool bIsFullscreen = false;
        bool bResizable = true;
        // Estilo y posición antes de entrar en pantalla completa, para restaurarlos al salir.
        uint32 SavedStyle = 0;
        int32 SavedRect[4] = {};
        bool bSavedMaximized = false;
    };
}
