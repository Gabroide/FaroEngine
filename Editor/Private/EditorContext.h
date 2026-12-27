// EditorContext.h — servicios compartidos entre la ventana principal y los paneles del editor.
//
// Los paneles no conocen la ventana principal: reciben este contexto con lo que necesitan
// (fuente actual, escala DPI, barra de estado y anuncios al lector de pantalla). Así un panel
// se puede mover de zona, o en el futuro a otra ventana, sin cambiar su código.
#pragma once

#include <windows.h>

#include <format>
#include <functional>
#include <optional>

#include "Announcer.h"
#include "Camera.h"
#include "Json/Json.h"
#include "Containers/Array.h"
#include "Delegate.h"
#include "Guid.h"
#include "Log.h"
#include "String/FaroString.h"
#include "String/Text.h"

FARO_DECLARE_LOG_CATEGORY(LogEditor);

namespace Faro
{
    class AActor;
    class FAssetRegistry;
    class UClass;
    class UObject;
    class UWidget;
    struct FSoundPlayback;
}

namespace Faro::Audio
{
    struct FPlayParams;
}

namespace Faro::Scripting
{
    class FGraph;
    struct FGraphParameter;
}

namespace Faro::Editor
{
    struct FEditorLayout;
    enum class EEditorPanelId : uint8;
    struct FEditorPreferences;
    class FTransactionHistory;
    class FEditorWorld;

    enum class EViewportCameraAction : uint8
    {
        OrbitLeft,
        OrbitRight,
        OrbitUp,
        OrbitDown,
        ZoomIn,
        ZoomOut,
        ToggleProjection,
        Reset,
        Describe,
        // Vistas predefinidas (04C).
        ViewPerspective,
        ViewTop,
        ViewFront,
        ViewSide,
        // Desplazar y mirar alrededor (06A): lo mismo que el botón central y el derecho del ratón.
        PanLeft,
        PanRight,
        PanUp,
        PanDown,
        LookLeft,
        LookRight,
        LookUp,
        LookDown,
        // Vistas opuestas (06B): Alt+5..7.
        ViewBottom,
        ViewBack,
        ViewLeft,
    };

    // Edición en el viewport (06A): órdenes del menú Editar/Actores, del menú contextual del
    // viewport y de sus atajos. El ratón hace lo mismo directamente sobre la vista.
    enum class EViewportEditAction : uint8
    {
        ModeTranslate,
        ModeRotate,
        ModeScale,
        ToggleLocalSpace,
        ToggleSnap,
        ToggleMultiSelect, // cada clic añade o quita, sin mantener Ctrl ni arrastrar un recuadro (15B)
        CreateActor,
        DeleteSelection,
        SelectAll,
        SelectNone,
        FrameSelection,
        // Recorrer los actores uno a uno: elegir uno concreto sin ratón.
        SelectNext,
        SelectPrevious,
        // Edición solo con teclado (06B). Tab/Mayús+Tab recorren los actores y, al pasar del
        // último o del primero, dejan salir el foco de la vista (sin trampa de foco).
        TraverseNext,
        TraversePrevious,
        FindActor,
        // Flechas (X, Y) y Re Pág/Av Pág (Z); "Fine" = con Ctrl, la décima parte del paso.
        // Sin selección mueven la cámara, como antes de 06B.
        NudgeXPositive,
        NudgeXNegative,
        NudgeYPositive,
        NudgeYNegative,
        NudgeZPositive,
        NudgeZNegative,
        NudgeXPositiveFine,
        NudgeXNegativeFine,
        NudgeYPositiveFine,
        NudgeYNegativeFine,
        NudgeZPositiveFine,
        NudgeZNegativeFine,
        ExactTransform,
        Duplicate,
        Group,
        Ungroup,
        AlignToFloor,
        SnapToSurface,
        // Formas de colisión de toda la selección (09C).
        AddBoxCollision,
        AddSphereCollision,
        AddCapsuleCollision,
        RemoveCollision,
        // Sonidos de los actores (10).
        AddSound,
        AddBeacon,
        RemoveSound,
        ListenSound,
        // Descripciones habladas (06C): la escena entera y la selección en detalle.
        DescribeScene,
        DescribeSelection,
    };

