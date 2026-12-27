// WidgetDesigner.h — el documento del diseñador de interfaces (etapa 12C). Sin ventanas: lo usan las pruebas.
//
// Hay UNA selección y UN documento; el lienzo, el árbol, Detalles y los eventos son vistas de lo mismo. Cada cosa que
// hace el ratón (soltar un tipo, arrastrar, estirar) acaba en la misma función que su orden de teclado, así que las
// dos vías no pueden dar resultados distintos.
//
// El documento son widgets de verdad, los del juego. Se colocan siempre a escala 1: una unidad del modelo es un píxel
// del juego al 100 %. Ampliar la vista solo cambia el dibujo (ToScreen), nunca el diseño.
//
// Deshacer guarda el documento entero antes de cada cambio (son unos kilobytes) y lo vuelve a crear. Por eso los
// widgets se recuerdan por su nombre y nunca por su puntero.
#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "UI/ControlWidgets.h"
#include "UI/WidgetAsset.h"

namespace Faro::Editor
{
    enum class EDesignHandle : uint8
    {
        None,
        Right,
        Bottom,
        Corner,
    };

    // Dónde caería lo que se arrastra.
    struct FDesignDrop
    {
        FName Panel;
        int32 Index = 0;
        FVector2 TopLeft;    // en un Canvas: esquina dentro de él, en unidades
        FWidgetRect Marker;  // lo que se enseña: el hueco en un Canvas, una línea entre dos hijos en los demás
        bool bCanvas = false;
    };

    // Un nudo del árbol, en orden de lectura.
    struct FDesignRow
    {
        FName Name;
        int32 Depth = 0;
        FString Text; // «BotonJugar, botón, Jugar»
        friend bool operator==(const FDesignRow&, const FDesignRow&) = default;
    };

    class FWidgetDesigner
    {
    public:
        FWidgetDesigner() = default;
        ~FWidgetDesigner() { Close(); }
        FWidgetDesigner(const FWidgetDesigner&) = delete;
        FWidgetDesigner& operator=(const FWidgetDesigner&) = delete;

        // Para medir texto. Hay que darlo antes de abrir nada, y debe vivir más que el diseñador.
        void SetMeasurer(Renderer::IUITextMeasurer* NewMeasurer) { Measurer = NewMeasurer; }
        void SetTextureLoader(FWidgetTextureLoader Loader) { TextureLoader = std::move(Loader); }

        // --- Documento ----------------------------------------------------------------------------
        void New();
        // Si falla, sigue abierto lo que hubiera.
        bool Open(const FWidgetAssetData& Data, FString& OutError);
        void Close();
        [[nodiscard]] bool IsOpen() const noexcept { return Root != nullptr; }
        [[nodiscard]] FWidgetAssetData GetData() const;
        [[nodiscard]] UPanelWidget* GetRoot() const noexcept { return Root; }
        [[nodiscard]] const FGuid& GetGraph() const noexcept { return Graph; }
        [[nodiscard]] const TArray<FWidgetEventBinding>& GetBindings() const noexcept { return Bindings; }
        // Las imágenes que usa, para las dependencias del asset.
        [[nodiscard]] TArray<FString> GetTexturePaths() const;

        // Cambia con cada modificación; las vistas lo comparan para saber si están al día.
        [[nodiscard]] uint64 GetState() const noexcept { return State; }
        [[nodiscard]] bool IsModified() const noexcept { return State != SavedState; }
        void MarkSaved() noexcept { SavedState = State; }
        void MarkUnsaved() noexcept { SavedState = 0; }

        // Antes de descargar el código del juego: suelta todos los objetos. Resume los rehace; falso si no se puede
        // (falta un tipo de widget), y entonces se conserva lo guardado para el siguiente intento.
        void Suspend();
        bool Resume(FString& OutError);
        [[nodiscard]] bool IsSuspended() const noexcept { return Suspended.has_value(); }

        // --- Resultado de la última orden, para anunciarlo -----------------------------------------
        [[nodiscard]] const FString& GetMessage() const noexcept { return Message; }

        // --- Selección ----------------------------------------------------------------------------
        [[nodiscard]] UWidget* GetSelected() const;
        [[nodiscard]] FName GetSelectedName() const noexcept { return Selected; }
        bool Select(FName Name);
        bool Step(int32 Direction); // en orden de lectura
        bool SelectParent();
        [[nodiscard]] TArray<FDesignRow> GetRows() const;

