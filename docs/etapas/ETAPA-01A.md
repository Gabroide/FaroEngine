# Etapa 01A — Core I: tipos, aserciones, logs, memoria y matemáticas

**Depende de:** 00 · **Modelo recomendado:** Sonnet

## Objetivo
Base numérica y de diagnóstico del motor.

## Tareas
1. Tipos básicos, `check`/`ensure`/`checkf`.
2. Logs con categorías, niveles (Verbose, Log, Warning, Error, Fatal) y sinks (consola, archivo y un sink en memoria que usará el Output Log). Mensajes legibles en voz alta.
3. Memoria: seguimiento de asignaciones en Debug (informe de fugas al salir), asignador lineal por fotograma y pool.
4. Matemáticas: FVector2/3/4, FQuat, FMatrix44, FTransform, FRotator (grados), FColor/FLinearColor. Z arriba, centímetros.
5. Pruebas unitarias de matemáticas (mini framework propio en Tests).

## Criterios de aceptación
- Pruebas de matemáticas pasan.
- Fuga provocada a propósito detectada en Debug.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Cadenas, reflexión, serialización.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
