# Etapa 00 — Solución, convenciones y documentación base

**Depende de:** — · **Modelo recomendado:** Sonnet

## Objetivo
Crear el esqueleto de la solución sin funcionalidad de motor.

## Tareas
1. Crear `FaroEngine.sln` con todos los proyectos (Core, Platform, Renderer, Audio, Physics, Engine, Scripting, AccessibilityKit, Editor, Runtime, Tests) y sus referencias entre proyectos.
2. Hoja de propiedades compartida `Faro.props`: salida en `Binaries/$(Platform)/$(Configuration)`, intermedios en `Intermediate/`, C++20, /W4, /permissive-, avisos como errores.
3. Configuraciones Debug, Development y Release (x64) con macros FARO_DEBUG, FARO_DEVELOPMENT y FARO_RELEASE.
4. `.editorconfig` coherente con `docs/CONVENCIONES.md`.
5. Editor.exe abre una ventana vacía con título; Tests.exe imprime "0 pruebas" y admite `--quiet`.

## Criterios de aceptación
- `tools\build.cmd` compila limpio en las tres configuraciones.
- No existe ningún CMakeLists.txt ni generador.
- `tools\test.cmd` funciona.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Cualquier código de motor.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
