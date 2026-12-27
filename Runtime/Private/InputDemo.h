// InputDemo.h — demostración de la etapa 02B dentro del Runtime: acciones de un juego de
// ejemplo asignadas a teclado, ratón y mando, remapeo en vivo y opciones de accesibilidad.
//
// Las acciones y sus teclas de serie están en Content/Config/Controles.json (Input/InputConfig.h). Todas las que son
// una pulsación se cambian en el menú de opciones (12D). Aquí solo se conectan las órdenes con lo que hacen.
//  - F2 o botón Vista: cambiar la tecla de Saltar sin pasar por el menú.
//  - F3 o doble toque de la palanca izquierda: mantener o conmutar.
//  - F4 o doble toque de la palanca derecha: restablecer las teclas.
// Las tres están también en el menú de la ventana (clic en el icono o Alt+Espacio), para hacerlas solo con el ratón.
// Los ajustes se guardan en Saved/Config/Input.json junto al ejecutable y se cargan al arrancar.
#pragma once

#include <functional>

#include "Input/InputRemapping.h"
#include "InputDevice.h"

namespace Faro
{
    class FWindow;

    class FInputDemo
    {
    public:
        // Frase para el lector de pantalla (se anuncia) y la consola.
        using FAnnounceFunction = std::function<void(const FString& Message)>;

        bool Initialize(FWindow& Window, FAnnounceFunction InAnnounce);
        void Shutdown();
        // Una vez por fotograma, antes de la lógica del juego.
        void Tick();

        // "Saltar, Mover" o "ninguna".
        [[nodiscard]] FString DescribeActiveActions() const;
        // Bloque de texto para el panel y la descripción UIA.
        [[nodiscard]] FString BuildStatusText() const;

        // El mapper lo consulta el controlador del jugador (APlayerController, 05C).
        [[nodiscard]] const FInputMapper& GetMapper() const noexcept { return Mapper; }
        [[nodiscard]] FInputMapper& GetMapper() noexcept { return Mapper; } // para el menú de opciones
        [[nodiscard]] const FInputConfig& GetConfig() const noexcept { return Config; }
        [[nodiscard]] FInputState& GetState() noexcept { return Device.GetState(); } // para la sesión automática (15A)
        // Mientras se espera la tecla nueva del remapeo el juego no debe recibir entrada.
        [[nodiscard]] bool IsCapturing() const noexcept { return Remapping.IsActive(); }
        void StartCapture(const FRemapTarget& Target);
        void CancelCapture(); // no hace nada si no se estaba esperando una tecla
        // Dónde ha caído un clic mientras se espera la tecla: lo sabe quien dibuja la pantalla.
        void SetCaptureFilter(std::function<ERemapPress(FKey Key)> Filter) { Remapping.Filter = std::move(Filter); }
        void ResetBindings();
        void Save(); // si falla, lo dice
        // Si se está apretando alguna de sus teclas, aunque la entrada sea ahora de la interfaz.
        [[nodiscard]] bool IsActionKeyDown(FName Action) const;
        // Las teclas de cada acción, como están ahora (para el panel y la ayuda).
        [[nodiscard]] FString DescribeGameControls() const;

        // Interfaz que se queda la entrada mientras está abierta (el menú). Recibe el estado del fotograma y
        // devuelve si era suya. El juego ve entonces una entrada vacía: nada queda pulsado a medias.
        using FUIInputFunction = std::function<bool(const FInputState& State, double Now, const FInputAccessibilityOptions& Options)>;
        void SetUIInput(FUIInputFunction Function) { UIInput = std::move(Function); }

        // Órdenes del sistema: las conecta el Runtime. LB hace lo mismo que F7.
        TMulticastDelegate<> OnMenuRequested; // Escape o Start
        TMulticastDelegate<> OnBindingsChanged; // una tecla nueva, o todas restablecidas
        TMulticastDelegate<> OnReadStatusRequested;
        TMulticastDelegate<> OnSilenceRequested; // LT: callar al narrador; en el teclado, Ctrl
        TMulticastDelegate<> OnSaveRequested; // 15A
        TMulticastDelegate<> OnLoadRequested;
        TMulticastDelegate<> OnSonarRequested; // cruceta arriba; en el teclado, F8

        // Se emite cuando cambia el conjunto de acciones activas.
        TMulticastDelegate<> OnActiveActionsChanged;

    private:
        void Announce(const FString& Message);
        void ToggleHoldMode();
        void HandleCapture();
        // Lo que hay que añadir al aviso: vacío si se ha guardado.
        [[nodiscard]] FString SaveSettings();
        [[nodiscard]] FString DescribeKeys(FName ActionName) const;

        // La del dispositivo de la tecla nueva: pulsar un botón del ratón cambia la del ratón.
        inline static const FRemapTarget JumpTarget{"Juego", "Saltar", FRemapTarget::SameDevice};

        FInputDevice Device;
        FInputConfig Config;
        std::vector<std::unique_ptr<FInputMappingContext>> Contexts; // antes que Mapper, que los usa
        FInputMapper Mapper;
        FInputRemapSession Remapping{Mapper, Config};
        FAnnounceFunction AnnounceFunction;
        FUIInputFunction UIInput;
        FInputState NeutralState; // sin nada pulsado
        bool bWaitForRelease = false; // el A o el Espacio que cierra el menú no debe hacer saltar al personaje
        FString LastActiveDescription;
        // El título y la descripción UIA se actualizan como mucho 4 veces por segundo: con el
        // ratón, "Mirar" empieza y termina sin parar y los lectores leerían cada cambio.
        bool bActiveChangePending = false;
        double NextActiveBroadcast = 0.0;
    };
}
