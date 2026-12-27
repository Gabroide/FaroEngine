// EditorMainWindow.h — ventana principal del editor: menú, barra de herramientas, barra de
// estado y las cinco zonas de anclaje con sus paneles y separadores.
//
// Toda acción es un Comando del registro (Commands): la barra de menús, el menú contextual de
// los paneles, la barra de herramientas, los atajos y la paleta (Ctrl+Mayús+P) salen de él.
// Los atajos se pueden cambiar en Saved/Config/EditorShortcuts.json; Ctrl+F1 los lista todos y
// F1 explica el elemento con el foco. Ctrl+Mayús+H: historial de anuncios. Ctrl+Coma: preferencias.
//  - F6 / Mayús+F6: siguiente / anterior panel (barra de herramientas incluida).
//  - Ctrl+1..9 y Ctrl+Mayús+1: ir a un panel (lo muestra si estaba oculto). Esc: volver al viewport.
//  - Ctrl+Tab / Ctrl+Mayús+Tab: siguiente / anterior pestaña de la zona activa.
//  - Alt+Mayús+flechas: ensanchar/estrechar y alargar/acortar el panel activo.
//  - Mayús+F10 o tecla Aplicación: menú contextual del control o, si no tiene, del panel.
#pragma once

#include <filesystem>
#include <memory>
#include <optional>

#include "AccessibleSplitter.h"
#include "AccessibleWindowRoot.h"
#include "Assets/AssetImporter.h"
#include "Assets/AssetRegistry.h"
#include "Assets/SoundLibrary.h"
#include "Commands/EditorCommands.h"
#include "EditorContext.h"
#include "FileSystem/VirtualFileSystem.h"
#include "GameModuleBuilder.h"
#include "GameModuleLoader.h"
#include "Layout/EditorLayout.h"
#include "Package/PackageJob.h"
#include "Panels/EditorPanel.h"
#include "Play/PlayView.h"
#include "Preferences/EditorPreferences.h"
#include "Project/ProjectFile.h"

namespace Faro::Editor
{
    // La del sistema a esos PPP, con el tamaño y la familia de las preferencias. La destruye quien la pide.
    [[nodiscard]] HFONT CreateEditorFont(const FEditorPreferences& Preferences, UINT Dpi);

    // Un programa del motor, de la misma carpeta que el editor.
    bool LaunchProgram(const wchar_t* Name, const FString& Arguments);

    class FEditorMainWindow
    {
    public:
        explicit FEditorMainWindow(FMemoryLogSink& LogSink);
        ~FEditorMainWindow();

        FEditorMainWindow(const FEditorMainWindow&) = delete;
        FEditorMainWindow& operator=(const FEditorMainWindow&) = delete;

        bool Create(int ShowCommand);
        [[nodiscard]] HWND GetHandle() const noexcept { return Hwnd; }

        // Antes de Create: abre ese proyecto o, sin archivo o si no se puede, enseña el Project Browser. Falso si se sale.
        bool ChooseProject(const std::filesystem::path& File);
        // Al cerrar: el proyecto que se ha pedido abrir en su lugar. Vacío si no hay ninguno.
        [[nodiscard]] const std::filesystem::path& GetNextProject() const noexcept { return NextProject; }

        // Atajos globales; se llama antes de IsDialogMessage. Devuelve true si consumió el mensaje.
        bool PreTranslateMessage(const MSG& Message);
        // Tras despachar cada mensaje: detecta cambios de foco para marcar el panel activo.
        void TrackFocus();
        // Entre mensajes: avanza los paneles (render del viewport). Devuelve la espera máxima en
        // ms hasta el siguiente Tick (INFINITE = solo cuando llegue un mensaje).
        [[nodiscard]] DWORD Tick();

        LRESULT HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam);

        // Tabla Markdown de todas las órdenes con su atajo (Editor --exportar-atajos <ruta>):
        // así la tabla de docs/ACCESIBILIDAD.md sale del registro y no se desfasa.
        [[nodiscard]] FString ExportShortcutsMarkdown();
        // Tras ExportShortcutsMarkdown, que es quien registra las órdenes.
        [[nodiscard]] TArray<FString> FindCommandProblems() const { return Commands.FindAccessibilityProblems(); }

