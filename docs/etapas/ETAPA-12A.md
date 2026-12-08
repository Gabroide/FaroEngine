# Etapa 12A — UI de juego I: widgets y foco

**Depende de:** 11E · **Modelo recomendado:** Sonnet

## Objetivo
Sistema de widgets en tiempo de ejecución (equivalente a UMG).

## Tareas
1. Render con Direct2D/DirectWrite: Canvas, VerticalBox, HorizontalBox, Button, Text, Image, Slider, CheckBox, ComboBox, ProgressBar, ScrollBox.
2. Navegación por foco con teclado, mando y ratón; foco visible configurable.
3. Nombre, rol y descripción accesibles en cada widget.

## Criterios de aceptación
- Menú de prueba utilizable con teclado, mando y ratón.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Lectores y TTS (12B).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
