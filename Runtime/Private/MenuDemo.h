// MenuDemo.h — menú de pausa de prueba (12A): usa todos los widgets sobre la escena 3D.
//
// Se abre con Esc, con Start o desde el menú de la ventana (Alt+Espacio o clic en el icono), y se cierra con
// las mismas, con B o con «Continuar». Abierto, el juego está en pausa y no recibe entrada.
//  - Teclado: Tab, flechas, Intro o Espacio; Inicio y Fin; Re Pág y Av Pág para desplazar.
//  - Mando: cruceta o palanca izquierda, A, B; palanca derecha para desplazar; LB lee el menú.
//  - Ratón: clic, arrastrar y rueda.
//
// «Opciones» abre el kit del motor (UI/OptionsMenu.h, 12D). Aquí se guardan, se aplican al juego y se dibujan los subtítulos.
//
// Lector de pantalla: los widgets están en el árbol UIA (WidgetAccessibility.h), y el lector dice él solo el foco y los
// valores. El narrador integrado los recibe de aquí. F7 o LB repiten dónde está el foco y leen los textos que no lo reciben.
#pragma once

#include <functional>

#include "Accessibility/GameAccessibilitySettings.h"
#include "InputState.h"
#include "SystemSettings.h"
#include "UI/OptionsMenu.h"
#include "UI/Subtitles.h"
#include "UI/WidgetNavigation.h"
#include "WidgetAccessibility.h"

namespace Faro
{
    class FRuntimeGame;
    class FGameSpeech;
    class FInputDemo;
    class FWindow;
    class UButton;
    class UPanelWidget;
    class UProgressBar;
    class UScrollBox;
    class UTextBlock;
    namespace Renderer
    {
        class FSceneViewport;
    }

    class FMenuDemo
    {
    public:
        struct FCallbacks
        {
            // Al abrir y al cerrar, antes de anunciarlo: aquí se pausa el juego.
            std::function<void(bool bOpen)> OnOpenChanged;
            // Al elegir Continuar: el juego sigue aunque ya estuviera en pausa antes de abrir el menú.
            std::function<void()> ResumeOnClose;
            std::function<bool()> IsPaused;
            std::function<void()> Quit;
            // Los volúmenes del juego, para la página Sonido (ver FOptionsMenu::FCallbacks).
            Audio::FAudioMixSettings* Mix = nullptr;
            std::function<void(int32 Group)> OnMixChanged;
        };

        FMenuDemo() = default;
        ~FMenuDemo() { Shutdown(); }
        FMenuDemo(const FMenuDemo&) = delete;
        FMenuDemo& operator=(const FMenuDemo&) = delete;

        void Initialize(FWindow& InWindow, FRuntimeGame& InGame, FInputDemo& InInput, FGameSpeech& InSpeech, FCallbacks InCallbacks);
        void Shutdown();

        // Tiempo real. Guarda las opciones un momento después del último cambio y hace pasar los subtítulos.
        void Tick(double DeltaSeconds);
        [[nodiscard]] const FGameAccessibilitySettings& GetSettings() const noexcept { return Settings; }

        void Open();
        void Close();
        void Toggle() { IsOpen() ? Close() : Open(); }
        [[nodiscard]] bool IsOpen() const noexcept { return bOpen; }

        // Verdadero si el menú estaba abierto: la entrada de este fotograma es suya y el juego no debe verla.
        bool HandleInput(const FInputState& State, double Now, const FInputAccessibilityOptions& InputOptions);
        // El menú para la ventana accesible; vacío mientras está cerrado.
        [[nodiscard]] AccessibilityKit::IElementTreeSource& GetElements() noexcept { return Elements; }
        // Coloca los widgets y los subtítulos, y entrega su dibujo a la vista.
        void UpdateView(Renderer::FSceneViewport& View, const FSystemAccessibilitySettings& System);
        // Dónde está el foco y los textos que no lo reciben.
        void AnnounceContents();
        // La ventana vuelve a tener el foco: el narrador recuerda dónde se quedó (el lector lo sabe por UIA).
        void NarratePlace();
        // Enseña en el menú algo que se acaba de decir: la franja de estado no se ve mientras está abierto.
        void ShowMessage(const FString& Message);

    private:
        void Build();
        void ShowMainPage();
        void ApplySettings();
        void Save();
        void RefreshValues();
        void PaintSubtitles(const FWidgetContext& Context, Renderer::FUIDrawList& Out);
        void TrackMouse(uint32 Message);
        void FlushAnnouncements();
        [[nodiscard]] FString DescribeFocus() const;
        // Enseña el botón Cancelar mientras se espera una tecla.
        void UpdateCapture();
        [[nodiscard]] ERemapPress FilterCapture(FKey Key) const;

        FWindow* Window = nullptr;
        FRuntimeGame* Game = nullptr;
        FInputDemo* Input = nullptr;
        FGameSpeech* Speech = nullptr;
        FCallbacks Callbacks;
        FWidgetNavigator Navigator;
        FWidgetElementSource Elements{Navigator};
        FWidgetTheme Theme;
        FGameAccessibilitySettings Settings;
        FOptionsMenu Options;
        FSubtitleQueue Subtitles;
        double SaveIn = 0.0; // segundos hasta guardar; 0 = nada pendiente
        bool bOpen = false;
        bool bSilenceHeld = false; // LT, que es analógico: calla una vez por pulsación
        bool bReadHeld = false;
        bool bMouseOver = false; // Windows está mandando el ratón a esta ventana

        // Los posee el árbol, que está en la raíz del recolector.
        UWidget* Root = nullptr;
        UPanelWidget* MainPage = nullptr;
        UButton* OptionsButton = nullptr;
        USubtitleBox* SubtitleBox = nullptr; // en la raíz por su cuenta
        UProgressBar* Beacons = nullptr;
        UTextBlock* Instructions = nullptr; // nulo si el juego no las tiene
        UScrollBox* MessageArea = nullptr;
        UTextBlock* MessageText = nullptr;
        UButton* CancelButton = nullptr;
        UWidget* CaptureFocus = nullptr; // dónde estaba el foco al pedir la tecla

        // Un clic puede mover el foco y cambiar un valor a la vez: se junta en una frase al final del fotograma.
        bool bFocusChanged = false;
        FString PendingValue;
        FString PendingTitle; // la página que se acaba de abrir
    };
}
