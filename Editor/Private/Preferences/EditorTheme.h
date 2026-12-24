// EditorTheme.h — aplica las preferencias visuales a lo que pinta el editor (Win32).
//
// Estado de proceso (hilo de interfaz): colores y grosor del foco vigentes. Lo consultan las
// subclases y los paneles al pintar, que no conocen la ventana principal.
//
// Alcance del esquema claro/oscuro: fondos y textos que pinta el editor (paneles, viewport,
// diálogos propios), listas, árboles y cuadros de texto, y la barra de título (DWM). Menús,
// botones, cuadros combinados, pestañas y barra de herramientas siguen el aspecto de Windows:
// los controles comunes v6 no tienen un modo oscuro documentado.
#pragma once

#include <windows.h>

#include "Preferences/EditorPreferences.h"

namespace Faro::Editor::Theme
{
    // Fija el esquema efectivo (con alto contraste: el del sistema) y el grosor del foco.
    void Apply(const FEditorPreferences& Preferences, bool bSystemHighContrast, bool bSystemReduceMotion);

    [[nodiscard]] EEditorColorScheme GetActiveScheme();
    [[nodiscard]] COLORREF GetColor(EThemeColor Color);
    // Pincel cacheado: no se libera (lo libera el tema al cambiar).
    [[nodiscard]] HBRUSH GetBrush(EThemeColor Color);
    // Grosor del marco de foco en píxeles para el PPP de esa ventana (≥ 3 px a 100 %).
    [[nodiscard]] int GetFocusThickness(HWND Window);
    [[nodiscard]] bool ShouldReduceMotion();

    // Colores de listas, árboles y barra de título de una ventana y sus hijos.
    void ApplyToWindowTree(HWND Root);
    // WM_CTLCOLORSTATIC/EDIT/LISTBOX/BTN de un diálogo o panel: devuelve el pincel de fondo.
    [[nodiscard]] LRESULT HandleCtlColor(UINT Message, HDC Dc, HWND Control);
    // Dibuja un marco de Thickness píxeles con el color de resaltado.
    void DrawFocusFrame(HDC Dc, const RECT& Rect, int Thickness, EThemeColor Color = EThemeColor::Highlight);
    // Igual, con un pincel dado. Para controles que conservan el aspecto de Windows (pestañas,
    // barra de herramientas): su fondo es el del sistema, así que el marco usa COLOR_HIGHLIGHT
    // del sistema; el resaltado del esquema oscuro no llegaría a 3:1 sobre un fondo claro.
    void DrawFocusFrame(HDC Dc, const RECT& Rect, int Thickness, HBRUSH Brush);

    // Marco de foco en diálogos de controles nativos, que solo traen un punteado de 1 px. Se dibuja en
    // el propio diálogo, alrededor del control: hay que dejar GetDialogFocusMargin píxeles libres y crear
    // la ventana con WS_CLIPCHILDREN. Paint va en WM_PAINT; Update, tras cada mensaje del bucle modal.
    [[nodiscard]] int GetDialogFocusMargin(HWND Dialog);
    void PaintDialogFocus(HWND Dialog);
    void UpdateDialogFocus(HWND Dialog, HWND& InOutLastFocus);
}