    // Órdenes del panel Detalles (07A).
    enum class EDetailsAction : uint8
    {
        Search,
        ToggleOnlyModified,
        ResetValue,
        NextCategory,
        PreviousCategory,
        CollapseAll,
        ExpandAll,
        // Texto del campo: el menú contextual del panel sustituye al que trae Windows.
        CutText,
        CopyText,
        PasteText,
    };

    // Órdenes del World Outliner (07C). Actúan sobre lo seleccionado en el árbol, que es lo mismo que en
    // el viewport más las carpetas.
    enum class EOutlinerAction : uint8
    {
        Rename,
        Cut,
        Paste, // dentro del elemento con el foco: lo mismo que arrastrar y soltar
        MoveToRoot,
        ToggleHidden,
        ToggleLocked,
        NewFolder,
        Delete,
    };

    // Órdenes del Content Browser (08B). Actúan sobre lo elegido en su lista o en su árbol.
    enum class EContentAction : uint8
    {
        Place,
        Rename,
        Move,
        Delete,
        NewFolder,
        FindReferences,
        Search,
        SelectAll,
        ToggleGrid,
        ParentFolder,
        AddToCollection,
        RemoveFromCollection,
        DeleteCollection,
        Reimport,
        // Sonidos y Sound Cues (10).
        PreviewSound,
        DescribeSound,
        NewSoundCue,
        EditSoundCue,
        // Grafos (11C).
        NewGraph,
        EditGraph,
        // Interfaces (12C).
        NewWidget,
        EditWidget,
        // Máquinas de estados (13B).
        NewAnimation,
        EditAnimation,
        // Efectos de partículas (13C).
        NewEffect,
        EditEffect,
        // Cinemáticas (13D).
        NewSequence,
        EditSequence,
    };

    // Órdenes del Secuenciador (13D). Actúan sobre la pista elegida y el cursor de tiempo; la clave es la que haya ahí.
    enum class ESequenceAction : uint8
    {
        New,
        Save,
        Check,
        SetDuration,
        AddTrack,
        EditTrack,
        DeleteTrack,
        ToggleTrack,
        TrackEarlier,
        TrackLater,
        AddCamera, // crea en el nivel una cámara donde está la vista
        AddKey,
        CaptureKey, // con la posición que tiene ahora el actor en el nivel
        EditKey,
        DeleteKey,
        DuplicateKey,
        KeyBack, // un fotograma; las largas, un segundo
        KeyForward,
        KeyBackLong,
        KeyForwardLong,
        Describe,
        DescribeAll,
        Undo,
        Redo,
        // Recorrerla sin ratón.
        PreviousKey,
        NextKey,
        FirstKey,
        LastKey,
        PreviousTrack,
        NextTrack,
        CursorBack,
        CursorForward,
        CursorBackLong,
        CursorForwardLong,
        CursorStart,
        CursorEnd,
        GoToTime,
        // Verla.
        Play,
        PlayFromStart,
        TogglePreview,
        Frame,
        ZoomIn,
        ZoomOut,
    };

    // Órdenes del panel Rendimiento (15A).
    enum class EProfilerAction : uint8
    {
        Refresh,
        Describe,
        Pause,
        Reset,
        Copy,
        SortSystem,
        SortAverage,
        SortMaximum,
    };

    // Órdenes del editor de efectos de partículas (13C). Actúan sobre el emisor elegido en el árbol o sobre la vista.
    enum class EEffectAction : uint8
    {
        New,
        NewFire,
        NewSparks,
        Save,
        Check,
        AddEmitter,
        Duplicate,
        Delete,
        MoveEarlier,
        MoveLater,
        ToggleEnabled,
        EditDetails,
        Describe,
        Undo,
        Redo,
        SwitchView,
        // La vista.
        DescribePreview,
        Play,
        Restart,
        StepForward,
        SpeedUp,
        SpeedDown,
        ShowReduced,
        OrbitLeft,
        OrbitRight,
        OrbitUp,
        OrbitDown,
        ZoomIn,
        ZoomOut,
        Frame,
    };

