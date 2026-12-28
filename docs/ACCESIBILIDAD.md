# Accesibilidad de Faro Engine

## Principios
Ver `CLAUDE.md` (los 8 principios). Este documento recoge, etapa a etapa, atajos, comportamiento con
lector de pantalla y limitaciones conocidas.

## Tabla de atajos
| Atajo | Comando | Contexto |
|---|---|---|
| F11 / Alt+Intro | Alternar pantalla completa (también en el menú de sistema, Alt+Espacio) | Ventana del motor (`FWindow`) |
| F2 / botón Vista | Cambiar la tecla de Saltar; las demás, en Opciones > Controles | Runtime |
| F3 / doble toque palanca izq. | Alternar mantener o conmutar (también en el menú de sistema) | Runtime (demo 02B) |
| F4 / doble toque palanca der. | Restablecer asignaciones (también en el menú de sistema) | Runtime (demo 02B) |
| Escape / Start / botón «Cancelar el cambio» | Cancelar el cambio de tecla | Runtime, mientras se espera la tecla nueva |
| WASD / palanca izq. / mantener botón izq. del ratón | Mover el personaje (el ratón avanza hacia donde mira la cámara) | Runtime (nivel 05C) |
| Ratón / flechas / palanca der. | Mirar o girar la cámara (mirar con el ratón se desactiva en Opciones > Juego) | Runtime (nivel 05C) |
| Espacio / botón der. del ratón / A | Saltar | Runtime (nivel 05C) |
| C / botón central / B | Agacharse (admite mantener o conmutar) | Runtime (nivel 05C) |
| R / RB | Centrar la cámara detrás del personaje (también en el menú de sistema) | Runtime (nivel 05C) |
| F5 | Pausar o reanudar el juego y la animación (también en el menú de sistema) | Runtime |
| F6 | Cuándo habla el narrador integrado: automático, siempre o desactivado (también en el menú de sistema y en el de pausa) | Runtime |
| Ctrl / LT | Callar al narrador integrado (también en el menú de sistema) | Runtime |
| Esc / Start | Abrir o cerrar el menú de pausa (también en el menú de sistema) | Runtime (nivel 05C) |
| Tab, flechas / cruceta o palanca izquierda | Mover el foco por el menú; las flechas también cambian el deslizador | Runtime, menú de pausa |
| Intro o Espacio / A, Esc / B | Elegir, y volver o cerrar la lista desplegada | Runtime, menú de pausa |
| Inicio, Fin, Re Pág, Av Pág / palanca derecha | Primera y última opción, y desplazar el menú | Runtime, menú de pausa |
| F7 / LB | Leer el estado del personaje: posición, estado y baliza más cercana (también en el menú de sistema). Con el menú de pausa abierto, leer el menú | Runtime (nivel 05C) |
| F8 / cruceta arriba | Sonar: qué hay alrededor del personaje y a qué distancia (también en el menú de sistema) | Runtime (nivel 05C) |
| G / cruceta abajo | Guardar la partida (también en el menú de pausa y en el de sistema) | Runtime, proyectos, y Editor, partida |
| L / cruceta izquierda, dos toques | Cargar la partida; con dos toques, para no volver atrás sin querer (también en los dos menús) | Runtime, proyectos, y Editor, partida |
| F6 / Mayús+F6 | Panel siguiente / anterior (incluye la barra de herramientas; también en Ver) | Editor |
| Ctrl+Tab / Ctrl+Mayús+Tab | Pestaña siguiente / anterior de la zona activa (también en Ver) | Editor |
| Alt+Mayús+Flechas | Ensanchar, estrechar, alargar o acortar el panel activo (Ver > Tamaño del panel activo) | Editor |
| Flechas, Re Pág, Av Pág, Inicio, Fin | Mover el separador enfocado | Editor, sobre un separador |
| Clic derecho en vacío o Ctrl+E / Ctrl+J | Añadir un nodo / uno que encaje con el pin elegido (Grafo) | Editor, panel Grafo |
| Flechas izquierda y derecha / arriba y abajo / Intro | Nodo o comentario anterior y siguiente / pin anterior y siguiente / cambiar el valor, empezar o terminar un cable (Grafo > Recorrer) | Editor, lienzo del grafo |
| Mayús+izquierda y derecha / Ctrl+Espacio | Ir al anterior o siguiente sin elegirlo / añadirlo a la selección o quitarlo (Grafo > Recorrer) | Editor, lienzo del grafo |
| Alt+flechas | Ensanchar, estrechar, alargar o acortar el comentario elegido (Grafo > Ajustar el tamaño del comentario) | Editor, panel Grafo |
| Ctrl+Intro / Ctrl+Mayús+Intro | Añadir un nodo después del elegido / conectar el pin eligiendo otro en una lista (Grafo) | Editor, panel Grafo |
| Mayús+Supr / Supr / F2 | Desconectar / eliminar / cambiar el valor o el texto (Grafo) | Editor, panel Grafo |
| Ctrl+T / Ctrl+G | Pasar del árbol al lienzo, de ahí al texto y vuelta al árbol / ir al otro extremo del cable (Grafo > Recorrer) | Editor, panel Grafo |
| Ctrl+Mayús+T / Mayús+F7 | Ver el grafo como texto o volver / aplicar el texto (Grafo > Texto y problemas) | Editor, panel Grafo |
| F8 / Mayús+F8 | Error del texto o problema del grafo siguiente / anterior (Grafo > Texto y problemas) | Editor, panel Grafo |
| F5 / Ctrl+F5 / Mayús+F5 | Probar el grafo o continuar / lanzar un evento / detener la prueba (Grafo > Probar y depurar) | Editor, panel Grafo |
| F9 / F10 | Poner o quitar un punto de ruptura / dar un paso (Grafo > Probar y depurar). Sin una pausa, F10 abre la barra de menús | Editor, panel Grafo |
| Ctrl+flechas / Ctrl+Mayús+flechas / Ctrl+Inicio, Más, Menos y 0 | Mover lo elegido / desplazar la vista / encuadrar, acercar, alejar y tamaño normal (Grafo) | Editor, panel Grafo |
| F7 / Ctrl+K / Ctrl+Mayús+V / Ctrl+I | Comprobar el grafo / comentario / variable nueva / describir lo elegido (Grafo) | Editor, panel Grafo |
| Ctrl+E / Ctrl+J / Ctrl+M | Añadir un estado / una transición / un aviso, como un paso (Animación) | Editor, panel Animación |
| Izquierda y derecha / arriba y abajo / Intro / Supr | Estado anterior y siguiente / transiciones que salen de él / editar / eliminar (Animación > Recorrer) | Editor, lienzo de Animación |
| Ctrl+Re Pág / Ctrl+Av Pág / Ctrl+flechas | Mirar antes o después la transición elegida / mover el estado (Animación) | Editor, panel Animación |
| Ctrl+T / F7 / Ctrl+I | Cambiar entre árbol y lienzo / comprobar / describir lo elegido (Animación) | Editor, panel Animación |
| F5 / Mayús+F5 / Alt+arriba y abajo | Probar / detener la prueba / subir o bajar el valor elegido; en la lista de valores, también derecha e izquierda (Animación > Prueba) | Editor, panel Animación |
| Mayús+F10 / tecla Aplicación / clic derecho | Menú contextual del panel o pestaña (mover, ocultar, tamaño, paleta) | Editor, sobre una pestaña o un panel |
| Ctrl+Mayús+P | Paleta de comandos (Herramientas > Paleta) | Editor |
| Ctrl+F7 | Comprobar la accesibilidad del proyecto (Herramientas) | Editor |
| Ctrl+Alt+F11 | Compilar el código C++ del juego y recargarlo sin cerrar el editor (Código) | Editor |
| F8 / Mayús+F8 | Error de compilación siguiente / anterior en el Output Log (Código) | Editor |
| Ctrl+1 … Ctrl+9 | Ir al Viewport, World Outliner, Detalles, Content Browser, Output Log, Historial, Grafo, Interfaz o Animación (Ver > Ir al panel) | Editor |
| Esc | Volver al viewport (salvo lista desplegada o edición de etiqueta) | Editor |
| F1 | Ayuda del control o panel con el foco (Ayuda > Ayuda del elemento con el foco); también en Preferencias | Editor |
| Ctrl+F1 | Lista de atajos generada del registro y avisos del archivo de atajos (Ayuda > Atajos) | Editor |
| Ctrl+Mayús+H | Historial de anuncios (Ayuda > Historial de anuncios) | Editor |
| Ctrl+Coma / Ctrl+Alt+Coma | Preferencias del editor / ajustes del proyecto (Editar). Dentro, Ctrl+F va al buscador | Editor |
| Alt+P / Alt+Mayús+P / Alt+S | Jugar en el Viewport / en una ventana nueva / simular (Juego) | Editor |
| Mayús+F1 | Devolver el teclado y el ratón al editor sin parar la partida, o dárselos otra vez al juego (Juego) | Editor, durante una partida |
| F5 / F7 / F8 / Esc | Pausa / estado / alrededores / terminar (Juego) | Editor, partida |
| Ctrl+N / Ctrl+O / Ctrl+S | Nuevo nivel / Abrir nivel / Guardar (aún "no disponible"; en el panel Grafo, Ctrl+S guarda el grafo) | Editor |
| Ctrl+Z / Ctrl+Y | Deshacer / Rehacer el último cambio del nivel o, en el panel Grafo, del grafo (en un cuadro con texto sin aplicar actúan sobre el texto) | Editor |
| Intro / doble clic | Ir al punto elegido: deshace o rehace de una vez hasta ahí | Editor, lista del panel Historial |
| Alt+1 … Alt+7 | Vista en perspectiva, superior, frontal, lateral derecha, inferior, trasera o lateral izquierda (Ver > Cámara del viewport) | Editor, foco en el viewport |
| Ctrl+Mayús+C | Siguiente modo de alto contraste del viewport: desactivado, contornos, siluetas (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+K | Siguiente filtro de daltonismo: ninguno, protanopía, deuteranopía, tritanopía (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+D | Describir escena: actores, el más cercano y dirección respecto a la cámara (Ver) | Editor, foco en el viewport |
| Ctrl+Mayús+I | Describir selección: tipo, transformación, tamaño, componentes y solapes (Ver) | Editor, foco en el viewport |
| Ctrl+Mayús+Más / Ctrl+Mayús+Menos | Contornos y líneas del viewport más gruesos / más finos, de 1 a 8 px (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+B | Anti-parpadeo: el brillo cambia de forma gradual (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+X | Mostrar u ocultar los contornos de colisión (Ver > Modos visuales) | Editor |
| Ctrl+Mayús+R | Medir y anunciar el rendimiento del viewport (Ver > Modos visuales) | Editor |
| W / E / R | Gizmo de mover / rotar / escalar (Editar > Transformar) | Editor, foco en el viewport |
| L / G | Alternar ejes locales o del mundo / ajuste a rejilla (Editar > Transformar) | Editor, foco en el viewport |
| N / Mayús+N | Seleccionar actor siguiente / anterior (Editar) | Editor, foco en el viewport |
| Ctrl+Mayús+S | Selección múltiple con clics: cada clic añade o quita un actor, sin Ctrl (Editar) | Editor |
| Flechas, Re Pág, Av Pág, Mayús+flechas, Inicio, I | Girar, acercar, alejar, desplazar, restablecer y describir la cámara (Juego > Cámara al simular) | Editor, mientras se simula |
| Ctrl+A / Esc | Seleccionar todo / quitar la selección (Editar) | Editor, foco en el viewport |
| Supr / Insertar | Eliminar la selección (pide confirmación si son varios) / crear actor con malla | Editor, foco en el viewport |
| F | Encuadrar la selección (Actores) | Editor, foco en el viewport |
| Ctrl+Mayús+Flechas / Mayús+Flechas | Desplazar la cámara / mirar alrededor (Ver > Cámara del viewport) | Editor, foco en el viewport |
| Clic / Ctrl+clic / arrastrar en el vacío | Seleccionar / añadir o quitar / seleccionar con recuadro | Editor, viewport |
| Arrastrar un asa del gizmo (Esc cancela) | Mover, rotar o escalar la selección | Editor, viewport |
| Botón der. mantenido + W A S D Q E / rueda | Mirar y volar / velocidad de vuelo | Editor, viewport |
| Alt + botón izq. / botón central / Alt + botón der. o rueda | Orbitar / desplazar / acercar | Editor, viewport |
| Tab / Mayús+Tab | Recorrer actores por distancia o nombre; tras el último sale del viewport (Editar) | Editor, foco en el viewport |
| Ctrl+F | Buscar actor por nombre (Editar) | Editor, foco en el viewport |
| Flechas / Re Pág, Av Pág (Ctrl = paso fino) | Mover, girar o escalar la selección en X, Y / Z según el gizmo; sin selección, cámara (Editar > Transformar) | Editor, foco en el viewport |
| Ctrl+F / Ctrl+M / Ctrl+R | Buscar propiedad / solo modificadas / restablecer el valor de serie (Editar > Detalles del actor) | Editor, foco en Detalles |
| Ctrl+Av Pág / Ctrl+Re Pág | Categoría siguiente / anterior (Editar > Detalles del actor) | Editor, foco en Detalles |
| Ctrl+Mayús+Flecha arriba / abajo | Plegar / desplegar todas las categorías (Editar > Detalles del actor) | Editor, foco en Detalles |
| Intro / Esc | Aplicar / descartar lo escrito en un campo | Editor, campo de Detalles |
| Flechas arriba y abajo / Re Pág, Av Pág (Ctrl + flecha = paso fino) | Cambiar un número un paso / diez pasos | Editor, campo numérico de Detalles |
| F2 | Cambiar el nombre del actor o la carpeta con el foco (Intro acepta, Esc cancela) | Editor, foco en el World Outliner |
| Mayús + flechas, Inicio, Fin / Mayús+clic | Ampliar la selección desde el último elegido | Editor, World Outliner |
| Ctrl + flechas, Inicio, Fin / Ctrl+Espacio / Ctrl+clic | Mover el foco sin cambiar la selección / añadir o quitar el elemento | Editor, World Outliner |
| Ctrl+X, Ctrl+V / arrastrar y soltar | Cortar y pegar dentro del elemento con el foco: colgar de un actor, guardar en una carpeta o sacar al nivel (Esc cancela) | Editor, World Outliner |
| Ctrl+Mayús+N / Supr | Carpeta nueva / eliminar lo seleccionado (Editar > World Outliner) | Editor, World Outliner |
| Ctrl+H / Ctrl+L | Ocultar o mostrar en la vista / bloquear o desbloquear lo seleccionado (menú Actores) | Editor |
| Ctrl+T | Transformación exacta (Editar > Transformar) | Editor, foco en el viewport |
| Alt+Flechas / Alt+Re Pág, Av Pág | Orbitar alrededor de la selección / acercar o alejar (Ver > Cámara del viewport) | Editor, foco en el viewport |
| Ctrl+D / Ctrl+G / Ctrl+Mayús+G | Duplicar / agrupar / desagrupar (Actores) | Editor, foco en el viewport |
| Fin / Mayús+Fin | Alinear con el suelo / ajustar a la superficie de debajo (Actores) | Editor, foco en el viewport |
| Ctrl+Mayús+1 | Ir al panel Efectos | Editor |
| Ctrl+Mayús+3 | Ir al panel Rendimiento | Editor |
| F5 / Ctrl+I | Poner al día las cifras y leer el resumen / leer el resumen (Herramientas > Rendimiento) | Rendimiento |
| Ctrl+E / Mayús+F5 / Ctrl+Mayús+I | Pausar las medidas / empezar de cero / copiar el informe | Rendimiento |
| Flechas, Inicio, Fin / clic | Recorrer los 24 tramos de la gráfica | Gráfica de Rendimiento |
| F5, Mayús+F5, Alt+Derecha | Poner en marcha o parar la vista, reiniciar y avanzar una décima | Efectos |
| Alt+Arriba, Alt+Abajo | Velocidad de la vista: 100, 50, 25 o 10 % | Efectos |
| Ctrl+E, Ctrl+D, Ctrl+H, Ctrl+Re Pág y Av Pág, Supr | Añadir, duplicar, activar o desactivar, ordenar y eliminar emisores | Efectos |
| Intro, F7, Ctrl+I, Ctrl+Mayús+I, Ctrl+T | Editar en Detalles, comprobar, describir el efecto, decir qué se ve, y cambiar entre árbol y vista | Efectos |
| Ctrl+Mayús+flechas, Ctrl++, Ctrl+-, Ctrl+Inicio | Girar, acercar, alejar y encuadrar la cámara (en la descripción, Ctrl con flechas o Inicio mueve por el texto) | Efectos |
| Flechas, Espacio, +, -, Inicio | Lo mismo, con el foco en la vista; con el ratón, arrastrar (Esc lo cancela), rueda y doble clic | Vista de Efectos |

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
- **Navegación**: F6/Mayús+F6 entre paneles, Ctrl+1..6 a cada panel (lo muestra si estaba oculto), Esc vuelve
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
- **Preferencias** (el diálogo es otro desde la 14B; Ctrl+Coma o Editar > Preferencias del editor), en `Saved/Config/EditorAccessibility.json`:
  verbosidad, esquema de colores (del sistema, claro, oscuro), fuente del editor (familias instaladas;
  escribir las primeras letras salta), tamaño del texto (100–200 % sobre el de Windows), grosor del marco
  de foco (3–8 px a 100 %, escalado por PPP), sonidos de interfaz y reducir animaciones (seguir a Windows,
  siempre, nunca). Ayuda de cada opción con F1 (no como descripción UIA, para no leerla en cada Tab). Sin fuentes de símbolos en la lista. Aplicar muestra el
  cambio en vivo sin cerrar; Cancelar (Esc) deshace lo aplicado; Aceptar (Intro) guarda.
- **Alto contraste** manda: con él activo el editor usa los colores de Windows sea cual sea el esquema
  elegido (lo explica la ayuda F1 del esquema), y se reevalúa al activarlo o desactivarlo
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
| Guardar | Ctrl+S | Guarda el grafo, la interfaz, la máquina de estados, el efecto o la cinemática si estás en su panel; si no, el nivel actual. |
| Nuevo proyecto | Ctrl+Alt+Mayús+N | Crea un juego a partir de una plantilla y lo abre. El editor se reinicia con él. |
| Abrir proyecto | Ctrl+Alt+O | Abre otro proyecto, de los recientes o buscando su archivo. El editor se reinicia con él. |
| Importar | Ctrl+Mayús+O | Crea assets a partir de mallas glTF y OBJ, imágenes PNG, JPG, TGA y DDS, y sonidos WAV y OGG. |
| Reimportar | Ctrl+Mayús+U | Elige un asset y vuelve a leer su archivo de origen con las mismas opciones. |
| Reimportar modificados | Ctrl+Mayús+J | Vuelve a importar todos los assets cuyo archivo de origen ha cambiado. |
| Reimportar automáticamente | sin atajo | Reimporta un asset en cuanto otro programa cambia su archivo de origen. Si está desactivado, solo avisa. |
| Cocinar los assets | Ctrl+Mayús+E | Prepara todos los assets para el juego terminado, en la carpeta que elijas. El Runtime los lee de ahí. |
| Salir | Alt+F4 (lo resuelve Windows) | Cierra el editor; la distribución de paneles se guarda. |

##### Editar

| Orden | Atajo | Descripción |
|---|---|---|
| Deshacer | Ctrl+Z | Deshace el último cambio. |
| Rehacer | Ctrl+Y | Rehace el último cambio deshecho. |
| Ir al punto elegido del historial | Intro (lo resuelve Windows) | Deshace o rehace de una vez hasta el cambio elegido en la lista del panel Historial. |
| Seleccionar todo | Ctrl+A | Selecciona todos los actores del nivel. |
| Quitar la selección | Esc | Deja el nivel sin ningún actor seleccionado. |
| Selección múltiple con clics | Ctrl+Mayús+S | Mientras está activa, cada clic en el viewport o en el World Outliner añade o quita un actor, sin Ctrl y sin arrastrar. |
| Seleccionar actor siguiente | N | Selecciona solo el siguiente actor del nivel (después del último vuelve al primero). |
| Seleccionar actor anterior | Mayús+N | Selecciona solo el actor anterior del nivel. |
| Eliminar | Supr | Elimina del nivel los actores seleccionados. |
| Transformar: Mover | W | Gizmo de mover: flechas para arrastrar la selección por un eje y un cuadrado central para moverla en el plano de la pantalla. |
| Transformar: Rotar | E | Gizmo de rotar: un anillo por eje; arrastrarlo gira la selección alrededor de ese eje. |
| Transformar: Escalar | R | Gizmo de escalar: un cubo por eje para estirar en ese eje y un cubo central para escalar en los tres. |
| Transformar: Ejes locales del actor | L | Alterna entre ejes del mundo y ejes del propio actor para mover y rotar (escalar usa siempre los del actor). |
| Transformar: Ajuste a rejilla | G | Alterna el ajuste: mover de 10 en 10 centímetros, rotar de 15 en 15 grados y escalar de 0,25 en 0,25. |
| Transformar: Transformación exacta | Ctrl+T | Escribe la posición en centímetros, la rotación en grados y la escala del actor principal. |
| Transformar: Paso con el teclado: Paso en X positivo (delante) | Flecha arriba | Mueve, gira o escala la selección un paso en el eje X, según el gizmo activo. Sin selección, orbita la cámara. |
| Transformar: Paso con el teclado: Paso en X negativo (detrás) | Flecha abajo | Un paso en el eje X en sentido negativo. |
| Transformar: Paso con el teclado: Paso en Y positivo (derecha) | Flecha derecha | Un paso en el eje Y en sentido positivo. |
| Transformar: Paso con el teclado: Paso en Y negativo (izquierda) | Flecha izquierda | Un paso en el eje Y en sentido negativo. |
| Transformar: Paso con el teclado: Paso en Z positivo (arriba) | Re Pág | Un paso en el eje Z hacia arriba. Sin selección, acerca la cámara. |
| Transformar: Paso con el teclado: Paso en Z negativo (abajo) | Av Pág | Un paso en el eje Z hacia abajo. Sin selección, aleja la cámara. |
| Transformar: Paso con el teclado: Paso fino en X positivo | Ctrl+Flecha arriba | Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara. |
| Transformar: Paso con el teclado: Paso fino en X negativo | Ctrl+Flecha abajo | Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara. |
| Transformar: Paso con el teclado: Paso fino en Y positivo | Ctrl+Flecha derecha | Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara. |
| Transformar: Paso con el teclado: Paso fino en Y negativo | Ctrl+Flecha izquierda | Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara. |
| Transformar: Paso con el teclado: Paso fino en Z positivo | Ctrl+Re Pág | Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara. |
| Transformar: Paso con el teclado: Paso fino en Z negativo | Ctrl+Av Pág | Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara. |
| Recorrer actores hacia delante | Tab | Selecciona el siguiente actor en el orden elegido en Preferencias (distancia o nombre). Tras el último, el foco sale de la vista. |
| Recorrer actores hacia atrás | Mayús+Tab | Selecciona el actor anterior en el orden de recorrido. Antes del primero, el foco sale de la vista. |
| Buscar actor | Ctrl+F | Busca un actor por su nombre y lo selecciona. |
| Detalles del actor: Buscar propiedad | Ctrl+F | Lleva al cuadro de búsqueda del panel Detalles. |
| Detalles del actor: Solo modificadas | Ctrl+M | Muestra solo las propiedades con un valor distinto del de serie. |
| Detalles del actor: Restablecer valor | Ctrl+R | Devuelve su valor de serie a la propiedad con el foco. |
| Detalles del actor: Categoría siguiente | Ctrl+Av Pág | Lleva el foco a la cabecera de la categoría siguiente. |
| Detalles del actor: Categoría anterior | Ctrl+Re Pág | Lleva el foco a la cabecera de la categoría anterior. |
| Detalles del actor: Plegar todas las categorías | Ctrl+Mayús+Flecha arriba | Pliega todas las categorías: solo quedan sus cabeceras. |
| Detalles del actor: Desplegar todas las categorías | Ctrl+Mayús+Flecha abajo | Despliega todas las categorías y muestra sus propiedades. |
| Detalles del actor: Cortar | Ctrl+X (lo resuelve Windows) | Corta el texto seleccionado del campo con el foco. |
| Detalles del actor: Copiar | Ctrl+C (lo resuelve Windows) | Copia el texto seleccionado del campo con el foco. |
| Detalles del actor: Pegar | Ctrl+V (lo resuelve Windows) | Pega el texto del portapapeles en el campo con el foco. |
| World Outliner: Cambiar el nombre | F2 | Edita en el árbol el nombre del actor o de la carpeta con el foco. Intro acepta y Esc cancela. |
| World Outliner: Cortar | Ctrl+X | Marca los elementos seleccionados para llevarlos a otro sitio del árbol con Pegar. |
| World Outliner: Pegar dentro | Ctrl+V | Lleva lo cortado dentro del elemento con el foco: de un actor pasa a colgar, en una carpeta se guarda, y en el nivel queda suelto. Es lo mismo que arrastrar y soltar. |
| World Outliner: Sacar a la raíz | sin atajo | Suelta los elementos seleccionados de su actor padre y los saca de su carpeta. No se mueven de sitio. |
| World Outliner: Carpeta nueva | Ctrl+Mayús+N | Crea una carpeta vacía junto al elemento con el foco, o dentro si es una carpeta, y pide su nombre. |
| World Outliner: Eliminar del árbol | Supr | Elimina los actores seleccionados. Las carpetas se deshacen y su contenido sube un nivel. |
| Content Browser: Colocar en el nivel | Ctrl+Intro | Crea un actor con la malla elegida, delante de la cámara y apoyado en el suelo. Es lo mismo que arrastrarla a la vista 3D. |
| Content Browser: Cambiar el nombre | F2 | Edita el nombre del recurso, la carpeta o la colección con el foco. Lo que lo usa lo sigue encontrando. Intro acepta y Esc cancela. |
| Content Browser: Mover a otra carpeta | Ctrl+Mayús+M | Lleva lo elegido a otra carpeta sin romper referencias. Es lo mismo que arrastrarlo a ella. |
| Content Browser: Eliminar | Supr | Manda lo elegido a la Papelera de reciclaje. Antes dice quién lo usa y pide confirmación. |
| Content Browser: Carpeta nueva | Ctrl+Mayús+N | Crea una carpeta dentro de la que se está viendo y pide su nombre. |
| Content Browser: Buscar referencias | Alt+Mayús+R | Muestra quién usa el recurso elegido, contando el nivel abierto, y qué recursos usa él. |
| Content Browser: Reimportar lo elegido | sin atajo | Vuelve a leer el archivo de origen de los recursos elegidos, con las mismas opciones. |
| Content Browser: Añadir a una colección | Ctrl+Mayús+L | Apunta lo elegido en una colección, nueva o ya existente. No mueve ni copia nada. |
| Content Browser: Escuchar o parar | sin atajo | Reproduce el sonido o el Sound Cue elegido o, si ya suena, lo para. En la lista basta con pulsar Espacio. |
| Content Browser: Describir el sonido | Ctrl+I | Dice la duración, los canales, la frecuencia y el pico del sonido, o qué toca el Sound Cue. |
| Content Browser: Sound Cue nuevo | sin atajo | Crea un Sound Cue en la carpeta que se está viendo, con los sonidos elegidos dentro, y pide su nombre. Intro sobre él lo abre. |
| Content Browser: Modificar el Sound Cue | sin atajo | Abre el árbol de piezas del Sound Cue elegido. Es lo mismo que Intro. |
| Content Browser: Grafo nuevo | sin atajo | Empieza un grafo que se guardará en la carpeta que se está viendo. Pide la clase de actor. |
| Content Browser: Abrir el grafo | sin atajo | Abre el grafo elegido en el panel Grafo. Es lo mismo que Intro. |
| Content Browser: Interfaz nueva | sin atajo | Empieza una interfaz de juego que se guardará en la carpeta que se está viendo. |
| Content Browser: Abrir la interfaz | sin atajo | Abre la interfaz elegida en el panel Interfaz. Es lo mismo que Intro. |
| Content Browser: Máquina de estados nueva | sin atajo | Empieza una máquina de estados de animación que se guardará en la carpeta que se está viendo. |
| Content Browser: Abrir la máquina de estados | sin atajo | Abre la máquina de estados elegida en el panel Animación. Es lo mismo que Intro. |
| Content Browser: Efecto de partículas nuevo | sin atajo | Empieza un efecto de partículas que se guardará en la carpeta que se está viendo. |
| Content Browser: Abrir el efecto de partículas | sin atajo | Abre el efecto elegido en el panel Efectos. Es lo mismo que Intro. |
| Content Browser: Cinemática nueva | sin atajo | Empieza una cinemática que se guardará en la carpeta que se está viendo. |
| Content Browser: Abrir la cinemática | sin atajo | Abre la cinemática elegida en el panel Secuenciador. Es lo mismo que Intro. |
| Content Browser: Quitar de la colección | sin atajo | Saca lo elegido de la colección que se está viendo, sin borrarlo. |
| Content Browser: Eliminar la colección | sin atajo | Elimina la colección que se está viendo. Sus recursos siguen en su sitio. |
| Content Browser: Buscar recursos | Ctrl+F | Lleva el foco al cuadro de búsqueda del Content Browser. |
| Content Browser: Seleccionar todo | Ctrl+A | Elige todos los elementos de la lista del Content Browser. |
| Content Browser: Vista de cuadrícula | Ctrl+Mayús+V | Alterna entre la lista con columnas y la cuadrícula con miniaturas. En las dos se lee el nombre y el tipo. |
| Content Browser: Subir a la carpeta superior | Retroceso | Muestra la carpeta que contiene a la actual. |
| Content Browser: Actualizar | F5 | Vuelve a leer del disco las carpetas y los recursos, y dice si alguno tiene referencias rotas. |
| Preferencias del editor | Ctrl+Coma | Abre las preferencias del editor, con buscador: verbosidad, fuente, foco, sonidos, animaciones, colores, vista 3D y assets. |
| Ajustes del proyecto | Ctrl+Alt+Coma | Abre los ajustes del juego, con buscador: nombre, descripción, versión, nivel inicial y ventana. |
| Volumen | Ctrl+Mayús+Coma | Ajusta o silencia la música, los efectos, la voz, la interfaz y los avisos de accesibilidad. |

##### Ver

| Orden | Atajo | Descripción |
|---|---|---|
| Viewport | sin atajo | Muestra u oculta el panel Viewport. |
| World Outliner | sin atajo | Muestra u oculta el panel World Outliner. |
| Detalles | sin atajo | Muestra u oculta el panel Detalles. |
| Content Browser | sin atajo | Muestra u oculta el panel Content Browser. |
| Output Log | sin atajo | Muestra u oculta el panel Output Log. |
| Historial | sin atajo | Muestra u oculta el panel Historial. |
| Grafo | sin atajo | Muestra u oculta el panel Grafo. |
| Interfaz | sin atajo | Muestra u oculta el panel Interfaz. |
| Animación | sin atajo | Muestra u oculta el panel Animación. |
| Efectos | sin atajo | Muestra u oculta el panel Efectos. |
| Secuenciador | sin atajo | Muestra u oculta el panel Secuenciador. |
| Rendimiento | sin atajo | Muestra u oculta el panel Rendimiento. |
| Ir a panel: Viewport | Ctrl+1 | Lleva el foco al panel Viewport; si estaba oculto, lo muestra. |
| Ir a panel: World Outliner | Ctrl+2 | Lleva el foco al panel World Outliner; si estaba oculto, lo muestra. |
| Ir a panel: Detalles | Ctrl+3 | Lleva el foco al panel Detalles; si estaba oculto, lo muestra. |
| Ir a panel: Content Browser | Ctrl+4 | Lleva el foco al panel Content Browser; si estaba oculto, lo muestra. |
| Ir a panel: Output Log | Ctrl+5 | Lleva el foco al panel Output Log; si estaba oculto, lo muestra. |
| Ir a panel: Historial | Ctrl+6 | Lleva el foco al panel Historial; si estaba oculto, lo muestra. |
| Ir a panel: Grafo | Ctrl+7 | Lleva el foco al panel Grafo; si estaba oculto, lo muestra. |
| Ir a panel: Interfaz | Ctrl+8 | Lleva el foco al panel Interfaz; si estaba oculto, lo muestra. |
| Ir a panel: Animación | Ctrl+9 | Lleva el foco al panel Animación; si estaba oculto, lo muestra. |
| Ir a panel: Efectos | Ctrl+Mayús+1 | Lleva el foco al panel Efectos; si estaba oculto, lo muestra. |
| Ir a panel: Secuenciador | Ctrl+Mayús+2 | Lleva el foco al panel Secuenciador; si estaba oculto, lo muestra. |
| Ir a panel: Rendimiento | Ctrl+Mayús+3 | Lleva el foco al panel Rendimiento; si estaba oculto, lo muestra. |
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
| Cámara del viewport: Orbitar a la izquierda | Alt+Flecha izquierda | Gira la cámara 15 grados a la izquierda alrededor de la selección (o del punto que mira). |
| Cámara del viewport: Orbitar a la derecha | Alt+Flecha derecha | Gira la cámara 15 grados a la derecha alrededor de la selección. |
| Cámara del viewport: Orbitar hacia arriba | Alt+Flecha arriba | Sube la cámara 10 grados para ver la selección más desde arriba. |
| Cámara del viewport: Orbitar hacia abajo | Alt+Flecha abajo | Baja la cámara 10 grados para ver la selección más desde abajo. |
| Cámara del viewport: Acercar | Alt+Re Pág | Acerca la cámara al objeto (también con la rueda del ratón). |
| Cámara del viewport: Alejar | Alt+Av Pág | Aleja la cámara del objeto (también con la rueda del ratón). |
| Cámara del viewport: Desplazar a la izquierda | Ctrl+Mayús+Flecha izquierda | Mueve la cámara hacia su izquierda sin girarla (también con el botón central del ratón). |
| Cámara del viewport: Desplazar a la derecha | Ctrl+Mayús+Flecha derecha | Mueve la cámara hacia su derecha sin girarla. |
| Cámara del viewport: Desplazar hacia arriba | Ctrl+Mayús+Flecha arriba | Sube la cámara sin girarla. |
| Cámara del viewport: Desplazar hacia abajo | Ctrl+Mayús+Flecha abajo | Baja la cámara sin girarla. |
| Cámara del viewport: Mirar a la izquierda | Mayús+Flecha izquierda | Gira la mirada 15 grados a la izquierda sin mover la cámara (también con el botón derecho del ratón). |
| Cámara del viewport: Mirar a la derecha | Mayús+Flecha derecha | Gira la mirada 15 grados a la derecha sin mover la cámara. |
| Cámara del viewport: Mirar hacia arriba | Mayús+Flecha arriba | Levanta la mirada 10 grados sin mover la cámara. |
| Cámara del viewport: Mirar hacia abajo | Mayús+Flecha abajo | Baja la mirada 10 grados sin mover la cámara. |
| Cámara del viewport: Proyección ortográfica | P | Alterna entre perspectiva y proyección ortográfica (sin deformación por la distancia). |
| Cámara del viewport: Restablecer cámara | Inicio | Vuelve a encuadrar el objeto entero, visto de tres cuartos. |
| Cámara del viewport: Describir vista | I | Lee qué se ve, desde dónde y con qué proyección. |
| Cámara del viewport: Vista en perspectiva | Alt+1 | Vista de tres cuartos en perspectiva, desde delante a la derecha. |
| Cámara del viewport: Vista superior | Alt+2 | Vista ortográfica desde arriba, con el eje X hacia arriba en pantalla. |
| Cámara del viewport: Vista frontal | Alt+3 | Vista ortográfica desde delante (desde el eje X positivo). |
| Cámara del viewport: Vista lateral | Alt+4 | Vista ortográfica desde la derecha (desde el eje Y positivo). |
| Cámara del viewport: Vista inferior | Alt+5 | Vista ortográfica desde abajo, a través del suelo. |
| Cámara del viewport: Vista trasera | Alt+6 | Vista ortográfica desde detrás (desde el eje X negativo). |
| Cámara del viewport: Vista lateral izquierda | Alt+7 | Vista ortográfica desde la izquierda (desde el eje Y negativo). |
| Modos visuales del viewport: Siguiente modo de alto contraste | Ctrl+Mayús+C | Pasa por los modos de alto contraste del viewport: desactivado, contornos y siluetas. |
| Modos visuales del viewport: Alto contraste desactivado | sin atajo | Colores normales de la escena (salvo si Windows tiene el alto contraste activo). |
| Modos visuales del viewport: Alto contraste con contornos | sin atajo | Solo los colores de primer plano y fondo: cada objeto con un contorno y sus zonas claras resaltadas. |
| Modos visuales del viewport: Alto contraste con siluetas | sin atajo | Cada objeto relleno del color de primer plano sobre el fondo, sin detalles. |
| Modos visuales del viewport: Siguiente filtro de daltonismo | Ctrl+Mayús+K | Pasa por ninguno, protanopía, deuteranopía y tritanopía. |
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
| Modos visuales del viewport: Ver contornos de colisión | Ctrl+Mayús+X | Muestra u oculta las formas de colisión: con trazo continuo, las que bloquean al jugador; a rayas, las que solo lo detectan; con puntos, las que no le afectan. |
| Modos visuales del viewport: Anunciar rendimiento | Ctrl+Mayús+R | Dice cuántos fotogramas por segundo dibuja el viewport y cuánto tarda cada uno. |
| Sonidos del viewport: Tono al ajustar a la rejilla | sin atajo | Suena un tono corto cada vez que el gizmo salta al siguiente paso de la rejilla. |
| Sonidos del viewport: Aviso de solape | sin atajo | Suena un tono grave cuando el actor movido empieza a meterse dentro de otro. |
| Sonidos del viewport: Sonido espacial de la selección | sin atajo | Al cambiar la selección suena un tono a la izquierda o a la derecha, más agudo si está por encima de la cámara y más grave y bajo si está detrás o lejos. |
| Describir escena | Ctrl+Mayús+D | Dice cuántos actores hay, cuál es el más cercano y dónde está cada uno respecto a la cámara (por ejemplo, 3 metros a la izquierda y 1 por encima). |
| Describir selección | Ctrl+Mayús+I | Dice el tipo, la posición, la rotación, la escala, el tamaño y los componentes del actor seleccionado, y con qué actores se solapa. |
| Restablecer distribución | sin atajo | Vuelve a colocar los paneles como al instalar el editor. |

##### Actores

| Orden | Atajo | Descripción |
|---|---|---|
| Añadir actor vacío | sin atajo | Añade al nivel un actor sin componentes. |
| Crear actor con malla | Insert | Crea un actor con la malla de muestra en el suelo, en el centro de la vista, y lo selecciona. |
| Añadir actor de juego | sin atajo | Elige una clase de actor del código del juego y crea un actor en el centro de la vista. |
| Encuadrar la selección | F | Acerca la cámara hasta que la selección ocupa la vista; sin selección, encuadra todo el nivel. |
| Duplicar | Ctrl+D | Crea una copia de cada actor seleccionado, desplazada un paso de mover en X y en Y, y selecciona las copias. |
| Agrupar | Ctrl+G | Agrupa los actores seleccionados: a partir de ahora, elegir uno selecciona todo el grupo. |
| Desagrupar | Ctrl+Mayús+G | Deshace los grupos de los actores seleccionados. |
| Alinear con el suelo | Fin | Baja o sube cada actor seleccionado hasta que su base toca el suelo (altura 0). |
| Ajustar a la superficie de debajo | Mayús+Fin | Deja caer cada actor seleccionado hasta apoyarlo en el actor que tiene debajo o, si no hay ninguno, en el suelo. |
| Colisión: Añadir caja | sin atajo | Añade a cada actor seleccionado una caja de colisión del tamaño de su malla. |
| Colisión: Añadir esfera | sin atajo | Añade a cada actor seleccionado una esfera de colisión tan ancha como el lado mayor de su malla. |
| Colisión: Añadir cápsula | sin atajo | Añade a cada actor seleccionado una cápsula de colisión vertical que rodea su malla. |
| Colisión: Quitar la colisión | sin atajo | Quita las formas de colisión de los actores seleccionados, salvo la que sea la pieza principal del actor. |
| Sonido: Añadir sonido | sin atajo | Pide un sonido o un Sound Cue y lo añade a cada actor seleccionado. Se ajusta en Detalles. |
| Sonido: Añadir baliza | sin atajo | Añade a cada actor seleccionado una baliza: un aviso que suena cada cierto tiempo para poder ir hacia él de oído. |
| Sonido: Escuchar o parar | sin atajo | Reproduce el sonido del actor principal como se oye desde la cámara o, si ya suena, lo para. |
| Sonido: Quitar los sonidos | sin atajo | Quita los sonidos y las balizas de los actores seleccionados. |
| Ocultar en la vista | Ctrl+H | Oculta o vuelve a mostrar en la vista 3D lo seleccionado, con todo lo que cuelga de ello. Los ocultos siguen en el World Outliner. |
| Bloquear | Ctrl+L | Bloquea o desbloquea lo seleccionado: un actor bloqueado se puede elegir, pero no mover, editar ni eliminar. |

##### Construir

| Orden | Atajo | Descripción |
|---|---|---|
| Construir todo | sin atajo | Construye iluminación, navegación y scripts. |

##### Juego

| Orden | Atajo | Descripción |
|---|---|---|
| Jugar en el Viewport | Alt+P | Prueba el nivel tal como está, aunque no esté guardado, en el sitio de la vista 3D. Al terminar, el nivel vuelve como estaba. |
| Jugar en una ventana nueva | Alt+Mayús+P | Prueba el nivel en una ventana aparte, del tamaño que dicen los ajustes del proyecto. Cerrarla termina la partida. |
| Simular | Alt+S | Pone en marcha la física y los actores del nivel sin jugador, para mirarlos desde fuera. Al terminar, el nivel vuelve como estaba. |
| Pausar | F5 | Detiene el tiempo de la partida, o lo pone otra vez en marcha. |
| Detener | Esc | Termina la partida y vuelve al nivel, que está como lo dejaste. |
| Teclado para el juego o para el editor | Mayús+F1 | Devuelve el teclado y el ratón al editor sin parar la partida, o se los vuelve a dar al juego. |
| Guardar la partida | sin atajo | Guarda por dónde va la partida de prueba. No cambia el nivel. |
| Cargar la partida | sin atajo | Vuelve a la última partida de prueba guardada en este proyecto. |
| Leer el estado | F7 | Dice cómo va la partida: dónde está el personaje y qué falta. Al simular, qué actores se han movido. |
| Leer los alrededores | F8 | Dice qué hay alrededor del personaje. Al simular, a qué altura está cada actor. |
| Centrar la vista | sin atajo | Pone la cámara del jugador recta, mirando hacia delante. |
| Mirar con el ratón | sin atajo | Elige si mover el ratón gira la vista del jugador. También se puede girar con las flechas. |
| Cámara al simular: Girar a la izquierda | Flecha izquierda | Mueve la cámara de Simular alrededor de la escena, hacia la izquierda. |
| Cámara al simular: Girar a la derecha | Flecha derecha | Mueve la cámara de Simular alrededor de la escena, hacia la derecha. |
| Cámara al simular: Mirar desde más arriba | Flecha arriba | Sube la cámara de Simular alrededor de la escena. |
| Cámara al simular: Mirar desde más abajo | Flecha abajo | Baja la cámara de Simular alrededor de la escena. |
| Cámara al simular: Acercar | Re Pág | Acerca la cámara de Simular. |
| Cámara al simular: Alejar | Av Pág | Aleja la cámara de Simular. |
| Cámara al simular: Desplazar a la izquierda | Mayús+Flecha izquierda | Desplaza la vista de Simular hacia la izquierda. |
| Cámara al simular: Desplazar a la derecha | Mayús+Flecha derecha | Desplaza la vista de Simular hacia la derecha. |
| Cámara al simular: Desplazar hacia arriba | Mayús+Flecha arriba | Desplaza la vista de Simular hacia arriba. |
| Cámara al simular: Desplazar hacia abajo | Mayús+Flecha abajo | Desplaza la vista de Simular hacia abajo. |
| Cámara al simular: Volver al principio | Inicio | Pone la cámara de Simular donde estaba al empezar. |
| Cámara al simular: Dónde está la cámara | I | Dice la distancia, el rumbo y la altura de la cámara de Simular. |
| Jugar el proyecto | Ctrl+Alt+F5 | Abre el juego en su propia ventana, con el nivel guardado. Si hay cambios sin guardar, pregunta antes. |
| Empaquetar el juego | Ctrl+Alt+Mayús+F5 | Crea una carpeta con el juego terminado, que funciona en otro equipo sin instalar nada. Pide dónde dejarla y trabaja en segundo plano. |
| Leer el progreso del empaquetado | Ctrl+Alt+Mayús+F7 | Dice qué se está haciendo y qué porcentaje lleva. |
| Cancelar el empaquetado | sin atajo | Detiene el empaquetado en marcha. Si había un paquete anterior, se queda como estaba. |

##### Código

| Orden | Atajo | Descripción |
|---|---|---|
| Compilar y recargar | Ctrl+Alt+F11 | Compila el código del juego y sustituye el que está en uso sin cerrar el editor. Los actores del nivel conservan sus valores. |
| Cancelar la compilación | sin atajo | Detiene la compilación en marcha y deja el código que ya estaba cargado. |
| Error siguiente | F8 | Va en el Output Log al siguiente error de compilación y lo lee: archivo, línea y mensaje. |
| Error anterior | Mayús+F8 | Va en el Output Log al error de compilación anterior y lo lee: archivo, línea y mensaje. |
| Crear módulo de juego | sin atajo | Crea en la carpeta Game un proyecto de C++ para el juego, con un actor de ejemplo. |
| Abrir en Visual Studio | sin atajo | Abre el código del juego para editarlo. |

##### Grafo

| Orden | Atajo | Descripción |
|---|---|---|
| Nuevo grafo | sin atajo | Empieza un grafo vacío para la clase de actor que elijas. |
| Guardar el grafo | sin atajo | Guarda el grafo abierto como recurso. En su panel, también con Ctrl+S. |
| Comprobar | F7 | Comprueba que el grafo se puede ejecutar y enseña los problemas en una lista. |
| Añadir nodo | Ctrl+E | Busca un nodo y lo añade al grafo. Desde el menú contextual, donde se ha hecho clic. |
| Añadir nodo después | Ctrl+Intro | Busca un nodo y lo pone a continuación del elegido, ya conectado. Lo que venía después sigue detrás del nuevo. |
| Añadir un nodo para el pin | Ctrl+J | Busca solo entre los nodos que encajan con el pin elegido y lo deja conectado. Es lo mismo que soltar un cable en vacío. |
| Conectar el pin con otro | Ctrl+Mayús+Intro | Enseña en una lista los pines del grafo que encajan con el elegido y lo conecta con el que elijas. |
| Empezar un cable en el pin | sin atajo | Empieza un cable desde el pin elegido. Se termina en otro pin con un clic o con Intro, y Esc lo cancela. |
| Desconectar | Mayús+Supr | Quita el cable elegido o todos los del pin elegido. |
| Cambiar el valor o el texto | F2 | Cambia el valor del pin elegido o el texto del comentario elegido. |
| Eliminar | Supr | Elimina los nodos, los comentarios o el cable elegidos. |
| Seleccionar todo | Ctrl+A | Elige todos los nodos y comentarios del grafo. |
| Comentario | Ctrl+K | Rodea los nodos elegidos con un recuadro con texto. Al moverlo, se mueven con él. |
| Variable nueva | Ctrl+Mayús+V | Crea una variable. Después, Añadir nodo ofrece leerla y cambiarla. |
| Quitar una variable | sin atajo | Elige una variable del grafo y la quita. |
| Describir lo elegido | Ctrl+I | Dice el nodo elegido con todos sus pines y conexiones o, si no hay ninguno, un resumen del grafo. |
| Recorrer: Nodo siguiente | Flecha derecha (lo resuelve Windows) | Elige el nodo o comentario siguiente, de izquierda a derecha. |
| Recorrer: Nodo anterior | Flecha izquierda (lo resuelve Windows) | Elige el nodo o comentario anterior. |
| Recorrer: Siguiente sin elegirlo | Mayús+Flecha derecha (lo resuelve Windows) | Va al nodo o comentario siguiente y deja la selección como está. |
| Recorrer: Anterior sin elegirlo | Mayús+Flecha izquierda (lo resuelve Windows) | Va al nodo o comentario anterior y deja la selección como está. |
| Recorrer: Añadir o quitar de la selección | Ctrl+Espacio (lo resuelve Windows) | Añade a la selección el nodo o comentario actual o, si ya estaba, lo quita. Es lo mismo que Ctrl y clic. |
| Recorrer: Pin siguiente | Flecha abajo (lo resuelve Windows) | Elige el pin siguiente del nodo: primero las entradas y luego las salidas. |
| Recorrer: Pin anterior | Flecha arriba (lo resuelve Windows) | Elige el pin anterior del nodo. |
| Recorrer: Actuar sobre el pin | Intro (lo resuelve Windows) | Cambia su valor o, si no tiene, empieza un cable. Con un cable a medias, lo termina en ese pin. |
| Recorrer: Ir al otro extremo del cable | Ctrl+G | Va al pin conectado con el elegido. Si hay varios, deja elegir. |
| Recorrer: Cambiar entre árbol, lienzo y texto | Ctrl+T | Pasa del árbol del grafo al lienzo, del lienzo al texto y del texto al árbol. Lo elegido es lo mismo en los tres. |
| Texto y problemas: Ver como texto o volver | Ctrl+Mayús+T | Enseña el grafo como un texto que se puede editar. Si ya se ve, lo aplica y vuelve a la vista de antes. |
| Texto y problemas: Aplicar el texto | Mayús+F7 | Lleva al grafo lo escrito, en un solo paso que se puede deshacer. También se aplica solo al cambiar de vista, al guardar, al comprobar y al probar. |
| Texto y problemas: Descartar lo escrito | sin atajo | Vuelve a poner el texto del grafo tal como está ahora y olvida lo escrito sin aplicar. Con Ctrl+Z en el texto se recupera. |
| Texto y problemas: Problema siguiente | F8 | Va al siguiente error del texto o, si no hay, al siguiente problema de la última comprobación, y lo lee. |
| Texto y problemas: Problema anterior | Mayús+F8 | Va al error del texto anterior o, si no hay, al problema anterior de la última comprobación, y lo lee. |
| Probar y depurar: Probar o continuar | F5 | Empieza a probar el grafo con un actor aparte, sin tocar el nivel. En pausa, continúa. |
| Probar y depurar: Lanzar un evento | Ctrl+F5 | Elige un evento del grafo y lo ejecuta en la prueba. Si no estaba en marcha, la empieza. |
| Probar y depurar: Dar un paso | F10 | En pausa, ejecuta el nodo actual y se detiene en el siguiente. Fuera de una pausa, F10 abre la barra de menús, como en todo Windows. |
| Probar y depurar: Detener la prueba | Mayús+F5 | Termina la prueba. Los puntos de ruptura se conservan. |
| Probar y depurar: Poner o quitar un punto de ruptura | F9 | La prueba se detendrá justo antes de ejecutar el nodo elegido. Si ya lo tenía, lo quita. |
| Probar y depurar: Quitar todos los puntos de ruptura | sin atajo | Quita los de todo el grafo. |
| Mover lo elegido: A la izquierda | Ctrl+Flecha izquierda | Mueve lo elegido un paso de la rejilla. |
| Mover lo elegido: A la derecha | Ctrl+Flecha derecha | Mueve lo elegido un paso de la rejilla. |
| Mover lo elegido: Hacia arriba | Ctrl+Flecha arriba | Mueve lo elegido un paso de la rejilla. |
| Mover lo elegido: Hacia abajo | Ctrl+Flecha abajo | Mueve lo elegido un paso de la rejilla. |
| Ajustar el tamaño del comentario: Ensanchar | Alt+Flecha derecha | Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha. |
| Ajustar el tamaño del comentario: Estrechar | Alt+Flecha izquierda | Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha. |
| Ajustar el tamaño del comentario: Alargar | Alt+Flecha abajo | Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha. |
| Ajustar el tamaño del comentario: Acortar | Alt+Flecha arriba | Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha. |
| Vista: Encuadrar | Ctrl+Inicio | Ajusta la vista a lo elegido o, si no hay nada elegido, a todo el grafo. |
| Vista: Acercar | Ctrl+Más | Agranda lo que se ve en el lienzo. |
| Vista: Alejar | Ctrl+Menos | Hace más pequeño lo que se ve, para que quepa más. |
| Vista: Tamaño normal | Ctrl+0 | Vuelve al 100 %, con la letra al tamaño elegido en Preferencias. |
| Vista: Desplazar a la izquierda | Ctrl+Mayús+Flecha izquierda | Desplaza la vista sin mover los nodos. |
| Vista: Desplazar a la derecha | Ctrl+Mayús+Flecha derecha | Desplaza la vista sin mover los nodos. |
| Vista: Desplazar hacia arriba | Ctrl+Mayús+Flecha arriba | Desplaza la vista sin mover los nodos. |
| Vista: Desplazar hacia abajo | Ctrl+Mayús+Flecha abajo | Desplaza la vista sin mover los nodos. |

##### Interfaz

| Orden | Atajo | Descripción |
|---|---|---|
| Nueva interfaz | sin atajo | Empieza una interfaz de juego vacía. |
| Guardar la interfaz | sin atajo | Guarda la interfaz abierta como recurso. En su panel, también con Ctrl+S. |
| Comprobar | F7 | Busca widgets sin nombre para los lectores de pantalla y eventos mal enlazados, y los enseña en una lista. |
| Añadir widget | Ctrl+E | Elige un tipo de widget y lo añade dentro del panel elegido o, si lo elegido no es un panel, detrás de él. Es lo mismo que arrastrarlo desde la paleta. |
| Duplicar | Ctrl+D | Hace una copia del widget elegido, con lo que contenga y sus eventos. |
| Eliminar | Supr (lo resuelve Windows) | Quita el widget elegido con todo lo que contenga. |
| Cambiar el nombre | F2 (lo resuelve Windows) | Cambia el nombre del widget elegido en el árbol. El texto que ve el jugador se cambia en Detalles. |
| Editar en Detalles | Intro (lo resuelve Windows) | Lleva el foco al panel Detalles, con las propiedades del widget elegido. |
| Describir lo elegido | Ctrl+I | Dice el widget elegido, dónde está, cuánto mide y qué lanza. |
| Probar | F5 | Usa la interfaz en el mismo lienzo como lo haría el jugador, con el teclado o el ratón, y ejecuta su grafo sin tocar el nivel. |
| Detener la prueba | Mayús+F5 | Termina la prueba y vuelve al diseño. También con Esc en el lienzo. |
| Eventos: Enlazar el evento | Ctrl+Intro | Elige qué evento del grafo se lanza al usar el widget elegido, o crea uno nuevo. |
| Eventos: Ir al evento en el grafo | Ctrl+G | Abre el grafo de la interfaz en el nodo del evento que lanza el widget elegido. |
| Eventos: Elegir el grafo | sin atajo | Elige el grafo que atiende los eventos de la interfaz, o crea uno. |
| Recorrer: Widget siguiente | Flecha abajo (lo resuelve Windows) | Elige el widget siguiente en el orden de lectura. |
| Recorrer: Widget anterior | Flecha arriba (lo resuelve Windows) | Elige el widget anterior en el orden de lectura. |
| Recorrer: Panel que lo contiene | Retroceso (lo resuelve Windows) | Elige el panel que contiene al widget elegido. |
| Recorrer: Cambiar entre árbol y lienzo | Ctrl+T | Pasa del árbol de la interfaz al lienzo y al revés. Lo elegido es lo mismo en los dos. |
| Orden y panel: Poner antes | Ctrl+Re Pág | Lo adelanta un puesto dentro de su panel. Es también el orden de lectura y el del tabulador. |
| Orden y panel: Poner después | Ctrl+Av Pág | Lo atrasa un puesto dentro de su panel. Es también el orden de lectura y el del tabulador. |
| Orden y panel: Meter en otro panel | Ctrl+M | Elige en una lista el panel que lo contendrá. Es lo mismo que arrastrarlo dentro. |
| Orden y panel: Sacar de su panel | Ctrl+Mayús+M | Lo pone detrás del panel que lo contiene. |
| Mover: A la izquierda | Ctrl+Flecha izquierda | En un Canvas, mueve el widget elegido 10 unidades. En una caja, cambia su orden. Es lo mismo que arrastrarlo. |
| Mover: A la derecha | Ctrl+Flecha derecha | En un Canvas, mueve el widget elegido 10 unidades. En una caja, cambia su orden. Es lo mismo que arrastrarlo. |
| Mover: Hacia arriba | Ctrl+Flecha arriba | En un Canvas, mueve el widget elegido 10 unidades. En una caja, cambia su orden. Es lo mismo que arrastrarlo. |
| Mover: Hacia abajo | Ctrl+Flecha abajo | En un Canvas, mueve el widget elegido 10 unidades. En una caja, cambia su orden. Es lo mismo que arrastrarlo. |
| Mover: Un poco a la izquierda | Mayús+Flecha izquierda (lo resuelve Windows) | Mueve el widget elegido una unidad. |
| Mover: Un poco a la derecha | Mayús+Flecha derecha (lo resuelve Windows) | Mueve el widget elegido una unidad. |
| Mover: Un poco hacia arriba | Mayús+Flecha arriba (lo resuelve Windows) | Mueve el widget elegido una unidad. |
| Mover: Un poco hacia abajo | Mayús+Flecha abajo (lo resuelve Windows) | Mueve el widget elegido una unidad. |
| Cambiar el tamaño: Ensanchar | Alt+Flecha derecha | Cambia 10 unidades el tamaño del widget elegido. Es lo mismo que arrastrar uno de sus tiradores. |
| Cambiar el tamaño: Estrechar | Alt+Flecha izquierda | Cambia 10 unidades el tamaño del widget elegido. Es lo mismo que arrastrar uno de sus tiradores. |
| Cambiar el tamaño: Alargar | Alt+Flecha abajo | Cambia 10 unidades el tamaño del widget elegido. Es lo mismo que arrastrar uno de sus tiradores. |
| Cambiar el tamaño: Acortar | Alt+Flecha arriba | Cambia 10 unidades el tamaño del widget elegido. Es lo mismo que arrastrar uno de sus tiradores. |
| Pegar a un sitio: Arriba a la izquierda | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: Arriba en el centro | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: Arriba a la derecha | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: A la izquierda, a media altura | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: En el centro | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: A la derecha, a media altura | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: Abajo a la izquierda | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: Abajo en el centro | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Pegar a un sitio: Abajo a la derecha | sin atajo | Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla. |
| Vista: Acercar | Ctrl+Más | Agranda lo que se ve en el lienzo. |
| Vista: Alejar | Ctrl+Menos | Hace más pequeño lo que se ve, para que quepa más. |
| Vista: Ver la pantalla entera | Ctrl+0 | Vuelve a enseñar la pantalla de juego completa. |
| Vista: Desplazar a la izquierda | Ctrl+Mayús+Flecha izquierda | Con la vista ampliada, la desplaza sin mover los widgets. |
| Vista: Desplazar a la derecha | Ctrl+Mayús+Flecha derecha | Con la vista ampliada, la desplaza sin mover los widgets. |
| Vista: Desplazar hacia arriba | Ctrl+Mayús+Flecha arriba | Con la vista ampliada, la desplaza sin mover los widgets. |
| Vista: Desplazar hacia abajo | Ctrl+Mayús+Flecha abajo | Con la vista ampliada, la desplaza sin mover los widgets. |
| Vista: Pantalla de 1280 × 720 | sin atajo | Elige la pantalla de juego que se imita, para ver cómo queda la interfaz en ella. |
| Vista: Pantalla de 1920 × 1080 | sin atajo | Elige la pantalla de juego que se imita, para ver cómo queda la interfaz en ella. |
| Vista: Pantalla de 1024 × 768 | sin atajo | Elige la pantalla de juego que se imita, para ver cómo queda la interfaz en ella. |

##### Animación

| Orden | Atajo | Descripción |
|---|---|---|
| Nueva máquina de estados | sin atajo | Empieza una máquina de estados vacía, con los parámetros del movimiento. |
| Nueva a partir del ejemplo | sin atajo | Empieza con una máquina que ya funciona para el personaje de ejemplo: Reposo, Andar, Correr y Saltar. |
| Guardar la máquina de estados | sin atajo | Guarda la máquina de estados abierta como recurso. En su panel, también con Ctrl+S. |
| Comprobar | F7 | Busca clips y parámetros que faltan y estados a los que no se llega, y los enseña en una lista. |
| Añadir estado | Ctrl+E | Crea un estado: su nombre y el clip que reproduce, o varios mezclados. |
| Añadir transición | Ctrl+J | Crea una transición desde el estado elegido. Es lo mismo que arrastrar desde su conector a otro estado. |
| Añadir aviso | Ctrl+M | Crea un aviso en un momento de un clip, como un paso: suena y ejecuta el evento del grafo que se llame igual. |
| Añadir parámetro | sin atajo | Crea un número o un sí o no que el juego puede cambiar y las condiciones pueden mirar. |
| Elegir la malla con esqueleto | sin atajo | Elige el modelo del que salen los clips que se ofrecen en las listas. |
| Editar lo elegido | Intro (lo resuelve Windows) | Abre los datos del estado, la transición, el aviso o el parámetro elegidos. Es lo mismo que un doble clic. |
| Eliminar | Supr (lo resuelve Windows) | Elimina lo elegido. Un estado se lleva sus transiciones. |
| Empezar por este estado | sin atajo | Hace que el estado elegido sea el inicial. |
| Mirar antes esta transición | Ctrl+Re Pág | Las transiciones de un estado se miran en orden y gana la primera que se cumple. Cambia un puesto la elegida. |
| Mirar después esta transición | Ctrl+Av Pág | Las transiciones de un estado se miran en orden y gana la primera que se cumple. Cambia un puesto la elegida. |
| Describir lo elegido | Ctrl+I | Dice todo sobre lo elegido, con los estados a los que pasa y desde los que se llega. |
| Prueba: Probar | F5 | Pone en marcha la máquina sin tocar el nivel. Se cambian los valores a mano, se oyen los avisos y se dice cada cambio de estado. |
| Prueba: Detener la prueba | Mayús+F5 | Termina la prueba. |
| Prueba: Subir el valor | Alt+Flecha arriba | En la prueba, sube un paso el valor elegido en la lista, o lo pone en sí. En la lista, también con la flecha derecha. |
| Prueba: Bajar el valor | Alt+Flecha abajo | En la prueba, baja un paso el valor elegido en la lista, o lo pone en no. En la lista, también con la flecha izquierda. |
| Prueba: Escribir el valor | sin atajo | En la prueba, pide el valor elegido en la lista; un sí o no lo cambia sin preguntar. |
| Recorrer: Estado siguiente | Flecha derecha (lo resuelve Windows) | Va al estado siguiente o, en una transición, a su destino. |
| Recorrer: Estado anterior | Flecha izquierda (lo resuelve Windows) | Va al estado anterior o, en una transición, a su origen. |
| Recorrer: Transición siguiente | Flecha abajo (lo resuelve Windows) | Va a la transición siguiente de las que salen del estado. |
| Recorrer: Transición anterior | Flecha arriba (lo resuelve Windows) | Va a la transición anterior o, desde la primera, vuelve al estado. |
| Recorrer: Cambiar entre árbol y lienzo | Ctrl+T | Pasa del árbol de la máquina al lienzo y al revés. Lo elegido es lo mismo en los dos. |
| Ajustar el sitio del estado: A la izquierda | Ctrl+Flecha izquierda | Mueve un paso el estado elegido en el lienzo. Es lo mismo que arrastrarlo, y no cambia lo que hace. |
| Ajustar el sitio del estado: A la derecha | Ctrl+Flecha derecha | Mueve un paso el estado elegido en el lienzo. Es lo mismo que arrastrarlo, y no cambia lo que hace. |
| Ajustar el sitio del estado: Hacia arriba | Ctrl+Flecha arriba | Mueve un paso el estado elegido en el lienzo. Es lo mismo que arrastrarlo, y no cambia lo que hace. |
| Ajustar el sitio del estado: Hacia abajo | Ctrl+Flecha abajo | Mueve un paso el estado elegido en el lienzo. Es lo mismo que arrastrarlo, y no cambia lo que hace. |
| Zoom y vista: Ver entera | Ctrl+Inicio | Ajusta la vista para que se vean todos los estados. |
| Zoom y vista: Acercar | Ctrl+Más | Agranda lo que se ve en el lienzo. |
| Zoom y vista: Alejar | Ctrl+Menos | Hace más pequeño lo que se ve, para que quepa más. |
| Zoom y vista: Tamaño normal | Ctrl+0 | Vuelve al 100 %, con la letra al tamaño elegido en Preferencias. |
| Zoom y vista: Desplazar a la izquierda | Ctrl+Mayús+Flecha izquierda | Desplaza la vista sin mover los estados. |
| Zoom y vista: Desplazar a la derecha | Ctrl+Mayús+Flecha derecha | Desplaza la vista sin mover los estados. |
| Zoom y vista: Desplazar hacia arriba | Ctrl+Mayús+Flecha arriba | Desplaza la vista sin mover los estados. |
| Zoom y vista: Desplazar hacia abajo | Ctrl+Mayús+Flecha abajo | Desplaza la vista sin mover los estados. |

##### Efectos

| Orden | Atajo | Descripción |
|---|---|---|
| Nuevo efecto | sin atajo | Empieza un efecto con un emisor sencillo. |
| Nuevo a partir del fuego | sin atajo | Empieza con el fuego de ejemplo: llamas y humo. |
| Nuevo a partir de las chispas | sin atajo | Empieza con las chispas de ejemplo: ráfagas que caen con su estela. |
| Guardar el efecto | sin atajo | Guarda el efecto abierto como recurso. En su panel, también con Ctrl+S. |
| Comprobar | F7 | Dice qué hará que el efecto no se vea o no sea como se ha escrito. También está en su descripción. |
| Añadir emisor | Ctrl+E | Añade otra fuente de partículas, detrás del emisor elegido. |
| Duplicar el emisor | Ctrl+D | Hace una copia del emisor elegido. |
| Eliminar el emisor | Supr (lo resuelve Windows) | Elimina el emisor elegido. |
| Activar o desactivar el emisor | Ctrl+H | Un emisor desactivado no suelta partículas, pero no se pierde. |
| Mover el emisor hacia arriba | Ctrl+Re Pág | Cambia el orden de los emisores en la lista. |
| Mover el emisor hacia abajo | Ctrl+Av Pág | Cambia el orden de los emisores en la lista. |
| Editar las propiedades | Intro (lo resuelve Windows) | Lleva al panel Detalles, con las propiedades del emisor o del módulo elegido. Es lo mismo que un doble clic. |
| Describir lo elegido | Ctrl+I | Cuenta con palabras el efecto, el emisor o el módulo elegido. |
| Decir qué se ve | Ctrl+Mayús+I | Dice cuántas partículas hay ahora en la vista, cuánto ocupan y si está en marcha. |
| Cambiar entre árbol y vista | Ctrl+T | Pasa del árbol de emisores a la vista del efecto y al revés. |
| Reproducción: Reproducir | F5 | Pone en marcha la vista, o la para. En la vista, también con Espacio. |
| Reproducción: Reiniciar | Mayús+F5 | Vuelve al principio del efecto. |
| Reproducción: Avanzar un paso | Alt+Flecha derecha | Para la vista, la adelanta una décima de segundo y dice qué se ve. |
| Reproducción: Más rápido | Alt+Flecha arriba | Cambia la velocidad de la vista: 10, 25, 50 o 100 %. El efecto no cambia. |
| Reproducción: Más lento | Alt+Flecha abajo | Cambia la velocidad de la vista: 10, 25, 50 o 100 %. El efecto no cambia. |
| Reproducción: Ver con animaciones reducidas | sin atajo | Enseña el efecto como lo verá quien juegue con las animaciones reducidas. |
| Vista y cámara: Ver entero | Ctrl+Inicio | Coloca la cámara de frente, a la distancia justa para ver todo el efecto. |
| Vista y cámara: Acercar | Ctrl+Más | Acerca o aleja la cámara. En la vista, también con más, menos o la rueda. |
| Vista y cámara: Alejar | Ctrl+Menos | Acerca o aleja la cámara. En la vista, también con más, menos o la rueda. |
| Vista y cámara: Girar a la izquierda | Ctrl+Mayús+Flecha izquierda | Gira la cámara alrededor del efecto. En la vista, también con las flechas o arrastrando. |
| Vista y cámara: Girar a la derecha | Ctrl+Mayús+Flecha derecha | Gira la cámara alrededor del efecto. En la vista, también con las flechas o arrastrando. |
| Vista y cámara: Subir la cámara | Ctrl+Mayús+Flecha arriba | Gira la cámara alrededor del efecto. En la vista, también con las flechas o arrastrando. |
| Vista y cámara: Bajar la cámara | Ctrl+Mayús+Flecha abajo | Gira la cámara alrededor del efecto. En la vista, también con las flechas o arrastrando. |

##### Cinemática

| Orden | Atajo | Descripción |
|---|---|---|
| Nueva cinemática | sin atajo | Empieza una cinemática vacía de cinco segundos. |
| Guardar la cinemática | sin atajo | Guarda la cinemática abierta como recurso. En su panel, también con Ctrl+S. |
| Comprobar | F7 | Busca actores que faltan, cortes demasiado seguidos, que parpadean, y lo que solo se ve o solo se oye. |
| Duración | sin atajo | Cambia lo que dura la cinemática. |
| Crear cámara en la vista actual | sin atajo | Pone en el nivel una cámara que ve lo mismo que ahora el Viewport, para usarla en los cortes. |
| Pistas: Añadir pista | Ctrl+E | Añade una pista de transformación, cámara, sonido o eventos. |
| Pistas: Cambiar el actor | F2 | Elige otro actor para la pista elegida. Es lo mismo que un doble clic en su nombre. |
| Pistas: Eliminar la pista | Ctrl+Supr | Elimina la pista elegida con todas sus claves. |
| Pistas: Pista activada | Ctrl+M | Una pista desactivada no hace nada, pero no se pierde. |
| Pistas: Mover hacia arriba | Ctrl+Re Pág | Cambia el orden de las pistas en la lista. |
| Pistas: Mover hacia abajo | Ctrl+Av Pág | Cambia el orden de las pistas en la lista. |
| Claves: Añadir clave | Ctrl+K | Añade una clave a la pista elegida en el momento del cursor. Es lo mismo que un doble clic en un sitio vacío. |
| Claves: Clave con la posición actual | Ctrl+J | Guarda en el momento del cursor cómo está ahora el actor en el nivel. Si ya hay una clave, la cambia. |
| Claves: Editar la clave | Intro (lo resuelve Windows) | Abre los datos de la clave del cursor. Es lo mismo que un doble clic en ella. |
| Claves: Duplicar la clave | Ctrl+D | Hace una copia un segundo después, o en el primer sitio libre. |
| Claves: Eliminar la clave | Supr (lo resuelve Windows) | Elimina la clave del cursor. |
| Claves: Un fotograma antes | Ctrl+Flecha izquierda | Cambia de momento la clave del cursor. Si el sitio está ocupado, pasa por encima. Es lo mismo que arrastrarla. |
| Claves: Un fotograma después | Ctrl+Flecha derecha | Cambia de momento la clave del cursor. Si el sitio está ocupado, pasa por encima. Es lo mismo que arrastrarla. |
| Claves: Un segundo antes | Ctrl+Mayús+Flecha izquierda | Cambia de momento la clave del cursor. Si el sitio está ocupado, pasa por encima. Es lo mismo que arrastrarla. |
| Claves: Un segundo después | Ctrl+Mayús+Flecha derecha | Cambia de momento la clave del cursor. Si el sitio está ocupado, pasa por encima. Es lo mismo que arrastrarla. |
| Ir a: Clave anterior | Flecha izquierda (lo resuelve Windows) | Va a la clave anterior de la pista. |
| Ir a: Clave siguiente | Flecha derecha (lo resuelve Windows) | Va a la clave siguiente de la pista. |
| Ir a: Primera clave | Inicio (lo resuelve Windows) | Va a la primera clave de la pista. |
| Ir a: Última clave | Fin (lo resuelve Windows) | Va a la última clave de la pista. |
| Ir a: Pista anterior | Flecha arriba (lo resuelve Windows) | Elige la pista de encima, sin mover el cursor. |
| Ir a: Pista siguiente | Flecha abajo (lo resuelve Windows) | Elige la pista de debajo, sin mover el cursor. |
| Ir a: Un fotograma atrás | Alt+Flecha izquierda | Mueve el cursor de tiempo, haya o no una clave. Es lo mismo que arrastrarlo en la regla. |
| Ir a: Un fotograma adelante | Alt+Flecha derecha | Mueve el cursor de tiempo, haya o no una clave. Es lo mismo que arrastrarlo en la regla. |
| Ir a: Un segundo atrás | Re Pág (lo resuelve Windows) | Mueve el cursor de tiempo, haya o no una clave. Es lo mismo que arrastrarlo en la regla. |
| Ir a: Un segundo adelante | Av Pág (lo resuelve Windows) | Mueve el cursor de tiempo, haya o no una clave. Es lo mismo que arrastrarlo en la regla. |
| Ir a: Principio | Ctrl+Inicio | Lleva el cursor al principio. |
| Ir a: Final | Ctrl+Fin | Lleva el cursor al final. |
| Ir a: Ir a un momento | Ctrl+G | Pide un tiempo en segundos y lleva allí el cursor. |
| Reproducir y ver: Reproducir | F5 | La reproduce en el Viewport desde el cursor, o la detiene. En la línea de tiempo, también con Espacio. |
| Reproducir y ver: Reproducir desde el principio | Mayús+F5 | La reproduce entera en el Viewport. |
| Reproducir y ver: Vista previa en el Viewport | Ctrl+T | Mientras el foco está en el Secuenciador, el Viewport enseña el momento del cursor. Al salir, los actores vuelven a su sitio. |
| Reproducir y ver: Ver entera | Ctrl+0 | Ajusta la línea de tiempo para que quepa todo. |
| Reproducir y ver: Acercar | Ctrl+Más | Acerca o aleja la línea de tiempo alrededor del cursor. Con el ratón, la rueda. |
| Reproducir y ver: Alejar | Ctrl+Menos | Acerca o aleja la línea de tiempo alrededor del cursor. Con el ratón, la rueda. |
| Reproducir y ver: Decir dónde estoy | Ctrl+I | Dice el momento del cursor, la pista y la clave que haya. |
| Reproducir y ver: Contar la cinemática | Ctrl+Mayús+I | Abre un texto con todo lo que pasa, en el orden en que pasa. |

##### Herramientas

| Orden | Atajo | Descripción |
|---|---|---|
| Paleta de comandos | Ctrl+Mayús+P | Busca cualquier orden del editor por su nombre y la ejecuta. |
| Comprobar la accesibilidad del proyecto | Ctrl+F7 | Busca en las interfaces, los controles y los niveles guardados widgets sin nombre, textos con poco contraste, acciones que no se pueden cambiar de tecla, metas que no se oyen y sonidos sin subtítulo, y enseña un informe. |
| Rendimiento: Actualizar las medidas | F5 | Pone al día la tabla, la gráfica y el resumen, y lee el resumen. |
| Rendimiento: Leer el resumen | Ctrl+I | Dice si se llega a 60 fotogramas por segundo y qué ocupa más, con las medidas que se están viendo. |
| Rendimiento: Pausar las medidas | Ctrl+E | Deja de medir, para mirar con calma lo último, o vuelve a medir. |
| Rendimiento: Empezar de cero | Mayús+F5 | Olvida lo medido hasta ahora. |
| Rendimiento: Copiar el informe | Ctrl+Mayús+I | Copia el resumen y la tabla al portapapeles, como texto. |
| Rendimiento: Tabla por sistema | sin atajo | Las filas, en el orden del fotograma: primero la CPU y luego la GPU. |
| Rendimiento: Tabla por media | sin atajo | Las filas, de la que más tarda de media a la que menos. |
| Rendimiento: Tabla por máximo | sin atajo | Las filas, de la que más ha llegado a tardar a la que menos: así se buscan los tirones. |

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
- **Daltonismo** (Ctrl+Mayús+K cicla desde 06C; antes Ctrl+Mayús+D; órdenes directas por tipo): protanopía, deuteranopía y tritanopía, en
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

### Etapa 05B — Framework II: componentes, delegados, temporizadores y etiquetas
Etapa sin interfaz: no añade controles, órdenes ni anuncios. Lo que sí afecta a la accesibilidad:
- **Metadatos de accesibilidad por clase**: `FARO_ACCESSIBILITY(NombreLegible, Descripción)` da a cada tipo
  reflejado un nombre que se lee bien en voz alta («brazo de cámara», no `USpringArmComponent`) y una
  descripción breve (`UStruct::GetDisplayName/GetDescription/HasAccessibilityMetadata`). Lo tienen todas las
  clases del motor (`UObject`, `AActor`, `ULevel`, `UWorld`, los seis componentes y las etiquetas); una prueba
  lo exige. No se heredan: una clase sin metadatos no se describe con el texto de su base. Traducidos en
  `es.json`/`en.json` (espacio `Tipos`); los tooltips de las propiedades nuevas en `Componente` y `Etiquetas`.
- **Brazo de cámara y «reducir animaciones»**: el retardo de cámara es movimiento no pedido que puede marear.
  `USpringArmComponent::SetReduceMotion(true)` (el anfitrión lo toma de `FSystemSettings::ShouldReduceMotion`)
  desactiva el retardo de posición y de rotación: la cámara va pegada al instante.
- **Una sola clase de luz con tipo**: `ULightComponent` con `LightType` (direccional, puntual, foco) en vez de
  tres clases: en el editor se cambia en una lista sin borrar el componente, y se lee «luz, tipo foco».
  Nombres legibles de tipos de luz y de reglas de enganche (`GetLightTypeDisplayName`,
  `GetAttachmentRuleDisplayName`).
- **Errores que se entienden**: enganches imposibles («No se puede enganchar Raiz a Punta: Punta ya cuelga de
  Raiz y se formaría un ciclo.»), delegados dinámicos mal enlazados («el parámetro 1 espera número entero y el
  delegado envía número decimal») y etiquetas no registradas o mal escritas se registran con frases completas.
- **Etiquetas con nombre y descripción**: `FGameplayTagsManager` guarda para cada etiqueta un nombre legible
  y una descripción (también desde JSON) para que el editor las lea en voz alta en vez de «Dano.Fuego».
- **Sin interfaz todavía**: `GatherWorldRenderScene` deja preparada la información para anunciar desde qué
  cámara se ve («Jugador») y qué malla es cada una (actor y componente).

### Etapa 05C — Framework III: GameMode, Pawn, Character y controlador
Primera etapa con juego interactivo (nivel de prueba del Runtime). Qué se hizo para que se juegue igual con
teclado, ratón, mando o lector de pantalla:
- **Tres formas completas de jugar**:
  - Teclado: WASD mueve, las flechas giran e inclinan la cámara, Espacio salta, C se agacha y R centra la cámara.
  - Ratón: mover el ratón mira, mantener el botón izquierdo avanza hacia donde mira la cámara (se llega a
    cualquier dirección girando), el derecho salta y el central agacha. Leer el estado, centrar la cámara,
    pausar y desactivar «mirar con el ratón» están en el menú de la ventana (clic en el icono).
  - Mando: la palanca izquierda mueve y la derecha gira; A salta, B agacha y RB centra la cámara. Start
    abre el menú de pausa (12A) y LB lee el estado, así que quien juega solo con mando también puede pausar y orientarse.
  Sin teclas modificadoras solas: Control y Mayúsculas son de los lectores de pantalla.
- **Mirar y Girar separados**: el ratón da un desplazamiento y la palanca o las flechas una velocidad
  (`LookYawRate`, `LookPitchRate`). Así ninguno cambia de sensibilidad con los FPS. Sensibilidad, velocidades,
  invertir Y e inclinación por defecto son propiedades de `APlayerController`, preparadas para la pantalla de opciones (12D).
- **Mantener → conmutar** (de 02B) funciona con Agacharse, porque el controlador lee el estado de la acción.
  Pausar o remapear no cambia el estado del personaje: un agachado conmutado se conserva, sin anuncios
  inesperados al reanudar. Un botón que se mantiene durante la pausa no salta al volver: hay que soltarlo.
- **Mirar con el ratón desactivable y con zona muerta**: el ratón gira la vista siempre que se mueve, también
  de camino al menú. Se apaga desde el menú de la ventana (se anuncia) y los temblores pequeños se filtran
  (`MouseLookDeadZone`).
- **Jugar sin ver la pantalla**: se anuncian agacharse y levantarse, el borde del nivel (con señal de aviso),
  centrar la cámara y llegar junto a una baliza (con señal de éxito). F7, o el menú de la ventana, lee el
  estado: posición en metros, si el personaje está quieto, andando, en el aire o agachado, y la baliza más
  cercana con su distancia y su dirección **relativa a la cámara** («delante a la izquierda»). Es lo que
  significa «delante» al pulsar W. La franja muestra ese texto en vivo. La descripción UIA solo lleva lo que
  cambia por eventos (agachado o de pie, junto a qué baliza), para que nunca quede desfasada ni cambie sin
  parar. Los avisos de borde y baliza se espacian (como mucho uno cada 2 s). Las frases se traducen enteras,
  con marcadores, y los decimales usan el separador del idioma («10,5 m»).
- **HUD como texto**: `AHUD::BuildLines` es la fuente de verdad del HUD. Se dibuja, se lee y se describe por UIA.
- **Pausa total**: F5 pausa el juego, no solo las animaciones.
- **Reducir animaciones**: el Runtime pasa la preferencia del sistema al brazo de cámara en cada fotograma,
  así que la cámara sigue al personaje sin retardo. Lo pendiente de 05B ya está hecho.
- **Nunca solo color**: el personaje es un faro de 1,8 m que se mueve y las balizas son faros de 2,75 m.
  Agachado, la malla se aplasta; además lo dicen el HUD y el anuncio.
- **Nombres legibles**: todas las clases nuevas tienen `FARO_ACCESSIBILITY` («controlador de jugador»,
  «movimiento de personaje»…) y sus propiedades tienen tooltips, en `es.json` y `en.json`.

### Etapa 06A — Viewport I: ratón, gizmos y cámara
Primera edición de la escena. Todo lo que hace el ratón es también una orden del registro; la edición
completa solo con teclado (mover un actor con flechas, elegir eje sin ratón) es de 06B.
- **Órdenes para todo**: Editar > Seleccionar todo (Ctrl+A), Quitar la selección (Esc), Eliminar (Supr),
  Editar > Transformar > Mover / Rotar / Escalar (W, E, R), Ejes locales (L), Ajuste a rejilla (G); Actores >
  Crear actor con malla (Insertar) y Encuadrar la selección (F). Seleccionar actor siguiente / anterior (N,
  Mayús+N) elige un actor concreto sin ratón. Ver > Cámara añade Desplazar (Ctrl+flechas) y Mirar
  (Mayús+flechas), equivalentes al botón central y al derecho. Los atajos de una letra solo valen con el foco
  en la vista (contexto «Viewport») y se pueden reasignar; en los demás paneles Esc sigue volviendo al viewport.
  Están en el menú, en la paleta y en un **menú contextual propio** del viewport (clic derecho sin mover,
  Mayús+F10 o tecla Aplicación).
- **Ratón como en Unreal**: clic, Ctrl+clic y recuadro seleccionan; las asas del gizmo transforman; botón
  derecho mantenido + W, A, S, D, Q, E vuela; Alt + izquierdo orbita, el central desplaza, Alt + derecho y la
  rueda acercan. Mientras dura un gesto las teclas son de la vista (no disparan atajos) y **Esc lo cancela**: un
  gizmo devuelve los actores a su sitio (se anuncia). Soltar Alt tras un gesto no abre la barra de menús.
- **Revisión a11y (06A)**: borrar varios actores pide confirmación (Cancelar por defecto, Esc cancela)
  mientras no haya deshacer; un clic con temblor (hasta 8 px a 100 %) sigue siendo clic y un recuadro vacío no
  borra la selección; la selección solo se anuncia si cambió; tolerancia de agarre de 24 px de diámetro.
- **Nunca solo color**: cada eje lleva su letra (X, Y, Z) dibujada junto a la punta o al anillo; con alto
  contraste las asas usan el color de texto del sistema. Además, cada asa tiene forma propia (flecha para mover, anillo para rotar, cubo para escalar,
  cuadrado o cubo central) y un contorno que la separa de cualquier fondo. El asa bajo el puntero engorda, cambia
  el cursor y su nombre sale en la barra de estado («Flecha: mover en el eje X (rojo)»). La selección se marca
  con la caja de cada actor; la del principal (donde está el gizmo) es más gruesa. El recuadro tiene borde y
  relleno tenue.
- **Grosor y contraste**: asas y cajas usan el grosor de líneas de Ver > Modos visuales (mínimo 3 px a 100 %) y
  la escala del monitor. Con alto contraste, contorno en el color de fondo y resalte en el color de selección
  del sistema. La superposición se dibuja antes del post-proceso, así que el filtro de daltonismo también la corrige.
- **Selección por lo que se ve**: el búfer de identificadores selecciona exactamente lo visible bajo el puntero
  (con unos píxeles de margen si se falla por poco). Ctrl+clic en el vacío no borra la selección.
- **Anuncios al terminar, no durante**: al cambiar la selección («Seleccionado Faro_2. En X 0, Y 300, Z 0
  centímetros.»), al soltar un gizmo (posición, ángulo o escala resultante), al crear o eliminar (con aviso de
  que aún no hay deshacer), al cambiar de modo («Gizmo de rotar, con los ejes del mundo, con ajuste a rejilla.»)
  y al soltar un gesto de cámara. Durante el arrastre el valor va solo a la barra de estado. La descripción UIA
  del viewport incluye nivel, selección, estado del gizmo y cámara.
- **Con lector de pantalla**: el viewport es un elemento UIA cuya descripción (Leer: I) dice nivel, actores
  seleccionados con posición en centímetros, gizmo, espacio, rejilla y cámara. Cada orden anuncia su resultado
  una vez; las órdenes no aplicables están desactivadas y no hablan. El diálogo de confirmación es un
  `MessageBox` estándar, leído por cualquier lector.
- **Sin movimiento propio**: con el mundo del editor la escena ya no gira; nada se anima sin que el usuario lo pida.

### Etapa 06B — Viewport II: selección y transformación por teclado
La escena se edita entera sin ratón. Todo son Comandos del registro (menú, atajo reasignable y paleta), en el
contexto «Viewport»: con el foco en otro panel las teclas siguen siendo de ese panel.
- **Elegir actor**: Tab y Mayús+Tab recorren los actores por distancia a la cámara o por nombre (orden natural:
  Faro_2 antes que Faro_10), a elegir en Preferencias. Se anuncia la selección y la posición («Seleccionado
  Faro_2. En X 0, Y 300, Z 0 centímetros. (2 de 3)»). **Sin trampa de foco**: tras el último (o antes del
  primero) el foco sale al control siguiente de la ventana, como en una lista de Windows; al volver a entrar se
  empieza por el primero. Las órdenes de Tab están siempre habilitadas, también si Direct3D no arrancó. Ctrl+F
  abre **Buscar actor**: cuadro de búsqueda y lista filtrada (como la paleta), número de resultados en una
  etiqueta y anunciado con retraso, flechas sin salir del cuadro, Intro selecciona, Esc cancela.
- **Mover, girar y escalar con flechas**: arriba/abajo = eje X, derecha/izquierda = eje Y, Re Pág/Av Pág = eje Z;
  con el gizmo de rotar giran alrededor de ese eje y con el de escalar cambian la escala de ese eje. Ctrl da un
  paso fino (la décima parte). Los pasos (1–100 cm, 1–90°, 1–100 %) están en Preferencias. Los ejes son los del
  gizmo (mundo o actor), así lo que se oye y lo que se ve coinciden. Cada paso se anuncia con el valor final
  («Faro_3 movido a X 150, Y 0, Z 50 centímetros.»); mantener la tecla interrumpe el anuncio anterior.
  Sin nada seleccionado, las flechas mueven la cámara como antes.
- **Transformación exacta** (Ctrl+T): nueve cuadros con etiqueta visible y letra de acceso (Alt+X, Alt+Y…), la
  unidad escrita a su derecha y en el nombre accesible («Posición X, en centímetros»). Coma o punto decimal. Un
  valor no numérico o una escala ≤ 0 no cierra el diálogo: se anuncia cuál, suena el aviso y el foco vuelve a ese
  cuadro con el texto marcado. Con varios seleccionados, el título dice que solo cambia el principal.
- **Cámara con teclado**: Alt+flechas orbitan **alrededor de la selección**, Alt+Re Pág/Av Pág acercan y alejan,
  Ctrl+Mayús+flechas desplazan, Mayús+flechas miran. Alt+1..7: perspectiva, superior, frontal, lateral derecha,
  inferior, trasera y lateral izquierda (se anuncia cuál). Soltar Alt tras estos atajos no abre la barra de menús.
- **Duplicar, agrupar y apoyar**: Ctrl+D duplica (copias desplazadas un paso, seleccionadas); Ctrl+G agrupa y
  Ctrl+Mayús+G desagrupa (elegir un actor del grupo, con ratón, Tab, N o búsqueda, selecciona el grupo entero);
  Fin apoya en el suelo y Mayús+Fin en la superficie del actor de debajo. Todo se anuncia con el resultado.
- **Preferencias**: el diálogo gana cuatro cuadros combinados etiquetados (orden de Tab y los tres pasos), con
  ayuda F1.

### Etapa 06C — Viewport III: UIA de la escena, descripciones y audio
- La superficie del viewport es un fragmento raíz UIA (`FAccessibleScene`): un hijo por actor (elemento de lista,
  tipo localizado «actor», ayuda con dirección y posición, rectángulo en pantalla, posición en el conjunto), en el
  orden estable del nivel. Patrón Selection en la vista y SelectionItem en cada actor: el lector puede seleccionar.
- Ctrl+Mayús+D describe la escena y Ctrl+Mayús+I la selección (importancia esencial). Direcciones en orden fijo:
  delante/detrás, derecha/izquierda, encima/debajo («3 metros a la izquierda y 1 por encima»).
- Al mover o crear se anuncia «Se solapa con…» / «Ya no se solapa…» (texto siempre).
- Sonidos opcionales (Ver > Sonidos del viewport y Preferencias, apagados de serie, requieren Sonidos de interfaz):
  tono al saltar de rejilla, aviso grave de solape y tono espacial (paneo, tono y volumen) al cambiar la selección.
- La vista es una lista UIA con tipo localizado «escena 3D»: el lector dice «elemento 2 de 5» y «seleccionado».
  El AutomationId de cada actor es `Faro.Actor.<n>`, estable aunque se renombre.
- Proveedores con `ProviderOptions_UseComThreading`: UIA los llama en el hilo de la UI (STA), el que edita la escena.
- Tras cada orden se lanzan eventos de propiedad por actor (seleccionado, ayuda con la nueva posición) y de
  selección y estructura; nunca en cada fotograma de un arrastre. Los datos se guardan en caché 250 ms.
- Ctrl+Mayús+D/I sin nivel cargado no callan: dicen que no hay actores que describir.
- Daltonismo pasa de Ctrl+Mayús+D a Ctrl+Mayús+K.
- Prueba automática con un cliente IUIAutomation real (lista, tipo, posición en el conjunto, Select y patrón
  Selection); pendiente la prueba manual con NVDA/JAWS/Narrador.
- Limitaciones: ids UIA por puntero (un actor nuevo en la dirección de uno borrado antes de sincronizar heredaría
  su id); tono de solape grave (196 Hz) poco
  audible en portátiles; plurales fijos («1 seleccionados»); la ayuda del viewport escribe los atajos a mano;
  no se comprobó si la hija «Imagen de la escena» sigue en el árbol UIA.

### Etapa 07A — Detalles I: propiedades editables
- El panel se genera por reflexión: cada propiedad de un actor y de sus componentes tiene su campo, con nombre, unidad,
  límites y paso tomados de los metadatos. Son controles nativos: cuadro de edición (números, textos, colores, archivos),
  casilla y cuadro combinado. Las estructuras se reparten en campos («Ubicación X», «Rotación, guiñada»).
- El lector oye «Ubicación X, cuadro de edición, 150 centímetros»: el nombre es el accesible, la unidad va en el valor y
  el rol lo pone el lector. F1 da además límites, paso y, si está modificada, el valor de serie.
- Cada categoría es una cabecera plegable (`FAccessibleExpander`): botón UIA con ExpandCollapse e Invoke y nivel de
  encabezado 2. Intro, Espacio o clic la cambian; derecha despliega, izquierda pliega, arriba y abajo van de una a otra.
- En un campo: Intro aplica, Esc descarta lo escrito (sin cambios, Esc vuelve al viewport) y salir también aplica. Un valor
  no válido se anuncia y no atrapa el foco: al salir vuelve el anterior. Si se ajusta a un límite, se dice.
- Números: flechas arriba y abajo, un paso (Ctrl, la décima parte); Re Pág y Av Pág, diez. Con ratón, los botones de subir
  y bajar. La rueda solo desplaza el panel: nunca cambia un valor.
- Las propiedades modificadas llevan un asterisco (no solo color). Búsqueda sin tildes ni mayúsculas y «Solo modificadas»;
  el número de resultados se anuncia al dejar de escribir. La fila con el foco nunca se oculta al filtrar.
- Color: hexadecimal en el propio panel y diálogo con colores por nombre, tono, saturación y brillo, canales y opacidad;
  el resultado siempre va también en palabras («naranja, #FF8000»). Archivos: diálogo con búsqueda, como Buscar actor.
- Foco de 3 px o más (Preferencias) alrededor del campo y el panel se desplaza solo para mostrarlo. Si algún nombre no cabe
  junto a su campo, las etiquetas pasan encima: lo que se cortaría es el final, que distingue X de Y.
- Ningún filtro ni plegado oculta el control con el foco: pasa antes a la cabecera o al cuadro de búsqueda.
- El menú contextual es el mismo en todas las filas e incluye cortar, copiar y pegar. Con varios actores seleccionados se
  anuncia al llegar al panel que solo se edita el principal.
- Comprobado con un cliente IUIAutomation real sobre el editor: ningún control sin nombre, foco, edición, errores,
  plegado, filtros y los dos diálogos. Pendiente la prueba manual con NVDA, JAWS y Narrador.

### Etapa 07B — Deshacer y rehacer
- **Qué se puede deshacer**: todo lo que cambia el nivel desde el viewport (gizmo, flechas, transformación exacta,
  crear, duplicar, eliminar, agrupar, desagrupar, apoyar) y cualquier campo de Detalles. Mantener una flecha o un botón de
  subir y bajar es un solo cambio; un arrastre, también. Cancelar un arrastre con Esc no deja rastro.
- **Anuncios**: «Deshacer: Mover Faro_3», «Rehacer: Eliminar 5 actores», siempre (importancia esencial); con verbosidad
  detallada se añade lo que queda seleccionado. Sin nada que deshacer se dice «No hay nada que deshacer.». El menú Editar
  nombra el cambio en la propia orden; los botones de la barra salen desactivados si no hay nada.
- **La selección vuelve** con cada paso, para seguir trabajando donde se estaba. Seleccionar no crea pasos.
- **Ctrl+Z en un campo**: si hay algo escrito sin aplicar, deshace el texto; si no, el último cambio del nivel. En los
  cuadros de solo lectura, siempre el nivel. El valor que cambia al deshacer queda seleccionado para sustituirlo.
- **Panel Historial** (Ctrl+6; pestaña junto al World Outliner): lista nativa con el estado escrito en cada línea
  («aplicado», «actual», «deshecho»), nunca solo con color. Las flechas solo la recorren; Intro, doble clic, «Ir a este
  punto» o el menú contextual llevan el nivel a ese punto. Un botón con el foco no se
  desactiva hasta que el foco sale de él: si ya no puede hacer nada, al pulsarlo dice por qué.
- **Eliminar ya no pide confirmación**: se puede deshacer, y el anuncio lo dice.

### Etapa 07C — World Outliner y edición múltiple
- **Árbol nativo** (Ctrl+2): nivel, carpetas y actores, con lo que cuelga de cada actor debajo de él. El estado va escrito en
  el propio elemento: «Faro_1 (oculto, bloqueado)», «oculto con su padre», «cortado», «carpeta vacía»; nunca solo con
  color o con un icono.
- **Selección múltiple sin trampas**: el árbol de Windows solo sabe elegir uno; el panel marca cada elemento elegido con el
  estado de selección que leen UIA y MSAA. Mayús amplía, Ctrl mueve el foco sin cambiar nada y Ctrl+Espacio o Ctrl+clic
  añaden o quitan, y se dice cuántos quedan («Faro_3 añadido a la selección. 3 seleccionados.»). La selección es la del
  viewport, en los dos sentidos, sin anunciarla dos veces.
- **Todo con teclado y todo con ratón**: renombrar (F2 o clic lento), cortar y pegar o arrastrar y soltar, carpeta nueva,
  sacar a la raíz, ocultar, bloquear y eliminar están en el menú Editar > World Outliner, en el menú Actores, en el menú
  contextual del árbol (Mayús+F10, tecla Aplicación o clic derecho, que elige antes lo pulsado) y en la paleta.
- **Arrastrar**: el destino se resalta y la barra de estado dice «Soltar en Faro_3.» o por qué no se puede; el cursor también
  lo indica. Junto al borde el árbol se desplaza y una rama plegada se despliega al detenerse encima. Esc, el botón derecho o
  perder la captura cancelan sin cambiar nada.
- **Renombrar**: el cuadro de edición trae solo el nombre (sin los estados), se llama «Nombre de Faro_1» y tiene ayuda.
  No se admiten dos actores con el mismo nombre ni carpetas con barra; se dice por qué y el nombre sigue siendo el de antes.
- **Ocultar y bloquear**: los ocultos no se dibujan ni se pueden elegir en la vista, ni salen en sus descripciones habladas;
  siguen en el árbol. Los bloqueados se pueden elegir, pero no mover, editar ni eliminar: el gizmo desaparece y cada intento
  dice qué actor lo impide y cómo desbloquearlo. Detalles los muestra de solo lectura.
- **Detalles con varios actores**: el título dice «Se editan 3 actores a la vez» (y se anuncia al llegar al panel); un campo
  que difiere muestra «Valores múltiples», y las casillas un tercer estado indeterminado. Lo que se escribe se aplica a todos
  en un solo paso de deshacer; si un actor cuelga de otro también elegido, no se mueve dos veces.
- **Deshacer**: cada operación del árbol es un paso con nombre («Mover Faro_1 a Faro_3», «Renombrar Faro_1 como Torre»),
  incluidas las carpetas. Al eliminar un actor, lo que colgaba de él se queda donde estaba.

### Etapa 08A — Importar y reimportar assets
- **Órdenes**: Archivo > Importar (Ctrl+Mayús+O), Reimportar (Ctrl+Mayús+U), Reimportar modificados (Ctrl+Mayús+J) y
  Reimportar automáticamente (casilla). Las que necesitan un asset dicen por qué no están disponibles si no hay ninguno.
- **Elegir archivos**: el diálogo de Windows, que ya conocen los lectores y admite varios archivos a la vez.
- **Opciones de importación**: solo salen las del tipo elegido. Carpeta y escala son listas en las que también se puede
  escribir (ratón o teclado, a elección); cada campo tiene nombre, letra de acceso y ayuda en F1. Un valor no válido no cierra
  el diálogo: se anuncia con señal de error, queda escrito arriba y el foco vuelve al campo con el texto marcado.
- **Resultado**: siempre en texto, en la barra de estado y anunciado con cualquier verbosidad cuando el foco ya ha vuelto: qué se importó, cuántos materiales y texturas, y el
  primer error o aviso; la lista completa queda en el Output Log. Los errores suenan distinto que los avisos y los aciertos.
- **Cambios de otros programas**: al guardar un archivo de origen, el editor lo reimporta y lo dice sin mover el foco. Si está
  en segundo plano o minimizado, lo dice al volver a él, todo junto. No interrumpe un arrastre. Con la reimportación automática desactivada solo avisa.
- **Importaciones largas** (4 archivos o 4 MB): bloquean la ventana, y se avisa antes de empezar. Sin progreso ni cancelar aún.
- **Foco**: marco del grosor elegido en Preferencias alrededor del control, también en combos, casillas y botones.
- **Al arrancar** se anuncian los assets con la cabecera dañada, con identificador repetido o con dependencias que no existen.
- **`.fasset.json`**: texto con sangría y los datos al final, para revisarlo o compararlo con un lector de pantalla.

### Etapa 08B — Content Browser y cocinado
- **Panel** (Ctrl+4): por orden de Tab, árbol de carpetas y colecciones, búsqueda, tipo de recurso y lista. El nombre de la lista dice
  qué muestra y cuántos elementos hay («Recursos de Casas: 3 elementos»); vacía, el marco de foco la rodea entera. Las órdenes actúan sobre el árbol o sobre la lista,
  según cuál tuvo el foco por última vez.
- **Lista y cuadrícula** (Ctrl+Mayús+V): el mismo ListView nativo. En la cuadrícula cada miniatura lleva debajo el nombre y el tipo en
  texto; en la lista, columnas de tipo, tamaño, estado y, al buscar o en una colección, carpeta. El estado dice qué falta con palabras.
- **Colocar en el nivel** (Ctrl+Intro, o arrastrar a la vista 3D): crea el actor delante de la cámara o donde se suelta, y se
  anuncia con su nombre y posición. Es un paso de deshacer.
- **Cambiar el nombre** (F2) edita en la propia lista o en el árbol. **Mover** (Ctrl+Mayús+M) abre un diálogo; con el ratón
  también se arrastra a una carpeta. Los actores y los recursos que lo usan lo siguen encontrando.
- **Eliminar** (Supr): antes dice cuántas referencias se rompen y cuáles; el botón de serie es Cancelar. Si son varios, los nombra. Va a la Papelera de
  reciclaje; Deshacer no lo recupera. Al terminar repite qué ha quedado roto: «La malla Torre usa Muestra_Cubierta».
- **Buscar referencias** (Alt+Mayús+R): texto que se recorre con el lector, con quién lo usa (también actores del nivel) y qué usa.
- **Colecciones** (Ctrl+Mayús+L): listas de recursos que no mueven ni copian nada; están al final del árbol.
- **Arrastre**: la barra de estado dice qué pasará al soltar («Soltar para mover a Juego»); el destino lleva un marco sin relleno,
  distinto de lo elegido. Esc lo cancela y las demás teclas esperan. Todo lo que hace tiene su orden.
- **Cocinar** (Ctrl+Mayús+E, o `Editor.exe --cocinar <carpeta>`, con el resultado en texto y código de salida 0 o 1).
  `Runtime.exe --contenido <carpeta> [--malla /Game/X]` lo carga y dice en el registro lo que falta.

### Etapa 09A — Física I: formas y colisiones (sin interfaz)
Etapa sin interfaz: no añade controles, atajos ni anuncios. Lo que sí afecta a la accesibilidad:
- Las consultas dan distancia, punto y normal del impacto, y `RaycastAll`/`SweepAll` los ordenan del más cercano al más lejano: es la
  información que necesitará el sonar de la etapa 09C para describir el entorno sin verlo.
- Los resultados salen siempre en el mismo orden para el mismo estado, así que lo anunciado a partir de ellos no variará sin motivo.

### Etapa 09C — Física III: personaje, colisiones visibles y sonar
- **Contornos de colisión** (Ctrl+Mayús+X, visibles de serie): el trazo dice qué le pasa al jugador, no el color. Continuo, lo bloquea; a
  rayas, lo detecta; con puntos, no le afecta. Con alto contraste usan el color de texto del sistema.
- **La misma información con palabras**: «Caja de colisión, 100 por 100 por 50 centímetros, bloquea al jugador». Se dice al añadirla, en la
  descripción de la selección (Ctrl+Mayús+I) y en la ayuda UIA de cada actor. Las medidas son las reales, con la escala aplicada.
- **Actores > Colisión** (también en los menús contextuales del viewport y del World Outliner y en la paleta): añadir caja, esfera o cápsula del
  tamaño de la malla, o quitarlas (menos la que sea la pieza principal del actor). Actúa sobre toda la selección y se deshace. Si los contornos están ocultos, el anuncio lo dice.
- **Sonar** (`USonarComponent`, para cualquier juego): distingue pared, escalón, rampa, desnivel, personaje y objeto móvil, con distancia y
  dirección. En el Runtime, F8, la cruceta arriba o el menú de la ventana: «Delante, pared a 2,5 metros. A la derecha, escalón de 18
  centímetros a 1 metro. Libre: a la izquierda.» «Delante» es hacia donde mira la cámara. Funciona también en pausa.
- **Choques y zonas en el Runtime**: al chocar se dice con qué («Choque: escalera.»), con señal de aviso y como mucho cada 2 segundos. Entrar
  y salir de la zona de descanso se anuncia con señales distintas, y F7 y la descripción de la ventana dicen si se está dentro. El último aviso
  se ve también arriba en la franja, para quien no usa lector. Los choques no sustituyen a la respuesta de F7 o F8. El personaje sube solo los escalones de hasta 45 centímetros, sin pedir un salto.
- Para otros juegos: `OnHitWall` avisa una vez por choque y `OnStandUpBlocked`, cuando no cabe de pie.

### Etapa 10 — Audio
- **Nada solo por sonido**: escuchar dice qué suena («Suena PasoA.») y al pararlo, «Parado.»; un sonido que no se puede oír explica por qué.
- **Describir un sonido** (Ctrl+I en el Content Browser): duración, canales, frecuencia y pico; de un Sound Cue, qué hará al sonar («Suena
  uno al azar entre 2: PasoA; PasoB»). También se dice con palabras cada sonido de un actor y hasta dónde se oye.
- **Espacio** en la lista del Content Browser escucha o para, solo si lo elegido es un sonido o un cue; si se está escribiendo para buscar por nombre, el
  espacio forma parte del nombre. Intro escucha un sonido y abre un cue. Con ratón: menús contextuales, menú Editar y doble clic.
- **Volumen de los sonidos** (Ctrl+Mayús+Coma, Editar > Volumen y botón «Volumen…» de Preferencias): un deslizador y una casilla Silenciar por grupo
  (General, Música, Efectos, Voz, Interfaz y Accesibilidad). Se oye al moverlos; Cancelar lo deja como estaba. **Accesibilidad es un grupo aparte**
  para bajar la música sin perder balizas ni avisos.
- **Editor de Sound Cues**: árbol y campos, no un grafo de nodos: se maneja entero con teclado. En el árbol, Supr quita, Alt+Arriba y Alt+Abajo
  mueven y Espacio escucha; todo tiene botón. Una frase describe el cue entero y cambia con cada edición; se llega a ella con Tab.
- **Texto grande**: los diálogos nuevos que no caben en la pantalla tienen barra de desplazamiento y siguen al foco.
- **Actores > Sonido** (y menús contextuales): añadir sonido o baliza, escuchar y quitar. Actúa sobre toda la selección y se deshace.
- **Balizas** (`UAudioBeaconComponent`): sonido periódico para orientarse sin ver; cada una con su tono y, si se quiere, más seguido al acercarse.
- **Runtime**: las cuatro balizas suenan con tonos distintos y hay música. F9 y Mayús+F9 eligen el grupo de volumen, + y − lo cambian de cinco en cinco
  y Ctrl+F9 lo silencia; las cuatro órdenes están también en el menú de la ventana. El cambio se anuncia, se oye y se ve en la franja. F5 (pausa)
  calla la partida, no los avisos.
- Los volúmenes se conservan entre sesiones y el editor y el Runtime comparten el archivo (`Saved/Config/Audio.json`, uno por configuración de compilación).
- Limitaciones de severidad baja (revisión a11y): el editor de cues no avisa al descartar cambios con Esc ni muestra dentro si está sonando; el selector no
  distingue un sonido de un cue ni deja escucharlo antes; Espacio e Intro no salen en la lista de atajos; los diálogos nuevos no se reajustan si cambia
  el PPP o el contraste con ellos abiertos; el diálogo de volumen no dice que falta salida de audio; + y − no se pueden reasignar en el Runtime.
- Limitaciones: con auriculares la derecha y la izquierda se distinguen bien, delante y detrás se parecen (girar lo aclara) y la altura no se
  distingue: no es una HRTF medida. El modo «Mono» de Windows anula la dirección: ahí queda el sonar (F8), que lo dice con palabras.

### Etapa 11A — Código C++ del juego y recarga en caliente
- **Menú Código**: Compilar y recargar (**Ctrl+Alt+F11**), Cancelar la compilación, Error siguiente (**F8**), Error anterior (**Mayús+F8**), Crear módulo
  de juego y Abrir en Visual Studio. Una orden no disponible dice por qué. **Actores > Añadir actor de juego** elige la clase en una lista con su
  nombre legible y el interno.
- **Compilar no bloquea**: se anuncia al empezar y al terminar, y mientras tanto se sigue trabajando. Si se está en otro programa, el resultado se dice al volver.
- **Resultado con palabras y con sonido**: «Código de MiJuego cargado en 5 segundos. Clases: 1. Actores del nivel actualizados: 2.», o cuántos errores hay
  y cuál es el primero. Se avisa también si se ha vaciado el historial de deshacer.
- **Errores legibles**: «Source\Faro.cpp, línea 12, columna 5: 'x': identificador no declarado (C2065)», sin el proyecto, y sin la ruta completa si el
  archivo es del juego. Un aviso tratado como error dice cuál es el aviso. De un mensaje muy largo se dice el principio; entero está en el registro.
- **F8** muestra el Output Log, elige la línea entera (Ctrl+C la copia), lleva allí el foco y dice «Error 2 de 5.»; la línea la lee
  el lector. Con el foco ya en el registro, o si se ha limpiado, el anuncio dice también el error. Al dar la vuelta avisa: «Desde el principio.», y si
  tiene que quitar el filtro, también lo dice.
- **Detalles** conserva el foco en la misma propiedad o categoría al recargar, también con otro programa delante. Lo que se está escribiendo no se aplica
  a medias: sigue en el campo. La selección y los grupos tampoco se pierden.
- Al abrir el editor el código se carga solo; con verbosidad mínima solo se anuncia si algo falla.
- Limitaciones: durante una compilación larga no hay avisos de progreso; F8 no abre el archivo en la línea del error.
- Limitaciones de severidad baja (revisión a11y): Cancelar la compilación, Añadir actor de juego, Crear módulo y Abrir en Visual Studio no tienen atajo;
  durante una compilación F8 dice que no hay errores; con más de 100, F8 recorre los 100 primeros sin decirlo; el motivo de no poder compilar junta dos
  causas; tras recargar puede sonar el aviso de selección del viewport; si una recarga pierde actores, el World Outliner puede seguir mostrándolos.

### Etapa 11B — Grafos: modelo, compilador y VM (sin interfaz)
- Sin atajos, paneles ni anuncios nuevos: el grafo todavía no se ve ni se edita desde el editor.
- El modelo ya está preparado para leerse sin ver el grafo: `FGraph::DescribeNode` da una frase por nodo («Llamar a Cambiar ubicación») y
  cada pin tiene nombre legible y tipo en palabras.
- Una conexión rechazada explica el motivo en una frase, y los errores de compilación indican el nodo y el pin, para llevar el foco hasta allí.
- La pausa del depurador no bloquea la ventana: el lector de pantalla seguirá respondiendo durante ella.

### Etapa 11C — Grafos: lienzo
- **Panel Grafo** (Ctrl+7, pestaña junto al Viewport): estado del grafo, botones, lienzo y, si la comprobación encuentra algo, la lista «Problemas del grafo».
- **Solo con ratón**: ningún paso pide el teclado. Los nombres llegan propuestos, los números tienen botones de subir y bajar, los sí o no cambian con un clic y la
  clase se elige en una lista. Arrastrar no es obligatorio para conectar: un clic en un pin engancha el cable y otro lo suelta. Los pines, los
  títulos de los comentarios y su esquina son blancos de al menos 24 píxeles con cualquier zoom; los recuadros de valor, desde el 100 %.
- **Solo con teclado**: cada gesto del ratón tiene su orden en el menú Grafo, en el menú contextual y en la paleta. Tab entra y sale del lienzo sin quedarse atrapado. Esc cancela
  el cable o el arrastre; después suelta la selección y, si no queda nada que soltar, vuelve al viewport. El cursor (marco discontinuo) puede ir a algo sin
  elegirlo, para reunir varios sueltos. Ninguna orden usa Insertar, que es la tecla de los lectores de pantalla.
- **Lector de pantalla**: el lienzo es un contenedor UIA («grafo») y cada nodo y comentario, un hijo con nombre, tipo, posición, selección y sus pines como ayuda: tipo,
  valor y con qué está conectado. El nodo actual tiene el foco UIA (voz y braille lo siguen, también al volver de un diálogo) y su pin actual va el primero en la ayuda.
  Sin contenido, la descripción del lienzo dice cómo empezar. Si al editar cambia el número de problemas, el mensaje siguiente lo añade. Al recorrer pines con un cable a medias se dice antes «Encaja» o «No encaja». Si una conexión se rechaza, se dice el motivo.
- **Nunca solo color**: cada familia de tipos tiene su forma de pin (flecha, rombo, cuadrado, círculo, barra, triángulo, hexágono, círculo con punto), rellena si está
  conectada; los que no encajan llevan un aspa; la ejecución va en línea gruesa y los datos en fina; un problema se marca con «!»; lo elegido, con un marco grueso.
- Colores del tema (alto contraste incluido), letra y tamaño del editor (el lienzo entero crece con ellos), foco de al menos 3 píxeles y sin animaciones.
- Cambios sin guardar: el estado lo dice con palabras, y se pregunta antes de abrir otro grafo o cerrar el editor.

### Etapa 11D — Grafos: árbol y depurador
- **Árbol del grafo**: junto al lienzo, un TreeView nativo con el mismo grafo contado en orden. Cada evento es una raíz y debajo van los nodos que ejecuta, uno tras otro;
  los pines son hijos del nodo y, donde el camino se divide, cada salida lleva debajo lo suyo. Un nodo al que se llega por dos caminos está una vez, y la otra fila
  «va a» él. Lo que no cuelga de ningún evento y los comentarios tienen su grupo al final. Ctrl+T cambia entre árbol y lienzo.
- **Una sola selección**: elegir en el árbol elige y enseña en el lienzo, y al revés. Todas las órdenes valen en los dos, y tras un diálogo el foco vuelve al que se usaba.
- **Sin ver la pantalla**: Ctrl+Intro añade el nodo siguiente ya conectado; Ctrl+Mayús+Intro enseña solo los pines que encajan y dice qué conexión se sustituiría; Ctrl+G
  va al otro extremo. Tras leer la fila se dice de dónde llega la ejecución y qué pines están sin conectar, con su valor; al recorrer deprisa solo suena la última. Ctrl+I lo dice todo.
- **Solo con ratón**: clic elige, doble clic hace lo que Intro y el botón derecho abre el menú sobre la fila pulsada. La prueba tiene sus botones.
- **Prueba y depurador**: F5 prueba el grafo con un actor aparte, sin tocar el nivel. Al detenerse se anuncia el nodo y los valores que va a usar, y queda elegido; al terminar un
  evento se dice qué ha cambiado. La lista «Variables de la prueba» lo enseña todo. Cambiar el grafo detiene la prueba y lo dice.
- **Nunca solo color**: un punto de ruptura es un disco en la esquina del nodo; la pausa, una flecha que lo señala. En el árbol y en UIA van con palabras.

### Etapa 11E — Grafos: texto
- **Vista de texto** (Ctrl+T o Ctrl+Mayús+T, botón «Ver como texto»): ocupa el sitio del árbol y el lienzo. Es un RichEdit nativo sin formato: el lector lee por letra, palabra
  y línea, y sigue el cursor en braille. Sintaxis en `GRAFOS-TEXTO.md`; F1 la resume.
- **Encima, siempre a la vista**: línea y columna y, si la instrucción del cursor tiene un punto de ruptura o la prueba está en pausa en ella, también se dice con palabras y va delante, para que no se corte.
- **Errores**: lista con línea, columna y qué hacer; F8 y Mayús+F8 van al sitio y lo leen («Problema 1 de 2…»), y doble clic o Intro en la lista también; con el texto a la vista basta un clic. Sirven igual para los problemas de
  Comprobar en las otras vistas. En el resto del editor, F8 sigue siendo la de los errores de C++.
- **Sin trampa de foco**: Tab sale del texto y Esc vuelve al viewport. Con errores también se puede salir: se anuncia, lo escrito se conserva y las otras vistas se pueden
  recorrer pero no cambiar: lo dicen el nombre del árbol, la descripción del lienzo y la línea de estado («Solo lectura»), y si se intenta, también Ctrl+Z, dicen por qué. Al cerrar el editor o abrir otro grafo se pregunta antes de perderlo.
- **Una sola selección**: el cursor elige el nodo de su línea y, al volver al árbol o al lienzo, es el elegido; y al revés. F9, Ctrl+I, F5 y F10 valen también desde el texto.
- **Teclas de escribir**: en el texto, Ctrl+flechas, Supr, Ctrl+A y demás son las de cualquier cuadro de texto. Ctrl+Z deshace lo escrito y después, los cambios del grafo.
- **Solo con ratón**: botón, menú Grafo > Texto y problemas, y menú contextual propio (deshacer, cortar, copiar, pegar, aplicar, descartar, punto de ruptura).
- Colores del tema (alto contraste incluido), letra y tamaño del editor, y marco de foco de al menos 3 píxeles.

### Etapa 12A — Interfaz de juego: widgets y foco
- **Menú de pausa de prueba** (Esc, Start o el menú de la ventana): se usa entero con teclado, con mando o con ratón. Pausa el juego y, al cerrarlo con Esc, Start o B, lo deja
  como estaba; Continuar lo reanuda siempre. Sus ajustes duran hasta cerrar el programa (se guardarán en la 12D).
- **Lo que se dice**: al abrir, título, pausa, balizas y dónde está el foco; al mover el foco, nombre, valor, rol, estado y descripción; al cambiar un valor, solo lo que cambia. F7 o LB leen el menú entero.
- **Nombre, rol y descripción** en los once widgets. `FindWidgetAccessibilityProblems` avisa en el registro de los que no tienen nombre al enseñar una pantalla.
- **Foco visible**: marco de 3 a 8 píxeles (nunca menos de 3), con borde contrario por fuera y por dentro para que se distinga sobre cualquier fondo. Grosor y color se eligen en el menú. Nada lo tapa.
- **Foco siempre a la vista**: la zona se desplaza sola hasta él, también al cambiar el tamaño o al aparecer un aviso. Si la rueda lo saca de la vista, Intro o A primero lo enseñan
  y no pulsan a ciegas. Si el widget se desactiva, el foco pasa al siguiente. Tab da la vuelta: no hay trampas.
- **Mando**: la palanca necesita pasar por el centro al abrir el menú, para que caminar no mueva el foco. Repetición con el retardo del jugador.
- **Ratón**: un clic solo cuenta si se suelta encima. Las listas largas tienen flechas para quien no tiene rueda. Una capa transparente de otro programa encima no lo bloquea (falta probarlo con Lupa).
- **Tamaño**: DPI, tamaño de texto de Windows y 100–200 % del menú se multiplican; lo que no cabe se desplaza. **Alto contraste**: colores de Windows; el color del marco se desactiva y se explica al lado.
- **Nunca solo color**: marca en la casilla, punto en la opción elegida, valor escrito en deslizador y barra.
- **Menú de sistema**: sus teclas y clics ya no llegan al juego (antes, el Intro que elegía una orden podía pulsar algo después).

### Etapa 12B — Interfaz de juego: lector de pantalla y narrador integrado
- **Árbol UIA**: cada widget es un elemento con nombre, rol, descripción, valor, estado, rectángulo y foco, y se maneja desde el lector: pulsar, marcar, cambiar el valor, desplegar,
  elegir y desplazar. Los paneles sin nombre y los adornos no salen. Lo que pide el lector pasa por el mismo camino que un clic.
- **Foco y cambios**: `FAccessibleElements::Sync` compara el árbol en cada fotograma y avisa solo de lo que cambia; un widget nuevo no tiene que acordarse de avisar. En una lista desplegada, el foco es la opción («Cian, 3 de 4»).
- **Ratón y pantalla táctil**: lo que hay bajo el puntero se encuentra aunque el menú se dibuje en una ventana hija (`AttachCanvas`).
- **Narrador integrado** (voces de Windows, en el idioma del juego si hay): en automático habla solo si no hay lector, y lo comprueba cada segundo. F6 cambia el modo; Ctrl, LT o el menú de la ventana lo callan; modo, velocidad y
  volumen están en el menú de pausa. Al arrancar dice qué es y cómo se apaga. El foco interrumpe; lo esencial cortado se repite después. Al cambiar de ventana calla, y al volver dice dónde estaba.
- **Sin repeticiones**: el foco del menú llega al lector por el árbol y al narrador por voz; los demás anuncios, a los dos, con la misma verbosidad e historial (`FGameSpeech`).
- **Para los juegos**: `AnnounceToPlayer(texto, {importancia, interrumpir})` en C++ y el nodo «Anunciar al jugador» en los grafos. Ejemplo: al visitar la última baliza.
  También se ve escrito, en la franja de estado o en el menú, aunque la voz esté apagada.

### Etapa 12C — Interfaz de juego: diseñador
- **Tres vistas, una selección**: en el panel Interfaz (Ctrl+8), el árbol nativo, el lienzo y Detalles enseñan siempre el mismo widget. Ctrl+T cambia entre árbol y lienzo, e Intro o doble clic van a Detalles.
- **Solo con teclado**: Ctrl+E añade; Ctrl+flechas mueven 10 unidades (o cambian el orden en una caja), Mayús+flechas una; Alt+flechas cambian el tamaño; Ctrl+Re Pág y Ctrl+Av Pág, el orden; Ctrl+M mete en
  otro panel y Ctrl+Mayús+M saca. Cada cambio dice dónde ha quedado. El orden del árbol es el de lectura y el del tabulador.
- **Solo con ratón**: arrastrar desde la paleta, en el lienzo, por los tiradores o entre filas del árbol; el resto, con botones y el menú contextual. Una prueba automática diseña el mismo menú de las dos maneras y compara el resultado.
- **Lienzo en UIA**: cada widget es un elemento con nombre, tipo, sitio, medidas y evento. Esc cancela un arrastre.
- **Comprobar** (F7): lista los widgets sin nombre para el lector y los eventos mal enlazados; al recorrerla se elige cada uno. En el lienzo llevan un signo «!», no solo un color.
- **Eventos** (Ctrl+Intro): se elige el evento del grafo o se crea uno, y también el grafo si no lo hay; Ctrl+G va a su nodo.
- **Probar** (F5): la interfaz se usa en el lienzo como en el juego, con teclado o ratón, y se oye lo que oiría el jugador y lo que hace el grafo. Los controles tienen los mismos roles y patrones UIA que en el Runtime: el lector puede pulsar, marcar y cambiar valores. El tabulador es entonces del juego; Esc termina y F6 sale, así que no hay trampa de foco.
- **Alto contraste**: el lienzo usa los colores de Windows, y el marco de foco no baja de su grosor mínimo aunque la vista esté reducida.

### Etapa 12D — Accesibilidad por defecto en cada juego
- **Menú de opciones hecho** (`FOptionsMenu`): Subtítulos, Visión, Juego, Controles y Narrador. Cada página lleva el foco a su primer control, y Volver lo devuelve al botón por el que se entró.
  Cada cambio se aplica al momento y se guarda solo en `/Saved/Config/GameAccessibility.json`; un archivo dañado o con valores imposibles no impide jugar.
- **Subtítulos**: tamaño (100–250 %), fondo, quién habla y de dónde viene, con palabras y con una flecha. Los ruidos van entre corchetes y se piden aparte. La página enseña una muestra.
  Desde C++, `ShowSubtitle`; en los grafos, «Enseñar un subtítulo»; y en el componente de sonido, su texto.
- **Teclas**: todas las de pulsar se cambian con teclado, ratón o mando, también las de los menús. Si otra acción ya la usa, se intercambian: ninguna se queda sin tecla. Escape y Start abren siempre el menú.
  Mientras se espera la tecla, Control, Insertar y Bloq Mayús se dejan para el lector, y los clics en la barra de título no cuentan. Hay 60 s, que cada intento reinicia. Intro, A y B eligen y vuelven siempre en los menús.
- **Restablecer** las opciones se puede deshacer con el botón que aparece debajo, hasta salir de ellas.
- **Visión y juego**: corrección de daltonismo, tamaño de la interfaz, marco de foco, velocidad (30–100 %), ayuda de puntería y movimiento de cámara (por defecto, lo que diga Windows).
- **Validador** (Ctrl+F7, o `Editor.exe --validar <informe.md>`, que devuelve 1 si hay errores): widgets sin nombre, textos marcados como adorno, contraste menor de 4,5:1 (3:1 en letra grande), y acciones sin remapeo, sin teclado,
  ratón o mando, con direcciones que faltan o con teclas reservadas. Cada problema dice dónde, qué y cómo se arregla. Una excepción hay que justificarla en `Content/Config/Controles.json`, y sale en el informe.
  También revisa los niveles (ampliado tras la 15B). Son errores: una meta sin nombre, muda o que suena igual en todas partes, y una voz sin subtítulo. Son avisos: metas que se llaman igual o no se oyen desde la anterior,
  un nivel inicial sin metas o sin instrucciones, otros sonidos sin subtítulo, balizas sin nombre, obstáculos sin nombre y fosos sin parada en la vista de lado.
- **Colores propios** en textos y paneles: con alto contraste se usan los de Windows.

### Etapa 13A — Animación: mallas con esqueleto
- **Sin atajos nuevos.** El personaje del Runtime anda, corre o espera según su velocidad. F7, LB y la franja de estado dicen «quieto», «andando» o «corriendo», lo mismo que se ve. No se anuncia cada cambio: al moverse sería un aviso continuo.
- **Si el personaje no se puede cargar o dibujar**, sigue siendo un faro pequeño. Se anuncia con la señal de error, queda escrito en la ventana y la descripción de la escena lo dice.
- **Reducir animaciones** (de Windows): el personaje no respira cuando está quieto y los cambios de clip son inmediatos. Andar y correr se siguen viendo, porque dicen que el personaje se mueve.
- **Pausa** (F5, Esc o Start): detiene también la animación.
- **Alto contraste**: el contorno y la silueta siguen la pose. El personaje se distingue de las balizas por la forma. Con los colores normales, una visera clara indica hacia dónde mira.
- **Para otros juegos**: `AHUD::SetMovingText` cambia la palabra «andando», `USkeletalMeshComponent::DescribeAnimation` da el nombre del clip tal como está en el archivo (sin traducir), y `SetPaused` permite parar los que solo son adorno.

### Etapa 13B — Animación: máquina de estados y avisos
- **Dos vistas, una selección**: en el panel Animación (Ctrl+9), un árbol nativo (malla, estados con sus transiciones debajo, parámetros y avisos) y un lienzo enseñan lo mismo. Ctrl+T cambia entre ellos, y tras un diálogo el foco vuelve al que se usaba.
- **Todo con palabras**: cada estado dice qué reproduce, a cuáles pasa y desde cuáles se llega; cada transición, sus condiciones, su fundido y su prioridad («De Reposo a Andar, si Velocidad es mayor que 10… Prioridad 2 de 2»). En UIA, cada estado y transición del lienzo es un elemento con nombre, tipo, sitio y ese texto.
- **Solo con teclado**: Ctrl+E, Ctrl+J y Ctrl+M añaden; Intro edita; Ctrl+Re Pág y Ctrl+Av Pág cambian la prioridad y dicen el puesto. **Solo con ratón**: botones, doble clic, menú contextual; una transición se crea con dos clics (la flecha de la esquina de un estado y el otro estado) o arrastrando. Esc lo cancela.
- **Diálogos** con controles nativos y etiquetas: los datos que no valen no cierran el diálogo, dicen por qué y llevan el foco al campo.
- **Comprobar** (F7): lista los clips y parámetros que faltan y los estados a los que no se llega. En el lienzo llevan un «!» y en el árbol, «con problemas». Al arreglarlos se dice cuántos quedan.
- **Probar** (F5): una lista con los parámetros; al cambiarlos se dice el valor y, si cambia el estado, cuál es ahora y por qué, en una sola frase. Los avisos suenan y quedan escritos con su cuenta y su subtítulo, pero no se dicen: serían dos por segundo. Si la máquina cambia de estado sin parar, se dice una vez. Mientras se prueba, el ratón elige pero no mueve. El estado en marcha lleva un segundo marco y la palabra «En marcha».
- **Un botón que no se puede usar no se desactiva**: al pulsarlo dice qué falta.
- **Letra grande o poco sitio**: el estado ocupa hasta tres líneas y los botones menos usados se quitan (siguen en el menú) para que el árbol y el lienzo no se queden sin altura. Al abrir, el lienzo no baja del 75 % del tamaño de letra elegido.
- **En el juego**: los pasos suenan con el pie en el suelo y ejecutan el evento del grafo que se llame igual; un aviso puede llevar subtítulo. Con «reducir animaciones», los cambios de estado son inmediatos y se paran los estados marcados como adorno.

### Etapa 13C — Partículas
- **Destellos, siempre**: la luz total de un efecto solo puede subir de golpe una vez cada 0,7 s, diga lo que diga el efecto y sin opción para quitarlo. Está en la simulación, así que vale en el juego, en la vista del editor y al reiniciar deprisa. Comprobar (F7) avisa si las ráfagas pedidas van más seguidas.
- **Reducir animaciones**: menos partículas, más lentas, sin estelas y con las ráfagas convertidas en un goteo. El efecto no desaparece, porque que algo arde es información. Se cambia en marcha.
- **Alto contraste**: discos lisos del color del texto con borde del color del fondo; lo transparente se dibuja más pequeño, no más tenue.
- **Una partícula no suena**: el componente lo dice en su descripción. Si un fuego avisa de algo, hay que añadirle un sonido.
- **Panel Efectos** (Ctrl+Mayús+1): un árbol nativo con los emisores y sus módulos, la descripción del efecto en un cuadro de solo lectura y la vista. Cada fila se entiende sola («Tamaño. Encogen de 34 a 8 centímetros»). Las propiedades se cambian en Detalles, que enseña solo las del módulo elegido y deshace en el efecto, no en el nivel.
- **La vista, sin verla**: Ctrl+Mayús+I dice cuántas partículas hay, cuánto ocupan y a qué altura; Alt+Derecha avanza una décima y lo repite. Se para (F5 o Espacio), se reinicia, se ralentiza al 50, 25 o 10 % y se gira con las flechas o arrastrando. No va más rápido de lo normal: el límite de destellos cuenta con el tiempo real.
- **Con las animaciones reducidas, la vista empieza parada** en un instante con el efecto ya formado. Quien no las reduce puede ver cómo quedará para quien sí (Efectos > Reproducción).
- **Un botón que no se puede usar no se desactiva**: dice qué falta. Con letra grande quedan los imprescindibles: sin efecto, los de empezar uno; con él, los de editarlo.

### Etapa 13D — Secuenciador
- **Panel Secuenciador** (Ctrl+Mayús+2): una línea de tiempo con pistas de transformación, cámara, sonido y eventos. Arriba y abajo cambian de pista; izquierda y derecha van de clave en clave, e Inicio y Fin a la primera y la última; Alt+flechas mueven el cursor un fotograma, y Re Pág y Av Pág, un segundo.
- **Cada parada dice lo mismo en el mismo orden**: tiempo, qué hace la clave, cuál es y de qué pista («4 segundos: posición X 400, Y 150, Z 200. Clave 2 de 2 de Transformación de Cámara 1»). Sin clave, también se dice. Ctrl+Mayús+I abre la cinemática contada en orden, como texto.
- **Paridad**: arrastrar una clave = Ctrl+flechas; arrastrar el cursor = Alt+flechas o Ctrl+G; doble clic = Intro (edita, o añade si no hay clave); la rueda = Ctrl+Más y Ctrl+Menos, y sobre los nombres recorre las pistas. Todo está también en el menú Cinemática y en el contextual.
- **Sin colocar nada a ojo**: Ctrl+J guarda la posición que tiene el actor en el nivel, y «Crear cámara en la vista actual» pone una que ve lo mismo que el Viewport.
- **Vista previa en el Viewport** mientras el foco está en el panel (Ctrl+T la quita). Al salir, los actores vuelven a su sitio y el historial del nivel no cambia. Al reproducir se dicen los cortes, los subtítulos y los eventos, que en el editor no se ejecutan.
- **Comprobar** (F7) avisa de más de tres cortes o saltos de cámara por segundo (parpadean), cortes sin descripción y sonidos sin subtítulo.
- **En el juego**: cada corte dice su descripción y cada sonido enseña su subtítulo. La acción Saltar la omite. Se avisa al tomar la vista y al devolverla, con cualquier verbosidad. Con «reducir animaciones», las cámaras no se deslizan: saltan de clave en clave, una vez por segundo como mucho; los demás actores sí se mueven, porque es lo que se cuenta.
- **Con las órdenes del lector**: pistas y claves dicen su sitio entre las suyas y su nivel; se pueden activar (editan) y las pistas, conmutar.
- **Claves sin depender del color**: son rombos, y la del cursor lleva además un recuadro.

### Etapa 14A — Proyectos y plantillas
- **Project Browser**: lo primero que se abre, una sola ventana sin páginas ni pestañas. El foco empieza en los proyectos recientes o, si no hay, en las plantillas. Cada plantilla dice lo que trae al elegirla, y se puede releer en un cuadro de solo lectura. Otro cuadro enseña entera la ruta del reciente elegido. Si con letra grande no caben lado a lado, cada etiqueta va encima de su campo.
- **Solo con teclado**: flechas para elegir, letras de acceso en cada campo, Intro abre el reciente elegido y, en el resto, crea el proyecto; Supr quita un reciente de la lista sin borrarlo del disco; F1 explica la ventana y Esc la cierra. **Solo con ratón**: doble clic, Examinar y los botones hacen lo mismo; el nombre ya viene escrito.
- **Los errores dicen qué pasa y cómo arreglarlo**, y dejan el foco en el campo. Los signos que no valen en un nombre se dicen con palabras, porque un lector puede callárselos.
- **Órdenes**: Nuevo proyecto (Ctrl+Alt+Mayús+N, porque Ctrl+Alt+N arranca NVDA), Abrir proyecto (Ctrl+Alt+O), Jugar el proyecto (Ctrl+Alt+F5) y Guardar (Ctrl+S), que dice cuántos actores ha guardado. Al cerrar o cambiar de proyecto se pregunta por los cambios. El título de la ventana empieza por el nombre del proyecto.
- **Las cinco plantillas se pueden jugar sin ver**: hay balizas que se visitan por orden y solo pita la que toca. Al llegar se dice cuál es la siguiente, hacia dónde y a cuánto. F7 lo repite, F8 dice qué hay alrededor y al chocar se dice con qué.
- **Juego de audio**: un patio cerrado con cuatro balizas de tonos distintos y obstáculos con nombre. Una prueba automática lo completa, y nada de lo necesario está solo en la imagen.
- **Plataformas 2D**: avisa «Foso a la derecha» antes de llegar y el personaje se para en el borde y se dice, una vez por intento (se puede quitar en las reglas del nivel); se cae solo saltando mal, y entonces se vuelve a la última baliza y se dice. Una prueba lo completa atendiendo solo a los avisos. **Solo con ratón**: el botón izquierdo anda, el derecho salta y un gesto a un lado cambia la dirección, y se dice.
- **Las instrucciones se repiten** en el menú de pausa, escritas y con un botón que las lee, junto con las teclas que haya ahora. Lo importante (llegar, caer, ganar) no lo corta girar ni agacharse.
- **Si el proyecto no se puede jugar**, el motivo se queda en la ventana, en su descripción y en F7.
- **Reglas del nivel** es un actor más: la vista, el suelo, los fosos y los mensajes de inicio y final se cambian en Detalles.
- **Los nombres de los bloques son lo que se oye** al chocar y en el sonar: salen en el idioma de quien crea el proyecto y se cambian en el World Outliner.

### Etapa 14B — Probar el juego en el editor y ajustes
- **Jugar (Alt+P) y Simular (Alt+S)** ocupan el sitio de la vista 3D; Alt+Mayús+P abre una ventana aparte. Todo está también en el menú Juego, en la barra y en la paleta. Se juega con una copia del nivel: al terminar, el nivel, la selección y el historial están como estaban.
- **Se dice** que la partida empieza y termina, y de quién es el teclado cada vez que cambia. Una franja bajo la imagen lo deja escrito, con el último aviso del juego y las teclas que sirven en ese momento. Son dos textos estándar que se pueden releer con el lector o en braille, y las teclas no se cortan aunque el aviso sea largo.
- **Sin trampa de foco**: Mayús+F1 devuelve el teclado al editor sin parar la partida; otra vez Mayús+F1, Intro o un clic se lo dan al juego. Esc termina, y las teclas de función y las que llevan Alt siguen siendo del editor. Al terminar, el foco vuelve a donde estaba, también si era otra pestaña. Desde la ventana aparte, ir a la del editor también le devuelve el teclado, y se dice.
- **F7 y F8 sirven también al simular**: dicen qué actores se han movido y a qué altura está cada uno. F1 dice las teclas del juego. Al desplazar la cámara se dice hacia dónde y qué actor queda más cerca del centro.
- **Mientras se prueba**, el World Outliner y la vista dicen que el nivel está en espera, en vez de quedarse mudos.
- **Preferencias del editor (Ctrl+Coma) y Ajustes del proyecto (Ctrl+Alt+Coma)** salen de la reflexión: un ajuste nuevo aparece con su nombre, su explicación y su control. Una prueba recorre todos y falla si a alguno le falta el nombre o la explicación, o si el buscador no lo encuentra.
- **Buscador**: el foco empieza en él. Busca sin tildes en el nombre, la categoría y la explicación, y al dejar de escribir se dice cuántos quedan. Se puede filtrar por categoría o ver solo los cambiados. Ctrl+F vuelve al buscador y Esc lo borra antes de cerrar.
- **Cada ajuste** es un control estándar con su etiqueta, dentro del grupo de su categoría. F1 lo explica y dice su valor de serie. El botón Restablecer lleva escrito cuál va a restablecer, que siempre es uno de los que se ven.
- **Un valor que no vale** se dice al salir del campo, con texto y sonido, sin retener el foco; al aceptar, el foco vuelve a él, aunque el filtro lo tapase. Lo escrito por dictado o por otro programa con UIA también cuenta. Un número fuera de rango se lleva al límite y se dice; si pasa justo al aceptar, el diálogo lo enseña y se acepta a la siguiente.

### Etapa 14C — Empaquetado
- **Empaquetar el juego (Ctrl+Alt+Mayús+F5)**, en el menú Juego y en la paleta. La carpeta se elige con el diálogo de Windows y el editor sigue respondiendo mientras trabaja.
- **Progreso**: se dice al cambiar de fase y cada 10 %. Con verbosidad mínima calla. Ctrl+Alt+Mayús+F7 lo dice cuando se quiera, y la barra de estado lo enseña.
- **Accesibilidad del juego**: al empezar se pasa el validador. Si hay errores, se dice cuántos antes de compilar y otra vez al terminar, y la lista queda en el registro. No impide empaquetar. Los avisos solo salen en Ctrl+F7.
- **Los errores dicen qué pasa y qué hacer**. Lo que se puede saber antes de compilar se dice al momento. Si el motor no compila, F8 recorre los errores.
- **`LEEME.html`**: una página con idioma, encabezados, listas y una tabla de controles por contexto (acción, teclado, ratón y mando) con cabeceras de fila y columna. No fija colores, así que respeta el tema y el alto contraste, y ninguna celda está vacía.
- **El juego empaquetado** se abre sin ventana de consola: lo primero que dice el lector es el nombre del juego. Si faltan archivos, el motivo está en la ventana y en F7. Un clic en la franja de texto de abajo abre el menú de la ventana, también a pantalla completa, donde antes no había salida con solo el ratón; Alt+Espacio también funciona ahí.

### Etapa 15A — Perfilador y partidas guardadas
- **Panel Rendimiento (Ctrl+Mayús+3)**: qué tarda cada sistema en la CPU y en la GPU. Lo mismo, de tres maneras: un resumen en frases («Llega a 60 fotogramas por segundo, con algún tirón»), una tabla nativa y una gráfica.
- **Las cifras se quedan quietas mientras se recorren.** Con el foco en el resumen, la tabla o la gráfica no cambia nada debajo del lector; F5 las pone al día y lee el resumen. Ningún dato nuevo se anuncia solo.
- **La tabla** se ordena con la cabecera o con Herramientas > Rendimiento, y el orden se dice. Cada columna lleva su unidad.
- **Con poca altura o letra grande** el panel Rendimiento se desplaza (barra y rueda) y el control con el foco queda siempre a la vista.
- **Vistas propias** (viewport, lienzos, línea de tiempo y gráfica): declaran por UIA que aceptan el foco, así un lector puede llevarlo a ellas.
- **La gráfica** es un control propio con 24 elementos UIA: cada tramo dice sus milisegundos y si pasa del objetivo. CPU y GPU se distinguen por la trama (llena o rayada), no solo por el color; el objetivo es una línea de trazos.
- **Copiar el informe** deja texto con tabuladores, para leerlo con calma o pegarlo en una hoja de cálculo.
- **Guardar y cargar la partida** en los juegos: teclado, mando, menú de pausa y menú de la ventana. Siempre se dice el resultado, y si no se puede, por qué («Espera a tener los pies en el suelo»). Al cargar se dice dónde se está y qué toca. Cargar pide elegirlo dos veces seguidas, porque se pierde lo jugado. Un archivo dañado, de otro juego o de un nivel cambiado se explica con palabras y la partida sigue como estaba.
- **`Runtime.exe --sesion`** (para quien desarrolla) no toma el foco ni suena, para no estorbar a un lector en marcha.

### Etapa 15B — Auditoría final
- **`docs/AUDITORIA.md`**: qué se comprueba solo, qué hay que probar a mano (NVDA, JAWS, Narrador, solo teclado, solo ratón, solo mando, vista y oído) y qué se ha encontrado y corregido.
- **`tools\auditar_uia.ps1`** recorre con la API de los lectores los paneles y los diálogos del editor en marcha, y el Runtime, y señala lo que no tiene nombre, tipo o sitio en la pantalla. `Editor.exe --exportar-atajos` termina con código 2 si una orden no tiene nombre, descripción o menú, o si dos del mismo contexto comparten atajo.
- **Viewport**: para el lector, el foco está en el actor elegido. Lo que se dice al elegir, mover o fallar se oye con cualquier verbosidad.
- **Selección múltiple con clics (Ctrl+Mayús+S)**: cada clic añade o quita un actor, en el viewport y en el World Outliner, sin mantener ninguna tecla.
- **Cámara al simular** (menú Juego): doce órdenes con su atajo, que solo valen mientras se simula.
- **Separadores**: el botón derecho ofrece aumentar, reducir, máximo y mínimo.
- **Diálogos**: todos los del editor llevan marco de foco. Casi todos comparten ya una misma base, con F1, desplazamiento si no caben y el error a la vista además de dicho; tienen ventana propia el selector de recursos (sin F1), el de cambiar un nombre y el visor de texto.
- **Paneles con poca altura o letra grande**: Efectos, Secuenciador, Animación y Output Log se desplazan como ya hacía Rendimiento, y el control con el foco queda a la vista.
- **Grafo e Interfaz**: al borrar, el cursor pasa a lo más cercano; al deshacer, vuelve a lo recuperado. Las asas de un widget crecen con la escala de la pantalla y se coge la más cercana.
- **En el juego**: Opciones > Sonido, con el volumen y el silencio de cada grupo, también con el mando. Los subtítulos se pueden leer con el cursor de revisión o en braille aunque el menú esté cerrado; no se anuncian, porque lo que dicen ya se oye.
- **Franja del Runtime**: primero los problemas y la partida. Los datos técnicos se quedan en la descripción para el lector.

## Limitaciones conocidas
- Etapa 15B: **sin certificar**: falta la comprobación manual de `docs/AUDITORIA.md`, incluido FastPass. La auditoría UIA no abre los diálogos que necesitan un asset o un documento abierto.
  Bajas de la revisión: la barra de estado del editor tiene una parte de ancho fijo; la paleta, el visor de texto y los demás diálogos no se recolocan al pasar a un monitor con otra escala; en la paleta y en el selector de recursos, las filas muy largas se cortan;
  el selector de recursos no tiene F1; en el Sound Cue, Esc descarta sin preguntar; en los diálogos del grafo, un error corregido sigue en la ayuda del campo; Mayús+F10 en el lienzo del grafo no abre el menú junto al cursor; los elementos de los lienzos del grafo y de la interfaz no admiten Invoke;
  el lienzo de la interfaz no dice si un widget está oculto o no disponible, ni avisa si cambia el número de problemas; varias órdenes del grafo y de la interfaz no tienen atajo; con valor 1 se lee «1 nodos»;
  las claves del Secuenciador miden unos 21 píxeles y los conectores de Animación, unos 18 con el zoom al 75 %, por debajo de 24 (con el teclado o sus diálogos se llega igual); en alto contraste, el asa central del gizmo aún se describe como blanca;
  el título de la ventana del Runtime cambia con cada acción; un subtítulo muy largo con letra enorme puede salirse; en el menú de ventana del Runtime se repite la letra P; «Salir del juego» no pide confirmación.
- Etapa 15A: una sola partida guardada por juego, y guardar otra vez la sustituye sin preguntar. No se guarda lo que se haya empujado. El panel mide el editor y lo que se juega en él, no un juego en su propia ventana. No se ha probado con lectores.
  Bajas de la revisión: con el panel estrecho, un tramo de la gráfica mide menos de 24 px (con el teclado o el lector se llega igual); guardar y cargar desde el editor no tienen atajo.
- Etapa 14C: no se ha probado con lectores ni en otro equipo. «Cancelar el empaquetado» no tiene atajo. Cerrar el editor cancela el empaquetado sin preguntar. Al responder que no se guarden los cambios, se empaqueta lo del disco sin recordarlo. Si alguien copia solo el `.exe`, sin su carpeta, se abre el nivel de prueba del motor.
- Etapa 14B: no se ha probado con lectores, en alto contraste ni con texto al 200 %. Solo una partida a la vez, y el código C++ no se recarga mientras se juega. Los ajustes ya no tienen letra de acceso propia: se llega con el buscador o con Tab.
  Bajas de la revisión: una lista cuyo valor ya no existe (una letra desinstalada, un nivel borrado) se queda vacía sin decir por qué; F7 y F8 con el teclado se escriben en la barra de estado del editor y no en la franja; la ventana aparte usa el tamaño de letra del monitor del editor;
  las instrucciones de las plantillas dicen que Escape abre el menú del juego, pero dentro del editor termina la partida; Centrar la vista y Mirar con el ratón no tienen atajo; en el menú Editar, Buscar actor y Content Browser comparten la letra B.
- Etapa 14A: no se ha probado con lectores, en alto contraste ni con texto al 200 %. Las plantillas se han completado por simulación, no de oído. El Runtime no carga todavía el código C++ del proyecto: los actores de sus clases no salen en el juego. Nuevo nivel y Abrir nivel siguen sin estar disponibles.
  Bajas de la revisión: al quitar un reciente no se dice cuál queda elegido; la descripción de la plantilla no se dice al llegar a la lista, solo al cambiar; con «Abrir proyecto» y sin recientes, «Buscar otro proyecto» queda al final;
  al arrancar, «Cerrar» no dice que sale del editor; el navegador no se adapta si se cambia de monitor o de contraste con él abierto; no se puede consultar si el nivel tiene cambios; en primera persona, si falla el personaje, se habla de un faro que no se ve;
  los subtítulos de sonidos vienen apagados.
- Etapa 13D: no se ha probado con lectores, en alto contraste ni con las animaciones completas. En el juego, una descripción larga puede juntarse con la siguiente.
  Bajas de la revisión: antes de tomar la vista, Saltar hace saltar; reproducir se detiene sin decirlo al cambiar de panel o dar otra orden; un doble clic en una fila a medias
  puede caer en la de al lado; los sonidos se leen con su ruta entera; si falta el sonido o quien lo emite, el juego no enseña su subtítulo; el cursor de tiempo no es un elemento
  UIA con valor (se dice al moverlo); el estado del panel se corta con letra grande.
- Etapa 13C: el viewport del nivel no dibuja los efectos; se ven en su panel y en el juego. Las partículas no chocan con nada. No se ha probado con lectores, en alto contraste ni con las animaciones completas (el equipo de desarrollo las tiene reducidas).
  Bajas de la revisión: con valor 1 se lee «1 partículas» o «1 segundos».
- Etapa 13B: no hay vista 3D del personaje en el panel, ni copiar y pegar estados. Durante la prueba solo se oye lo que ocurre, no se ve la pose. No se ha probado con lectores, ni con texto al 200 %.
  Bajas de la revisión: los elementos del lienzo se eligen por UIA pero no se pueden editar desde ahí (falta Invoke); varias transiciones entre los mismos dos estados se llaman igual; el lector puede decir la fila vecina al cambiar un valor de la prueba;
  sin parámetros, «Añadir condición» está desactivado sin decir por qué; el subtítulo de un aviso no se puede traducir; en el juego, F7 solo dice «corriendo» si el clip se llama «Correr».
- Etapa 13A: agacharse aún aplasta el cuerpo, y en el aire se usa el clip de reposo: no hay otros para eso. La opción del juego «Movimiento de la cámara» no detiene la respiración, solo la de Windows. En alto contraste la visera no se distingue de la cara, así que cuesta ver hacia dónde mira. En Detalles, una malla o una animación que no existen solo dan un aviso en el registro. No se ha probado con lectores.
- Etapa 12D: no se puede elegir la voz del narrador, ni la zona muerta de las palancas. Los nombres de las acciones se quedan en el idioma del arranque. El juego de muestra no tiene voces grabadas.
  El validador mira lo guardado en disco (y no avisa si hay cambios sin guardar) y no ve lo que se crea por código. No se ha probado con lectores ni con mando.
  Bajas de la revisión: en alto contraste, la página Subtítulos no explica por qué el fondo está desactivado; los botones de tecla no dicen que sirven para cambiarla; el tamaño de la interfaz no agranda la franja de estado;
  quedan textos del remapeo sin `FText`; `--validar` sin ruta abre el editor. Restablecer las teclas no se puede deshacer.
- Etapa 12C: el Runtime aún no carga interfaces diseñadas, y un grafo recibe eventos de la interfaz pero no puede cambiar sus widgets. La paleta solo se ordena por tipos, sin buscador. Con la vista reducida, el texto del lienzo es pequeño (Ctrl++ la amplía).
  Dónde caerá lo que se arrastra se ve, pero no se anuncia hasta soltar. Al añadir con el foco en el lienzo, el lector puede decir el widget dos veces. La prueba no simula el mando. Si Windows se apaga, no se pregunta por los cambios sin guardar. No se ha probado con lectores.
  Bajas de la revisión: desplazar la vista no se anuncia; con la prueba en marcha, Esc fuera del lienzo va al viewport y no la termina; al renombrar, Aceptar sin cambios da un error, y el mensaje de nombre ya usado
  dice que hay dos iguales; el árbol no marca los widgets con problemas; se repiten letras de acceso en el menú contextual; los atajos citados en los mensajes no siguen los cambios del usuario; con un panel muy bajo
  la paleta puede quedarse sin altura; los nombres de partida (Boton, CajaVertical) están siempre en español. Supr y F2 solo valen en el árbol y el lienzo, y no se pueden reasignar.
- Etapa 12B: el narrador no baja el volumen del juego al hablar. La detección usa el aviso de Windows (y el proceso de Narrador, que no lo activa):
  un lector que se cierre mal puede dejarlo puesto, y entonces hay que elegir «Siempre». El Runtime no tiene interfaz para la verbosidad. En el editor, `AnnounceToPlayer` solo se oye al probar una interfaz (12C).
  Bajas de la revisión: en una lista desplegada el lector no puede llevar el foco ni desplazarse a una opción concreta; si la rueda saca el foco de la vista, el primer Intro solo lo enseña y el lector no lo dice;
  «Opciones restablecidas» puede perderse en el narrador si el botón se pulsa desde un lector; no se avisa del desplazamiento; el menú sale como grupo y no como diálogo; el nodo de grafo no elige importancia;
  F6 en el editor recorre paneles y aquí cambia el narrador. Falta confirmar de oído con NVDA, JAWS, Narrador y el narrador integrado.
- Etapa 12A: el menú no tiene sonidos propios.
- Etapa 01B: sin interfaz ni atajos nuevos. Los nombres derivados del identificador están en
  inglés hasta que se traduzcan en las tablas (espacio de nombres = nombre de la clase).
- Etapa 01C: sin interfaz ni atajos nuevos. Los mensajes de error de serialización aún son
  `FString` en español, no `FText` traducible.
- Etapa 02A: el panel del Runtime es un único elemento UIA (sin hijos ni foco propio ni foco visible:
  no hay controles todavía). `Announce` es por ventana y sin niveles de verbosidad. Los atajos
  F11/Alt+Intro son de la ventana, no Comandos registrados (llegarán con la entrada). Los textos del
  panel, del título y de `FSystemSettings::Describe` aún no son `FText`.
- Etapa 02B: F2/F3/F4 son entradas del menú de sistema, aún no Comandos
  registrados. Nombres de teclas, de acciones y mensajes del Runtime aún son `FString`, no `FText`.
  Los anuncios no tienen niveles de verbosidad (pendiente desde 02A). Letras por código virtual
  (carácter de la distribución), no por posición física: en AZERTY, WASD no queda en su sitio.
- Etapa 03A: anclaje por zonas fijas: sin paneles flotantes ni arrastrar pestañas
  (mover se hace con menú). Por MSAA el separador se
  ve como "cliente" (su rol rico solo está en UIA) y su valor es un número en DIP sin unidad. Mover,
  mostrar o restablecer anuncian el resultado además del foco nuevo (dos mensajes seguidos).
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
- Etapa 04C: en el Runtime, de las opciones visuales solo se elige la corrección de daltonismo. Las
  opciones excluyentes del menú (contraste, daltonismo) se marcan como casillas, no como botones de opción. Los
  atajos de grosor usan las teclas + y − de la fila principal (sin alternativa en el teclado numérico). La escena
  de respaldo (sin malla) ignora siluetas y grosor. Las opciones del viewport no están en el diálogo de
  preferencias. Algunos anuncios se componen de fragmentos de texto (peor para traducir).
- Etapa 05A: sin interfaz. Los registros del mundo y del recolector aún no se anuncian (solo van al registro);
  las frases de recuento no distinguen singular y plural («1 actores»).
- Etapa 05B: sin interfaz. El brazo de cámara no consulta el sistema por sí mismo (lo indica el anfitrión, que
  aún no lo hace: el editor y el Runtime no usan componentes). Las descripciones de las etiquetas cargadas de
  JSON no se traducen. La cámara ignora el alabeo (roll).
- Etapa 05C: el nivel de prueba usa una sola malla (el faro) para todo. Con solo ratón no se puede retroceder ni desplazarse de lado (se gira).
  El ratón no se captura. F5, F7 y las órdenes del menú no
  son Comandos (el Runtime no tiene ese sistema). Muchos textos anteriores del Runtime y de la demo de entrada
  (franja, remapeo, pantalla completa, escala) siguen sin ser `FText`. Los anuncios no tienen niveles de
  verbosidad propios. Al agacharse, la altura de la cámara cambia de golpe. No se ha probado con lectores.
- Etapa 06A: con el teclado no se vuela con W, A, S, D. Mover, Rotar y Escalar
  se marcan como casillas, no como botones de opción. Las frases de recuento no distinguen singular y plural.
  Un gesto de ratón solo se cancela con Esc (no con el otro botón). Esc sin selección vuelve a anunciar «Nada
  seleccionado». El cursor es el mismo para las tres asas. La ayuda
  del viewport cita los atajos escritos a mano: no refleja los que cambie el usuario. No se ha probado con lectores.
- Etapa 06B: la transformación exacta solo cambia el actor principal. Los grupos y duplicados viven en memoria
  (el nivel aún no se guarda). «Ajustar a superficie» usa las cajas de los actores, no la malla exacta. El ajuste
  a rejilla no se aplica a los pasos del teclado (el paso es la rejilla del teclado). La vista
  trasera no tiene letra de acceso en el menú (todas las letras de su nombre están ya usadas). El
  diálogo de preferencias se titula «de accesibilidad» aunque ya incluye los pasos del viewport. No se ha
  probado con lectores.
- Etapa 07A: con varios actores seleccionados solo se edita el principal (el panel lo dice).
  Cambiar el archivo de la malla se guarda en el actor, pero el viewport sigue dibujando la de muestra. Las listas solo
  añaden y quitan por el final. Los controles de giro no reciben el foco (las flechas hacen lo
  mismo). Las categorías plegadas no se recuerdan al cerrar el editor. El editor aún no puede crear luces ni cámaras, así
  que el diálogo de color no es alcanzable todavía salvo por código. Los controles de giro exponen un valor 0 por UIA (el
  valor real está en su cuadro). Mantener una flecha en un límite repite el aviso y su sonido. El eco de las flechas y los
  recuentos se dicen también con verbosidad mínima. Los diálogos no se recolocan con `WM_DPICHANGED`. No se ha probado
  con lectores.
- Etapa 07B: el historial vive en memoria, guarda 200 cambios y se vacía al cerrar el editor. Dos ediciones seguidas del mismo campo dan dos líneas iguales (las distingue su
  posición en la lista). Los nombres de los cambios no cambian de idioma en vivo. No se ha probado con lectores.
- Etapa 07C: las carpetas, los nombres visibles y los enganches entre actores viven en memoria como el resto del nivel; el
  JSON de niveles aún no guarda los enganches entre actores ni las carpetas vacías. Elegir en el árbol un actor de un grupo
  no elige al grupo (sí en la vista). Mayús con Re Pág y Av Pág no amplía la selección. No se puede arrastrar desde el árbol
  a otros paneles. El arrastre lo describe la barra de estado, que el lector no lee por sí solo durante el gesto. No se ha
  probado con lectores.
- Etapa 08A: las importaciones largas bloquean la ventana, sin progreso ni cancelar. En el diálogo, un nombre de archivo muy
  largo puede cortar la introducción; a 200 % en una pantalla baja los botones podrían quedar fuera, y no se recoloca con
  `WM_DPICHANGED`. «Reimportar automáticamente» no tiene atajo.
  Al arrancar, el aviso de assets sustituye al de atajos en la barra de estado (ambos quedan en el historial). El motivo
  técnico de una imagen ilegible sale siempre en inglés. Si falla el selector de archivos, no se anuncia nada. No se ha probado con lectores.
- Etapa 08B: renombrar, mover y eliminar recursos no se deshacen con Ctrl+Z. El destino del arrastre solo está en la barra de estado, que
  el lector no lee por sí solo durante el gesto. Cocinar bloquea la ventana (lo avisa antes), sin
  progreso. Con el foco en Tipo de recurso o en el separador, Supr actúa sobre lo último elegido en el árbol o la lista (siempre pregunta).
  La confirmación de borrado usa la fuente y los colores de Windows, no los del editor. Varias letras de acceso del menú contextual se
  repiten. El resultado de `--contenido` se anuncia y se registra, pero no se ve en la ventana del Runtime.
  Un mensaje de error muy largo puede no caber en el diálogo de nombre. No se ha probado con lectores.
- Etapa 09A: sin interfaz ni atajos nuevos. Las colisiones todavía no se ven, no suenan ni se anuncian.
- Etapa 09B: sin atajos ni paneles nuevos. Los componentes físicos aparecen en Detalles con los editores de siempre: tipo de cuerpo y perfil
  de colisión son listas con nombres en palabras («dinámico», «zona de detección»), y masa y medidas dicen su unidad completa. Desde
  la 09C el editor añade y dibuja colisiones. Los choques entre cuerpos no suenan ni se anuncian: `FComponentHit::ApproachSpeed` está pensado para graduar esos sonidos (etapa 10). No se ha probado con lectores.
- Etapa 09C: las órdenes de añadir y quitar colisión no tienen atajo propio (menú o paleta). Una forma añadida se cambia desde Detalles, no con el
  gizmo. Dos choques distintos en menos de 2 segundos dan un solo aviso, y el sonar no conoce el borde invisible del nivel. En aristas muy largas,
  los puntos parecen rayas cortas. El sonar no distingue una baliza de una pared, no mide huecos más estrechos que medio metro y no usa sonidos (etapa 10). Los contornos
  se dibujan encima de todo, también los de actores tapados por otros. Las medidas de la caja no dicen cuál es el fondo, el ancho y el alto, y
  `OnStandUpBlocked` no se repite si se vuelve a intentar. Las colisiones añadidas no se recuperan al cargar el nivel desde su JSON. No se ha probado con lectores.
- Etapa 11B: sin interfaz. Los errores de un grafo en ejecución solo van al registro y a `OnRuntimeError`, con el número del nodo y no su nombre; nadie los anuncia aún.
- Etapa 11C: los pines no son elementos UIA propios: se leen en la ayuda del nodo o con arriba y abajo; en el árbol (11D) sí tienen fila propia. Lo que hay bajo el ratón solo
  se escribe en la barra de estado. Con zoom por debajo del 100 % la letra es menor que la elegida (Ctrl+0 la devuelve). No se puede
  copiar ni duplicar nodos, cambiar el nombre de una variable ni darle valor inicial. Si Windows se apaga, no se pregunta por los cambios
  sin guardar. Varias letras de acceso del menú contextual se repiten. Los botones de subir y bajar de un
  valor son bajos (unos 13 píxeles); las flechas hacen lo mismo. Al 25 % de zoom, los cables de ejecución y de datos casi no se distinguen por el grosor. El marco del pin no sigue el grosor de
  foco de Preferencias. Un lector que guarde la ayuda de un nodo no recibe aviso si cambia sin moverse el foco. Clic derecho cancela un cable sin decirlo. Con un cable a medias,
  el atajo de una orden no disponible da un motivo genérico. Supr en la lista de problemas elimina el nodo elegido (se puede deshacer). No se ha probado con lectores.
- Etapa 11D: los puntos de ruptura no se guardan con el grafo. Al lanzar un evento no se eligen sus datos: el otro actor es un visitante de prueba. Las variables solo se
  actualizan al detenerse o al terminar un evento, y no se pueden cambiar. En un panel estrecho, las filas largas del árbol se cortan; la barra de estado enseña entera la elegida.
  En el menú contextual se repiten dos letras: D (Desconectar, Deshacer) y R (Rehacer, Recorrer). No se ha probado con lectores.
- Etapa 11E: las palabras de la sintaxis están siempre en español, también con el editor en inglés. En el texto, las órdenes que no valen (Ctrl+G, Ctrl+J, F2, zoom) dan un motivo
  genérico por atajo. «Texto aplicado al grafo» puede oírse tarde si se cancela un buscador, y las confirmaciones se dicen también con verbosidad mínima. Con el texto oculto, un clic en un error
  de la lista no hace nada (doble clic o Intro sí); tras editar, la lista conserva las posiciones antiguas hasta F8, y su ayuda solo habla de los nodos del lienzo. Al menú contextual del texto le faltan
  Rehacer y Problema anterior. «Descartar lo escrito» no tiene atajo. La ayuda del texto no cita Esc, F6 ni que al pasar a otro panel se aplica solo. No se ha probado con lectores.
