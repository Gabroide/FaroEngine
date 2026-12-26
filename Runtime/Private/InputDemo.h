// InputDemo.h — demostración de la etapa 02B dentro del Runtime: acciones de un juego de
// ejemplo asignadas a teclado, ratón y mando, remapeo en vivo y opciones de accesibilidad.
//
// Controles (también en el panel y en la descripción UIA de la ventana):
//  - Mover: WASD o palanca izquierda; mantener el botón izquierdo del ratón avanza (05C: así se
//    puede jugar solo con el ratón, girando con él).
//  - Mirar: ratón (desplazamiento). Girar la cámara: flechas o palanca derecha (velocidad).
//  - Centrar la cámara detrás del personaje: R o botón superior derecho (RB).
//  - Saltar: Espacio, botón derecho o A.          - Disparar: F o gatillo derecho.
//  - Agacharse: C, botón central o B (admite "mantener -> conmutar").
//  - Interactuar: E, botón lateral trasero o X (una pulsación).
//  - Inspeccionar: doble toque de Q, doble clic del botón lateral delantero o doble toque de Y.
//  - Remapear Saltar: F2 o botón Vista; después, la tecla nueva (Escape o B cancelan; 10 s máximo).
//    La tecla nueva sustituye a la asignación del mismo dispositivo (teclado, ratón o mando).
//  - Mantener o conmutar: F3 o doble toque de la palanca izquierda.
//  - Restablecer asignaciones: F4 o doble toque de la palanca derecha.
//  - Abrir el menú, que pausa el juego: Escape o Start (12A). Mientras está abierto, la entrada es suya.
//  - Leer el estado del personaje: F7 o LB (05C: así quien juega solo con mando también puede
//    orientarse). F5 (pausar sin menú) y F7 los atiende la ventana; aquí solo el mando.
// Las tres órdenes también están en el menú de la ventana (clic en el icono o Alt+Espacio), para
// hacerlas solo con el ratón. Pasarán a ser Comandos cuando exista ese sistema.
// Los ajustes se guardan en Saved/Config/Input.json junto al ejecutable y se cargan al arrancar.
#pragma once

#include <functional>

#include "Input/InputMapping.h"
#include "InputDevice.h"

namespace Faro
{
    class FWindow;

    class FInputDemo
    {
    public:
        // Frase para el lector de pantalla (se anuncia) y la consola.
        using FAnnounceFunction = std::function<void(const FString& Message)>;

        FInputDemo();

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
        // Mientras se espera la tecla nueva del remapeo el juego no debe recibir entrada.
        [[nodiscard]] bool IsCapturing() const noexcept { return bCapturing; }
        // Controles de juego en una frase (para el panel y la ayuda).
        [[nodiscard]] static FString DescribeGameControls();

        // Interfaz que se queda la entrada mientras está abierta (el menú). Recibe el estado del fotograma y
        // devuelve si era suya. El juego ve entonces una entrada vacía: nada queda pulsado a medias.
        using FUIInputFunction = std::function<bool(const FInputState& State, double Now, const FInputAccessibilityOptions& Options)>;
        void SetUIInput(FUIInputFunction Function) { UIInput = std::move(Function); }

        // Órdenes del sistema: las conecta el Runtime. LB hace lo mismo que F7.
        TMulticastDelegate<> OnMenuRequested; // Escape o Start
        TMulticastDelegate<> OnCaptureStarting; // va a pedir una tecla para Saltar
        TMulticastDelegate<> OnReadStatusRequested;
        TMulticastDelegate<> OnSilenceRequested; // LT: callar al narrador; en el teclado, Ctrl
        TMulticastDelegate<> OnSonarRequested; // cruceta arriba; en el teclado, F8

        // Se emite cuando cambia el conjunto de acciones activas.
        TMulticastDelegate<> OnActiveActionsChanged;

    private:
        void Announce(const FString& Message);
        void Save();
        void StartCapture();
        void ToggleHoldMode();
        void ResetBindings();
        void HandleCapture();
        // Motivo por el que una tecla no puede ser la de Saltar, o vacío si sirve.
        [[nodiscard]] FString CheckJumpKey(FKey Key) const;
        [[nodiscard]] FString DescribeJumpKeys() const;

        FInputDevice Device;
        FInputMapper Mapper;
        FInputMappingContext GameContext{"Juego"};
        FInputMappingContext SystemContext{"Sistema"};
        FAnnounceFunction AnnounceFunction;
        FUIInputFunction UIInput;
        FInputState NeutralState; // sin nada pulsado
        bool bWaitForRelease = false; // el A o el Espacio que cierra el menú no debe hacer saltar al personaje
        bool bCapturing = false;
        bool bCaptureArmed = false; // la tecla que inició la captura ya se soltó
        double CaptureDeadline = 0.0;
        FString LastActiveDescription;
        // El título y la descripción UIA se actualizan como mucho 4 veces por segundo: con el
        // ratón, "Mirar" empieza y termina sin parar y los lectores leerían cada cambio.
        bool bActiveChangePending = false;
        double NextActiveBroadcast = 0.0;
    };
}
