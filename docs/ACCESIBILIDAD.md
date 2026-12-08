# Accesibilidad de Faro Engine

## Principios
Ver `CLAUDE.md` (los 8 principios). Este documento recoge, etapa a etapa, atajos, comportamiento con
lector de pantalla y limitaciones conocidas.

## Tabla de atajos
| Atajo | Comando | Contexto |
|---|---|---|
| F11 / Alt+Intro | Alternar pantalla completa (también en el menú de sistema, Alt+Espacio) | Ventana del motor (`FWindow`) |
| F2 / botón Vista | Remapear Saltar (también en el menú de sistema) | Runtime (demo 02B) |
| F3 / doble toque palanca izq. | Alternar mantener o conmutar (también en el menú de sistema) | Runtime (demo 02B) |
| F4 / doble toque palanca der. | Restablecer asignaciones (también en el menú de sistema) | Runtime (demo 02B) |
| Escape / botón B | Cancelar la captura de remapeo | Runtime, durante el remapeo |
| F6 / Mayús+F6 | Panel siguiente / anterior (incluye la barra de herramientas; también en Ver) | Editor |
| Ctrl+Tab / Ctrl+Mayús+Tab | Pestaña siguiente / anterior de la zona activa (también en Ver) | Editor |
| Alt+Mayús+Flechas | Ensanchar, estrechar, alargar o acortar el panel activo (Ver > Tamaño del panel activo) | Editor |
| Flechas, Re Pág, Av Pág, Inicio, Fin | Mover el separador enfocado | Editor, sobre un separador |
| Mayús+F10 / tecla Aplicación / clic derecho | Menú contextual del panel o pestaña (mover, ocultar, tamaño, paleta) | Editor, sobre una pestaña o un panel |
| Ctrl+Mayús+P | Paleta de comandos (Herramientas > Paleta) | Editor |
| Ctrl+1 … Ctrl+5 | Ir al Viewport, World Outliner, Detalles, Content Browser u Output Log (Ver > Ir al panel) | Editor |
| Esc | Volver al viewport (salvo lista desplegada o edición de etiqueta) | Editor |
| F1 | Lista de atajos y avisos del archivo de atajos | Editor |
| Ctrl+N / Ctrl+O / Ctrl+S | Nuevo nivel / Abrir nivel / Guardar (aún "no disponible") | Editor |
| Ctrl+Z / Ctrl+Y | Deshacer / Rehacer (en un cuadro de texto actúan sobre el texto) | Editor |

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

### Etapa 02B — Plataforma II: entrada e Input Mapping
- **Acciones, no teclas**: el juego consulta acciones con nombre (`FInputAction`); qué las produce lo
  deciden los contextos (`FInputMappingContext`). Cada acción admite varias asignaciones a la vez
  (teclado, ratón y mando), así se puede jugar con un solo dispositivo o mezclándolos.
- **Remapeo en tiempo de ejecución** (`FInputMapper::Remap`) guardado en JSON legible
  (`Saved/Config/Input.json`), editable a mano con cualquier editor accesible. Las teclas se guardan
  por nombre estable (`SpaceBar`, `Gamepad_A`), independiente del idioma y de la distribución.
  Cada tecla tiene además un nombre legible en español para anunciarlo (`FKey::GetDisplayName`).
- **Mantener → conmutar** (`bHoldToToggle`): las acciones con `bAllowToggle` se activan y desactivan
  con pulsaciones sucesivas, sin mantener nada pulsado.
- **Repetición propia del motor** (`RepeatDelay`, `RepeatInterval`) para acciones con `bRepeat`; se
  ignora la repetición automática de Windows para que mande la preferencia del jugador.
- **Tolerancia de doble toque** en tiempo (`DoubleClickTime`) y distancia (`DoubleClickDistance`, solo
  ratón), para temblor o movilidad reducida. Un triple toque no da dos dobles.
- **Zona muerta, inversión y escala por asignación**: el mando no aplica zona muerta fija; la decide
  cada asignación (y en 12D, el jugador).
- **Pulsaciones brevísimas no se pierden**: una pulsación y liberación entre dos fotogramas (típica de
  conmutadores) activa la acción un fotograma.
- **Raw Input sin `RIDEV_NOLEGACY`**: siguen llegando `WM_KEYDOWN`/`WM_CHAR`, así funcionan F11, Alt+F4,
  menús y atajos de los lectores de pantalla. El texto llega por `WM_CHAR` (teclas muertas e IME).
- Al perder el foco se sueltan todas las teclas (sin teclas atascadas tras Alt+Tab o al pasar el
  control al lector) y no se lee el mando. Varios mandos se combinan (modo copiloto).
- **Runtime (demostración)**: las acciones activas van al principio del título y del panel (y de su
  descripción UIA) y se escriben en la consola. Título y descripción se actualizan como mucho 4 veces
  por segundo, y la descripción UIA ya no lleva los FPS ni se refresca por tiempo (sin ruido continuo
  en el lector). Se anuncian (prioridad "lo más reciente") la conexión y desconexión de mandos, el
  remapeo, el cambio de mantener/conmutar y el restablecimiento.
