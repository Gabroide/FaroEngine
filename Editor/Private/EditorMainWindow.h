// EditorMainWindow.h — ventana principal del editor: menú, barra de herramientas, barra de
// estado y las cinco zonas de anclaje con sus paneles y separadores.
//
// Teclado (todo tiene también vía con ratón, y viceversa):
//  - F6 / Mayús+F6: siguiente / anterior panel (barra de herramientas incluida).
//  - Ctrl+Tab / Ctrl+Mayús+Tab: siguiente / anterior pestaña de la zona activa.
//  - Alt+Mayús+flechas: ensanchar/estrechar (derecha/izquierda) y alargar/acortar (arriba/abajo)
//    el panel activo. Con ratón: arrastrar los separadores, o menú Ver > Tamaño del panel.
//  - Mayús+F10 o tecla de menú sobre una pestaña: mover u ocultar ese panel.
// Hasta la etapa 03B (Comandos) estos atajos se tratan aquí directamente.
#pragma once

#include <memory>
#include <optional>

#include "AccessibleSplitter.h"
#include "AccessibleWindowRoot.h"
#include "EditorContext.h"
#include "Layout/EditorLayout.h"
#include "Panels/EditorPanel.h"

namespace Faro::Editor
{
    class FEditorMainWindow
    {
    public:
        explicit FEditorMainWindow(FMemoryLogSink& LogSink);
        ~FEditorMainWindow();

        FEditorMainWindow(const FEditorMainWindow&) = delete;
        FEditorMainWindow& operator=(const FEditorMainWindow&) = delete;

        bool Create(int ShowCommand);
        [[nodiscard]] HWND GetHandle() const noexcept { return Hwnd; }

        // Atajos globales; se llama antes de IsDialogMessage. Devuelve true si consumió el mensaje.
        bool PreTranslateMessage(const MSG& Message);
        // Tras despachar cada mensaje: detecta cambios de foco para marcar el panel activo.
        void TrackFocus();

        LRESULT HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam);

    private:
        // Creación.
        void CreateMenuBar();
        void CreateToolbar();
        void CreateStatusBar();
        void CreateZonesAndPanels();
        void UpdateFont();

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
        void PressToolbarHotItem();
        [[nodiscard]] bool HandleShortcut(const MSG& Message, bool bShift, bool bControl);

        // Mensajes.
        void OnCommand(int CommandId);
        LRESULT OnNotify(const NMHDR* Header);
        void OnTabContextMenu(HWND Tab, LPARAM LParam);
        void OnInitMenuPopup(HMENU Menu);
        void SetStatus(const FString& Text, bool bAnnounce);
        void ShowShortcutsHelp();
        void ReportNotAvailable(const FText& What);

        HWND Hwnd = nullptr;
        HWND Toolbar = nullptr;
        HWND StatusBar = nullptr;
        HMENU ViewMenu = nullptr;
        HFONT Font = nullptr;
        HWND ZoneTabs[DockZoneCount] = {};
        TArray<EEditorPanelId> ZoneTabPanels[DockZoneCount]; // lo que muestra cada control de pestañas
        AccessibilityKit::FAccessibleSplitter Splitters[SplitterCount];
        std::unique_ptr<FEditorPanel> Panels[EditorPanelCount];
        std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> AccessibleRoot;

        FEditorLayout Layout;
        FEditorContext Context;
        EDockZone ActiveZone = EDockZone::Center;
        HWND LastTrackedFocus = nullptr;
        HWND SavedFocus = nullptr; // foco al desactivar la ventana, para devolverlo al volver
        FString LastStatus;
    };
}
