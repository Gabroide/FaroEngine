// PlayView.h — la ventana en la que se ve y se maneja una partida del editor (etapa 14B).
//
// La misma vista vale dentro del panel Viewport, como ventana hija, y en una ventana aparte. Tiene su propio dispositivo de
// Direct3D: así la partida no comparte nada con la vista de edición, que espera intacta debajo.
//
// Debajo de la imagen hay una franja de texto con lo último que se ha dicho, los subtítulos y el estado: lo que se oye
// también se ve. Si Direct3D falla la partida sigue, porque también se puede jugar de oído.
//
// ENTRADA: solo llega al juego con el foco en la vista y el control cedido. Las teclas de función, Esc y todo lo que lleva
// Alt nunca son del juego: son la salida, y no se pueden perder (sin trampa de foco).
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <vector>

#include "AccessibleWindowRoot.h"
#include "Accessibility/GameAccessibilitySettings.h"
#include "EditorContext.h"
#include "Input/InputConfig.h"
#include "Json/Json.h"
#include "InputDevice.h"
#include "Play/PlaySession.h"
#include "SceneViewport.h"
#include "UI/Subtitles.h"

namespace Faro::Editor
{
    struct FPlayViewDesc
    {
        EPlayMode Mode = EPlayMode::Play;
        FJsonValue Level;
        FString ProjectName;
        HWND Parent = nullptr; // nulo: ventana aparte
        HWND Editor = nullptr; // la ventana principal: ir a ella suelta el teclado
        SIZE WindowSize = {1280, 720}; // de la ventana aparte, a escala 100 %
        Renderer::FOrbitCamera Camera; // desde dónde se mira al simular
        // Órdenes del menú de la ventana aparte: las mismas del menú del editor. El nombre es su identificador.
        std::vector<std::pair<FName, FString>> MenuCommands;
        std::function<void(FName Command)> RunCommand;
        std::function<void(POINT Screen)> ShowMenu; // el contextual, solo dentro del panel
        // Ha cambiado la pausa o quién tiene el teclado.
        std::function<void()> OnStateChanged;
    };

    class FPlayView
    {
    public:
        explicit FPlayView(FEditorContext& InContext);
        ~FPlayView();
        FPlayView(const FPlayView&) = delete;
        FPlayView& operator=(const FPlayView&) = delete;

        // Si falla, OutError es una frase para leer en voz alta.
        bool Start(FPlayViewDesc InDesc, FString& OutError);
        // Devuelve cuántos milisegundos puede dormir el bucle.
        [[nodiscard]] DWORD Tick(double DeltaSeconds);

        [[nodiscard]] HWND GetHandle() const noexcept { return Hwnd; }
        [[nodiscard]] bool IsOwnWindow() const noexcept { return Desc.Parent == nullptr; }
        // Se ha cerrado la ventana aparte: hay que terminar la partida.
        [[nodiscard]] bool WantsToClose() const noexcept { return bCloseRequested; }
        [[nodiscard]] const FPlaySession& GetSession() const noexcept { return Session; }

        // ¿Es esta tecla del juego y no una orden del editor?
        [[nodiscard]] bool WantsKey(UINT Key, bool bAlt) const;
        void SetControl(bool bInControl);
        void SetPaused(bool bPaused);
        // Dicen ellas el resultado. Falso al simular, o si no se ha podido.
        bool SaveGame() { return Session.SaveGame(); }
        bool LoadGame() { return Session.LoadGame(); }
        void ToggleMouseLook();
        void CenterView();
        [[nodiscard]] bool IsMouseLookEnabled() const;
        // Verdadero si la orden de cámara tiene sentido al simular.
        bool MoveCamera(EViewportCameraAction Action);
        [[nodiscard]] FString DescribeStatus() const { return Session.DescribeStatus(); }
        [[nodiscard]] FString DescribeSurroundings() const { return Session.DescribeSurroundings(); }
        // Las teclas del juego, como están ahora.
        [[nodiscard]] FString DescribeControls() const;
        // Han cambiado la letra, los colores o la escala.
        void Refresh();

    private:
        class FScene;
        static LRESULT CALLBACK WindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);
        static LRESULT CALLBACK ImageProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);
        LRESULT HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam);
        bool HandleCameraMouse(UINT Message, WPARAM WParam, LPARAM LParam);
        [[nodiscard]] bool HandleCameraKey(UINT Key);
        void HandleRawInput(LPARAM LParam);
        [[nodiscard]] bool LoadControls(FString& OutError);
        void StartRenderer();
        void ReadInput();
        void Render();
        void Paint();
        void Layout();
        void UpdateText();
        void UpdateAccessibleName();
        void Say(const FString& Text, AccessibilityKit::EAnnounceCue Cue, const char* Group,
                 AccessibilityKit::EAnnounceImportance Importance = AccessibilityKit::EAnnounceImportance::Essential);
        [[nodiscard]] int MeasureStrip(HWND Label, int Width) const;
        [[nodiscard]] FText GetHint() const;

        FEditorContext& Context;
        FPlayViewDesc Desc;
        HWND Hwnd = nullptr;
        HWND Image = nullptr;
        // La franja: lo último que se ha dicho y, aparte, las teclas. Son textos estándar, así que un lector o una línea braille
        // los pueden releer, y las teclas no se cortan por largo que sea lo de arriba.
        HWND MessageLabel = nullptr;
        HWND HintLabel = nullptr;
        std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

        FInputConfig Config;
        std::vector<std::unique_ptr<FInputMappingContext>> InputContexts; // antes que Mapper, que los usa
        FInputMapper Mapper;
        FInputDevice Device;
        FInputState NeutralState;
        bool bWaitForRelease = false; // el clic o el Intro con los que se toma el control no son del juego
        FGameAccessibilitySettings Accessibility;

        FPlaySession Session; // antes que Scene, que la lee
        std::unique_ptr<FScene> Scene;
        Renderer::FRenderDevice Graphics;
        Renderer::FShaderLibrary Shaders;
        Renderer::FSceneViewport Viewport;
        bool bCanRender = false;
        bool bOccluded = false;

        FSubtitleQueue Subtitles;
        FString LastMessage;
        std::wstring MessageText;
        std::wstring HintText;
        double NextTextUpdate = 0.0;
        POINT DragPoint = {};
        bool bDragging = false;
        bool bDragMoved = false; // el botón derecho sin mover abre el menú
        AccessibilityKit::FAccessibleWindowRoot* PreviousTarget = nullptr; // quién hablaba antes que esta ventana
        bool bCloseRequested = false;
        bool bStarted = false;
    };
}
