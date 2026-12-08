# Etapa 06B — Viewport II: selección y transformación por teclado

**Depende de:** 06A · **Modelo recomendado:** Sonnet

## Objetivo
Editar la escena sin ratón.

## Tareas
1. Tab/Mayús+Tab recorren actores visibles (orden por distancia o nombre, configurable); Ctrl+F busca actor por nombre.
2. Flechas y RePág/AvPág mueven en X, Y, Z con paso configurable; Ctrl para paso fino; modos rotar y escalar análogos.
3. Diálogo Transformación exacta (Ctrl+T) con campos etiquetados y unidades.
4. Cámara con teclado: orbitar la selección, acercar, alejar; vistas Alt+1..7.
5. Duplicar (Ctrl+D), borrar, agrupar, alinear al suelo, ajustar a superficie.
6. Cada cambio se anuncia ("Cubo_3 movido a X 150, Y 0, Z 50 centímetros").

## Criterios de aceptación
- Colocar tres actores en posiciones exactas solo con teclado.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Proveedor UIA del viewport (06C).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
