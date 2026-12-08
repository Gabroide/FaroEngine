# Etapa 03C — Editor III: AccessibilityKit, preferencias y ayuda

**Depende de:** 03B · **Modelo recomendado:** Sonnet

## Objetivo
Servicios de accesibilidad compartidos y configuración del editor.

## Tareas
1. `AccessibilityKit::Announce(texto, prioridad)` con UiaRaiseNotificationEvent; verbosidad mínima, normal y detallada.
2. Historial de anuncios consultable (Ctrl+Mayús+H).
3. Preferencias de accesibilidad: verbosidad, fuente del editor, grosor del foco, sonidos de interfaz, reducir animaciones, esquema (claro, oscuro, alto contraste del sistema).
4. F1 = ayuda contextual del control enfocado; Ayuda > Atajos genera la lista desde el registro de comandos.

## Criterios de aceptación
- Los anuncios se oyen en NVDA y Narrador sin interrumpir la navegación.
- Tabla de atajos completa en ACCESIBILIDAD.md.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
