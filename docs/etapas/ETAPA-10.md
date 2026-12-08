# Etapa 10 — Audio

**Depende de:** 09C · **Modelo recomendado:** Sonnet

## Objetivo
Audio 2D y 3D con XAudio2 y X3DAudio.

## Tareas
1. WAV y OGG (stb_vorbis), streaming de música.
2. UAudioComponent: atenuación, espacialización 3D, oclusión por raycast, prioridades.
3. Mezclador con grupos Música, Efectos, Voz, Interfaz y Accesibilidad.
4. Sound Cues sencillos (aleatorio, tono, concatenar).
5. Componente AudioBeacon (baliza sonora periódica).
6. Editor: previsualizar con Espacio; descripción textual del sonido (duración, canales, frecuencia, pico). Sustituir el stub de 06C.

## Criterios de aceptación
- Sonido 3D localizable con auriculares; volúmenes persistentes.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
