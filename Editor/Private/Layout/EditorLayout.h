// EditorLayout.h — modelo de la distribución de paneles del editor (lógica pura, sin HWND).
//
// Por qué separado de la interfaz: el reparto de espacio, los límites de tamaño y el guardado
// son reglas que conviene probar con pruebas automáticas. Este archivo solo depende de Core, así
// que Tests lo compila directamente (el Editor es un ejecutable y no se puede enlazar).
//
// Modelo:
//  - Cinco zonas de anclaje: en la fila superior Izquierda | Centro | Derecha; en la inferior
//    Abajo | AbajoDerecha. Cada zona aloja paneles como pestañas (una sola visible a la vez).
//  - Una zona sin paneles visibles desaparece y su espacio pasa a la zona "flexible" de su fila
//    (Centro, o la que quede). Las zonas laterales tienen tamaño fijo guardado en DIP.
//  - Cuatro separadores: cada uno fija el tamaño de UNA zona (la "dimensionada"); arrastrarlo o
//    moverlo con teclado cambia ese valor. Así el modelo guardado es solo un puñado de números.
#pragma once

#include "Containers/Array.h"
#include "Reflection/Reflection.h"
#include "String/Text.h"

namespace Faro::Editor
{
    FARO_ENUM(EDockZone, uint8, Left, Center, Right, Bottom, BottomRight);
    FARO_ENUM(EEditorPanelId, uint8, Viewport, Outliner, Details, ContentBrowser, OutputLog, History, Graph, Widget, Animation, Effects, Sequencer, Performance);
    FARO_ENUM(ESplitterId, uint8, LeftCenter, CenterRight, TopBottom, BottomSplit);

    inline constexpr int32 DockZoneCount = 5;
    inline constexpr int32 EditorPanelCount = 12;
    inline constexpr int32 SplitterCount = 4;

    // Medidas en DIP (1 DIP = 1 píxel a 96 PPP).
    inline constexpr float SplitterThicknessDip = 6.0f; // ≥ 3 px a cualquier escala: se ve y se agarra
    inline constexpr float MinSideZoneDip = 120.0f;
    inline constexpr float MinFlexZoneDip = 160.0f;
    inline constexpr float MinRowDip = 120.0f; // = MinSideZoneDip: un único mínimo para todo valor guardado
    inline constexpr float MaxZoneDip = 4000.0f;

    struct FPanelPlacement
    {
        FARO_STRUCT(FPanelPlacement)
        FARO_PROPERTY("Distribucion", EEditorPanelId, Panel) = EEditorPanelId::Viewport;
        FARO_PROPERTY("Distribucion", EDockZone, Zone) = EDockZone::Center;
        FARO_PROPERTY("Distribucion", bool, bVisible) = true;
        // Pestaña activa de su zona.
        FARO_PROPERTY("Distribucion", bool, bSelected) = false;
    };

    struct FLayoutRect
    {
        int32 X = 0;
        int32 Y = 0;
        int32 Width = 0;
        int32 Height = 0;
    };

    struct FSplitterGeometry
    {
        bool bVisible = false;
        FLayoutRect Rect;
        // Zonas a cada lado (izquierda/arriba y derecha/abajo). En TopBottom no aplican: separa filas.
        EDockZone Before = EDockZone::Left;
        EDockZone After = EDockZone::Center;
        // true si el valor es el tamaño de lo que queda a la derecha/abajo (moverlo a la derecha
        // lo reduce). LeftCenter dimensiona la zona de antes; los demás, la de después.
        bool bSizesAfter = true;
        // Valor actual y límites, en DIP, ya ajustados al tamaño de la ventana.
        float Value = 0.0f;
        float MinValue = 0.0f;
        float MaxValue = 0.0f;
    };

    struct FLayoutGeometry
    {
        FLayoutRect Zones[DockZoneCount];
        bool bZoneVisible[DockZoneCount] = {};
        FSplitterGeometry Splitters[SplitterCount];
    };

    struct FResizeResult
    {
        bool bFound = false;   // había un borde que mover en ese eje
        bool bChanged = false; // y se movió (false: estaba en el límite)
        ESplitterId Splitter = ESplitterId::LeftCenter;
        float NewValue = 0.0f;
    };

    struct FEditorLayout
    {
        FARO_STRUCT(FEditorLayout)
        FARO_PROPERTY("General", int32, Version) = 1;
        FARO_PROPERTY("Tamanos", float, LeftWidth) = 280.0f;
        FARO_PROPERTY("Tamanos", float, RightWidth) = 340.0f;
        FARO_PROPERTY("Tamanos", float, BottomHeight) = 260.0f;
        FARO_PROPERTY("Tamanos", float, BottomRightWidth) = 520.0f;
        // Ancho del árbol de carpetas dentro del Content Browser.
        FARO_PROPERTY("Tamanos", float, ContentTreeWidth) = 220.0f;
        FARO_PROPERTY("Paneles", TArray<FPanelPlacement>, Panels);
        // Posición de la ventana en píxeles físicos (Width 0 = usar la predeterminada).
        FARO_PROPERTY("Ventana", int32, WindowX) = 0;
        FARO_PROPERTY("Ventana", int32, WindowY) = 0;
        FARO_PROPERTY("Ventana", int32, WindowWidth) = 0;
        FARO_PROPERTY("Ventana", int32, WindowHeight) = 0;
        FARO_PROPERTY("Ventana", bool, bMaximized) = true;

        [[nodiscard]] static FEditorLayout MakeDefault();

        // Repara un modelo leído de disco: cada panel exactamente una vez, tamaños dentro de
        // límites y una pestaña seleccionada por zona.
        void Sanitize();

        [[nodiscard]] FPanelPlacement* Find(EEditorPanelId Panel);
        [[nodiscard]] const FPanelPlacement* Find(EEditorPanelId Panel) const;
        // Paneles visibles de la zona, en orden de pestañas.
        [[nodiscard]] TArray<EEditorPanelId> GetVisiblePanels(EDockZone Zone) const;
        [[nodiscard]] bool IsZoneOccupied(EDockZone Zone) const;
        // Pestaña activa de la zona (si la zona está ocupada).
        [[nodiscard]] bool GetSelectedPanel(EDockZone Zone, EEditorPanelId& OutPanel) const;

        void SelectPanel(EEditorPanelId Panel);
        // Mueve el panel al final de las pestañas de la zona, lo muestra y lo selecciona.
        void MovePanel(EEditorPanelId Panel, EDockZone Zone);
        void SetPanelVisible(EEditorPanelId Panel, bool bVisible);

        [[nodiscard]] float GetSplitterValue(ESplitterId Splitter) const;
        void SetSplitterValue(ESplitterId Splitter, float ValueDip);

        // Reparte el área de cliente (píxeles físicos) entre zonas y separadores.
        [[nodiscard]] FLayoutGeometry ComputeGeometry(const FLayoutRect& Client, float DpiScale) const;

        // Agranda (Delta > 0) o encoge la zona en un eje moviendo uno de sus bordes. Es lo que
        // hace Alt+Mayús+flechas: no hace falta saber qué separador hay, solo qué panel se quiere.
        FResizeResult ResizeZone(EDockZone Zone, bool bHorizontal, float DeltaDip, const FLayoutRect& Client,
                                 float DpiScale);
    };

    [[nodiscard]] FText GetPanelDisplayName(EEditorPanelId Panel);
    [[nodiscard]] FText GetZoneDisplayName(EDockZone Zone);
}
