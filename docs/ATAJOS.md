# Órdenes y atajos del editor

Todas las órdenes del editor, por menús, con el atajo de serie. Esta página la genera el propio editor con
`python tools/generar_docs.py`: no la cambies a mano. Cómo se usan está en el [manual](MANUAL.md).

- Un atajo puede repetirse en paneles distintos: vale el del panel que tiene el foco.
- «Sin atajo» no quiere decir que haga falta el ratón: la orden está en su menú y en la paleta, **Ctrl+Mayús+P**.
- Los atajos vigentes en tu equipo, con tus cambios, se leen en el editor con **Ctrl+F1**.

## Archivo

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

## Editar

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

## Ver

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

## Actores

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

## Construir

| Orden | Atajo | Descripción |
|---|---|---|
| Construir todo | sin atajo | Construye iluminación, navegación y scripts. |

## Juego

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

## Código

| Orden | Atajo | Descripción |
|---|---|---|
| Compilar y recargar | Ctrl+Alt+F11 | Compila el código del juego y sustituye el que está en uso sin cerrar el editor. Los actores del nivel conservan sus valores. |
| Cancelar la compilación | sin atajo | Detiene la compilación en marcha y deja el código que ya estaba cargado. |
| Error siguiente | F8 | Va en el Output Log al siguiente error de compilación y lo lee: archivo, línea y mensaje. |
| Error anterior | Mayús+F8 | Va en el Output Log al error de compilación anterior y lo lee: archivo, línea y mensaje. |
| Crear módulo de juego | sin atajo | Crea en la carpeta Game un proyecto de C++ para el juego, con un actor de ejemplo. |
| Abrir en Visual Studio | sin atajo | Abre el código del juego para editarlo. |

## Grafo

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

## Interfaz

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

## Animación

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

## Efectos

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

## Cinemática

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

## Herramientas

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

## Ayuda

| Orden | Atajo | Descripción |
|---|---|---|
| Ayuda del elemento con el foco | F1 | Explica el control o panel con el foco y los atajos que sirven ahí. |
| Atajos de teclado | Ctrl+F1 | Muestra todos los atajos de teclado y los avisos del archivo de atajos. |
| Historial de anuncios | Ctrl+Mayús+H | Muestra los últimos anuncios del editor, también los que la verbosidad calló. |
| Acerca de Faro Editor | sin atajo | Muestra la versión y el propósito del editor. |
