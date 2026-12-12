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
| F1 | Ayuda del control o panel con el foco (Ayuda > Ayuda del elemento con el foco); también en Preferencias | Editor |
| Ctrl+F1 | Lista de atajos generada del registro y avisos del archivo de atajos (Ayuda > Atajos) | Editor |
| Ctrl+Mayús+H | Historial de anuncios (Ayuda > Historial de anuncios) | Editor |
| Ctrl+Coma | Preferencias de accesibilidad (Editar > Preferencias) | Editor |
| Ctrl+N / Ctrl+O / Ctrl+S | Nuevo nivel / Abrir nivel / Guardar (aún "no disponible") | Editor |
| Ctrl+Z / Ctrl+Y | Deshacer / Rehacer (en un cuadro de texto actúan sobre el texto) | Editor |
| Alt+1 … Alt+4 | Vista en perspectiva, superior, frontal o lateral (Ver > Cámara del viewport) | Editor, foco en el viewport |
| Ctrl+Mayús+C | Siguiente modo de alto contraste del viewport: desactivado, contornos, siluetas (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+D | Siguiente filtro de daltonismo: ninguno, protanopía, deuteranopía, tritanopía (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+Más / Ctrl+Mayús+Menos | Contornos y líneas del viewport más gruesos / más finos, de 1 a 8 px (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+B | Anti-parpadeo: el brillo cambia de forma gradual (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+R | Medir y anunciar el rendimiento del viewport (Ver > Modos visuales) | Editor |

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

### Etapa 03C — Editor III: anuncios, preferencias y ayuda
- **Anuncios con verbosidad** (`AccessibilityKit::Announce`, `FAnnouncer`): cada anuncio declara su
  importancia (esencial, normal, detalle) y el usuario elige verbosidad mínima, normal o detallada.
  Mínima solo dice lo esencial (errores, avisos de atajos, respuestas a lo que se pide: órdenes no
  disponibles, resultados de la paleta); normal añade confirmaciones (panel movido, registro limpiado);
  detallada añade explicaciones (p. ej. "Ctrl+5 lleva al Output Log" tras un error). Salen por
  `UiaRaiseNotificationEvent`: los informativos con `NotificationProcessing_All` (se encolan, no cortan
  la lectura en curso) y los de estado que cambia rápido con `MostRecent` (sustituyen al anterior de su
  misma actividad). Una ventana modal (paleta, preferencias) anuncia por su propia raíz UIA.
- **Señales sonoras** opcionales (sonidos del esquema de Windows vía `MessageBeep`): error, aviso,
  información y hecho. Nunca solo voz: quien no usa lector también se entera; se desactivan en
  preferencias o en el Panel de control de Windows.
- **Historial de anuncios** (Ctrl+Mayús+H o Ayuda > Historial de anuncios): los 200 últimos, del más
  reciente al más antiguo, con hora y tipo de señal; los que la verbosidad calló van marcados
  "(no dicho)". Se lee en el visor de texto (flechas, copiar, Esc). Los efímeros (recuento de la
  paleta, elemento elegido) no se guardan.
- **Preferencias** (Ctrl+Coma o Editar > Preferencias), en `Saved/Config/EditorAccessibility.json`:
  verbosidad, esquema de colores (del sistema, claro, oscuro), fuente del editor (familias instaladas;
  escribir las primeras letras salta), tamaño del texto (100–200 % sobre el de Windows), grosor del marco
  de foco (3–8 px a 100 %, escalado por PPP), sonidos de interfaz y reducir animaciones (seguir a Windows,
  siempre, nunca). Diálogo con etiquetas visibles y letra de acceso (Alt+V, E, F, T, G, S, R; A**p**licar,
  Resta**b**lecer), ayuda de cada opción con F1 (no como descripción UIA, para no leerla en cada Tab; solo el
  esquema la expone cuando el alto contraste lo anula). Sin fuentes de símbolos en la lista. Aplicar muestra el
  cambio en vivo sin cerrar; Cancelar (Esc) deshace lo aplicado; Aceptar (Intro) guarda.
- **Alto contraste** manda: con él activo el editor usa los colores de Windows sea cual sea el esquema
  elegido (el diálogo lo explica en la descripción del esquema), y se reevalúa al activarlo o desactivarlo
  en vivo. Las paletas clara y oscura cumplen 4,5:1 en texto y 3:1 en foco y bordes (prueba automática).
- **F1 contextual**: explica el control con el foco (botón de la barra con su orden y atajo, pestañas,
  árbol, lista, filtro…), el panel que lo contiene y los atajos generales con su tecla vigente.
  La lista completa pasa a **Ctrl+F1** (Ayuda > Atajos de teclado) y se genera del registro agrupada por
  menú. Los archivos de atajos de 03B (versión 1) se migran solos: se descarta "Ayuda.Atajos = F1" para
  que F1 no choque con la ayuda contextual, y se reescribe el archivo
  (si traía conflictos o entradas inválidas no se reescribe, para no perder los cambios del usuario).
- La tabla siguiente la genera el propio editor: `Editor.exe --exportar-atajos <archivo.md>` (atajos
  predeterminados, español). Se vuelve a generar cuando cambian los comandos.

#### Tabla completa de órdenes del editor (generada)

##### Archivo

| Orden | Atajo | Descripción |
|---|---|---|
| Nuevo nivel | Ctrl+N | Crea un nivel vacío. |
| Abrir nivel | Ctrl+O | Abre un nivel guardado. |
| Guardar | Ctrl+S | Guarda el nivel actual. |
| Salir | Alt+F4 (lo resuelve Windows) | Cierra el editor; la distribución de paneles se guarda. |

##### Editar

| Orden | Atajo | Descripción |
|---|---|---|
| Deshacer | Ctrl+Z | Deshace el último cambio. |
| Rehacer | Ctrl+Y | Rehace el último cambio deshecho. |
| Preferencias | Ctrl+Coma | Abre las preferencias de accesibilidad: verbosidad, fuente, foco, sonidos, animaciones y colores. |

##### Ver

| Orden | Atajo | Descripción |
|---|---|---|
| Viewport | sin atajo | Muestra u oculta el panel Viewport. |
| World Outliner | sin atajo | Muestra u oculta el panel World Outliner. |
| Detalles | sin atajo | Muestra u oculta el panel Detalles. |
| Content Browser | sin atajo | Muestra u oculta el panel Content Browser. |
| Output Log | sin atajo | Muestra u oculta el panel Output Log. |
| Ir a panel: Viewport | Ctrl+1 | Lleva el foco al panel Viewport; si estaba oculto, lo muestra. |
| Ir a panel: World Outliner | Ctrl+2 | Lleva el foco al panel World Outliner; si estaba oculto, lo muestra. |
| Ir a panel: Detalles | Ctrl+3 | Lleva el foco al panel Detalles; si estaba oculto, lo muestra. |
| Ir a panel: Content Browser | Ctrl+4 | Lleva el foco al panel Content Browser; si estaba oculto, lo muestra. |
| Ir a panel: Output Log | Ctrl+5 | Lleva el foco al panel Output Log; si estaba oculto, lo muestra. |
| Ir a panel: Volver al viewport | Esc | Devuelve el foco al viewport desde cualquier panel. |
| Mover panel activo a: Izquierda | sin atajo | Mueve el panel activo a la zona Izquierda. |
| Mover panel activo a: Centro | sin atajo | Mueve el panel activo a la zona Centro. |
| Mover panel activo a: Derecha | sin atajo | Mueve el panel activo a la zona Derecha. |
| Mover panel activo a: Abajo | sin atajo | Mueve el panel activo a la zona Abajo. |
| Mover panel activo a: Abajo a la derecha | sin atajo | Mueve el panel activo a la zona Abajo a la derecha. |
| Ocultar panel activo | sin atajo | Oculta el panel activo; se vuelve a mostrar desde el menú Ver. |
| Tamaño del panel activo: Ensanchar | Alt+Mayús+Flecha derecha | Hace más ancho el panel activo. |
| Tamaño del panel activo: Estrechar | Alt+Mayús+Flecha izquierda | Hace más estrecho el panel activo. |
| Tamaño del panel activo: Alargar | Alt+Mayús+Flecha arriba | Hace más alto el panel activo. |
| Tamaño del panel activo: Acortar | Alt+Mayús+Flecha abajo | Hace más bajo el panel activo. |
| Panel siguiente | F6 | Lleva el foco al panel siguiente, barra de herramientas incluida. |
| Panel anterior | Mayús+F6 | Lleva el foco al panel anterior. |
| Pestaña siguiente | Ctrl+Tab | Muestra la pestaña siguiente de la zona activa. |
| Pestaña anterior | Ctrl+Mayús+Tab | Muestra la pestaña anterior de la zona activa. |
| Menú contextual | Mayús+F10 (lo resuelve Windows) | Abre el menú contextual del elemento con el foco (también con la tecla Aplicación). |
| Pausar animación del viewport | Ctrl+Mayús+A | Detiene o reanuda el giro de la escena del viewport. |
| Cámara del viewport: Orbitar a la izquierda | Flecha izquierda | Gira la cámara 15 grados a la izquierda alrededor del objeto. |
| Cámara del viewport: Orbitar a la derecha | Flecha derecha | Gira la cámara 15 grados a la derecha alrededor del objeto. |
| Cámara del viewport: Orbitar hacia arriba | Flecha arriba | Sube la cámara 10 grados para ver el objeto más desde arriba. |
| Cámara del viewport: Orbitar hacia abajo | Flecha abajo | Baja la cámara 10 grados para ver el objeto más desde abajo. |
| Cámara del viewport: Acercar | Re Pág | Acerca la cámara al objeto (también con la rueda del ratón). |
| Cámara del viewport: Alejar | Av Pág | Aleja la cámara del objeto (también con la rueda del ratón). |
| Cámara del viewport: Proyección ortográfica | P | Alterna entre perspectiva y proyección ortográfica (sin deformación por la distancia). |
| Cámara del viewport: Restablecer cámara | Inicio | Vuelve a encuadrar el objeto entero, visto de tres cuartos. |
| Cámara del viewport: Describir vista | I | Lee qué se ve, desde dónde y con qué proyección. |
| Cámara del viewport: Vista en perspectiva | Alt+1 | Vista de tres cuartos en perspectiva, desde delante a la derecha. |
| Cámara del viewport: Vista superior | Alt+2 | Vista ortográfica desde arriba, con el eje X hacia arriba en pantalla. |
| Cámara del viewport: Vista frontal | Alt+3 | Vista ortográfica desde delante (desde el eje X positivo). |
| Cámara del viewport: Vista lateral | Alt+4 | Vista ortográfica desde la derecha (desde el eje Y positivo). |
| Modos visuales del viewport: Siguiente modo de alto contraste | Ctrl+Mayús+C | Pasa por los modos de alto contraste del viewport: desactivado, contornos y siluetas. |
| Modos visuales del viewport: Alto contraste desactivado | sin atajo | Colores normales de la escena (salvo si Windows tiene el alto contraste activo). |
| Modos visuales del viewport: Alto contraste con contornos | sin atajo | Solo los colores de primer plano y fondo: cada objeto con un contorno y sus zonas claras resaltadas. |
| Modos visuales del viewport: Alto contraste con siluetas | sin atajo | Cada objeto relleno del color de primer plano sobre el fondo, sin detalles. |
| Modos visuales del viewport: Siguiente filtro de daltonismo | Ctrl+Mayús+D | Pasa por ninguno, protanopía, deuteranopía y tritanopía. |
| Modos visuales del viewport: Daltonismo: ninguno | sin atajo | Simula o corrige ese tipo de daltonismo en la imagen del viewport. |
| Modos visuales del viewport: Daltonismo: protanopía (rojo) | sin atajo | Simula o corrige ese tipo de daltonismo en la imagen del viewport. |
| Modos visuales del viewport: Daltonismo: deuteranopía (verde) | sin atajo | Simula o corrige ese tipo de daltonismo en la imagen del viewport. |
| Modos visuales del viewport: Daltonismo: tritanopía (azul) | sin atajo | Simula o corrige ese tipo de daltonismo en la imagen del viewport. |
| Modos visuales del viewport: Corregir el daltonismo en vez de simularlo | sin atajo | Simular muestra la escena como la ve una persona daltónica (para revisar un diseño); corregir desplaza los colores que no distingue a otros que sí. |
| Modos visuales del viewport: Líneas más gruesas | Ctrl+Mayús+Más | Engrosa un píxel los contornos de alto contraste y las líneas del viewport (hasta 8). |
| Modos visuales del viewport: Líneas más finas | Ctrl+Mayús+Menos | Adelgaza un píxel los contornos de alto contraste y las líneas del viewport (hasta 1). |
| Modos visuales del viewport: Anti-parpadeo (brillo gradual) | Ctrl+Mayús+B | Limita lo rápido que cambia el brillo de la imagen: ningún destello ni corte brusco, a cambio de fundidos cortos al mover la cámara. |
| Modos visuales del viewport: Sombras | sin atajo | Muestra u oculta la sombra que proyecta el sol. |
| Modos visuales del viewport: Cielo y niebla | sin atajo | Muestra el cielo de fondo, el suelo y la niebla de la distancia, o solo el objeto sobre un fondo liso. |
| Modos visuales del viewport: Anunciar rendimiento | Ctrl+Mayús+R | Dice cuántos fotogramas por segundo dibuja el viewport y cuánto tarda cada uno. |
| Restablecer distribución | sin atajo | Vuelve a colocar los paneles como al instalar el editor. |

##### Actores

| Orden | Atajo | Descripción |
|---|---|---|
| Añadir actor vacío | sin atajo | Añade al nivel un actor sin componentes. |

##### Construir

| Orden | Atajo | Descripción |
|---|---|---|
| Construir todo | sin atajo | Construye iluminación, navegación y scripts. |
| Reproducir en el editor | sin atajo | Prueba el nivel dentro del editor. |

##### Herramientas

| Orden | Atajo | Descripción |
|---|---|---|
| Paleta de comandos | Ctrl+Mayús+P | Busca cualquier orden del editor por su nombre y la ejecuta. |

##### Ayuda

| Orden | Atajo | Descripción |
|---|---|---|
| Ayuda del elemento con el foco | F1 | Explica el control o panel con el foco y los atajos que sirven ahí. |
| Atajos de teclado | Ctrl+F1 | Muestra todos los atajos de teclado y los avisos del archivo de atajos. |
| Historial de anuncios | Ctrl+Mayús+H | Muestra los últimos anuncios del editor, también los que la verbosidad calló. |
| Acerca de Faro Editor | sin atajo | Muestra la versión y el propósito del editor. |

### Etapa 04A — Renderer I: escena 3D en el viewport y en el Runtime
- **Viewport del editor**: la superficie enfocable (nombre "Vista de la escena", F1, marco de foco) se
  mantiene; dentro hay una ventana hija con la imagen Direct3D, metida hacia dentro el grosor del
  marco para que el foco siga viéndose (lo que GDI pinta encima de una swap chain flip no se ve). La
  imagen es transparente al ratón (los clics enfocan la superficie) y tiene nombre UIA propio
  ("Imagen de la escena"). La descripción UIA dice qué hay en la escena y si gira o está quieta.
- **Reducir animaciones y pausa propia**: con la preferencia del editor (o la de Windows si sigue al
  sistema), el triángulo y el cubo se quedan quietos y el editor deja de dibujar en bucle. Además,
  la orden **Ver > Pausar animación del viewport** (Ctrl+Mayús+A, también en la paleta) detiene o
  reanuda la animación aunque no se haya activado la preferencia (WCAG 2.2.2), con anuncio y marca
  de verificación en el menú. En el Runtime, **F5** (o el menú de sistema) pausa la escena y la barra.
- **Alto contraste**: la escena usa solo los colores de ventana y de texto del sistema; las caras del
  cubo se distinguen por el patrón de cuadros (forma), no por color, y el borde de cada cara va
  siempre en primer plano para que la silueta quede cerrada. Una prueba lo garantiza
  (`Renderer.AltoContrasteSoloColoresDelSistema`: ningún píxel fuera de esos dos colores).
- **Anuncios**: recarga de shaders (éxito normal; error esencial, con señal de error, y remite al
  registro de salida) y recuperación tras perder la tarjeta gráfica. Si la recuperación falla, se
  anuncia una vez como esencial, el viewport muestra el motivo (texto con saltos de línea, nunca
  recortado) y su descripción UIA deja de hablar de la escena; se reintenta cada 3 s sin gastar CPU.
  Si Direct3D no arranca, el viewport lo explica igual. Todos los textos nuevos son `FText`.
- **Runtime**: la escena ocupa la parte superior; el panel de estado queda como franja GDI inferior
  (mismo texto que la descripción UIA, ahora con la línea "Escena 3D: …"), separada por una línea.
  La franja crece con el tamaño de texto del sistema hasta dos tercios de la ventana. La ventana de la
  escena nunca toma el foco: el teclado sigue en la ventana principal.

### Etapa 04B — Renderer II: mallas, texturas, materiales y cámaras
- **Malla de muestra**: el viewport y el Runtime muestran `Content/Meshes/Muestra.gltf`, un faro con
  franjas rojas y blancas, ventanas y linterna (generado por `tools/generar_muestra_gltf.py`, sin
  recursos de terceros). Si no carga, se vuelve a la escena de 04A y la descripción UIA del viewport
  dice el motivo. La descripción UIA describe la malla (nombre, triángulos, materiales), la cámara
  (proyección, desde qué lado, elevación, distancia en metros) y si gira o está quieta.
- **Cámara con teclado, ratón, menú y paleta**: nueve órdenes en **Ver > Cámara del viewport**, con
  atajos en el contexto "Viewport" (solo con el foco en la vista 3D; fuera, las flechas siguen siendo
  de cada control): flechas = orbitar (15° en horizontal, 10° en vertical), Re Pág/Av Pág = acercar y
  alejar, P = perspectiva/ortográfica (marca de verificación en el menú), Inicio = restablecer, I =
  describir la vista. Con el ratón, arrastrar con el botón izquierdo orbita (como agarrar el objeto) y
  la rueda acerca; el clic sigue dando el foco. Las órdenes salen deshabilitadas si no hay malla.
- **Anuncios**: toda orden de cámara se anuncia con importancia **normal** (se oye con la verbosidad
  por defecto; la mínima la calla) y la posición nueva: proyección, lado desde el que se mira respecto
  a la parte delantera de la malla (calculado con su giro real), elevación y distancia. Orbitar y
  acercar se repiten al mantener la tecla: misma actividad y prioridad "más reciente", así el lector
  interrumpe y solo dice la última posición. Con el ratón se anuncia la vista al soltar el arrastre y
  0,3 s después de la última muesca de la rueda (una sola vez). Mientras la malla gira, la
  descripción UIA no dice el lado (cambiaría sin parar); la orden I lo dice en el momento.
- **Movimiento**: la plataforma giratoria es lenta (20°/s) y respeta "reducir animaciones" y la
  pausa propia (Ctrl+Mayús+A / F5 en el Runtime). Los mipmaps evitan el parpadeo de las texturas al
  alejarse (aliasing), que también es un riesgo para personas fotosensibles.
- **Alto contraste**: `MeshPBR.hlsl` usa solo los dos colores del sistema; la textura se conserva como
  forma (zonas claras en primer plano, oscuras en fondo). Para que las zonas oscuras no se fundan con
  el fondo, una pasada previa dibuja un **contorno de 3 px** en primer plano alrededor de la silueta
  (malla inflada por sus normales, solo caras traseras; grosor constante en pantalla). Prueba:
  `Renderer.MuestraSeDibujaYAltoContraste` (solo dos colores, y con la malla entera en negro los
  píxeles justo fuera de la silueta salen en primer plano). Límite: una malla abierta y plana (un
  plano suelto) no tiene caras traseras y no recibe contorno.
- **Pendiente**: el Runtime aún no tiene control de cámara; la distancia se dice con un decimal y el
  separador del idioma.

### Etapa 04C — Renderer III: luces, sombras y accesibilidad visual
- **Modos visuales como Comandos**: menú **Ver > Modos visuales del viewport** (contexto global: sirven con el
  foco en cualquier panel). Se guardan al momento en `Saved/Config/EditorAccessibility.json` (categoría
  "Viewport") y cada cambio se anuncia con importancia normal, actividad `Faro.ModoVisual` y prioridad "más
  reciente" (pulsar varias veces solo deja oír el último estado). Las opciones de lista llevan marca de
  verificación en el menú. La descripción UIA del viewport añade los modos que no están en su valor de serie.
- **Alto contraste del viewport** (Ctrl+Mayús+C cicla; también tres órdenes directas): desactivado,
  **contornos** (lo de 04B) o **siluetas** (cada objeto relleno de primer plano sobre el fondo). Sin luces,
  sombras, cielo, niebla ni suelo: solo los dos colores del sistema. El alto contraste de Windows activa
  siempre al menos los contornos; si se desactiva el modo propio con él encendido, el anuncio lo dice.
- **Grosor de contornos y líneas** (Ctrl+Mayús+Más / Ctrl+Mayús+Menos, de 1 a 8 px, por defecto 3 px, × escala
  del monitor): hoy mueve el contorno de alto contraste; los gizmos (etapas futuras) deben leer el mismo valor
  (`FSceneStyle::LinePixels`). El anuncio dice el valor y avisa al llegar al mínimo o al máximo.
- **Daltonismo** (Ctrl+Mayús+D cicla; órdenes directas por tipo): protanopía, deuteranopía y tritanopía, en
  **simulación** (revisar que nada dependa solo del color) o **corrección** (orden "Corregir el daltonismo en
  vez de simularlo"). Matrices de Machado (2009) y daltonización de Fidaner en `ColorVision.h`; blanco,
  negro y grises no cambian (probado). Con alto contraste la corrección no se aplica (bajaría el contraste de
  los colores del sistema); la simulación sí.
- **Anti-parpadeo** (Ctrl+Mayús+B): el post-proceso limita cuánto puede cambiar cada canal por fotograma
  respecto al anterior; de negro a blanco tarda 0,7 s, así que ningún destello se repite más de ~1,4 veces
  por segundo (WCAG 2.3.1 pide como máximo 3). Cubre cualquier causa (luces, cortes de cámara, shaders
  rotos). Tras cada cambio el editor sigue dibujando hasta que el fundido termina (contado por fotogramas,
  así también a pocos FPS; tope de 10 s). Al redimensionar no se usa el historial (sin destello negro).
- **Vistas** (Alt+1 a Alt+4, en Ver > Cámara del viewport con marca de la actual): perspectiva, superior,
  frontal y lateral; se anuncian con el nombre de la vista y la posición de la cámara. Orbitar saca de la
  vista predefinida (la marca desaparece).
- **Sombras y cielo/niebla** se pueden apagar (órdenes con marca); sin cielo tampoco hay suelo (fondo liso).
- **Rendimiento** (Ctrl+Mayús+R): mide 120 fotogramas sin sincronía vertical y anuncia FPS y milisegundos,
  y si supera 60. Sirve aunque el editor esté quieto. El Runtime escribe la media en el registro al cerrar.
- **Nunca solo color**: la sombra es oscurecimiento (forma), el alto contraste usa forma (contorno o silueta),
  los estados de las órdenes van con marca y anuncio.
- **Pendiente**: el Runtime no tiene aún menú de opciones visuales (usa los valores de serie y el alto
  contraste del sistema); la niebla no actúa en las vistas ortográficas; los colores de luces y cielo no son
  editables desde la interfaz (no hay panel Details todavía).

### Etapa 05A — Framework I: objetos, mundo, niveles y actores
Etapa sin interfaz: no añade controles, órdenes ni anuncios. Lo que sí afecta a la accesibilidad:
- **Registro legible en voz alta**: `LogWorld` y `LogObject` escriben frases completas que un lector de
  pantalla lee bien en la ventana de registro: «Nivel Puerto cargado: 3 actores, 1 omitidos.», «Subnivel Muelle
  descargado: 2 actores.», «No se pudo cargar el nivel Persistente. Actor Malo (AWorldTestActor): La propiedad
  Intensity esperaba un valor de tipo número decimal.». Los errores dicen qué actor y qué propiedad fallaron.
- **Nombres de objeto pronunciables**: sin nombre explícito se genera «Clase_N» (no direcciones de memoria), y
  los nombres son únicos dentro de un nivel, para que el Outliner futuro pueda anunciarlos sin ambigüedad.
- **Textos traducibles para la interfaz futura**: descripciones de las propiedades de `AActor` y nombres
  legibles de los grupos de tick y de los motivos de fin de juego (`GetTickGroupDisplayName`,
  `GetEndPlayReasonDisplayName`), en `es.json`/`en.json` (espacio `Actor`).
- **Archivos de nivel en JSON con sangría**: se recorren línea a línea con un lector de pantalla y se
  comparan en control de versiones; enumeraciones guardadas por nombre («PostPhysics»), no por número.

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
  Output Log. Atajos con contexto de panel: desde 04B solo los usa la cámara del viewport (contexto "Viewport").
- Etapa 03C: el esquema claro/oscuro solo cambia lo que pinta el editor, listas, árboles, cuadros de
  texto y la barra de título: menús, botones, cuadros combinados, pestañas y barra de herramientas siguen
  a Windows (los controles comunes no tienen modo oscuro documentado); por eso el marco de foco de pestañas y barra
  usa el resaltado del sistema, y en el esquema oscuro las casillas pierden el tema visual (foco punteado de 1 px). "Reducir animaciones" se guarda
  y se expone (`Theme::ShouldReduceMotion`), pero el editor aún no tiene animaciones que reducir. El
  diálogo de preferencias no se recoloca con `WM_DPICHANGED` (sí al aplicar). Los textos de
  ayuda no cambian de idioma en vivo. El historial no distingue de qué ventana vino cada anuncio.
- Etapa 04A: la escena de demostración (si la malla de 04B no carga) no tiene cámara ni interacción. El texto de la franja del Runtime sigue en GDI hasta DirectWrite. El editor
  deja de animar durante los bucles modales de Windows (menús, arrastre de separadores).
- Etapa 04C: el Runtime no tiene menú de opciones visuales (valores de serie y alto contraste del sistema). Las
  opciones excluyentes del menú (contraste, daltonismo) se marcan como casillas, no como botones de opción. Los
  atajos de grosor usan las teclas + y − de la fila principal (sin alternativa en el teclado numérico). La escena
  de respaldo (sin malla) ignora siluetas y grosor. Las opciones del viewport no están en el diálogo de
  preferencias. Algunos anuncios se componen de fragmentos de texto (peor para traducir).
- Etapa 05A: sin interfaz. Los registros del mundo y del recolector aún no se anuncian (solo van al registro);
  las frases de recuento no distinguen singular y plural («1 actores»).
