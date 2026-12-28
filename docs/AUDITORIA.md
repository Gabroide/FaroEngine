# Auditoría final de accesibilidad (etapa 15B)

**Estado: pendiente de la comprobación manual. El editor y el Runtime no están certificados todavía.**
El código está revisado y lo que se puede medir solo está medido (sección 1). Nada se ha probado aún con NVDA, JAWS ni
Narrador, y FastPass no se ha pasado: es lo que piden las secciones 2 a 10.

Cómo usarla: marca `[x]` lo que salga como se espera. Si algo falla, no lo marques y apúntalo en la sección 11.

## 1. Lo que se comprueba solo
| Qué | Cómo | Resultado |
|---|---|---|
| Pruebas unitarias, con las de `AccessibilityAuditTests.cpp` | `tools\test.cmd` | 613, sin fallos |
| Todas las órdenes tienen nombre, descripción y menú, y no se pisan los atajos de un mismo contexto | `Editor.exe --exportar-atajos <archivo.md>` (código 2 si hay fallos) | Sin fallos |
| Todo lo que recibe el foco tiene nombre, tipo y sitio, y no hay hermanos que suenen igual: editor | `powershell -File tools\auditar_uia.ps1` | 12 paneles y 12 diálogos, sin fallos |
| Lo mismo, Runtime (con el menú cerrado) | `powershell -File tools\auditar_uia.ps1 -Programa Runtime` | Sin fallos |

`auditar_uia.ps1` abre una copia del programa durante medio minuto: no toques su ventana mientras tanto. No cubre los
diálogos que necesitan un asset, un grafo o una interfaz abiertos (dice cuáles), ni el menú de pausa, ni el contraste.

## 2. FastPass de Accessibility Insights (criterio de aceptación)
La etapa pedía «Assessment», pero esa revisión solo existe para páginas web. En Windows, lo equivalente es **FastPass**.
- [ ] Editor: FastPass con la ventana principal, sin errores en *Automated checks*.
- [ ] Editor: *Tab stops* recorre todo en orden y vuelve al principio.
- [ ] Editor: FastPass con cada uno de estos abierto: Preferencias, Ajustes del proyecto, Transformación exacta, Volumen, paleta de comandos.
- [ ] Editor: FastPass con un grafo, una interfaz y un efecto abiertos en su panel.
- [ ] Runtime: FastPass con el juego en marcha, con el menú de pausa abierto y con cada página de Opciones.

La barra de título sin nombre la pone Windows en todos los programas: si aparece, no es un fallo de Faro.

## 3. Con lector de pantalla
Hazla entera con NVDA y repítela con JAWS y con Narrador.

| Paso | Se espera | NVDA | JAWS | Narrador |
|---|---|---|---|---|
| Abrir el editor y elegir un proyecto | Dice el diálogo, la lista y la plantilla elegida | [ ] | [ ] | [ ] |
| F6 y Mayús+F6 por todos los paneles | Dice el nombre de cada panel, una vez | [ ] | [ ] | [ ] |
| Viewport: Tab, N y flechas | Dice el actor elegido y dónde queda, también con verbosidad mínima | [ ] | [ ] | [ ] |
| Viewport: línea braille o «leer foco» | Enseña el actor elegido, no solo «escena 3D» | [ ] | [ ] | [ ] |
| Viewport: elegir un actor, Supr y «leer foco» | Dice la vista, no el actor borrado | [ ] | [ ] | [ ] |
| Runtime: menú abierto sobre un subtítulo, explorar con el ratón | Lee el botón, no el subtítulo | [ ] | [ ] | [ ] |
| Outliner: Ctrl+flecha y Ctrl+Espacio con varios actores | Dice si cada uno queda elegido o no | [ ] | [ ] | [ ] |
| Detalles con dos actores distintos | «Valores múltiples»; los campos de nombre repetido dicen su categoría | [ ] | [ ] | [ ] |
| Output Log: escribir en el filtro | Al parar, dice cuántos mensajes hay | [ ] | [ ] | [ ] |
| Grafo e Interfaz: recorrer el lienzo, Supr y Ctrl+Z | Al borrar pasa al vecino y al deshacer vuelve a lo recuperado | [ ] | [ ] | [ ] |
| Animación, Efectos, Secuenciador y Rendimiento | Cada elemento dice nombre, estado y valor | [ ] | [ ] | [ ] |
| Transformación exacta con un número mal escrito | Dice qué campo está mal, y el foco va a él | [ ] | [ ] | [ ] |
| F1 en varios controles, también dentro de un diálogo | Explica ese control | [ ] | [ ] | [ ] |
| Alt+P, jugar, Mayús+F1, Esc | Dice quién tiene el teclado y cuándo termina | [ ] | [ ] | [ ] |
| Empaquetar el juego y cancelar | Dice el avance sin repetirse, y que se ha cancelado | [ ] | [ ] | [ ] |
| Runtime: menú de pausa, Opciones > Sonido | Cada volumen dice nombre y porcentaje; el tono suena al cambiarlo | [ ] | [ ] | [ ] |
| Runtime: subtítulo en pantalla con el menú cerrado | Se puede leer con el cursor de revisión o en braille, y no se dice solo | [ ] | [ ] | [ ] |
| Runtime: cambiar una tecla y cancelar | Dice qué espera y cómo se cancela | [ ] | [ ] | [ ] |

