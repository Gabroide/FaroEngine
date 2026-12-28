# Manual del editor de Faro

Faro es un motor de videojuegos que se usa entero solo con teclado, solo con ratón o con los dos, y con lector de pantalla.
Este manual explica el editor por tareas. Si es tu primera vez, empieza por el [tutorial](TUTORIAL.md).

Otros documentos:
- [Órdenes y atajos](ATAJOS.md): la lista completa, por menús.
- [Guía de grafos](GUIA-GRAFOS.md): programar sin C++, con nodos o con texto.
- [Referencia de la API](API.md): programar en C++.

## Empezar

### Qué necesitas
- Windows 10 u 11 de 64 bits y una tarjeta gráfica con Direct3D 11.
- Visual Studio 2026 con «Desarrollo para el escritorio con C++», para compilar el motor, el código de tu juego y los paquetes.

### Compilar y abrir
Desde la carpeta del motor, en una terminal:

```powershell
tools\build.cmd
```

```powershell
Binaries\x64\Development\Editor.exe
```

Lo primero que se abre es **Proyectos de Faro**, con tus proyectos recientes y las plantillas para crear uno nuevo.

| Campo | Letra de acceso | Qué se hace |
|---|---|---|
| Proyectos recientes | Alt+R | Intro abre el elegido. Supr lo quita de la lista, sin borrarlo del disco. |
| Buscar otro proyecto | Alt+B | Abre un archivo `.faroproject` de cualquier carpeta. |
| Plantilla para crear | Alt+P | Vacía, Tercera persona, Primera persona, Plataformas 2D o Juego de audio. |
| Nombre y Carpeta | Alt+N y Alt+C | Cómo se llama y dónde se guarda. |
| Crear proyecto | Alt+Y | Crea la carpeta del juego y lo abre. |

Todas las plantillas menos la vacía son juegos que ya se pueden terminar, también sin ver.

## Moverse por el editor
La ventana tiene barra de menús, barra de herramientas, paneles y barra de estado.

- **F6** y **Mayús+F6** van de panel en panel. **Tab** recorre los controles de dentro.
- Cada panel tiene su atajo. Si está oculto, lo muestra:

| Panel | Atajo | Para qué sirve |
|---|---|---|
| Viewport | Ctrl+1 | La escena 3D: elegir, mover y mirar. |
| World Outliner | Ctrl+2 | El árbol con todos los actores del nivel. |
| Detalles | Ctrl+3 | Las propiedades de lo elegido. |
| Content Browser | Ctrl+4 | Los recursos del proyecto: mallas, sonidos, grafos… |
| Output Log | Ctrl+5 | Los mensajes y los errores. |
| Historial | Ctrl+6 | Los cambios, para deshacer hasta uno concreto. |
| Grafo | Ctrl+7 | Programación visual. |
| Interfaz | Ctrl+8 | Menús y pantallas de juego. |
| Animación | Ctrl+9 | Máquinas de estados del personaje. |
| Efectos | Ctrl+Mayús+1 | Partículas. |
| Secuenciador | Ctrl+Mayús+2 | Cinemáticas. |
| Rendimiento | Ctrl+Mayús+3 | Cuánto tarda cada parte. |

- **Ctrl+Mayús+P** abre la paleta: escribe parte del nombre de cualquier orden, elígela con las flechas y pulsa Intro.
- **F1** explica el control que tiene el foco. **Ctrl+F1** lee todos los atajos vigentes.
- **Mayús+F10**, la tecla Aplicación o el botón derecho abren el menú contextual.
- **Esc** vuelve al Viewport. En un campo a medio escribir, antes descarta lo escrito.
- **Alt+Mayús+flechas** cambian el tamaño del panel activo. También se puede arrastrar el separador.

**Lo que se anuncia** queda en la barra de estado y en **Ctrl+Mayús+H**, el historial de anuncios. Cuánto habla el editor se elige
en Preferencias.

