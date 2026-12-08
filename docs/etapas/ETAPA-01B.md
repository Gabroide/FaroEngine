# Etapa 01B — Core II: cadenas, localización y reflexión

**Depende de:** 01A · **Modelo recomendado:** Opus

## Objetivo
Sistema de reflexión sin generador externo, base de editor, serialización y scripting.

## Tareas
1. FString (UTF-8; conversión UTF-16 para Win32), FName internado, FText con tablas JSON (es, en).
2. Macros FARO_CLASS, FARO_STRUCT, FARO_ENUM, FARO_PROPERTY(Categoria, Metadatos), FARO_FUNCTION con registro estático (plantillas y macros, sin herramientas externas).
3. Metadatos de accesibilidad por propiedad: DisplayName, Tooltip, Unidades, Min, Max, Paso.
4. Consulta en tiempo de ejecución: listar clases, herencia, propiedades y funciones; get/set genérico; invocar funciones.
5. Documentar el diseño en ARQUITECTURA.md.

## Criterios de aceptación
- Pruebas: enumerar propiedades de una clase de prueba con herencia, leer y escribir valores, invocar una función.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Serialización y GC.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
