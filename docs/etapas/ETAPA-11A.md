# Etapa 11A — Scripting I: módulos C++ de juego y recarga en caliente

**Depende de:** 10 · **Modelo recomendado:** Opus

## Objetivo
Programar jugabilidad en C++ como en Unreal.

## Tareas
1. Plantilla de .vcxproj de módulo de juego (DLL) generada por el editor, sin CMake.
2. Hot reload desde el editor (Ctrl+Alt+F11): recompilar con MSBuild, recargar DLL y clases reflejadas, anunciar resultado.
3. Errores de compilación en Output Log con archivo, línea y mensaje legible; F8/Mayús+F8 para saltar entre ellos.

## Criterios de aceptación
- Cambiar una clase de actor de juego y recargarla sin cerrar el editor.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Grafos.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
