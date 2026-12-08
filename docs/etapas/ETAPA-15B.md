# Etapa 15B — Auditoría final de accesibilidad

**Depende de:** 15A · **Modelo recomendado:** Opus

## Objetivo
Certificar el editor y el Runtime.

## Tareas
1. Ejecutar /revisar-a11y sobre todos los módulos con interfaz, por lotes.
2. Lista de comprobación manual para NVDA, JAWS, Narrador, solo teclado y solo ratón (docs/AUDITORIA.md).
3. Corregir todo lo Alto y Medio; documentar limitaciones.

## Criterios de aceptación
- Accessibility Insights (Assessment) sin errores.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
—

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
