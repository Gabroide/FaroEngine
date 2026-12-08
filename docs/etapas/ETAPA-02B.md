# Etapa 02B — Plataforma II: entrada e Input Mapping

**Depende de:** 02A · **Modelo recomendado:** Sonnet

## Objetivo
Entrada unificada y remapeable (requisito de accesibilidad de los juegos).

## Tareas
1. Teclado (Raw Input + WM_CHAR), ratón (absoluto, relativo, rueda) y XInput con conexión en caliente.
2. Input Mapping tipo Enhanced Input: acciones y ejes con nombre, múltiples asignaciones, contextos apilables, modificadores (zona muerta, invertir, escala).
3. Remapeo en tiempo de ejecución persistido en configuración.
4. Opciones accesibles: mantener convertible en conmutar, retardo de repetición y tolerancia de doble clic.

## Criterios de aceptación
- App de prueba muestra la acción activa en el título y la imprime; funciona con teclado, ratón y mando.
- El remapeo sobrevive a un reinicio.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
UI del remapeo (etapa 12D).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
