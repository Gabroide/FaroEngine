# Etapa 07A — Panel Details generado por reflexión

**Depende de:** 06C · **Modelo recomendado:** Sonnet

## Objetivo
Editar cualquier propiedad reflejada.

## Tareas
1. Categorías plegables; editores por tipo: número con spinner, texto, casilla, enum en combo, vector como X/Y/Z etiquetados, color (selector accesible + hexadecimal + numérico), referencia a asset con buscador.
2. Anuncio completo: "Ubicación X, 150 centímetros, cuadro de edición" usando metadatos de 01B.
3. Búsqueda de propiedades y filtro Solo modificadas.

## Criterios de aceptación
- Todas las propiedades de los actores de 05 son editables; ningún campo sin nombre accesible.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Deshacer (07B).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
