# Etapa 05B — Framework II: componentes, delegados, timers y tags

**Depende de:** 05A · **Modelo recomendado:** Sonnet

## Objetivo
Composición de actores y comunicación.

## Tareas
1. UActorComponent, USceneComponent (attach/detach, transform relativa y mundial).
2. UStaticMeshComponent, UCameraComponent, ULightComponent, USpringArmComponent conectados al renderer.
3. Delegados single, multicast y dinámicos reflejados.
4. TimerManager y Gameplay Tags jerárquicas.
5. Metadatos de accesibilidad en cada clase: nombre legible y descripción breve.

## Criterios de aceptación
- Jerarquía de componentes se mueve correctamente; delegados y timers con pruebas.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Pawn y Character.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