    private:
        // Creación.
        void CreateMenuBar();
        // Comandos (EditorCommandSetup.cpp).
        void RegisterCommands();
        void RegisterGraphCommands();
        void BuildGraphContextMenu();
        [[nodiscard]] bool IsGraphActive() const;
        void RegisterAnimationCommands();
        void BuildAnimationContextMenu();
        [[nodiscard]] bool IsAnimationActive() const;
        void RegisterEffectCommands();
        void BuildEffectContextMenu();
        // El panel Efectos, o Detalles mientras enseña un emisor suyo.
        [[nodiscard]] bool IsEffectActive() const;
        void RegisterSequencerCommands();
        void BuildSequencerContextMenu();
        [[nodiscard]] bool IsSequencerActive() const;
        // Panel Rendimiento (15A), en EditorProfiler.cpp.
        void RegisterProfilerCommands();
        void BuildProfilerContextMenu();
        void RegisterWidgetCommands();
        void BuildWidgetContextMenu();
        // El panel Interfaz, o Detalles mientras enseña un widget suyo.
        [[nodiscard]] bool IsWidgetActive() const;
        void LoadShortcuts();
        // Nombre, sobre qué actúa (si la orden lo dice) y atajo, como se ven en el menú.
        [[nodiscard]] std::wstring MakeMenuText(int32 Index) const;
        // Deshacer (-1) o rehacer (+1) un paso.
        void StepHistory(int32 Delta);
        // ¿Ctrl+Z y Ctrl+Y son del cuadro de texto con el foco (y no del historial del nivel)?
        [[nodiscard]] bool OwnsTextUndo(HWND Window) const;
        [[nodiscard]] HMENU BuildMenu(FName Menu, bool bPopup) const;
        void ExecuteCommand(int32 Index);
        void OpenCommandPalette();
        void ShowPopupMenu(FName Menu, POINT Screen);
        [[nodiscard]] FName GetActiveContext() const;
        void CreateToolbar();
        // Activa, desactiva o marca los botones según el estado de su comando.
        void UpdateToolbarState();
        void CreateStatusBar();
        void CreateZonesAndPanels();
        void UpdateFont();

        // Proyecto (14A, EditorProject.cpp).
        void SwitchProject(bool bCreate);
        void PlayProject();

        // Empaquetar el juego (14C, EditorPackage.cpp).
        void ReadPackageProgress();
        void PackageGame(); // pide la carpeta y sigue en segundo plano
        [[nodiscard]] DWORD TickPackage(); // cuenta el progreso; devuelve la espera en ms
        void OnPackaged(const FPackageJobResult& Result);
        FPackageJob PackageJob;
        FPackageProgressAnnouncer PackageProgress;
        FString LastPackageStatus;

        // Probar el juego (14B, EditorPlay.cpp).
        void RegisterPlayCommands();
        void StartPlay(EPlayMode Mode, bool bOwnWindow);
        // Termina en el siguiente Tick: quien lo pide puede ser la propia vista, a mitad de un mensaje.
        void RequestStopPlay() { bStopPlay = true; }
        void StopPlay(bool bAnnounce);
        void TogglePlayControl();
        void OnPlayStateChanged();
        [[nodiscard]] DWORD TickPlay(double DeltaSeconds);
        [[nodiscard]] bool IsPlayFocused() const;
        std::unique_ptr<FPlayView> PlayView; // nulo si no se está jugando
        bool bStopPlay = false;
        bool bPlayHadControl = false;
        HWND FocusBeforePlay = nullptr;
        std::optional<EEditorPanelId> PanelBeforePlay; // el suyo: al empezar puede quedar detrás de la pestaña Viewport
        // Pregunta por todo lo que no esté guardado. Falso si se ha elegido seguir editando.
        bool ConfirmCloseAll();
        FProjectFile Project;
        std::filesystem::path NextProject;

        // Preferencias de accesibilidad (Saved/Config/EditorAccessibility.json).
        void LoadPreferences();
        void SavePreferences();
        // Menú Ver > Modos visuales del viewport (04C).
        void RegisterViewportVisualCommands();
        // Momento (FPlatformTime::Seconds) en que guardar las preferencias cambiadas; 0 = nada pendiente.
        double PendingPreferencesSaveAt = 0.0;
        // Aplica verbosidad, sonidos, tema, grosor del foco y fuente a todo el editor.
        void ApplyPreferences();

