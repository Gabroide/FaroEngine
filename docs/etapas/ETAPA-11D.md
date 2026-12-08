# Etapa 11D — Scripting IV: vista de árbol accesible (teclado y lector)

**Depende de:** 11C · **Modelo recomendado:** Opus

## Objetivo
Editar grafos sin ver la pantalla.

## Tareas
1. TreeView: cada evento es raíz, los nodos siguen el flujo de ejecución, los pines son hijos.
2. Comandos: Añadir nodo después (Ctrl+Intro con buscador), Conectar pin (lista de compatibles), Ir a pin conectado, Desconectar, Editar valor.
3. Anuncios: "Nodo Imprimir cadena, ejecución conectada a Evento BeginPlay, pin Texto sin conectar, valor Hola".
4. Sincronización en vivo con el lienzo (misma selección).
5. UI de depuración accesible: puntos de ruptura (F9), paso (F10) y variables.

## Criterios de aceptación
- Crear y depurar el grafo de la puerta solo con teclado y NVDA; el lienzo refleja los cambios.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Vista de texto.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
