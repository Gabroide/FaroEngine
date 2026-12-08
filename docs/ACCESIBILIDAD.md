# Accesibilidad de Faro Engine

## Principios
Ver `CLAUDE.md` (los 8 principios). Este documento recoge, etapa a etapa, atajos, comportamiento con
lector de pantalla y limitaciones conocidas.

## Tabla de atajos
| Atajo | Comando | Contexto |
|---|---|---|
| F11 / Alt+Intro | Alternar pantalla completa (también en el menú de sistema, Alt+Espacio) | Ventana del motor (`FWindow`) |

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

### Etapa 02A — Plataforma I: ventana, tiempo y bucle
- **DPI Per-Monitor v2**: `FWindow` mide su tamaño en DIP y aplica el rectángulo de `WM_DPICHANGED`
  al cambiar de monitor o de escala; emite `OnDpiChanged`. Runtime lleva manifiesto PMv2 y, si no
  lo hubiera, `FWindow::EnsureDpiAwareness` lo activa por código.
- **Preferencias del sistema en vivo**: `FSystemSettings` lee alto contraste (y nombre del tema),
  "Mostrar animaciones" (`bReduceMotion`) y el tamaño de texto (`TextScale`, registro
  `TextScaleFactor`). `WM_SETTINGCHANGE`, `WM_THEMECHANGED` y `WM_SYSCOLORCHANGE` llaman a `Refresh`,
  que emite `OnChanged` solo si algo cambió. `Describe` da una frase legible en voz alta.
- **Pantalla completa** sin bordes (no exclusiva: Alt+Tab y lectores de pantalla siguen funcionando).
  Equivalencias: F11 o Alt+Intro con teclado; menú de sistema con ratón (clic en el icono) o con
  teclado (Alt+Espacio). La entrada del menú tiene marca de verificación, que el lector anuncia.
  Texto traducible en `Plataforma.MenuPantallaCompleta`.
- **Runtime (demostración provisional con GDI)**: en alto contraste usa solo colores del sistema
  (`COLOR_WINDOW`, `COLOR_WINDOWTEXT`, `COLOR_HIGHLIGHT`); la letra se escala con DPI y tamaño de
  texto; con "reducir animaciones" la barra de actividad se detiene y el texto lo dice (nunca solo
  movimiento o color). Contraste fuera de alto contraste: texto 14,2:1 y barra 10,7:1 sobre el fondo
  (#181C24). El estado más importante va en las primeras líneas por si se recorta el final.
- **UI Automation** (`AccessibilityKit/Public/AccessibleWindowRoot.h`): `FAccessibleWindowRoot` da a
  una ventana dibujada a mano un proveedor UIA raíz (responde a `WM_GETOBJECT` mediante
  `FWindow::SetMessageHook`). Nombre = título; descripción = el mismo texto del panel (NVDA+Tab), que
  se actualiza cada segundo. `Announce` lanza `UiaRaiseNotificationEvent` (solo si hay clientes UIA):
  el Runtime anuncia una vez cada cambio de escala, de pantalla completa y de preferencias del sistema.
- El título resume escala, tamaño de texto, alto contraste, animaciones y pantalla completa (NVDA+T).
- El tamaño mínimo de la ventana crece con el tamaño de texto. Las preferencias se releen también al
  activar la ventana (`WM_ACTIVATE`), porque Windows no siempre avisa del cambio de tamaño de texto.
- Con la ventana minimizada el bucle no dibuja y duerme 50 ms por vuelta.

## Limitaciones conocidas
- Etapa 00: el editor aún no tiene menús, comandos, atajos ni anuncios propios. Su única
  interacción es la de una ventana estándar de Windows.
- Etapa 01A: sin interfaz ni atajos nuevos. El registro solo llega a la consola y a archivos; el
  panel Output Log accesible (con anuncios) llegará con el editor.
- Etapa 01B: sin interfaz ni atajos nuevos. Los nombres derivados del identificador están en
  inglés hasta que se traduzcan en las tablas (espacio de nombres = nombre de la clase).
- Etapa 01C: sin interfaz ni atajos nuevos. Los mensajes de error de serialización aún son
  `FString` en español, no `FText` traducible.
- Etapa 02A: el panel del Runtime es un único elemento UIA (sin hijos ni foco propio ni foco visible:
  no hay controles todavía). `Announce` es por ventana y sin niveles de verbosidad. Los atajos
  F11/Alt+Intro son de la ventana, no Comandos registrados (llegarán con la entrada). Los textos del
  panel, del título y de `FSystemSettings::Describe` aún no son `FText`.
