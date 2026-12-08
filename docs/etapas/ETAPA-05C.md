# Etapa 05C — Framework III: GameMode, Pawn, Character y controlador

**Depende de:** 05B · **Modelo recomendado:** Sonnet

## Objetivo
Clases de juego estilo Unreal.

## Tareas
1. AGameModeBase, AGameStateBase, APlayerState, APlayerController, AHUD.
2. APawn y ACharacter con componente de movimiento provisional (andar, saltar, caer, agacharse) sin física completa.
3. Integración con Input Mapping (02B).
4. Nivel de prueba con cámara en tercera persona.

## Criterios de aceptación
- El personaje se controla con teclado, ratón y mando.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Física real (09).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
