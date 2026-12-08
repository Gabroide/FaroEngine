# Etapa 12B — UI de juego II: puente UIA y texto a voz

**Depende de:** 12A · **Modelo recomendado:** Opus

## Objetivo
Juegos accesibles con y sin lector de pantalla.

## Tareas
1. Puente UI Automation de los widgets en el Runtime.
2. Narrador propio con texto a voz (SAPI o Windows.Media.SpeechSynthesis) activable cuando no hay lector.
3. API para que los juegos anuncien eventos (AccessibilityKit en Runtime).

## Criterios de aceptación
- El menú de prueba se usa con NVDA y con el narrador integrado.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
