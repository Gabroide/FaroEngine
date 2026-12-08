# Etapa 04C — Renderer III: luces, sombras y accesibilidad visual

**Depende de:** 04B · **Modelo recomendado:** Sonnet

## Objetivo
Iluminación y opciones visuales accesibles.

## Tareas
1. Luz direccional, puntual y foco; shadow map para la direccional; cielo y niebla simples.
2. Vistas Perspectiva, Superior, Frontal y Lateral.
3. Post-proceso de simulación y corrección de daltonismo (protanopía, deuteranopía, tritanopía).
4. Modo alto contraste del viewport (contornos y siluetas), grosor de gizmos y líneas configurable, opción anti-parpadeo.

## Criterios de aceptación
- 60 FPS con luz y sombra.
- Los modos visuales se activan por comando y se anuncian.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
