// GraphCanvas.h — modelo del lienzo de grafos (etapa 11C): qué hay, dónde está y qué hace el ratón.
//
// Lógica pura, sin ventanas ni Direct2D: el panel le pasa el ratón y las órdenes, y dibuja lo que hay aquí.
// Así las pruebas crean un grafo entero solo con el ratón, igual que una persona.
//
// Coordenadas:
//  - Pantalla: píxeles desde la esquina del lienzo.
//  - Lienzo: unidades en las que la letra mide siempre lo mismo (NominalFontSize). El tamaño de letra de
//    Windows y del editor entra en la escala (SetBaseScale): con letra grande crece todo a la vez y los nodos
//    no se pisan, y las posiciones guardadas valen para cualquiera.
//
// Conectar no exige arrastrar: un clic en un pin deja el cable enganchado al ratón y el siguiente lo suelta.
// Mantener el botón mientras se mueve es difícil o imposible para mucha gente.
#pragma once

#include <functional>
#include <optional>
#include <set>

#include "Graph/GraphAsset.h"
#include "Graph/GraphCatalog.h"

namespace Faro::Editor
{
    struct FGraphRect
    {
        float X = 0.0f;
        float Y = 0.0f;
        float Width = 0.0f;
        float Height = 0.0f;

        [[nodiscard]] float Right() const noexcept { return X + Width; }
        [[nodiscard]] float Bottom() const noexcept { return Y + Height; }
        [[nodiscard]] FVector2 Center() const noexcept { return {X + Width * 0.5f, Y + Height * 0.5f}; }
        [[nodiscard]] bool Contains(const FVector2& Point) const noexcept
        {
            return Point.X >= X && Point.X <= Right() && Point.Y >= Y && Point.Y <= Bottom();
        }
        [[nodiscard]] bool Contains(const FGraphRect& Other) const noexcept
        {
            return Other.X >= X && Other.Right() <= Right() && Other.Y >= Y && Other.Bottom() <= Bottom();
        }
        [[nodiscard]] bool Intersects(const FGraphRect& Other) const noexcept
        {
            return X < Other.Right() && Other.X < Right() && Y < Other.Bottom() && Other.Y < Bottom();
        }
    };

    // «Sí», «90», «vacío»: como se enseña y se lee.
    [[nodiscard]] FString DescribeGraphValue(const Scripting::FGraphValue& Value);

    struct FGraphPinLayout
    {
        FGraphPinEnd End;
        Scripting::EGraphType Type = Scripting::EGraphType::Exec;
        FVector2 Center; // del dibujo del pin
        FGraphRect LabelRect;
        FString Label;
        FString Value;         // lo que vale una entrada sin conectar; vacío si no se enseña
        bool bEditable = false; // Value se puede cambiar (el objeto de una llamada, no)
        FGraphRect ValueRect;
        bool bConnected = false;
    };

    struct FGraphNodeLayout
    {
        int32 Id = 0;
        FGraphRect Rect;
        FString Title;
        TArray<FGraphPinLayout> Pins; // entradas y después salidas
    };

    // Un nodo o un comentario: lo que se recorre con las flechas.
    struct FGraphItem
    {
        int32 Id = 0;
        bool bComment = false;

        bool operator==(const FGraphItem&) const = default;
    };

    enum class EGraphHit : uint8
    {
        None,
        Pin,
        Value, // el recuadro con el valor de una entrada
        Node,
        Wire,
        Comment, // su título: el interior se comporta como el fondo
        CommentCorner,
    };

    struct FGraphHit
    {
        EGraphHit Kind = EGraphHit::None;
        int32 Id = 0; // nodo o comentario
        FGraphPinEnd Pin;
        Scripting::FGraphConnection Wire;
    };

    // Lo que ha pasado con el ratón, para que el panel lo diga o abra lo que toque.
    struct FGraphGestureResult
    {
        enum class EKind : uint8
        {
            None,
            Selection,
            Moved,
            WireStarted, // el cable queda enganchado al ratón
            Connected,
            Rejected,    // Message dice por qué
            Search,      // soltado en vacío: elegir en Position un nodo que encaje con Pin
            EditValue,   // Pin
            EditComment, // Id
        };
        EKind Kind = EKind::None;
        FString Message;
        FVector2 Position; // en el lienzo
        FGraphPinEnd Pin;
        int32 Id = 0;
    };

    class FGraphCanvas
    {
    public:
        static constexpr float NominalFontSize = 12.0f;
        static constexpr float HeaderHeight = 28.0f;
        static constexpr float RowHeight = 24.0f;
        static constexpr float PinRadius = 6.0f;
        static constexpr float CommentTitleHeight = 26.0f;
        static constexpr float CommentCornerSize = 20.0f;
        static constexpr float GridStep = 10.0f;
        static constexpr float MinZoom = 0.25f;
        static constexpr float MaxZoom = 3.0f;
        static constexpr size_t MaxUndoSteps = 100;

