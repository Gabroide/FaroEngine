// AnimCanvas.h — modelo del editor de máquinas de estados (etapa 13B): qué hay, dónde está, qué está elegido y
// qué hace el ratón. Sin ventanas ni Direct2D: el panel le pasa las órdenes y dibuja lo que hay aquí.
//
// El árbol, el lienzo y la lista de problemas comparten ESTA selección y ESTE historial: no hay una vista
// «accesible» aparte que se pueda quedar atrás.
//
// Coordenadas como en el lienzo de grafos: el lienzo mide la letra siempre igual y la escala la pone el tamaño
// de letra del editor por el zoom.
//
// Unir dos estados no exige arrastrar: un clic en el conector y otro en el destino. Al terminar no se crea
// nada todavía: se piden antes las condiciones, porque una transición sin ellas se cumple siempre.
#pragma once

#include <functional>

#include "Animation/AnimStateMachine.h"
#include "Graph/GraphCanvas.h" // FGraphRect

namespace Faro::Editor
{
    enum class EAnimItem : uint8
    {
        None,
        State,
        Transition,
        Notify,
        Parameter, // por nombre: no tienen número
    };

    struct FAnimRef
    {
        EAnimItem Kind = EAnimItem::None;
        int32 Id = 0;
        FName Name;
        friend bool operator==(const FAnimRef&, const FAnimRef&) = default;
    };

    // Una transición dibujada: flecha de un borde a otro con un recuadro en medio, que es donde se pulsa.
    struct FAnimWire
    {
        int32 Id = 0;
        FVector2 Start;
        FVector2 End;
        FGraphRect Label;
        int32 Priority = 1; // entre las que salen del mismo estado: lo que se escribe en el recuadro
    };

    enum class EAnimGesture : uint8
    {
        None,
        Selected,
        Moved,
        WireStarted,
        WireCancelled,
        Connect, // pide una transición de From a To
        Edit,    // doble clic en lo elegido
    };
    struct FAnimGestureResult
    {
        EAnimGesture Kind = EAnimGesture::None;
        int32 From = 0;
        int32 To = 0;
    };

    class FAnimCanvas
    {
    public:
        static constexpr float NominalFontSize = 14.0f;
        static constexpr float StateWidth = 210.0f;
        static constexpr float StateHeight = 78.0f;
        static constexpr float HeaderHeight = 30.0f;
        static constexpr float ConnectorSize = 28.0f; // de sobra para acertar con el ratón
        static constexpr float LabelWidth = 34.0f;
        static constexpr float LabelHeight = 26.0f;
        static constexpr float MoveStep = 20.0f;

        // --- Documento ------------------------------------------------------------------------------
        void SetMachine(FAnimStateMachine InMachine); // olvida el historial
        [[nodiscard]] const FAnimStateMachine& GetMachine() const noexcept { return Machine; }
        [[nodiscard]] uint64 GetState() const noexcept { return State; } // cambia con cada cambio
        [[nodiscard]] bool IsModified() const noexcept { return State != SavedState; }
        void MarkSaved() noexcept { SavedState = State; }
        bool Undo() { return Step(UndoSteps, RedoSteps); }
        bool Redo() { return Step(RedoSteps, UndoSteps); }
        [[nodiscard]] FString GetUndoLabel() const { return UndoSteps.empty() ? FString() : UndoSteps.back().Label; }
        [[nodiscard]] FString GetRedoLabel() const { return RedoSteps.empty() ? FString() : RedoSteps.back().Label; }

        // --- Cambios --------------------------------------------------------------------------------
        // Con Id 0 (o sin nombre anterior) lo añaden; si no, sustituyen al que hay. Lo dejan elegido. Si devuelven
        // falso, OutError dice por qué y nada ha cambiado.
        bool SaveState(FAnimState Value, FString& OutError);
        bool SaveTransition(FAnimTransition Value, FString& OutError);
        bool SaveNotify(FAnimNotify Value, FString& OutError);
        // Al cambiar de nombre, los estados y las condiciones que lo usaban siguen usándolo.
        bool SaveParameter(FName OldName, FAnimParameter Value, FString& OutError);
        bool SetMeshPath(const FString& Path);
        bool SetEntry(int32 StateId);
        // Lo elegido. Un estado se lleva sus transiciones; un parámetro en uso no se borra.
        bool DeleteSelection(FString& OutError);
        // Antes (-1) o después (1) entre las que salen del mismo estado: gana la primera que se cumple.
        bool MovePriority(int32 Direction);
        [[nodiscard]] bool CanMovePriority(int32 Direction) const;
        bool MoveSelected(const FVector2& Delta);

        // Propuestas para los diálogos: nombre sin repetir y valores que ya sirven.
        [[nodiscard]] FAnimState MakeState(const FString& Clip) const;
        [[nodiscard]] FAnimTransition MakeTransition(int32 From, int32 To) const;
        [[nodiscard]] FAnimNotify MakeNotify(const FString& Clip) const;
        [[nodiscard]] FAnimParameter MakeParameter() const;

