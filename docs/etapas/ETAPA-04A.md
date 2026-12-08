# Etapa 04A — Renderer I: dispositivo, swap chain y shaders

**Depende de:** 03C · **Modelo recomendado:** Sonnet

## Objetivo
Base de Direct3D 11 integrada en el viewport.

## Tareas
1. Dispositivo D3D11, swap chain flip model en ventana hija del panel Viewport; redimensionado y pérdida de dispositivo.
2. Shaders HLSL compilados con fxc/dxc mediante Custom Build Tool del .vcxproj; recarga en caliente en Development.
3. Buffers, texturas, samplers, render targets y estados encapsulados.
4. Bucle de render del editor y del Runtime.

## Criterios de aceptación
- Triángulo y cubo girando en el viewport del editor sin fugas de COM (debug layer limpia).
- Compila limpio (`tools\build.cmd`) y las pruebas pasan (`tools\test.cmd`).

## Fuera de alcance
Mallas importadas, materiales.

## Al terminar
`/revisar-a11y` si la etapa tiene interfaz, después `/cerrar-etapa`.
