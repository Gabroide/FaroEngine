# Faro Engine — instrucciones permanentes para Claude

Motor de videojuegos estilo Unreal Engine, en C++20 (con capa C para plugins), **totalmente accesible**:
se usa entero solo con teclado, solo con ratón o con ambos, y con NVDA, JAWS y Narrador.
Proyecto docente: el código se comenta en español y explica el *porqué*.

## Restricciones (no negociables)
- Visual Studio 2026 (toolset v145), `.sln` + `.vcxproj` (MSBuild). **Prohibido** CMake, Premake, Meson o generadores.
- **Prohibido** Dear ImGui, Qt, wxWidgets o cualquier UI de modo inmediato.
- Editor = aplicación Win32 con Common Controls v6 (accesibles vía UI Automation). Todo control propio
  implementa un proveedor UIA (`IRawElementProviderSimple`/`Fragment`).
- Direct3D 11, DirectWrite/Direct2D, XAudio2/X3DAudio, XInput. Windows 10/11 x64.
- Terceros: solo bibliotecas de uno o pocos archivos en `ThirdParty/`, compiladas en su propio `.vcxproj`.
- `/W4 /permissive- /std:c++20`, avisos como errores en código propio. Configs: Debug, Development, Release.
- Convenciones de nombres tipo Unreal (A, U, F, E, I): ver `docs/CONVENCIONES.md`.

## Módulos (FaroEngine.sln)
Core · Platform · Renderer · Audio · Physics · Engine · Scripting · AccessibilityKit (libs) ·
Editor · Runtime · Tests (exe). Dependencias en `docs/ARQUITECTURA.md`.

## Principios de accesibilidad (aplican siempre)
1. Toda acción es un **Comando** registrado (id, nombre, descripción, atajo): menú + atajo + paleta (Ctrl+Mayús+P).
2. Todo lo que se hace con teclado se puede hacer con ratón, y al revés.
3. Tabulación lógica, foco visible (≥3 px, contraste 3:1), sin trampas de foco. F6 recorre paneles.
4. Todo control expone nombre, rol, estado y valor por UIA. Ningún control sin etiqueta.
5. Cambios relevantes se anuncian con `AccessibilityKit::Announce` (UiaRaiseNotificationEvent), con verbosidad.
6. Alto contraste del sistema, DPI Per-Monitor v2, tamaño de texto y "reducir animaciones" respetados.
7. Nunca solo color: también texto, forma o sonido.
8. Cada etapa añade su sección a `docs/ACCESIBILIDAD.md`.

## Flujo de trabajo y ahorro de tokens
- Lee **solo** `docs/ESTADO.md` y el archivo de la etapa activa en `docs/etapas/`. No abras otras etapas.
- Antes de abrir un archivo, localiza con Grep/Glob y lee solo el rango necesario. No releas lo ya leído.
- No leas `ThirdParty/` entero: busca la función concreta con Grep.
- Edita los archivos directamente; **no** pegues código en el chat ni repitas lo que ya está en disco.
- Respuestas en el chat: breves, en español, sin resúmenes largos ni listas de archivos obvias.
- Compila con `tools\build.cmd [Config]` y prueba con `tools\test.cmd [Config]` (salida ya filtrada a errores).
  No invoques MSBuild directamente ni muestres logs completos.
- Corrige errores de compilación por lotes: arregla todos los de un mismo archivo antes de recompilar.
- No adelantes trabajo de etapas futuras salvo interfaces mínimas imprescindibles.
- Si algo choca con estas restricciones, pregunta antes de seguir.
- Al terminar una etapa: `/cerrar-etapa`. Mantén `docs/ESTADO.md` por debajo de 150 líneas.
