# Etapa 06C — Viewport III: UIA de la escena, descripciones y audio

**Depende de:** 06B · **Modelo recomendado:** Opus

## Objetivo
Que una persona ciega comprenda y edite la escena.

## Tareas
1. Proveedor UIA del viewport: cada actor como elemento hijo (nombre, tipo, posición), con patrón de selección.
2. Describir escena (Ctrl+Mayús+D): número de actores, más cercano, distancias y direcciones relativas a la cámara ("3 metros a la izquierda y 1 por encima").
3. Describir selección (Ctrl+Mayús+I): tipo, transformación, componentes, solapes con otros actores.
4. Sonidos opcionales: tono al ajustar a rejilla, aviso de solape y audio espacial que indica la dirección del seleccionado (puede usar un stub de audio hasta la etapa 10).

## Criterios de aceptación
- Con NVDA se crea y verifica una disposición de tres actores solo con teclado y anuncios.
- El navegador de objetos de NVDA lista los actores.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