        // --- Cambios ------------------------------------------------------------------------------
        // Todas devuelven falso si no se puede, y Message dice por qué.
        [[nodiscard]] static TArray<const UClass*> GetPalette();
        // Dentro del panel elegido o, si lo elegido no es un panel, detrás de él.
        bool Add(const UClass& Class);
        bool Delete();
        bool Duplicate();
        bool Rename(const FString& NewName);
        // Entre sus hermanos: es también el orden del tabulador y el de lectura.
        bool Reorder(int32 Direction);
        // Dentro de un panel, al final; junto a otro widget, detrás de él. Lo mismo que soltarlo en su fila del árbol.
        bool MoveNextTo(FName Target);
        bool MoveOut();
        // Los sitios donde se puede meter lo elegido: todos los paneles menos él, los de dentro y el que ya lo tiene.
        [[nodiscard]] TArray<FName> GetPanelsForMove() const;
        // En un Canvas, unidades. En una caja, cambia el orden en el sentido en que coloca a sus hijos.
        bool Nudge(FVector2 Delta, bool bMerge);
        bool Resize(FVector2 Delta, bool bMerge);
        [[nodiscard]] bool CanMoveFreely() const; // está en un Canvas
        [[nodiscard]] bool CanResize() const;
        // De 0 a 8, por filas: arriba a la izquierda, arriba, arriba a la derecha...
        bool AnchorTo(int32 Preset);
        [[nodiscard]] static TArray<FText> GetAnchorNames();

        // GraphEvent vacío = quitar el enlace.
        bool Bind(FName Event, FName GraphEvent);
        [[nodiscard]] FName GetBinding(FName Widget, FName Event) const;
        void SetGraph(const FGuid& NewGraph);

        // Lo que cambie por fuera de estas funciones (Detalles escribe por reflexión) va entre las dos. bMerge: es
        // continuación del cambio anterior y se deshace con él. EndChange devuelve si ha cambiado algo.
        void BeginChange(const FString& Label, bool bMerge = false);
        bool EndChange();

        [[nodiscard]] bool CanUndo() const noexcept { return IsOpen() && !UndoSteps.empty() && !IsGesturing(); }
        [[nodiscard]] bool CanRedo() const noexcept { return IsOpen() && !RedoSteps.empty() && !IsGesturing(); }
        [[nodiscard]] FString GetUndoLabel() const { return UndoSteps.empty() ? FString() : UndoSteps.back().Label; }
        [[nodiscard]] FString GetRedoLabel() const { return RedoSteps.empty() ? FString() : RedoSteps.back().Label; }
        bool Undo() { return Travel(UndoSteps, RedoSteps); }
        bool Redo() { return Travel(RedoSteps, UndoSteps); }

        // --- Vista --------------------------------------------------------------------------------
        [[nodiscard]] FVector2 GetScreenSize() const noexcept { return ScreenSize; }
        void SetScreenSize(FVector2 Size); // la pantalla del juego que se imita, en unidades
        void SetViewSize(FVector2 Pixels);
        [[nodiscard]] FVector2 GetViewSize() const noexcept { return ViewSize; }
        [[nodiscard]] float GetZoom() const noexcept { return Zoom; } // 1 = cabe entera
        [[nodiscard]] float GetScale() const;                         // píxeles por unidad
        void SetZoom(float NewZoom, FVector2 AnchorPixels);
        void Pan(FVector2 Pixels);
        void RevealSelection();
        [[nodiscard]] FVector2 ToScreen(FVector2 Point) const;
        [[nodiscard]] FWidgetRect ToScreen(const FWidgetRect& Rect) const;
        [[nodiscard]] FVector2 ToDesign(FVector2 Pixels) const;

        // Coloca los widgets si hace falta y los pinta, en unidades.
        void Paint(Renderer::FUIDrawList& Out);
        [[nodiscard]] const FWidgetTheme& GetTheme() const noexcept { return Theme; }
        void SetTheme(const FWidgetTheme& NewTheme);
        // El hueco que ocupa, con un mínimo para poder verlo y pulsarlo aunque esté vacío. Vacío si no se ve.
        [[nodiscard]] FWidgetRect GetDesignRect(const UWidget& Widget);
        [[nodiscard]] UWidget* HitTest(FVector2 Point); // el más interior; nulo fuera de la pantalla

        // --- Ratón (en píxeles de la vista) --------------------------------------------------------
        void MouseDown(FVector2 Pixels);
        // Empieza a arrastrar un tipo de la paleta.
        void BeginCreate(const UClass& Class);
        // Verdadero si hay que repintar.
        bool MouseMove(FVector2 Pixels);
        // Verdadero si algo ha cambiado o se ha elegido otra cosa; Message lo cuenta.
        bool MouseUp(FVector2 Pixels);
        bool CancelGesture();
        [[nodiscard]] bool IsGesturing() const noexcept { return Gesture.Kind != EGesture::None; }
        [[nodiscard]] bool IsDragging() const noexcept { return Gesture.Kind > EGesture::Press; }
        [[nodiscard]] EDesignHandle HitHandle(FVector2 Pixels);
        [[nodiscard]] const std::optional<FDesignDrop>& GetDrop() const noexcept { return Drop; }
        [[nodiscard]] const std::optional<FWidgetRect>& GetResizeGhost() const noexcept { return ResizeGhost; }

