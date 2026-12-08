# Etapa 07B — Transacciones: deshacer y rehacer

**Depende de:** 07A · **Modelo recomendado:** Opus

## Objetivo
Historial de cambios fiable en todo el editor.

## Tareas
1. Sistema de transacciones basado en instantáneas de propiedades reflejadas.
2. Ctrl+Z/Ctrl+Y para cualquier cambio (viewport, Details, Outliner).
3. Panel Historial accesible; anuncio "Deshacer: Mover Cubo_3".

## Criterios de aceptación
- Secuencia mixta de 20 cambios se deshace y rehace exactamente.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
