# Etapa 01C — Core III: serialización y sistema de archivos

**Depende de:** 01B · **Modelo recomendado:** Sonnet

## Objetivo
Guardar y cargar cualquier objeto reflejado.

## Tareas
1. Serializador JSON legible basado en la reflexión (parser propio o biblioteca de un solo archivo en ThirdParty).
2. Serializador binario versionado para assets cocinados.
3. Sistema de archivos virtual: rutas `/Game/...` y `/Engine/...` mapeadas a carpetas.
4. Pruebas de ida y vuelta JSON y binario.

## Criterios de aceptación
- Un objeto reflejado con structs anidados, arrays y enums se guarda y recarga idéntico en ambos formatos.
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Assets y paquetes (etapa 08).

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