        FGraphCanvas();

        // --- Documento ----------------------------------------------------------------------------
        // Deja el lienzo como recién abierto: sin selección, sin historial y sin cambios.
        void SetDocument(Scripting::FGraphDocument NewDocument);
        [[nodiscard]] const Scripting::FGraphDocument& GetDocument() const noexcept { return Document; }
        [[nodiscard]] const Scripting::FGraph& GetGraph() const noexcept { return Document.Graph; }
        [[nodiscard]] bool IsModified() const noexcept { return State != SavedState; }
        void MarkSaved() noexcept { SavedState = State; }
        // Obliga a guardar aunque no haya cambios (un grafo nuevo que aún no está en el disco).
        void MarkUnsaved() noexcept { SavedState = 0; }
        // Cambia con cada edición, también al deshacer.
        [[nodiscard]] uint64 GetState() const noexcept { return State; }
        // Con un motivo, nada cambia el grafo hasta que se quite: se puede recorrer y elegir, y quien intente
        // editar con el ratón recibe el motivo. Para cuando hay un texto sin aplicar (11E).
        void SetLock(FString Reason);
        [[nodiscard]] bool IsLocked() const noexcept { return !LockReason.IsEmpty(); }
        // Lo que sale de editar el texto, en un solo paso. Falso si es lo mismo que ya había.
        bool ReplaceDocument(const FString& Label, Scripting::FGraphDocument NewDocument);

        // --- Cambios (cada uno, un paso para deshacer) ----------------------------------------------
        // Con From, además lo conecta. Devuelve el Id, o 0.
        // Un evento personalizado con sus parámetros: lo pide el diseñador de interfaces (12C).
        int32 AddCustomEvent(FName Name, const TArray<Scripting::FGraphParameter>& Parameters, FString* OutError = nullptr);
        int32 AddNode(const FGraphCatalogEntry& Entry, const FVector2& Position, const FGraphPinEnd* From = nullptr, FString* OutError = nullptr);
        // Lo pone en el camino, a continuación de una salida de ejecución: lo que venía después sigue ahora al
        // nodo nuevo. Devuelve su Id, o 0.
        int32 InsertNode(const FGraphCatalogEntry& Entry, const FVector2& Position, const FGraphPinEnd& From, FString* OutError = nullptr);
        bool Connect(const FGraphPinEnd& A, const FGraphPinEnd& B, FString* OutError = nullptr);
        // Quita el cable elegido o, si no hay, todos los del pin actual. Devuelve cuántos.
        int32 Disconnect();
        // Quita los nodos, los comentarios y el cable elegidos. Devuelve cuántos.
        int32 DeleteSelection();
        bool SetPinValue(const FGraphPinEnd& Pin, const Scripting::FGraphValue& Value, FString* OutError = nullptr);
        bool AddVariable(FName Name, const Scripting::FGraphType& Type, FString* OutError = nullptr);
        bool RemoveVariable(FName Name);
        // Alrededor de los nodos elegidos o, si no hay, en Position. Devuelve su Id.
        int32 AddComment(const FString& Text, const FVector2& Position);
        bool SetCommentText(int32 Id, const FString& Text);
        // Mueve la esquina inferior derecha del comentario elegido. Falso si no hay uno solo o ya no puede encoger.
        bool ResizeComment(const FVector2& Delta, bool bMerge);
        // Mueve lo elegido. bMerge: amplía el paso anterior (tecla mantenida).
        bool MoveSelection(const FVector2& Delta, bool bMerge);

        [[nodiscard]] bool CanUndo() const noexcept { return !UndoSteps.empty() && !IsGesturing() && !IsLocked(); }
        [[nodiscard]] bool CanRedo() const noexcept { return !RedoSteps.empty() && !IsGesturing() && !IsLocked(); }
        [[nodiscard]] FString GetUndoLabel() const { return UndoSteps.empty() ? FString() : UndoSteps.back().Label; }
        [[nodiscard]] FString GetRedoLabel() const { return RedoSteps.empty() ? FString() : RedoSteps.back().Label; }
        bool Undo() { return Step(UndoSteps, RedoSteps); }
        bool Redo() { return Step(RedoSteps, UndoSteps); }