        // Distribución.
        void LoadLayout();
        void SaveLayout();
        // Sincroniza pestañas y visibilidad con Layout. Con FocusTarget, el foco pasa a ese panel
        // antes de ocultar el anterior (un único cambio de foco que el lector anuncia una vez).
        void ApplyLayout(std::optional<EEditorPanelId> FocusTarget = std::nullopt);
        void FocusAnyPanel();
        void Relayout();
        void UpdateZOrder();
        [[nodiscard]] FLayoutRect GetLayoutClient() const;
        [[nodiscard]] FEditorPanel* GetPanel(EEditorPanelId Id) const;
        [[nodiscard]] FString DescribeZonePanels(EDockZone Zone) const;

        // Foco y navegación.
        [[nodiscard]] bool GetActivePanel(EEditorPanelId& OutPanel) const;
        void FocusPanel(EEditorPanelId Panel);
        void CyclePanels(bool bForward);
        void CycleTabs(bool bForward);
        void ResizeActivePanel(bool bHorizontal, float DeltaDip);
        void MoveActivePanel(EDockZone Zone);
        void MovePanel(EEditorPanelId Panel, EDockZone Zone);
        void SetPanelVisible(EEditorPanelId Panel, bool bVisible);
        void ResetLayout();
        void GoToPanel(EEditorPanelId Panel);
        void HideActivePanel();
        void PressToolbarHotItem();

        // Mensajes.
        void OnCommand(int CommandId);
        LRESULT OnNotify(const NMHDR* Header);
        // Mayús+F10, tecla Aplicación o clic derecho sobre una pestaña o un panel.
        void OnContextMenu(HWND Source, LPARAM LParam);
        void OnInitMenuPopup(HMENU Menu);
        void SetStatus(const FString& Text, bool bAnnounce);
        // Barra de estado + anuncio con importancia y señal (AccessibilityKit::Announce).
        void Notify(const AccessibilityKit::FAnnounceRequest& Request);
        void ShowShortcutsHelp();
        // F1: ayuda del control con el foco, de su panel y atajos útiles ahí.
        [[nodiscard]] FString DescribeFocusedElement() const;
        void ShowContextHelp();
        // Ctrl+Mayús+H: historial de anuncios (AccessibilityKit::FAnnouncer).
        void ShowAnnouncementHistory();
        // Ctrl+F7: informe de accesibilidad del proyecto (Accessibility/ProjectValidator.h, 12D).
        void ValidateAccessibility();
        // Editar > Preferencias (Ctrl+Coma).
        void OpenPreferences();
        // Editar > Ajustes del proyecto (Ctrl+Alt+Coma, EditorProject.cpp).
        void OpenProjectSettings();
        [[nodiscard]] FString MakeWindowTitle() const { return FString::Printf("{} - {}", Project.Name, FARO_TEXT("Editor", "TituloVentana", "Faro Editor")); }
        void ReportNotAvailable(const FString& What);