- [ ] Sin lector: el narrador integrado saluda, F6 lo cambia y Ctrl lo calla. Con lector en marcha, no habla.
- [ ] Narrador en «Desactivado» y un proyecto con el nivel dañado: al abrirlo no habla el narrador; el motivo se ve.

## 4. Solo teclado (sin tocar el ratón)
- [ ] Crear un proyecto, añadir un actor, moverlo, guardarlo y jugarlo.
- [ ] Texto al 200 % y panel Efectos muy bajo: al llegar con F6 se ve el foco; también tras usar la rueda e ir y volver de otro panel.
- [ ] F6 y Tab llegan a todo. El marco de foco se ve siempre, también al desplazarse un panel bajo.
- [ ] En ningún sitio se queda atrapado el foco (visor de texto, lienzos, partida en marcha).
- [ ] En los diálogos, Esc cancela, Intro acepta y al cerrar el foco vuelve a donde estaba, también con uno dentro de otro.
- [ ] Simular: flechas, Re Pág, Av Pág, Mayús+flechas, Inicio e I mueven y describen la cámara; al parar, vuelven a hacer lo de siempre.
- [ ] Importar un sonido: Alt+C elige el canal y Alt+D los OGG comprimidos, sin chocar.
- [ ] Runtime: Alt+Tab y volver durante la partida. Alt+Espacio abre el menú de la ventana.

## 5. Solo ratón (sin tocar el teclado)
- [ ] Elegir dos actores con Editar > Selección múltiple con clics, y agruparlos.
- [ ] Ensanchar el árbol del Content Browser: arrastrando y con el botón derecho en el separador.
- [ ] Simular y mover la cámara con Juego > Cámara al simular.
- [ ] Mover el foco y la selección en el grafo y en la interfaz; cambiar el tamaño de un widget bajo por la derecha, por abajo y por la esquina, y mover uno muy pequeño desde el centro.
- [ ] En Preferencias y en Detalles, cambiar números con los botones de subir y bajar.
- [ ] Runtime: abrir el menú, cambiar un volumen, cambiar una tecla y cancelar con su botón.

## 6. Solo mando (Runtime)
- [ ] Bajar la música, silenciar los efectos y restablecerlo todo desde Opciones.
- [ ] Cambiar un botón, cancelar el cambio y guardar y cargar la partida.