        // --- Descripción --------------------------------------------------------------------------
        // «BotonJugar, botón, Jugar.»
        [[nodiscard]] static FString DescribeShort(const UWidget& Widget);
        // Además, dónde está, cuánto mide y qué lanza.
        [[nodiscard]] FString Describe(const UWidget& Widget);
        // Lo mismo sin repetir nombre ni tipo.
        [[nodiscard]] FString DescribeDetails(const UWidget& Widget);
        [[nodiscard]] FString DescribeDocument() const;

        static constexpr float NudgeStep = 10.0f;
        static constexpr float FineStep = 1.0f;
        static constexpr float SnapStep = 5.0f;
        static constexpr float MinSize = 8.0f;
        static constexpr float HandlePixels = 12.0f; // a cada lado: 24 × 24 es el mínimo de WCAG 2.2
        // Píxeles por unidad lógica del monitor: las asas crecen con él.
        void SetPixelScale(float Scale) noexcept { PixelScale = std::max(Scale, 1.0f); }
        [[nodiscard]] float GetHandlePixels() const noexcept { return HandlePixels * PixelScale; }

    private:
        float PixelScale = 1.0f;
        struct FSnapshot
        {
            std::vector<uint8> Bytes;
            FName Selected;
            uint64 State = 0; // al volver al estado guardado, ya no hay cambios pendientes
        };
        struct FStep
        {
            FString Label;
            FSnapshot Before;
        };
        enum class EGesture : uint8
        {
            None,
            Press, // pulsado, aún sin moverse
            Move,
            Resize,
            Create,
        };
        struct FGesture
        {
            EGesture Kind = EGesture::None;
            FVector2 Start;  // unidades
            FVector2 Grab;   // de la esquina del widget al ratón
            FWidgetRect Rect; // la de partida
            EDesignHandle Handle = EDesignHandle::None;
            FName ClickSelect; // al soltar sin haber movido, se elige este
            const UClass* Class = nullptr;
        };

        bool Fail(const FText& Reason);
        [[nodiscard]] FSnapshot Capture() const;
        bool Restore(const FSnapshot& Snapshot, FString& OutError);
        bool Travel(TArray<FStep>& From, TArray<FStep>& To);
        void SetRoot(UPanelWidget* NewRoot);
        void Layout();
        void RefreshTextures();
        [[nodiscard]] FName MakeUniqueName(const FString& Base, const TArray<FName>& Reserved = {}) const;
        [[nodiscard]] bool HasRoomFor(const UPanelWidget& Panel, UWidget* Existing);
        // Crea el widget con un contenido de muestra y lo coloca en Panel.
        bool Insert(const UClass& Class, UPanelWidget& Panel, int32 Index, const std::optional<FVector2>& TopLeft);
        bool MoveTo(UWidget& Widget, UPanelWidget& Panel, int32 Index, const std::optional<FVector2>& TopLeft);
        // Deja la esquina del widget en ese punto del Canvas, con su tamaño Size, sin tocar su ancla.
        void PlaceInCanvas(UWidget& Widget, const UPanelWidget& Canvas, FVector2 TopLeft, FVector2 Size);
        [[nodiscard]] FVector2 FindFreeSpot(const UPanelWidget& Canvas, const UWidget* Ignore);
        [[nodiscard]] FWidgetRect GetContentRect(const UPanelWidget& Panel) const;
        [[nodiscard]] std::optional<FDesignDrop> FindDrop(FVector2 Point);
        bool ApplySize(FVector2 Size, const FString& Label, bool bMerge);
        [[nodiscard]] FString DescribePlace(const UWidget& Widget);

        Renderer::IUITextMeasurer* Measurer = nullptr;
        FWidgetTextureLoader TextureLoader;
        FWidgetTheme Theme;
        UPanelWidget* Root = nullptr; // en la raíz del recolector
        FGuid Graph;
        TArray<FWidgetEventBinding> Bindings;
        FName Selected;
        FString Message;

        uint64 State = 0;
        uint64 LastState = 0; // no se reutilizan, ni al deshacer
        uint64 SavedState = 0;
        uint64 LayoutState = 0; // con qué estado están colocados
        TArray<FStep> UndoSteps;
        TArray<FStep> RedoSteps;
        std::optional<FStep> Pending;
        bool bPendingMerge = false;
        FName MergeWidget;
        std::optional<FSnapshot> Suspended;

        FVector2 ScreenSize{1280.0f, 720.0f};
        FVector2 ViewSize;
        float Zoom = 1.0f;
        FVector2 PanOffset;
        FGesture Gesture;
        std::optional<FDesignDrop> Drop;
        std::optional<FWidgetRect> ResizeGhost;
    };
}
