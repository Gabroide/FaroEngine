# Etapa 08A — Assets I: registro, formato e importación

**Depende de:** 07C · **Modelo recomendado:** Sonnet

## Objetivo
Base del sistema de contenido.

## Tareas
1. Registro de assets con GUID, tipo y dependencias.
2. Formato .fasset (binario) con equivalente JSON para control de versiones.
3. Importadores: glTF, OBJ, PNG, JPG, TGA, DDS, WAV, OGG; diálogo de opciones accesible; reimportación al cambiar el origen.

## Criterios de aceptación
- Importar y reimportar cada tipo; dependencias correctas.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Content Browser (08B).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