    // Lo que enseña Detalles: lo último en lo que se ha trabajado.
    enum class EDetailsSource : uint8
    {
        Level,  // los actores seleccionados
        Widget, // el widget elegido en el panel Interfaz (12C)
        Effect, // el emisor o el módulo elegido en el panel Efectos (13C)
    };

    // Órdenes del editor de máquinas de estados (13B). Actúan sobre lo elegido, lo haya elegido el árbol, el
    // lienzo o la lista de problemas.
    enum class EAnimAction : uint8
    {
        New,
        NewSample,
        Save,
        Check,
        AddState,
        AddTransition,
        AddNotify,
        AddParameter,
        ChooseMesh,
        Edit,
        Delete,
        SetEntry,
        PriorityEarlier,
        PriorityLater,
        Describe,
        Undo,
        Redo,
        // Recorrerla sin ratón.
        NextState,
        PreviousState,
        NextTransition,
        PreviousTransition,
        SwitchView,
        // Prueba.
        Test,
        TestStop,
        ValueUp,
        ValueDown,
        ValueEdit,
        // Colocar y mirar.
        MoveLeft,
        MoveRight,
        MoveUp,
        MoveDown,
        Frame,
        ZoomIn,
        ZoomOut,
        ZoomReset,
        PanLeft,
        PanRight,
        PanUp,
        PanDown,
    };

    // Órdenes del editor de grafos (11C). Actúan sobre lo elegido en el grafo abierto, lo haya elegido el
    // lienzo o cualquier otra vista del mismo grafo.
    enum class EGraphAction : uint8
    {
        New,
        Save,
        Compile,
        AddNode,
        AddNodeAfter, // a continuación del elegido, en el camino de la ejecución
        ConnectTo,    // elegir en una lista el pin con el que conectar el actual
        GoToConnected,
        SwitchView, // del árbol al lienzo, de ahí al texto y vuelta a empezar
        // Vista de texto (11E).
        ToggleText, // enseña el texto, o vuelve de él a la vista de antes
        ApplyText,
        DiscardText,
        NextProblem, // de lo escrito en el texto o de la última comprobación
        PreviousProblem,
        // Prueba con depurador (11D). TestRun empieza o, en pausa, continúa.
        ToggleBreakpoint,
        ClearBreakpoints,
        TestRun,
        TestLaunch,
        TestStep,
        TestStop,
        AddNodeForPin, // solo los que se pueden conectar al pin elegido; queda conectado
        Connect,
        Disconnect,
        Delete,
        EditValue,
        AddComment,
        AddVariable,
        RemoveVariable,
        Undo,
        Redo,
        SelectAll,
        // Recorrerlo sin ratón. Activate es Intro: cambia el valor del pin, o empieza o termina un cable.
        NextNode,
        PreviousNode,
        // Mueven el cursor sin tocar la selección, y ToggleSelection añade o quita lo que hay en él.
        CursorNext,
        CursorPrevious,
        ToggleSelection,
        NextPin,
        PreviousPin,
        Activate,
        Describe,
        MoveLeft,
        MoveRight,
        MoveUp,
        MoveDown,
        WidenComment,
        NarrowComment,
        LengthenComment,
        ShortenComment,
        Frame,
        ZoomIn,
        ZoomOut,
        ZoomReset,
        PanLeft,
        PanRight,
        PanUp,
        PanDown,
    };

