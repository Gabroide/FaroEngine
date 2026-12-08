# Etapa 03B — Editor II: comandos, atajos, paleta y navegación

**Depende de:** 03A · **Modelo recomendado:** Sonnet

## Objetivo
Que toda acción sea alcanzable por menú, atajo y paleta.

## Tareas
1. Registro central de Comandos (id, FText nombre, descripción, atajo, contexto, habilitado).
2. Atajos configurables en JSON, con detección de conflictos.
3. Paleta de comandos (Ctrl+Mayús+P) con búsqueda difusa; número de resultados anunciado.
4. F6/Mayús+F6 entre paneles, Ctrl+1..5 ir a panel, Esc al viewport, Mayús+F10 y tecla Aplicación para menús contextuales.
5. Menús generados desde el registro de comandos (una única fuente).

## Criterios de aceptación
- Todas las opciones de menú se alcanzan sin ratón y con solo ratón.
- Un conflicto de atajos se detecta y se informa.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Anuncios avanzados (03C).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
