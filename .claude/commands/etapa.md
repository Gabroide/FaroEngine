---
description: Inicia una etapa del motor (ej. /etapa 06B)
argument-hint: <id de etapa, ej. 06B>
---
Vamos a trabajar en la etapa **$ARGUMENTS**.

1. Lee `docs/ESTADO.md` y `docs/etapas/ETAPA-$ARGUMENTS.md`. No leas ninguna otra etapa.
2. Comprueba que las dependencias indicadas en la etapa figuran como completadas en ESTADO.md.
   Si falta alguna, dímelo y para.
3. Presenta un plan de 5 a 10 líneas: qué harás y qué archivos crearás o modificarás. Espera mi "ok".
4. Implementa. Compila con `tools\build.cmd` tras cada bloque lógico y corrige hasta que compile limpio.
5. Verifica uno a uno los criterios de aceptación y dime cuáles requieren comprobación manual mía
   (por ejemplo, probar con NVDA). Sé breve.