- **Órdenes con teclado, ratón y mando**: remapear Saltar (F2 o botón Vista), mantener/conmutar (F3 o
  doble toque de la palanca izquierda) y restablecer (F4 o doble toque de la palanca derecha) están
  también en el menú de la ventana (`FWindow::AddSystemMenuCommand`: clic en el icono o Alt+Espacio).
- **Captura de remapeo segura**: rechaza con anuncio las teclas reservadas (Tab, Alt, Windows, menú,
  F11), las del contexto de sistema, ejes y rueda, y las que ya usa otra acción ("ya la usa
  Disparar"), y sigue esperando. Escape o B cancelan; se cancela sola a los 10 s o al perder el foco
  (el clic para recuperarlo no se asigna). La tecla nueva sustituye a la del mismo dispositivo.
  Si `Remap` falla, se anuncia.
- **Asignaciones por defecto sin conflictos**: ninguna acción usa modificadores solos (Control calla
  a NVDA); las acciones frecuentes son de una pulsación y el doble toque solo se usa en una acción
  secundaria (Inspeccionar) y en teclas que no comparte con otra acción.
- El estado conmutado (Agacharse) se conserva al cambiar de ventana, a propósito.

### Etapa 03A — Editor I: ventana principal y paneles
- **Solo controles nativos** (Common Controls v6): menú, barra de herramientas, barra de estado,
  pestañas, TreeView, ListView, Edit, ComboBox y botones. Cada uno tiene nombre accesible (etiqueta
  visible delante + anotación dinámica `IAccPropServices`); comprobado con MSAA: ningún control
  enfocable sin nombre.
- **Paneles con nombre y descripción UIA** (World Outliner, Viewport, Detalles, Content Browser,
  Output Log): al entrar en uno, el lector puede anunciar el panel además del control.
- **Panel activo visible**: marco de 3 px con el color de resaltado del sistema (1 px gris si no está
  activo: cambia el grosor, no solo el color). La barra de estado dice "Panel activo: …".
- **Separador accesible** (`AccessibilityKit::FAccessibleSplitter`): enfocable con Tab, se mueve con
  flechas/Re Pág/Av Pág/Inicio/Fin o arrastrando (Esc cancela el arrastre). Proveedor UIA de rol
  control deslizante, tipo localizado "separador ajustable", patrón RangeValue (valor en DIP,
  modificable por el lector) y evento de cambio de valor. Nombre según lo que dimensiona ("Ancho de
  World Outliner"). Foco: la franja entera (6 DIP) en color de resaltado.
- **Redimensionar sin ratón**: Alt+Mayús+flechas actúa sobre el panel activo sin saber qué separador
  hay; anuncia el nuevo tamaño ("World Outliner: ancho 296") o por qué no se puede (límite, sin borde).
- **Anclaje por zonas**: cinco zonas con pestañas; mover/ocultar desde Ver o desde el menú contextual
  de la pestaña (ratón o Mayús+F10). Se anuncia cada cambio. Ocultar el panel enfocado lleva el foco a
  otro panel (nunca se pierde). El orden de Tab se rehace al mover paneles para seguir el visual.
- **Distribución persistente** en `Saved/Config/EditorLayout.json` (JSON legible, enums por nombre):
  tamaños, paneles, pestañas y ventana. "Restablecer distribución" en Ver y en la barra.
- **Output Log**: EDIT de solo lectura (se lee como documento con las flechas), filtro de texto y de
  nivel. Al llegar mensajes no se mueve el cursor ni el desplazamiento si el usuario está leyendo más
  arriba; si está al final, lo sigue. Los errores nuevos se anuncian ("2 errores nuevos…").
- **Órdenes futuras** (Guardar, Reproducir…) ya están en menús y barra; al usarlas anuncian que
  llegarán en una etapa posterior, en vez de estar ocultas.
- Fuente del sistema (`lfMessageFont`) a los PPP del monitor; se rehace con `WM_DPICHANGED` y
  `WM_SETTINGCHANGE`, y `WM_SYSCOLORCHANGE`/`WM_THEMECHANGED` se reenvían a los controles (alto
  contraste en vivo). Todos los colores propios son colores de sistema.
- Al volver a la ventana (Alt+Tab) el foco regresa al control donde estaba.
- **Cambios de distribución con un solo cambio de foco**: al cambiar de pestaña, mover u ocultar un
  panel, el foco pasa al destino antes de ocultar el anterior (el lector habla una vez). Las
  pestañas solo se reconstruyen si cambia su lista (sus elementos UIA no se recrean al cambiar).
- **Barra de herramientas en el orden de Tab** (y en F6); Intro/Espacio no se repiten al mantenerlos.
  Cada botón tiene su descripción como texto de ayuda accesible (no solo en la información sobre
  herramientas). Pestañas y barra pintan un marco de 3 px de resaltado alrededor del elemento enfocado.
- **Atajos mostrados en los menús funcionan** (Ctrl+N/O/S/Z/Y, Ctrl+Mayús+P): por ahora anuncian que
  la orden llegará más adelante. En un cuadro de texto, Ctrl+Z/Y siguen siendo del cuadro.
- **Tamaño del texto de Windows** aplicado: la fuente del sistema se multiplica por el factor de
  Accesibilidad > Tamaño del texto y se rehace al cambiarlo.
- **Output Log sin ruido**: como mucho un anuncio de errores cada 3 s (se agrupan), solo de los que el
  filtro deja ver, con singular/plural, y nunca mientras se escribe en el filtro.

### Etapa 03B — Editor II: comandos, atajos, paleta y navegación
- **Una única fuente**: toda orden del editor es un Comando (`FCommandRegistry`) con id, nombre, descripción,
  atajo, contexto, habilitado y marcado. Barra de menús, menú contextual de los paneles, barra de
  herramientas, atajos, paleta y ayuda F1 se generan desde él: no hay orden solo de menú ni atajo oculto.
- **Menús**: el atajo vigente va tras un tabulador (Windows lo alinea y los lectores lo leen como atajo).
  Al abrir cada menú se calcula su estado: las órdenes que no se pueden ejecutar salen desactivadas
  (los lectores dicen "no disponible") y las opciones activas, marcadas. Letras de acceso sin repetir.
- **Paleta de comandos** (Ctrl+Mayús+P o Herramientas > Paleta): búsqueda difusa sin tildes ni mayúsculas,
  también por ruta de menú ("mover izq") y por atajo ("f6"). Etiquetas visibles y nombres accesibles;
  las flechas eligen sin salir del cuadro y la orden elegida se anuncia; el número de resultados se
  muestra y se anuncia 450 ms después de la última tecla (no tapa el eco de escritura). Ratón: clic y
  Ejecutar, o doble clic. Esc, Cancelar y el botón de cerrar salen siempre; el foco vuelve a donde estaba
  antes de ejecutar.
- **Navegación**: F6/Mayús+F6 entre paneles, Ctrl+1..5 a cada panel (lo muestra si estaba oculto), Esc vuelve
  al viewport (salvo si cierra una lista desplegada o cancela el cambio de nombre en una lista o un árbol).
- **Menús contextuales**: Mayús+F10 y la tecla Aplicación los resuelve el control con el foco; si no tiene
  menú propio, sube al panel y se muestra el menú "Panel" (mover, ocultar, tamaño, paleta). Sobre una
  pestaña, ese panel pasa a ser el activo. Igual con clic derecho. También en Ver > Menú contextual.
- **Atajos configurables** en `Saved/Config/EditorShortcuts.json` (lista completa al primer arranque).
  Se rechazan con aviso los atajos reservados (Tab, Intro, flechas, letras sin Ctrl/Alt, F10, Mayús+F10,
  Aplicación, Alt+letra de los menús, Alt+F4…) y los de órdenes nativas. Un **conflicto** se detecta, se anuncia al iniciar, se
  registra en el Output Log y se lista en F1; el atajo se quita de la orden que cambió el usuario.
- Mantener una tecla solo repite F6, Ctrl+Tab y redimensionar; en cuadros de texto Ctrl+Z/Y son del cuadro.
- **Ayuda F1** en una ventana con texto de solo lectura desplazable (flechas, copiar), sin trampa de Tab;
  Esc, Intro o Cerrar la cierran. La paleta no anuncia el recuento al abrirse (no pisa al lector) y cada
  orden se lee con el nombre y "no disponible" primero. Los botones de la barra de herramientas toman el
  estado desactivado/marcado de su comando. Mayús+F10 donde no hay menú lo dice en vez de callar.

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
- Etapa 02B: sin UI de remapeo (etapa 12D); en el Runtime solo se remapea Saltar y la ayuda del
  panel es fija (salvo Saltar). F2/F3/F4 son entradas del menú de sistema, aún no Comandos
  registrados. Nombres de teclas, de acciones y mensajes del Runtime aún son `FString`, no `FText`.
  Los anuncios no tienen niveles de verbosidad (pendiente desde 02A). Letras por código virtual
  (carácter de la distribución), no por posición física: en AZERTY, WASD no queda en su sitio.
- Etapa 03A: anclaje por zonas fijas: sin paneles flotantes ni arrastrar pestañas
  (mover se hace con menú). Outliner y Details están vacíos (no hay mundo). Por MSAA el separador se
  ve como "cliente" (su rol rico solo está en UIA) y su valor es un número en DIP sin unidad. Mover,
  mostrar o restablecer anuncian el resultado además del foco nuevo (dos mensajes seguidos). Sin
  niveles de verbosidad en los anuncios (pendiente desde 02A).
- Etapa 03B: los atajos se cambian editando el JSON (sin interfaz de remapeo; se lee al iniciar). Las
  descripciones generadas por panel o zona no cambian de idioma en vivo. Esc fuera de los casos citados siempre lleva al viewport, también desde el filtro del
  Output Log. Atajos solo con contexto global por ahora (el modelo admite contexto por panel).