## Proyectos y niveles
Un proyecto es una carpeta con un archivo `.faroproject` y otra carpeta, `Content`, que el motor llama `/Game`.

- **Ctrl+S** guarda. En los paneles Grafo, Interfaz, Animación, Efectos y Secuenciador guarda lo que está abierto en ellos; en los demás,
  el nivel.
- **Ctrl+Alt+Mayús+N** crea otro proyecto y **Ctrl+Alt+O** abre uno. El editor se cierra y se vuelve a abrir con él.
- **Ctrl+Alt+Coma** abre los ajustes del proyecto: nombre, descripción, versión, nivel inicial y ventana.

Por ahora cada proyecto tiene un solo nivel: Nuevo nivel y Abrir nivel están en el menú, pero todavía no hacen nada.

## Actores
Todo lo que hay en un nivel es un actor. Las distancias van en centímetros. El eje X va hacia delante, el Y a la derecha y el Z hacia arriba.

### Elegir
| Con teclado | Con ratón |
|---|---|
| Tab y Mayús+Tab en el Viewport van al siguiente y al anterior; tras el último, el foco sale de la vista. | Clic en el actor. |
| Ctrl+F busca por nombre. | Clic en el World Outliner. |
| En el World Outliner, flechas. Mayús amplía; Ctrl+Espacio añade o quita. | Ctrl+clic, o un recuadro en el Viewport. |
| Ctrl+A elige todos y Esc, ninguno. | Editar > Selección múltiple con clics (Ctrl+Mayús+S): cada clic añade o quita, sin mantener teclas. |

**Ctrl+Mayús+D** describe la escena y **Ctrl+Mayús+I**, lo elegido.

### Mover, girar y escalar
Con el foco en el Viewport:
1. Elige qué hacer: **W** mueve, **E** gira y **R** escala.
2. Flechas arriba y abajo actúan en X; derecha e izquierda, en Y; Re Pág y Av Pág, en Z. Con Ctrl, el paso es la décima parte.
3. Con el ratón, arrastra el asa del eje. Esc cancela el arrastre.

**Ctrl+T** abre **Transformación exacta**: posición, giro y escala escritos con números. **Fin** apoya lo elegido en el suelo y **Mayús+Fin**,
en lo que tenga debajo. El tamaño de los pasos se cambia en Preferencias.

### Crear, copiar y ordenar
- **Insertar** crea un actor con la malla de muestra. Si tu lector usa Insertar como tecla propia, hazlo desde el menú Actores o la paleta.
- **Ctrl+D** duplica y **Supr** elimina, con el foco en el Viewport.
- **F2** en el World Outliner cambia el nombre. **El nombre importa**: es lo que se oye al chocar con el actor.
- Ctrl+X y Ctrl+V en el World Outliner, o arrastrar, cuelgan un actor de otro o lo guardan en una carpeta.
- **Ctrl+H** oculta en la vista y **Ctrl+L** bloquea para no cambiarlo sin querer.
- Actores > Colisión añade una forma para chocar. Actores > Sonido añade un sonido o una baliza.

Las balizas de meta y las reglas del nivel vienen con las plantillas. Para tener otra baliza de meta, **duplica una**: no hay orden para crearla
desde cero.

### Detalles
Muestra las propiedades de lo elegido, agrupadas por categorías.
- **Ctrl+F** busca una propiedad, **Ctrl+M** deja solo las modificadas y **Ctrl+R** devuelve la del foco a su valor de serie.
- **Intro** aplica y **Esc** descarta. Salir del campo también aplica.
- En los números, flechas arriba y abajo suman y restan un paso; Re Pág y Av Pág, diez.
- Con varios actores elegidos, lo que se escribe se aplica a todos. Si no coinciden, pone «Valores múltiples».

### Deshacer
**Ctrl+Z** y **Ctrl+Y** dicen qué deshacen y qué rehacen. En el panel Historial, Intro lleva el nivel hasta el cambio elegido. El historial guarda
200 cambios y se vacía al cerrar el editor.

