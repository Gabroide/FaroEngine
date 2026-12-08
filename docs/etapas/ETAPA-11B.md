# Etapa 11B — Scripting II: modelo de grafo, compilador y VM

**Depende de:** 11A · **Modelo recomendado:** Opus

## Objetivo
Motor de los grafos visuales (equivalente a Blueprints), sin interfaz todavía.

## Tareas
1. Modelo: nodos (eventos, funciones reflejadas, variables, Branch, Sequence, ForLoop, Delay), pines de ejecución y datos con tipos, conexiones validadas.
2. Compilación a bytecode y VM; integración con UObject y delegados.
3. Depuración: puntos de ruptura, paso a paso y observación de variables (API, la UI llega después).
4. Clases de grafo que heredan de clases C++ reflejadas.

## Criterios de aceptación
- Pruebas: un grafo construido por código abre una puerta al entrar en un trigger.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Cualquier vista del grafo.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