    // Órdenes del diseñador de interfaces (12C). Actúan sobre el widget elegido, lo haya elegido el lienzo, el árbol
    // o la lista de problemas.
    enum class EDesignAction : uint8
    {
        New,
        Save,
        Check,
        Add,
        Delete,
        Duplicate,
        Rename,
        MoveInto, // elegir en una lista el panel que lo contendrá
        MoveOut,
        MoveEarlier, // entre sus hermanos: el orden de lectura y del tabulador
        MoveLater,
        Describe,
        EditDetails,
        // Eventos.
        BindEvent,
        GoToEvent,
        ChooseGraph,
        // Recorrerlo sin ratón.
        Next,
        Previous,
        SelectParent,
        SwitchView,
        Undo,
        Redo,
        // Colocar.
        NudgeLeft,
        NudgeRight,
        NudgeUp,
        NudgeDown,
        FineLeft,
        FineRight,
        FineUp,
        FineDown,
        Narrow,
        Widen,
        Shorten,
        Lengthen,
        Anchor, // los nueve sitios, seguidos y en el orden de FWidgetDesigner::AnchorTo
        AnchorLast = Anchor + 8,
        // Vista.
        ZoomIn,
        ZoomOut,
        ZoomReset,
        PanLeft,
        PanRight,
        PanUp,
        PanDown,
        Screen1280,
        Screen1920,
        Screen1024,
        // Prueba.
        Test,
        TestStop,
    };