## Las piezas de un juego
Con estos actores se hace un juego entero sin programar:

- **Reglas del nivel**: la vista (tercera persona, primera persona o de lado), el suelo, los fosos y los mensajes «Al empezar» y «Al terminar».
- **Inicio del jugador**: dónde aparece el personaje y hacia dónde mira.
- **Baliza de meta**: un lugar al que hay que llegar. Se visitan de menor a mayor «Orden» y solo pita la que toca. Al llegar a la última, se gana.
- **Bloques con malla y colisión**: paredes, rampas y escaleras. El personaje sube solo los escalones de hasta 45 centímetros.
- **Sonidos**: para orientarse y dar ambiente. Escribe siempre su subtítulo.

## Recursos: el Content Browser
- **Ctrl+Mayús+O** importa mallas glTF y OBJ, imágenes y sonidos WAV y OGG. Cuando otro programa cambia el archivo original, el editor lo
  reimporta solo.
- En la lista, **Intro** abre lo elegido y **Espacio** escucha un sonido. **Ctrl+I** lo describe.
- **Ctrl+Intro**, o arrastrar a la escena, coloca una malla en el nivel.
- **F2** cambia el nombre y **Ctrl+Mayús+M** mueve de carpeta; lo que use el recurso lo sigue encontrando.
- **Alt+Mayús+R** dice quién usa un recurso. **Supr** lo manda a la Papelera, después de avisar de lo que se rompería.

Mover, renombrar y eliminar recursos no se deshace con Ctrl+Z.

## Probar el juego
| Orden | Atajo | Qué hace |
|---|---|---|
| Jugar en el Viewport | Alt+P | Prueba el nivel en el sitio de la vista 3D, aunque no esté guardado. |
| Jugar en una ventana nueva | Alt+Mayús+P | Lo mismo, en una ventana aparte. |
| Simular | Alt+S | Mueve la física sin jugador. |
| Jugar el proyecto | Ctrl+Alt+F5 | Abre el juego de verdad, con lo guardado. |

Mientras se juega en el editor, **Esc** termina, **F5** hace una pausa y **Mayús+F1** pasa el teclado del juego al editor y al revés. El nivel
queda como estaba.

### Controles del juego
| Acción | Teclado | Ratón | Mando |
|---|---|---|---|
| Andar | W, A, S y D | Botón izquierdo: adelante | Palanca izquierda |
| Girar | Flechas | Mover el ratón | Palanca derecha |
| Saltar | Barra espaciadora | Botón derecho | A |
| Agacharse | C | Botón central | B |
| Centrar la cámara | R | Menú de la ventana | RB |
| Dónde está la baliza | F7 | Menú de la ventana | LB |
| Qué hay alrededor | F8 | Menú de la ventana | Cruceta arriba |
| Guardar la partida | G | Menú del juego | Cruceta abajo |
| Cargar la partida | L, dos veces | Menú del juego | Cruceta izquierda, dos veces |
| Callar al narrador | Control | Menú de la ventana | LT |
| Menú del juego | Esc | Menú de la ventana | Start |

El menú de la ventana se abre con Alt+Espacio o con un clic en la franja de texto de abajo. En el menú del juego, **Opciones** permite cambiar las teclas, los
subtítulos, el tamaño, los colores, la velocidad, los volúmenes y el narrador. Los subtítulos de los ruidos vienen apagados.

Dos diferencias al jugar dentro del editor: Esc termina la partida en vez de abrir el menú, y Guardar y Cargar están en el menú Juego.

## Comprobar la accesibilidad
**Ctrl+F7** revisa lo guardado y enseña un informe. Encuentra, por ejemplo, metas sin nombre, sonidos sin subtítulo, botones sin etiqueta,
letra con poco contraste y acciones que no se pueden hacer con teclado, ratón o mando. Cada problema dice dónde está y cómo se arregla.

No sustituye a jugar con un lector de pantalla.