## 7. Vista
- [ ] Alto contraste de Windows con el grosor de foco máximo: se ven los paneles, los lienzos, los diálogos y el menú del juego.
- [ ] En alto contraste, pasar el ratón por un eje del gizmo dice «eje X», sin nombrar colores.
- [ ] Texto al 200 % con escala del 150 % y del 200 %, en 1920×1080, 1366×768 y 1280×720: ningún control fuera de alcance; los paneles bajos se desplazan.
- [ ] Diálogos de Sound Cue y de color al 200 % en 1280×720: botones enteros y error a la vista.
- [ ] Runtime al 200 %: el aviso de «pulsa la tecla nueva» deja ver las opciones y el botón Cancelar.
- [ ] Cambiar el tamaño del texto en Windows con el editor abierto: se adapta al volver a él.
- [ ] Llevar la ventana a un monitor con otra escala, con y sin un diálogo abierto.
- [ ] Reducir animaciones, los filtros de daltonismo y el anti-parpadeo hacen lo que dicen.

## 8. Oído
- [ ] Sin sonido se entiende todo: los avisos tienen texto y los sonidos del juego, subtítulo (se activan en Opciones).
- [ ] Una cinemática con sonido enseña su subtítulo y el lector lo puede leer.

## 9. Otros equipos
- [ ] Un juego empaquetado, en un equipo sin Visual Studio: menú, narrador y opciones.

## 10. Documentación y juego de ejemplo (criterio de aceptación de la 15C)
- [ ] El [tutorial](TUTORIAL.md) entero, de abrir el editor a empaquetar, solo con teclado y lector, sin más ayuda que los documentos.
- [ ] «La luz del faro» (`Samples/LaLuzDelFaro`), hasta el final sin mirar la pantalla, con auriculares.
- [ ] El mismo juego, hasta el final sin sonido, con los subtítulos activados en Opciones.

## 11. Hallazgos
Seis revisiones del código, módulo a módulo (ninguna Alta, unas veinticinco Medias), y una séptima sobre lo corregido, que
encontró una Alta y cuatro Medias en los propios arreglos. Las Altas y Medias están corregidas; esos últimos arreglos no han tenido otra revisión.

| Zona | Lo que pasaba | Ahora |
|---|---|---|
| Diálogos | Varios sin marco de foco, sin F1 o sin desplazamiento con letra grande; el error solo se oía | Comparten la misma base: marco, F1, desplazamiento y error a la vista |
| Barra de herramientas y paleta | Botones fuera con letra grande; no se sabía si una orden estaba disponible | Los botones pasan a otra fila; la paleta lo dice al elegirla |
| Separadores | Con el ratón solo se podían arrastrar | Menú contextual con el tamaño |
| Selección múltiple | Con el ratón exigía Ctrl | Orden Selección múltiple con clics |
| Viewport | El lector veía «escena 3D», no el actor; con verbosidad mínima no se oía la respuesta | El foco UIA está en el actor, y las respuestas se dicen siempre |
| Detalles | Campos con el mismo nombre; una lista con valores distintos aparecía vacía | Dicen su categoría; «Valores múltiples» |
| Output Log | Se cortaba con letra grande y el filtro no decía nada | Se adapta y dice cuántos mensajes hay |
| Grafo | Al borrar, el cursor se perdía | Pasa al vecino; deshacer lo devuelve |
| Interfaz | Asas pequeñas en pantallas densas; las de un control bajo se tapaban | Crecen con la escala y gana la más cercana |
| Paneles bajos | Controles fuera de la vista; al llegar con F6, el foco podía seguir oculto (Alta) | Se desplazan, siguen al foco y vuelven arriba del todo cuando cabe |
| Simular | La cámara solo se movía con teclas que no estaban en ningún menú | Doce órdenes, en el menú y en la paleta |
| Content Browser | Celdas vacías sin nombre | Llevan una raya |
| Subtítulos | No estaban en el árbol UIA | Se pueden leer con el menú cerrado |
| Volúmenes del juego | Imposibles solo con el mando | Página Sonido en Opciones |
| Franja del Runtime | Con letra grande, los datos técnicos tapaban la partida | Primero la partida; lo técnico, solo para el lector |
| Aviso al cambiar una tecla | Al 200 % podía dejar sin sitio a las opciones | Se desplaza |

Los de severidad Baja que quedan están en `docs/ACCESIBILIDAD.md`, en Limitaciones conocidas (etapa 15B).

Encontrados a mano (rellenar):

| Fecha | Con qué | Dónde | Qué pasa | Severidad |
|---|---|---|---|---|
| | | | | |