        // --- Selección ------------------------------------------------------------------------------
        [[nodiscard]] const std::set<int32>& GetSelectedNodes() const noexcept { return SelectedNodes; }
        [[nodiscard]] const std::set<int32>& GetSelectedComments() const noexcept { return SelectedComments; }
        [[nodiscard]] const std::optional<Scripting::FGraphConnection>& GetSelectedWire() const noexcept { return SelectedWire; }
        // El pin sobre el que actúan las órdenes: el último pulsado o al que se ha ido con las flechas.
        [[nodiscard]] const std::optional<FGraphPinEnd>& GetCurrentPin() const noexcept { return CurrentPin; }
        // El último nodo elegido, o 0.
        [[nodiscard]] int32 GetMainNode() const noexcept { return SelectedNodes.contains(MainNode) ? MainNode : 0; }
        [[nodiscard]] bool HasSelection() const noexcept { return !SelectedNodes.empty() || !SelectedComments.empty() || SelectedWire.has_value(); }
        void ClearSelection();
        void SelectNode(int32 Id, bool bAdd = false);
        void DeselectNode(int32 Id);
        void SelectComment(int32 Id, bool bAdd = false);
        void DeselectComment(int32 Id);
        void SelectPin(const FGraphPinEnd& Pin);
        void SelectAll();
        // Los nodos y comentarios, de izquierda a derecha y de arriba abajo.
        [[nodiscard]] const TArray<FGraphItem>& GetItemOrder() const;
        // Dónde está el teclado. Suele ser lo último elegido, pero puede estar en algo sin elegir: así se
        // reúnen varios sueltos sin ratón.
        [[nodiscard]] const std::optional<FGraphItem>& GetCursor() const noexcept { return Cursor; }
        [[nodiscard]] bool IsSelected(const FGraphItem& Item) const { return (Item.bComment ? SelectedComments : SelectedNodes).contains(Item.Id); }
        // Nodo o comentario siguiente (+1) o anterior (-1); con un cable a medias, solo nodos. Falso si no hay más.
        // bKeepSelection: solo se mueve el cursor.
        bool StepNode(int32 Direction, bool bKeepSelection = false);
        // Añade a la selección lo que hay en el cursor, o lo quita.
        bool ToggleCursor();
        // Pin siguiente o anterior del nodo elegido: entradas y después salidas.
        bool StepPin(int32 Direction);

        // --- Vista ----------------------------------------------------------------------------------
        void SetTextMeasure(std::function<float(const FString&)> Measure);
        void SetBaseScale(float Scale);
        void SetViewSize(const FVector2& Size) { ViewSize = Size; }
        [[nodiscard]] const FVector2& GetViewSize() const noexcept { return ViewSize; }
        [[nodiscard]] float GetScale() const noexcept { return Zoom * BaseScale; } // píxeles por unidad
        [[nodiscard]] float GetZoom() const noexcept { return Zoom; }
        [[nodiscard]] FVector2 ToScreen(const FVector2& Point) const noexcept { return (Point - Origin) * GetScale(); }
        [[nodiscard]] FVector2 ToCanvas(const FVector2& Point) const noexcept { return Point / GetScale() + Origin; }
        // El punto de pantalla Anchor no se mueve.
        void SetZoom(float NewZoom, const FVector2& Anchor);
        void Pan(const FVector2& ScreenDelta) { Origin = Origin - ScreenDelta / GetScale(); }
        // Encuadra lo elegido o, si no hay nada, todo.
        void Frame();
        // Desplaza lo justo para que se vea.
        void Reveal(const FGraphRect& Rect);
        void RevealSelection();
        void RevealCursor(); // puede no estar elegido: tras borrar está en un vecino
        // Un hueco para un nodo nuevo cuando no se ha señalado ninguno.
        [[nodiscard]] FVector2 FindFreePosition() const;

        // --- Contenido para dibujar y describir -------------------------------------------------------
        [[nodiscard]] const TArray<FGraphNodeLayout>& GetLayout() const;
        [[nodiscard]] const FGraphNodeLayout* FindLayout(int32 NodeId) const;
        [[nodiscard]] const FGraphPinLayout* FindPinLayout(const FGraphPinEnd& End) const;
        // Tras recargar el código del juego, que puede cambiar nombres.
        void InvalidateLayout() noexcept { LayoutState = 0; }
        [[nodiscard]] FGraphRect GetItemRect(const FGraphItem& Item) const;
        [[nodiscard]] static FGraphRect GetCommentRect(const Scripting::FGraphComment& Comment) noexcept;
        [[nodiscard]] const Scripting::FGraphComment* FindComment(int32 Id) const;
        // Los cuatro puntos de la curva de un cable.
        struct FWireCurve
        {
            FVector2 Points[4];
        };
        [[nodiscard]] static FWireCurve MakeWire(const FVector2& From, const FVector2& To) noexcept;
        [[nodiscard]] FGraphHit HitTest(const FVector2& Screen) const;

        // «Entrada Ángulo, número decimal, vale 90.»
        [[nodiscard]] FString DescribePin(const FGraphPinEnd& End) const;
        // Todos los pines del nodo, uno detrás de otro.
        [[nodiscard]] FString DescribePins(int32 NodeId) const;
        // «Después de Evento Al entrar algo en la zona»
        [[nodiscard]] FString DescribeEnd(const FGraphPinEnd& End) const;
        [[nodiscard]] FString DescribeSelection() const;
        [[nodiscard]] FString DescribeGraph() const;

