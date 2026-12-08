# Accesibilidad de Faro Engine

## Principios
Ver `CLAUDE.md` (los 8 principios). Este documento recoge, etapa a etapa, atajos, comportamiento con
lector de pantalla y limitaciones conocidas.

## Tabla de atajos
| Atajo | Comando | Contexto |
|---|---|---|

## Comportamiento por etapa
(cada etapa añade aquí su sección)

### Etapa 00 — Esqueleto
- `Editor.exe` abre una ventana Win32 estándar titulada "Faro Editor". Los lectores de pantalla la
  anuncian por su título; se cierra con Alt+F4 o con el botón de cerrar.
- El fondo usa `COLOR_WINDOW`, así que respeta el alto contraste del sistema.
- El manifiesto declara DPI Per-Monitor v2 (con gestión de `WM_DPICHANGED`) y Common Controls v6.
- `Tests.exe` y `Runtime.exe` escriben en la consola en UTF-8, para que las tildes se lean bien.

### Etapa 01A — Core I (sin interfaz)
- Los mensajes del registro son frases: "Aviso de LogRender: No se encontró la textura." Sin
  corchetes, siglas ni códigos de nivel, que un lector de pantalla deletrearía. Niveles en español:
  Detalle, Información, Aviso, Error, Error fatal.
- Los fallos de `check`/`ensure`, el informe de fugas y los fallos de pruebas indican el nombre
  del archivo (sin la ruta completa) y la línea en palabras: "en Memory.cpp, línea 12".
- La consola vacía stdout antes de escribir un error en stderr, para que se lea en orden.
- `FFileLogSink` deja leer el archivo mientras se escribe, para seguirlo con cualquier editor.
- `FMemoryLogSink` es la fuente del futuro panel Output Log (`GetRevision()` para detectar cambios).
- `FLinearColor::ContrastRatio` (WCAG 2) servirá para validar foco y texto (3:1 y 4,5:1).

### Etapa 01B — Core II: cadenas, localización y reflexión (sin interfaz)
- Todo texto visible o anunciado será `FText`: se traduce con `Content/Localization/<idioma>.json`
  (es, en) y cambia de idioma en caliente. `FTextLocalization::GetRevision()` avisará a la interfaz
  de que debe refrescar textos y volver a exponerlos por UI Automation.
- Las propiedades reflejadas llevan metadatos para el futuro panel de detalles: nombre legible
  (DisplayName o derivado del identificador: `MaxHealth` → "Max Health"), descripción (HelpText en
  UIA), unidades en palabras completas, mínimo, máximo y paso (RangeValue en UIA) y solo lectura.
- Categorías, nombres de tipo ("número decimal", "sí o no") y valores de enumeraciones tienen nombre
  legible y traducible, para que un lector de pantalla no lea identificadores de código.
- Los resultados de escribir por reflexión son anunciables con `GetResultDescription`: por ejemplo,
  "El valor estaba fuera del rango permitido y se ha ajustado al límite." El ajuste a Min/Max se
  aplica en el núcleo, así cualquier herramienta (también el scripting) lo respeta y lo comunica.
- Los errores de JSON son frases con línea y columna en palabras.

### Etapa 01C — Core III: serialización y sistema de archivos (sin interfaz)
- Los archivos JSON guardados son legibles en voz alta: un campo por línea, sangría constante,
  enumeraciones por nombre ("Fire", no "-1") y nombres de propiedad tal cual en el código.
- Los errores de carga (JSON y binario) son frases completas que nombran la propiedad y lo que se
  esperaba con el nombre de tipo legible: "La propiedad Items[1].Count esperaba un valor de tipo número entero.",
  "El archivo contiene un FSerItem pero se esperaba un USerCharacter."

## Limitaciones conocidas
- Etapa 00: el editor aún no tiene menús, comandos, atajos ni anuncios propios. Su única
  interacción es la de una ventana estándar de Windows.
- Etapa 01A: sin interfaz ni atajos nuevos. El registro solo llega a la consola y a archivos; el
  panel Output Log accesible (con anuncios) llegará con el editor.
- Etapa 01B: sin interfaz ni atajos nuevos. Los nombres derivados del identificador están en
  inglés hasta que se traduzcan en las tablas (espacio de nombres = nombre de la clase).
- Etapa 01C: sin interfaz ni atajos nuevos. Los mensajes de error de serialización aún son
  `FString` en español, no `FText` traducible.
