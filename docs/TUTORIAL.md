# Tutorial: tu primer juego

Vas a hacer un juego corto de principio a fin: un paseo con cuatro balizas que se visitan de oído o con la vista. Partirás de una plantilla,
añadirás una baliza y un obstáculo, cambiarás los mensajes, lo comprobarás y lo empaquetarás.

- **Tiempo**: el que necesites. Puedes guardar con **Ctrl+S** y seguir otro día.
- **Todo está explicado con teclado.** Al final de cada parte se dice cómo hacerlo con ratón.
- Las frases entre «comillas» son lo que dice el editor. Puede cambiar alguna palabra según tu lector y tu verbosidad.
- Si te pierdes: **F1** explica dónde estás, **Esc** vuelve al Viewport y **Ctrl+Mayús+H** repite los últimos anuncios.
- Si te equivocas: **Ctrl+Z** deshace el último cambio del nivel.

Antes de empezar, compila y abre el editor como dice el [manual](MANUAL.md#compilar-y-abrir). Se recomiendan auriculares.

## 1. Crear el proyecto
Al abrirse, el editor muestra la ventana «Proyectos de Faro».

1. Pulsa **Alt+P** para ir a «Plantilla para crear».
2. Con las flechas, elige **Tercera persona**.
3. Pulsa **Alt+N**, borra el nombre propuesto y escribe `Paseo`.
4. Pulsa **Alt+Y**, «Crear proyecto».

El editor se abre con tu juego. El título de la ventana empieza por «Paseo».

*Con ratón*: clic en la plantilla, clic en el nombre para cambiarlo y botón Crear proyecto.

## 2. Jugarlo tal como está
1. Pulsa **Ctrl+1** para ir al Viewport.
2. Pulsa **Alt+P**. Oirás «Empieza la partida» y las instrucciones.
3. Pulsa **F7**: dice qué baliza toca, hacia dónde está y a cuántos metros.
4. Gira con las flechas izquierda y derecha hasta que F7 diga que está delante, y mantén **W** para andar.
5. Al llegar oirás «Llegas a: baliza del campo. 1 de 3.», y cuál es la siguiente.
6. La segunda está en alto. Se sube por la escalera, que está en el lado del inicio, o por la rampa, en el lado contrario. **F8** dice qué hay alrededor.
   El personaje sube los escalones solo.
7. Pulsa **Esc** cuando quieras. Dirá «Partida terminada. El nivel está como lo dejaste.»

*Con ratón*: Juego > Jugar en el Viewport. Mover el ratón gira y mantener el botón izquierdo avanza.

## 3. Conocer el nivel
1. Pulsa **Ctrl+2** para ir al World Outliner. Es un árbol con todo lo que hay.
2. Recórrelo con las flechas. Encontrarás tres balizas, una escalera de cuatro piezas, una pared, una plataforma, una rampa, el inicio del jugador
   y las reglas del nivel.

Esos nombres son los que se oyen durante el juego.

## 4. Añadir una baliza
Se hace copiando una que ya existe.

1. Pulsa **Ctrl+1** y después **Ctrl+F**. Escribe `detrás` y pulsa **Intro**. Dirá «Seleccionado baliza de detrás de la pared».
2. Pulsa **Ctrl+D** para duplicarla. Dirá «Duplicados 1 actores: GoalPoint_1, seleccionados», y que se solapa con la primera, porque está casi en el
   mismo sitio.
3. Pulsa **Ctrl+T** para abrir «Transformación exacta».
4. Escribe la posición. Las letras de acceso son **Alt+X**, **Alt+Y** y **Alt+Z**:
   - Posición X: `0`
   - Posición Y: `900`
   - Posición Z: `0`
5. Pulsa **Intro**. Dirá «GoalPoint_1 movido a X 0, Y 900, Z 0 centímetros» y «Ya no se solapa con ningún actor».

Ahora, el nombre:

6. Pulsa **Ctrl+2**. El foco debe estar en `GoalPoint_1`. Si no lo está, escribe sus primeras letras.
7. Pulsa **F2**, escribe `baliza del jardín` y pulsa **Intro**. Dirá «GoalPoint_1 se llama ahora baliza del jardín.»

Y sus propiedades:

8. Pulsa **Ctrl+3** para ir a Detalles y **Ctrl+F** para buscar. Escribe `orden`.
9. Pulsa **Tab** hasta llegar al campo «Orden», escribe `4` y pulsa **Intro**. Dirá «Orden: 4.»
10. Pulsa **Ctrl+F**, borra lo que haya y escribe `pitido`. Con **Tab**, ve al campo «Tono del pitido», escribe `440` y pulsa **Intro**. Dirá «Tono del
    pitido: 440 hercios.» Así esta baliza suena más grave y se reconoce.

*Con ratón*: clic en la baliza en el World Outliner; Actores > Duplicar; Editar > Transformar > Transformación exacta; clic en el nombre ya elegido para
cambiarlo; y clic en cada campo de Detalles.

## 5. Añadir un obstáculo
Un seto entre las dos últimas balizas obligará a dar un rodeo.

1. Pulsa **Ctrl+1** y **Ctrl+F**. Escribe `pared`, baja con las flechas hasta «pared», no hasta la baliza, y pulsa **Intro**.
2. Pulsa **Ctrl+D**. La copia se llama «pared_1».
3. Pulsa **Ctrl+T** y escribe X `-450`, Y `500` y Z `125`. Pulsa **Intro**.
4. Pulsa **Ctrl+2** y **F2**, escribe `seto` y pulsa **Intro**.

Al chocar con él se oirá «Choque: seto.»

## 6. Cambiar los mensajes
1. Pulsa **Ctrl+1** y **Ctrl+F**. Escribe `reglas` y pulsa **Intro**.
2. Pulsa **Ctrl+3** y **Ctrl+F**. Borra lo que haya y escribe `al empezar`.
3. Con **Tab**, ve al campo «Al empezar». Pulsa **Ctrl+A** para elegir el texto que tiene y escribe el tuyo. Por ejemplo:
   `Visita las cuatro balizas. Avanza con W y gira con las flechas. F7 dice dónde está la siguiente y F8, qué hay alrededor.`
4. Pulsa **Intro**.
5. Haz lo mismo con el campo «Al terminar». Por ejemplo: `Has llegado al jardín. ¡Fin del paseo!`

Di siempre qué hay que hacer y con qué teclas: es lo primero que oye quien juega.

## 7. Guardar y comprobar
1. Pulsa **Ctrl+S**. Dirá «Nivel guardado, con 14 actores.»
2. Pulsa **Ctrl+F7**. Se abre el «Informe de accesibilidad», que se lee con las flechas. Debe decir «No se ha encontrado ningún problema».
3. Pulsa **Esc** para cerrarlo.

Si dice que una meta o un objeto no tienen nombre, vuelve al paso 7 de la parte 4 o al paso 4 de la parte 5, guarda y repite.

## 8. Jugar tu versión
1. Pulsa **Ctrl+1** y **Alt+P**.
2. Llega a las cuatro balizas. Tras la tercera, si vas en línea recta chocarás con el seto. **F8** dice por qué lado queda libre.
3. Al llegar a la última oirás tu mensaje final.
4. Pulsa **Esc** para terminar.

Pruébalo también con los ojos cerrados y con el sonido apagado: las dos formas tienen que servir.

## 9. Presentarlo y empaquetarlo
1. Pulsa **Ctrl+Alt+Coma** para abrir los ajustes del proyecto.
2. El foco empieza en el buscador. Pulsa **Tab** hasta «Descripción», escribe de qué va tu juego y pulsa el botón **Aceptar**.
3. Pulsa **Ctrl+Alt+F5**. El juego se abre en su propia ventana, como lo verá quien lo reciba. **Esc** abre su menú y dentro está Opciones. Ciérralo con
   **Alt+F4** antes de seguir.
4. Pulsa **Ctrl+Alt+Mayús+F5** para empaquetarlo y elige una carpeta. La primera vez puede tardar varios minutos.
   **Ctrl+Alt+Mayús+F7** dice cuánto lleva.
5. Al terminar dirá «Juego empaquetado en» y la carpeta. Dentro está el juego, con un archivo `LEEME.html` que explica los controles.

Para dárselo a alguien, copia la carpeta entera.

## Y ahora
- **Juega el ejemplo**: pulsa **Ctrl+Alt+O**, después **Alt+B**, y abre `Samples\LaLuzDelFaro\LaLuzDelFaro.faroproject`. Añade a lo que ya
  sabes sonidos de ambiente que orientan, una casa en la que se entra y un efecto de fuego. Mira en Detalles cómo está hecho.
- **Programa** algo con la [guía de grafos](GUIA-GRAFOS.md) o con la [referencia de C++](API.md).
- **Consulta** el resto del editor en el [manual](MANUAL.md).