        // Assets (EditorAssets.cpp, 08A).
        bool ScanAssets(); // false si ha encontrado problemas (y los ha dicho)
        void ImportAssets();
        void RefreshAssets();  // orden Actualizar: ScanAssets y, si todo está bien, también se dice
        void CookAllAssets(); // pide la carpeta y anuncia el resultado
        void ReimportAsset();
        void ReimportModifiedAssets();
        // Anuncia el resultado. One lleva la ruta del asset; Many, cuántos se han importado.
        // bRequested: lo pidió el usuario, así que se dice con cualquier verbosidad.
        void ReportImport(const TArray<FAssetImportResult>& Results, const FText& One, const FText& Many, bool bRequested);
        // La importación bloquea la ventana: si va a tardar, se dice antes de empezar.
        void AnnounceLongImport(const TArray<std::filesystem::path>& Sources);
        void ReimportAll(const std::vector<FGuid>& Ids, const FText& One, const FText& Many, bool bRequested);
        // Sonido (EditorAudio.cpp, 10).
        void StartAudio();
        void PreviewSound(const FGuid& Id);
        [[nodiscard]] FString TogglePreview(const FString& Key, const FString& What, FSoundPlayback Playback, const Audio::FPlayParams& Params);
        [[nodiscard]] FString GetSoundName(const FGuid& Id) const;
        [[nodiscard]] FString DescribeSoundAsset(const FGuid& Id) const;
        void EditSoundCue(const FGuid& Id);
        void OpenVolume(HWND Owner);
        // Código C++ del juego (EditorScripting.cpp, 11A).
        void StartScripting(); // si ya hay un módulo, lo compila y lo carga
        void CreateGameCode();
        void OpenGameCode();
        void BuildGameCode(); // en segundo plano; al terminar se recarga solo
        // Recoge el resultado de la compilación; devuelve la espera en ms.
        [[nodiscard]] DWORD TickScripting();
        void OnGameCodeBuilt(const Scripting::FGameBuildResult& Result);
        void SetBuildErrors(const TArray<Scripting::FBuildDiagnostic>& Errors); // al registro, y a F8
        void ReloadGameCode();
        void GoToBuildError(int32 Direction);
        void PlaceGameActor();
        [[nodiscard]] TArray<const UClass*> GetGameActorClasses() const;
        [[nodiscard]] FString GetGameName() const;
        // Como Notify, pero el anuncio espera a que el foco se asiente (al cerrar un diálogo su voz lo
        // taparía) y a que la ventana esté activa (en segundo plano, el lector lo descartaría).
        void NotifyWhenReady(const AccessibilityKit::FAnnounceRequest& Request);
        // Dice lo pendiente si ya toca; devuelve la espera en ms.
        [[nodiscard]] DWORD FlushPendingNotices(double Now);
        // Vigila los archivos de origen; devuelve la espera hasta la próxima consulta.
        [[nodiscard]] DWORD TickAssets(double Now);

        // Identificador Win32 (menú y barra de herramientas) = base + índice del comando.
        static constexpr int CommandIdBase = 41000;

        HWND Hwnd = nullptr;
        HWND Toolbar = nullptr;
        HWND StatusBar = nullptr;
        HFONT Font = nullptr;
        HWND ZoneTabs[DockZoneCount] = {};
        TArray<EEditorPanelId> ZoneTabPanels[DockZoneCount]; // lo que muestra cada control de pestañas
        AccessibilityKit::FAccessibleSplitter Splitters[SplitterCount];
        // Antes que los paneles, para destruirse después: los actores del juego viven en el viewport.
        Scripting::FGameModule GameModule;
        std::unique_ptr<FEditorPanel> Panels[EditorPanelCount];
        std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> AccessibleRoot;

        FCommandRegistry Commands;
        TArray<FString> ShortcutProblems; // avisos al cargar los atajos (se repiten en la ayuda F1)
        FEditorLayout Layout;
        FEditorPreferences Preferences;
        FEditorContext Context;
        EDockZone ActiveZone = EDockZone::Center;
        HWND LastTrackedFocus = nullptr;
        HWND SavedFocus = nullptr; // foco al desactivar la ventana, para devolverlo al volver
        FString LastStatus;
        double LastTickSeconds = 0.0;
        FAssetRegistry Assets{FVirtualFileSystem::Get()};
        FAssetSourceMonitor SourceMonitor;
        double NextSourcePoll = 0.0;
        TArray<AccessibilityKit::FAnnounceRequest> PendingNotices;
        double PendingNoticesAt = 0.0; // 0 = aún sin hora, porque la ventana no estaba activa
        // Lo último elegido al importar, para la siguiente vez.
        FString LastImportFolder = "/Game";
        FAssetImportSettings LastImportSettings;
        // Código del juego (11A).
        [[nodiscard]] std::filesystem::path GetGameFolder() const;
        std::filesystem::path GameProject; // vacío si no hay módulo
        Scripting::FGameModuleBuilder GameBuilder;
        std::filesystem::path PendingModule; // compilado y a la espera de poder recargarse
        double BuildSeconds = 0.0;
        bool bStartupBuild = false; // la de arrancar el editor: nadie la ha pedido
        TArray<Scripting::FBuildDiagnostic> BuildErrors; // de la última compilación
        int32 CurrentBuildError = INDEX_NONE; // el último al que ha ido F8
        uint64 LastHistoryRevision = 0; // para activar o desactivar los botones Deshacer y Rehacer
    };
}
