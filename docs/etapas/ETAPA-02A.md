# Etapa 02A — Plataforma I: ventana, tiempo y bucle principal

**Depende de:** 01C · **Modelo recomendado:** Sonnet

## Objetivo
Ventana del motor y bucle de juego.

## Tareas
1. Ventana Win32 con DPI Per-Monitor v2, redimensionado y pantalla completa.
2. Detección de alto contraste (SPI_GETHIGHCONTRAST, WM_SETTINGCHANGE) y de 'reducir animaciones' (SPI_GETCLIENTAREAANIMATION); eventos para el resto del motor.
3. Temporizador de alta precisión, delta time, paso fijo y limitador de FPS.
4. Bucle PreTick, Tick, PostTick y Render. Job system simple con hilos de trabajo.

## Criterios de aceptación
- La ventana reacciona en vivo al cambio de alto contraste y de DPI.
- El job system pasa sus pruebas.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Entrada.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
