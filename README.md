# Faro Engine

Accessible Game Engine. Un motor de videojuegos en C++20 para Windows que se usa entero solo con teclado, solo con ratón o con los dos, y con lector de
pantalla. Es un proyecto docente: el código está comentado en español y explica el porqué.

**Estado**: versión 1.0 pendiente de certificar. Falta la [comprobación manual](docs/AUDITORIA.md) con lectores de pantalla.

## Empezar
Hace falta Visual Studio 2026 con «Desarrollo para el escritorio con C++».

```powershell
tools\build.cmd
```

```powershell
Binaries\x64\Development\Editor.exe
```

## Documentación
- [Tutorial](docs/TUTORIAL.md): tu primer juego, paso a paso.
- [Manual del editor](docs/MANUAL.md)
- [Órdenes y atajos](docs/ATAJOS.md)
- [Guía de grafos](docs/GUIA-GRAFOS.md) y [su sintaxis como texto](docs/GRAFOS-TEXTO.md)
- [Referencia de la API](docs/API.md)
- [Arquitectura](docs/ARQUITECTURA.md) y [accesibilidad](docs/ACCESIBILIDAD.md), para quien trabaje en el motor.

## Juego de ejemplo
«La luz del faro» se puede terminar de oído, con la vista o con las dos cosas. El proyecto está en `Samples/LaLuzDelFaro` y se abre desde el editor, o
directamente:

```powershell
Binaries\x64\Development\Runtime.exe --proyecto Samples\LaLuzDelFaro\LaLuzDelFaro.faroproject
```
