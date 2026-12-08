# Etapa 14C — Empaquetado

**Depende de:** 14B · **Modelo recomendado:** Sonnet

## Objetivo
Distribuir el juego.

## Tareas
1. Cocinado + compilación del Runtime con MSBuild desde el editor.
2. Carpeta de distribución con ejecutable, datos y LEEME accesible con los controles.
3. Progreso anunciado por porcentaje; errores en lenguaje claro.

## Criterios de aceptación
- El juego empaquetado funciona en otro equipo sin Visual Studio.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
