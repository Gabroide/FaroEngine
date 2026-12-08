# Etapa 03A — Editor I: ventana principal y paneles

**Depende de:** 02B · **Modelo recomendado:** Sonnet

## Objetivo
Carcasa del editor con controles nativos.

## Tareas
1. Ventana principal con menú (Archivo, Editar, Ver, Actores, Construir, Herramientas, Ayuda), barra de herramientas con texto y tooltips, barra de estado.
2. Paneles anclables: Viewport (vacío), World Outliner (TreeView), Details, Content Browser (TreeView + ListView), Output Log (texto de solo lectura con filtro, conectado al sink de logs).
3. Redimensionar paneles con ratón y con teclado (Alt+Mayús+flechas). Guardar y restaurar distribución.
4. Etiquetas y nombres UIA en todos los controles.

## Criterios de aceptación
- Con Narrador y NVDA, cada panel y control anuncia nombre y rol.
- Accessibility Insights FastPass sin errores.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Sistema de comandos (03B).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
