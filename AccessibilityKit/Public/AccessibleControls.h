// AccessibleControls.h — utilidades de accesibilidad para controles Win32 estándar.
//
// Los controles comunes (TreeView, ListView, Edit…) ya tienen proveedor UIA propio, pero su
// NOMBRE lo deducen de la etiqueta estática que los precede o de su texto, y no siempre hay una.
// La "anotación dinámica" (IAccPropServices) permite fijar el nombre y la ayuda de cualquier HWND
// sin escribir un proveedor: UIA y MSAA la respetan. Requiere COM inicializado en el hilo.
#pragma once

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::AccessibilityKit
{
    // Nombre accesible del control (lo que el lector dice antes del rol). Cadena vacía = quitarlo.
    bool SetAccessibleName(void* Hwnd, const FString& Name);
    // Texto de ayuda (NVDA lo lee con la descripción; Narrador tras una pausa). ChildId 0 es el
    // propio control; 1..N, sus elementos MSAA (p. ej. el botón N de una barra de herramientas).
    // Con ChildId 0 el texto se guarda además como ayuda contextual (GetContextHelp).
    bool SetAccessibleHelpText(void* Hwnd, const FString& HelpText, int32 ChildId = 0);
    // Ayuda contextual (la que muestra F1) SIN exponerla como descripción UIA: así el lector no
    // la repite cada vez que el control recibe el foco, pero está a una tecla. Vacío = quitarla.
    void SetContextHelp(void* Hwnd, const FString& HelpText);
    [[nodiscard]] FString GetContextHelp(void* Hwnd);
    // Quita las anotaciones; conviene llamarla antes de destruir el control.
    void ClearAccessibleProperties(void* Hwnd);
    // Libera el servicio COM del hilo. Llamar antes de CoUninitialize (si no, se liberaría al
    // terminar el hilo, con COM ya cerrado).
    void ShutdownAccessibleControls();
}