        // --- Ratón ------------------------------------------------------------------------------------
        // bToggle: Ctrl o Mayús, para añadir a la selección o quitar de ella.
        FGraphGestureResult MouseDown(const FVector2& Screen, bool bToggle);
        // Verdadero si hay que volver a dibujar.
        bool MouseMove(const FVector2& Screen);
        FGraphGestureResult MouseUp(const FVector2& Screen);
        FGraphGestureResult DoubleClick(const FVector2& Screen);
        // Botón derecho sin arrastrar: elige lo que hay debajo para que el menú actúe sobre ello.
        void SelectUnderMouse(const FVector2& Screen);
        // Empieza un cable en el pin actual sin ratón; el siguiente clic o FinishWire lo suelta.
        bool StartWire();
        FGraphGestureResult FinishWire(const FGraphPinEnd& Target);
        // Deja todo como antes de empezar el gesto. Falso si no había ninguno.
        bool CancelGesture();
        [[nodiscard]] bool IsGesturing() const noexcept { return Gesture != EGesture::None; }
        // Un arrastre con el botón pulsado. Un cable enganchado no lo es: se puede seguir con el teclado.
        [[nodiscard]] bool IsDragging() const noexcept { return IsGesturing() && (Gesture != EGesture::Wire || bWireHeld); }
        // El cable a medio poner, y hasta dónde llega.
        [[nodiscard]] const FGraphPinEnd* GetPendingWire() const noexcept { return Gesture == EGesture::Wire ? &WireStart : nullptr; }
        [[nodiscard]] FVector2 GetMousePosition() const noexcept { return MouseCanvas; }
        // El recuadro de selección, mientras se arrastra.
        [[nodiscard]] std::optional<FGraphRect> GetMarquee() const;

    private:
        struct FStep
        {
            Scripting::FGraphDocument Document;
            uint64 State = 0;
            FString Label;
        };
        enum class EGesture : uint8
        {
            None,
            Press, // aún no se sabe si es un clic o un arrastre
            Move,
            Marquee,
            Wire,
            Resize,
        };

        // Aplica Change; si devuelve falso, no queda rastro.
        bool Edit(const FString& Label, const std::function<bool()>& Change, bool bMerge = false);
        void PushStep(Scripting::FGraphDocument Before, uint64 BeforeState, const FString& Label);
        bool Step(TArray<FStep>& From, TArray<FStep>& To);
        void SelectRestored(const Scripting::FGraphDocument& Before);
        // Quita de la selección lo que ya no existe.
        void SanitizeSelection();
        // Los nodos y comentarios que se mueven con la selección: un comentario lleva lo que tiene dentro.
        void GatherMoving(std::set<int32>& OutNodes, std::set<int32>& OutComments) const;
        void ApplyMove(const Scripting::FGraphDocument& Start, const FVector2& Delta);
        void ClickSelect(const FGraphHit& Hit, bool bToggle);
        [[nodiscard]] FGraphNodeLayout MakeNodeLayout(const Scripting::FGraphNode& Node) const;
        FGraphGestureResult DropWire(const FGraphHit& Hit);

        Scripting::FGraphDocument Document;
        uint64 State = 1;
        uint64 LastState = 1;
        uint64 SavedState = 1;
        FString LockReason;
        TArray<FStep> UndoSteps;
        TArray<FStep> RedoSteps;

        std::set<int32> SelectedNodes;
        std::set<int32> SelectedComments;
        std::optional<Scripting::FGraphConnection> SelectedWire;
        std::optional<FGraphPinEnd> CurrentPin;
        int32 MainNode = 0;
        std::optional<FGraphItem> Cursor;

        std::function<float(const FString&)> MeasureText;
        float BaseScale = 1.0f;
        float Zoom = 1.0f;
        FVector2 Origin;
        FVector2 ViewSize{800.0f, 600.0f};
        mutable TArray<FGraphNodeLayout> Layout;
        mutable uint64 LayoutState = 0;
        mutable TArray<FGraphItem> ItemOrder;
        mutable uint64 OrderState = 0;

        EGesture Gesture = EGesture::None;
        FGraphHit PressHit;
        bool bPressToggle = false;
        bool bWireHeld = false; // el cable se lleva con el botón pulsado
        FVector2 PressScreen;
        FVector2 PressCanvas;
        FVector2 MouseCanvas;
        FGraphPinEnd WireStart;
        Scripting::FGraphDocument GestureStart;
        uint64 GestureStartState = 0;
        std::set<int32> MarqueeBase; // lo elegido antes, si se añade
    };
}