        // --- Selección ------------------------------------------------------------------------------
        [[nodiscard]] const FAnimRef& GetSelection() const noexcept { return Selection; }
        [[nodiscard]] bool IsSelected(EAnimItem Kind, int32 Id) const noexcept { return Selection.Kind == Kind && Selection.Id == Id; }
        bool Select(const FAnimRef& Item); // falso si no existe
        void ClearSelection() { Selection = {}; }
        // El estado elegido o, con una transición elegida, del que sale.
        [[nodiscard]] int32 GetCurrentState() const;
        // Izquierda y derecha: el estado anterior o siguiente; en una transición, su origen o su destino.
        bool StepState(int32 Direction);
        // Abajo y arriba: las transiciones que salen del estado, en su orden. Antes de la primera está el estado.
        bool StepTransition(int32 Direction);
        [[nodiscard]] TArray<int32> GetTransitionsFrom(int32 StateId) const;
        [[nodiscard]] int32 GetPriority(int32 TransitionId) const; // desde 1

        // --- Con palabras ---------------------------------------------------------------------------
        [[nodiscard]] FString GetItemName(const FAnimRef& Item) const; // «Andar», «De Andar a Correr», «Paso»
        [[nodiscard]] FString Describe(const FAnimRef& Item) const;    // todo, con lo que entra y lo que sale
        [[nodiscard]] FString DescribeMachine() const;                 // «4 estados, 9 transiciones…»

        // --- Vista ----------------------------------------------------------------------------------
        void SetBaseScale(float Scale) { BaseScale = Scale; }
        void SetViewSize(const FVector2& Size) { ViewSize = Size; }
        [[nodiscard]] const FVector2& GetViewSize() const noexcept { return ViewSize; }
        [[nodiscard]] float GetScale() const noexcept { return BaseScale * Zoom; }
        [[nodiscard]] float GetZoom() const noexcept { return Zoom; }
        [[nodiscard]] FVector2 ToCanvas(const FVector2& Screen) const { return Origin + Screen / GetScale(); }
        [[nodiscard]] FVector2 ToScreen(const FVector2& Point) const { return (Point - Origin) * GetScale(); }
        void SetZoom(float NewZoom, const FVector2& Anchor);
        void Pan(const FVector2& ScreenDelta) { Origin = Origin - ScreenDelta / GetScale(); }
        void Frame();
        void RevealSelection();
        [[nodiscard]] static FGraphRect GetStateRect(const FAnimState& Value);
        [[nodiscard]] static FGraphRect GetConnectorRect(const FAnimState& Value);
        [[nodiscard]] TArray<FAnimWire> GetWires() const;

        // --- Ratón, en píxeles de pantalla ------------------------------------------------------------
        // bSelectOnly: mientras se prueba, un clic elige pero no arrastra ni empieza una transición.
        FAnimGestureResult MouseDown(const FVector2& Screen, bool bSelectOnly = false);
        bool MouseMove(const FVector2& Screen); // verdadero si hay que redibujar
        FAnimGestureResult MouseUp(const FVector2& Screen);
        FAnimGestureResult DoubleClick(const FVector2& Screen);
        bool SelectUnderMouse(const FVector2& Screen);
        [[nodiscard]] FAnimRef HitTest(const FVector2& Point) const; // coordenadas del lienzo
        [[nodiscard]] int32 HitConnector(const FVector2& Point) const;
        [[nodiscard]] int32 GetPendingWire() const noexcept { return WireFrom; } // 0 = ninguna
        [[nodiscard]] const FVector2& GetMousePosition() const noexcept { return Mouse; }
        [[nodiscard]] bool IsDragging() const noexcept { return DragState != 0; }
        [[nodiscard]] bool IsPanning() const noexcept { return bPanning; }
        // Deshace lo que esté a medias. Falso si no había nada.
        bool CancelGesture();

    private:
        struct FStep
        {
            FAnimStateMachine Machine;
            uint64 State = 0;
            FString Label;
        };
        // bMerge: se une al paso anterior si es el mismo cambio seguido (mover con las flechas).
        bool Edit(const FString& Label, const std::function<bool()>& Change, bool bMerge = false);
        void PushStep(FAnimStateMachine Before, const FString& Label);
        bool Step(TArray<FStep>& From, TArray<FStep>& To);
        [[nodiscard]] bool Exists(const FAnimRef& Item) const;
        void SanitizeSelection();
        [[nodiscard]] FString MakeUniqueStateName(const FString& Base) const;
        [[nodiscard]] FVector2 FindFreePosition() const;

        FAnimStateMachine Machine;
        TArray<FStep> UndoSteps;
        TArray<FStep> RedoSteps;
        uint64 State = 1;
        uint64 LastState = 1;
        uint64 SavedState = 1;
        FAnimRef Selection;

        float BaseScale = 1.0f;
        float Zoom = 1.0f;
        FVector2 Origin{-40.0f, -40.0f};
        FVector2 ViewSize{800.0f, 600.0f};

        FVector2 Mouse;     // en el lienzo
        FVector2 PressedAt; // en pantalla
        int32 WireFrom = 0;
        bool bWirePressed = false; // el botón sigue pulsado desde el conector
        int32 DragState = 0;
        bool bMoved = false;
        FAnimStateMachine BeforeDrag;
        FVector2 GrabOffset;
        bool bPanning = false;
    };
}