## Programar
- **Grafos** (Ctrl+7): nodos en un árbol, en un lienzo o como texto. Ver la [guía de grafos](GUIA-GRAFOS.md).
- **C++**: Código > Crear módulo de juego lo prepara, y **Ctrl+Alt+F11** compila y recarga sin cerrar el editor. **F8** recorre los errores. Ver
  la [referencia](API.md).

**Límite importante**: el juego abierto en su propia ventana y el empaquetado todavía no cargan ni el código C++ ni los grafos. Lo que
programes funciona dentro del editor. Un juego para repartir se hace, por ahora, con las piezas del motor.

## Interfaz, animación, efectos y cinemáticas
Los cuatro paneles se manejan igual:

- Con el foco en el panel, **Ctrl+E** añade, **F7** comprueba, **F5** prueba o reproduce, **Ctrl+I** describe y **Ctrl+S** guarda. En el Secuenciador
  mira antes sus atajos, que son algo distintos.
- **Ctrl+T** cambia entre el árbol y el lienzo o la vista. En el Secuenciador quita y pone la vista previa.
- Los recursos nuevos se crean en el menú Editar > Content Browser, o en el menú de cada panel.

| Panel | Qué se hace |
|---|---|
| Interfaz | Botones, textos, casillas y listas, colocados con teclado o arrastrando. El orden del árbol es el de lectura. |
| Animación | Estados y transiciones que dependen de números, como la velocidad. |
| Efectos | Fuego, chispas y humo. Los destellos están limitados siempre. |
| Secuenciador | Pistas de movimiento, cámara, sonido y eventos en una línea de tiempo. |

El juego terminado aún no puede cargar interfaces hechas en el panel Interfaz.

## Entregar el juego
**Ctrl+Alt+Mayús+F5** empaqueta: pide una carpeta, compila y deja dentro el programa, sus datos y `LEEME.html` con los controles. Mientras tanto se
puede seguir trabajando; **Ctrl+Alt+Mayús+F7** dice cuánto lleva. La primera vez puede tardar varios minutos.

Reparte la carpeta entera, no solo el `.exe`. Quien juegue no necesita instalar nada.

## Adaptar el editor
**Ctrl+Coma** abre las preferencias, con buscador: cuánto habla, fuente, tamaño del texto, colores, grosor del marco de foco, sonidos,
animaciones y pasos del Viewport. **Ctrl+Mayús+Coma** abre los volúmenes.

El editor respeta el alto contraste, la escala, el tamaño del texto y «reducir animaciones» de Windows.

**Cambiar atajos**: cierra el editor y edita `Saved/Config/EditorShortcuts.json`. Si dos órdenes chocan, el editor lo dice al arrancar.

## Desde la línea de órdenes
| Orden | Qué hace |
|---|---|
| `Editor.exe <archivo.faroproject>` | Abre ese proyecto. |
| `Editor.exe --validar <informe.md> [proyecto]` | Escribe el informe de accesibilidad. Termina con código 1 si hay errores. |
| `Editor.exe --empaquetar <carpeta> <proyecto>` | Empaqueta el juego. |
| `Editor.exe --cocinar <carpeta> [proyecto]` | Prepara solo los recursos. |
| `Editor.exe --exportar-atajos <archivo.md>` | Escribe la tabla de órdenes. |
| `Runtime.exe --proyecto <proyecto>` | Juega el proyecto. |

## Si algo va mal
- **No sé dónde está el foco**: pulsa F1, o Esc para volver al Viewport.
- **He perdido un anuncio**: Ctrl+Mayús+H.
- **Una orden sale como no disponible**: suele faltar algo elegido, o el foco está en otro panel.
- **El narrador del juego y mi lector hablan a la vez**: F6 en el juego cambia cuándo habla el narrador.
- **Un sonido no se oye**: comprueba los volúmenes, y que «Sonar al empezar» esté marcado en Detalles.
- **Algo falla sin explicación**: el motivo está en el Output Log, Ctrl+5.