    struct FEditorContext
    {
        HFONT Font = nullptr;
        float DpiScale = 1.0f;
        FEditorLayout* Layout = nullptr;
        FMemoryLogSink* LogSink = nullptr;
        // Pausa propia de la animación del viewport (orden Ver > Pausar animación), además de
        // "reducir animaciones": cualquier contenido en movimiento debe poder detenerse.
        bool bViewportAnimationPaused = false;
        // Cámara del viewport (04B). Las órdenes del menú Ver > Cámara del viewport llaman a
        // ViewportCamera; lo instala el panel Viewport al crearse. HasViewportCamera dice si hay
        // una malla con cámara (si no, las órdenes salen deshabilitadas en menús y paleta).
        std::function<void(EViewportCameraAction Action)> ViewportCamera;
        std::function<bool()> HasViewportCamera;
        std::function<bool()> IsViewportOrthographic;
        // true si la vista predefinida de esa orden (ViewTop…) es la actual (marca del menú).
        std::function<bool(EViewportCameraAction Action)> IsViewportViewActive;
        // Modos visuales del viewport (04C): viven en las preferencias (se guardan al cambiar).
        // Las órdenes cambian *Preferences, llaman a SavePreferences y piden un fotograma nuevo
        // con RedrawViewport. DescribeViewportPerformance da el texto de la orden Rendimiento.
        FEditorPreferences* Preferences = nullptr;
        std::function<void()> SavePreferences;
        std::function<void()> RedrawViewport;
        std::function<FString()> DescribeViewportPerformance;
        // Edición del viewport (06A). CanViewportEdit dice si la orden tiene sentido ahora (p. ej.
        // eliminar sin selección sale deshabilitado); IsViewportEditChecked da la marca de los
        // modos. IsViewportCapturingInput: mientras se arrastra o se vuela con el botón derecho,
        // las teclas son del viewport (W, A, S, D mueven la cámara) y no disparan atajos.
        std::function<void(EViewportEditAction Action)> ViewportEdit;
        std::function<bool(EViewportEditAction Action)> CanViewportEdit;
        std::function<bool(EViewportEditAction Action)> IsViewportEditChecked;
        std::function<bool()> IsViewportCapturingInput;
        // Detalles (07A). El viewport da la selección (el último es el principal, el que se edita) y
        // atiende OnActorEdited, que hay que llamar tras cambiar un actor desde fuera de la vista.
        std::function<TArray<AActor*>()> GetSelectedActors;
        std::function<void()> OnActorEdited;
        // Cambia la selección sin anunciarla (07C): quien la pide ya la está leyendo, como el árbol.
        std::function<void(const TArray<AActor*>& Actors)> SelectActors;
        // El nivel que se edita; nulo si no hay. Se cambia siempre dentro de una transacción.
        FEditorWorld* World = nullptr;
        // Deshacer y rehacer (07B). History es nulo si no hay nivel. Los paneles registran sus cambios
        // en él (FScopedTransaction); para recorrerlo se llama a GoToHistory, que además repinta la
        // vista y lo anuncia. CommitPendingEdits aplica lo escrito en un campo y aún sin aplicar.
        FTransactionHistory* History = nullptr;
        // El nivel del proyecto (14A). La ruta la pone la ventana principal antes de crear los paneles; lo demás, el
        // viewport si ha podido abrirlo.
        FString LevelPath;
        std::function<bool()> SaveLevel; // falso, con el motivo ya dicho, si no se ha guardado
        std::function<bool()> ConfirmCloseLevel; // como ConfirmCloseGraph
        std::function<void(int32 Position)> GoToHistory;
        std::function<void()> CommitPendingEdits;
        // Las instala el panel Historial: ir al punto elegido en su lista.
        std::function<void()> GoToSelectedHistory;
        std::function<bool()> CanGoToSelectedHistory;
        // El mensaje en curso es la repetición de una tecla o de un botón mantenidos: los cambios
        // que provoque amplían el paso anterior del historial en vez de añadir otro.
        bool bInputRepeat = false;
        // Selección múltiple con clics: en el viewport y en el World Outliner, un clic añade o quita (15B).
        bool bMultiSelectClicks = false;
        // Las instala el panel Detalles, para las órdenes del menú Editar > Detalles.
        std::function<void(EDetailsAction Action)> DetailsAction;
        std::function<bool(EDetailsAction Action)> CanDetailsAction;
        std::function<bool()> IsDetailsOnlyModified;
        // Las instala el World Outliner (07C).
        std::function<void(EOutlinerAction Action)> OutlinerAction;
        std::function<bool(EOutlinerAction Action)> CanOutlinerAction;
        std::function<bool(EOutlinerAction Action)> IsOutlinerChecked;
        // --- Assets (08B) ---------------------------------------------------------------------
        FAssetRegistry* Assets = nullptr;
        // Tras importar, mover, borrar o volver a leer assets: lo reciben la vista 3D y el Content Browser.
        TMulticastDelegate<> OnAssetsChanged;
        // Crea un actor con esa malla y lo anuncia. Screen: dónde se ha soltado con el ratón; sin él,
        // delante de la cámara. Lo instala el viewport.
        std::function<void(const FGuid& Asset, std::optional<POINT> Screen)> PlaceAsset;
        std::function<bool(POINT Screen)> IsOverViewport;
        // Las instala el Content Browser.
        std::function<void(EContentAction Action)> ContentAction;
        std::function<bool(EContentAction Action)> CanContentAction;
        std::function<bool()> IsContentGrid;
        // Muestra el asset en el Content Browser, elegido.
        std::function<void(const FGuid& Asset)> ShowAsset;
        // El resultado de una orden que ha abierto un diálogo: espera a que el foco se asiente.
        std::function<void(const AccessibilityKit::FAnnounceRequest& Request)> NotifyWhenReady;
        // Reimporta un asset con sus opciones guardadas y anuncia el resultado.
        std::function<void(const FGuid& Asset)> ReimportAsset;
        // --- Sonido (10) ------------------------------------------------------------------------
        // Reproduce el sonido o el cue o, si ya sonaba, lo para.
        std::function<void(const FGuid& Asset)> PreviewSound;
        // Lo mismo con cualquier sonido ya preparado. Key lo identifica para saber si es el que suena; What
        // va a la barra de estado. Devuelve lo que haya que decir, o vacío.
        std::function<FString(const FString& Key, const FString& What, FSoundPlayback Playback, const Audio::FPlayParams& Params)> TogglePreview;
        std::function<FString(const FGuid& Asset)> DescribeSound;
        std::function<void(const FGuid& Asset)> EditSoundCue;
        // --- Grafos (11C) -------------------------------------------------------------------------
        // Las instala el panel Grafo.
        std::function<void(EGraphAction Action)> GraphAction;
        std::function<bool(EGraphAction Action)> CanGraphAction;
        std::function<FString(bool bRedo)> GetGraphStepLabel;
        std::function<void(const FGuid& Asset)> EditGraph;
        // Folder: dónde se guardará cuando se le dé nombre.
        std::function<void(const FString& Folder)> NewGraph;
        // Pregunta qué hacer con los cambios sin guardar. Falso si hay que seguir como se estaba.
        std::function<bool()> ConfirmCloseGraph;
        // Para enlazar los eventos de una interfaz (12C). El grafo que se lee es el abierto, con lo que aún no se ha
        // guardado. AddGraphEvent añade un evento personalizado: si el grafo está abierto queda sin guardar, como
        // cualquier otro cambio (bOutUnsaved); si no, se guarda.
        std::function<bool(const FGuid& Asset, Scripting::FGraph& OutGraph, FString& OutError)> ReadGraph;
        std::function<bool(const FGuid& Asset, FName Event, const TArray<Scripting::FGraphParameter>& Parameters, bool& bOutUnsaved, FString& OutError)>
            AddGraphEvent;
        std::function<void(const FGuid& Asset, FName Event)> ShowGraphEvent;
        // --- Interfaces (12C) -----------------------------------------------------------------------
        // Las instala el panel Interfaz.
        std::function<void(EDesignAction Action)> DesignAction;
        std::function<bool(EDesignAction Action)> CanDesignAction;
        std::function<bool(EDesignAction Action)> IsDesignChecked;
        std::function<FString(EDesignAction Action)> DescribeDesignProblem; // por qué no se puede ahora
        std::function<FString(bool bRedo)> GetDesignStepLabel;
        std::function<void(const FGuid& Asset)> EditWidget;
        std::function<void(const FString& Folder)> NewWidget;
        std::function<bool()> ConfirmCloseWidget;
        // Detalles enseña el widget elegido desde que se entra en el panel Interfaz hasta que se vuelve al nivel. Sus
        // cambios van entre BeginWidgetEdit y EndWidgetEdit, al historial del diseñador.
        EDetailsSource DetailsSource = EDetailsSource::Level;
        std::function<UWidget*()> GetDetailsWidget;
        std::function<void(const FString& Label, bool bMerge)> BeginWidgetEdit;
        std::function<void()> EndWidgetEdit;
        // --- Máquinas de estados (13B) ----------------------------------------------------------------
        // Las instala el panel Animación.
        std::function<void(EAnimAction Action)> AnimAction;
        std::function<bool(EAnimAction Action)> CanAnimAction;
        std::function<FString(EAnimAction Action)> DescribeAnimProblem; // por qué no se puede ahora
        std::function<FString(bool bRedo)> GetAnimStepLabel;
        std::function<void(const FGuid& Asset)> EditAnimation;
        std::function<void(const FString& Folder)> NewAnimation;
        std::function<bool()> ConfirmCloseAnimation;
        // --- Efectos de partículas (13C) --------------------------------------------------------------
        // Las instala el panel Efectos. Detalles edita el emisor elegido igual que un widget: sus cambios van entre
        // BeginEffectEdit y EndEffectEdit, al historial del efecto.
        std::function<void(EEffectAction Action)> EffectAction;
        std::function<bool(EEffectAction Action)> CanEffectAction;
        std::function<bool(EEffectAction Action)> IsEffectChecked;
        std::function<FString(EEffectAction Action)> DescribeEffectProblem; // por qué no se puede ahora
        std::function<FString(bool bRedo)> GetEffectStepLabel;
        std::function<void(const FGuid& Asset)> EditEffect;
        std::function<void(const FString& Folder)> NewEffect;
        std::function<bool()> ConfirmCloseEffect;
        std::function<UObject*()> GetDetailsEffect;              // nulo si no hay emisor elegido
        std::function<FName()> GetDetailsEffectFilter;           // la propiedad del módulo elegido; vacío = todas
        std::function<FString(const UObject&)> GetDetailsEffectName; // cómo se llama un emisor
        std::function<void(const FString& Label, bool bMerge)> BeginEffectEdit;
        std::function<void()> EndEffectEdit;
        // --- Cinemáticas (13D) --------------------------------------------------------------------------
        // Las instala el panel Secuenciador.
        std::function<void(ESequenceAction Action)> SequenceAction;
        std::function<bool(ESequenceAction Action)> CanSequenceAction;
        std::function<bool(ESequenceAction Action)> IsSequenceChecked;
        std::function<FString(ESequenceAction Action)> DescribeSequenceProblem; // por qué no se puede ahora
        std::function<FString(bool bRedo)> GetSequenceStepLabel;
        std::function<void(const FGuid& Asset)> EditSequence;
        std::function<void(const FString& Folder)> NewSequence;
        std::function<bool()> ConfirmCloseSequence;
        // Vista previa: mientras dura, los actores están prestados (FSequencePreview). Todo el que vaya a cambiar el nivel
        // la termina antes; del historial ya se encarga el viewport.
        std::function<void()> EndSequencePreview;
        std::optional<Renderer::FCamera> SequenceCamera; // desde dónde dibuja el viewport; vacío = su cámara
        // Las instala el viewport: volver a dibujar los actores donde estén, y crear una cámara en el punto de vista actual
        // (devuelve cómo se llama, o vacío si no se ha podido).
        std::function<void()> RefreshSequencePreview;
        std::function<FString()> AddCameraAtView;
        // --- Rendimiento (15A) ---------------------------------------------------------------------------
        std::function<void(EProfilerAction Action)> ProfilerAction;
        std::function<bool(EProfilerAction Action)> IsProfilerChecked;
        // --- Jugar en el editor (14B) ------------------------------------------------------------------
        // Las instala el viewport. Mientras se juega, el nivel queda en espera: ni World ni History, para que nada lo
        // toque. HoldLevel entrega una copia; HostPlayView mete la vista de juego en el sitio de la de edición.
        struct FHeldLevel
        {
            FJsonValue Level;
            int32 Missing = 0; // actores cuya clase no está cargada, que no jugarán
            Renderer::FOrbitCamera Camera;
        };
        std::function<bool(FHeldLevel& Out)> HoldLevel;
        std::function<void(HWND View)> HostPlayView;
        std::function<void()> ReleaseLevel;
        bool bPlaying = false;
        // Muestra un panel, aunque estuviera oculto o detrás de otra pestaña, y le da el foco.
        std::function<void(EEditorPanelId Panel)> ShowPanel;
        // --- Código del juego (11A) ---------------------------------------------------------------
        // Se va a descargar la DLL: hay que soltar YA todo objeto, clase o propiedad del juego que no sea
        // del nivel. Después, con las clases nuevas y los actores rehechos, llega OnGameCodeReloaded
        // (también si ha fallado y sigue la versión anterior).
        TMulticastDelegate<> OnGameCodeUnloading;
        TMulticastDelegate<> OnGameCodeReloaded;
        // Crea un actor de esa clase delante de la cámara y lo anuncia. Lo instala el viewport.
        std::function<void(const UClass& Class)> PlaceActorOfClass;
        // Elige en el Output Log la última línea con ese mensaje y la deja lista para recibir el foco.
        // Falso si ya no está. Si el filtro la ocultaba, lo quita y lo indica para poder decirlo.
        std::function<bool(const FString& Category, const FString& Message, bool& bOutFilterCleared)> ShowLogMessage;
        // El foco de la ventana principal, también con otro programa delante: entonces Windows no da
        // ninguno y lo que cuenta es el control que lo recibirá al volver.
        std::function<HWND()> GetPanelFocus;
        std::function<void(HWND Control)> SetPanelFocus;
        // Muestra el texto en la barra de estado y, si bAnnounce, lo anuncia por UIA con
        // importancia normal (se dice salvo con verbosidad mínima; siempre queda en el historial).
        std::function<void(const FString& Text, bool bAnnounce)> SetStatus;
        // Como SetStatus, pero con importancia, prioridad y señal sonora a elegir.
        std::function<void(const AccessibilityKit::FAnnounceRequest& Request)> Announce;

        [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
    };
}
