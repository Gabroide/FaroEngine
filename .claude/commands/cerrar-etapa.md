---
description: Cierra la etapa activa y actualiza la documentación
---
Cierra la etapa activa:

1. Ejecuta `tools\build.cmd Debug`, `tools\build.cmd Release` y `tools\test.cmd`. Si algo falla, arréglalo antes.
2. Actualiza `docs/ESTADO.md`: etapa marcada como completada, archivos clave, APIs públicas nuevas,
   decisiones y deuda técnica. Máximo 150 líneas; comprime las etapas antiguas a una línea si hace falta.
3. Añade a `docs/ACCESIBILIDAD.md` la sección de esta etapa (atajos nuevos en la tabla, comportamiento
   con lector de pantalla, limitaciones).
4. Si hubo decisiones de arquitectura, añádelas a `docs/ARQUITECTURA.md`.
5. Propón un mensaje de commit de una línea en español. No hagas commit salvo que te lo pida.
6. Termina indicando la siguiente etapa y recordándome usar `/clear` antes de empezarla.
