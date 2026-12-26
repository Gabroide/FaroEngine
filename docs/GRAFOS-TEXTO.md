# Grafos como texto

Cada grafo se puede ver y editar de tres maneras: árbol, lienzo y texto. Las tres enseñan lo mismo. En el panel Grafo,
**Ctrl+T** pasa de una a otra y **Ctrl+Mayús+T** va directamente al texto o sale de él.

```
grafo de APuerta

variable Veces: entero = 0

evento BeginOverlap
    Veces = 3
    si IsDoorOpen() entonces
        CloseDoor()
    si no
        OpenDoor(Angle: 90)
        esperar 2
        CloseDoor()
    fin
fin

comentario "Se abre al acercarse y se cierra sola"
```

## Reglas generales
- Una instrucción por línea. La sangría es libre: se pone sola al aplicar el texto.
- Las palabras de la sintaxis van siempre en español, sea cual sea el idioma del editor, para que un grafo se lea igual en
  todos los equipos. Mayúsculas y acentos dan igual: `sí`, `Si` y `SI` son lo mismo.
- Los nombres de funciones, variables y eventos se escriben como en C++. Si llevan espacios o coinciden con una palabra de la
  sintaxis, van entre comillas simples: `'Mi puerta' = sí`.
- El archivo guarda el grafo, no el texto. Por eso no se conservan ni la sangría propia ni las líneas en blanco, y no hay notas con
  `//`: se perderían. Para una nota, usa `comentario`.

## Fuera de los eventos

| Se escribe | Qué es |
|---|---|
| `grafo de Clase` | La clase del grafo. Se puede quitar, pero no cambiar. |
| `variable Nombre: tipo = valor` | Una variable del grafo. El valor inicial se puede omitir y tiene que ser fijo. |
| `valor @etiqueta = consulta` | Un valor que se usa en varios sitios, como `valor @abierta = IsDoorOpen()`. Se usa escribiendo `@abierta`. |
| `evento Nombre` … `fin` | Lo que se ejecuta al ocurrir un evento: `BeginPlay`, `Tick`, `BeginOverlap`, `Hit`… |
| `evento Nombre(Dato: tipo, …)` … `fin` | Un evento propio, con los datos que recibe. |
| `suelto` … `fin` | Instrucciones que aún no cuelgan de ningún evento. No se ejecutan, pero no se pierden. |
| `comentario "texto"` | Un comentario del lienzo. |

Tipos: `lógico`, `entero`, `decimal`, `texto`, `nombre`, `texto_traducible`, `vector`, `rotación`, `color` y `objeto Clase`.

## Dentro de un evento

| Se escribe | Qué hace |
|---|---|
| `Función(Dato: valor, …)` | Llama a una función. También valen los valores en orden, sin nombre. Lo que no se escribe toma su valor de partida. |
| `Función(…) en objeto` | La llama en otro objeto, como `CloseDoor() en OtraPuerta`. |
| `Clase::Función(…)` | Una función que no es de la clase del grafo. |
| `Variable = valor` | Cambia una variable. |
| `esperar segundos` | Espera y luego sigue. |
| `si condición entonces` … `si no` … `fin` | Elige un camino. `si no` es opcional y también se puede escribir `sino`. |
| `secuencia`, `paso` …, `paso` …, `fin` | Hace cada paso por orden. De 2 a 16. |
| `repetir desde 1 hasta 5` … `fin` | Repite lo de dentro. Lo que sigue a `fin` se ejecuta al acabar. |
| `lanzar Evento(…)` | Lanza un evento propio. |
| `ir a @etiqueta` | Sigue en la instrucción que lleva esa etiqueta delante: `@otra_vez esperar 1`. Una instrucción no puede volver a sí misma: entre las dos tiene que haber otra. |

Detrás de un `si`, de una `secuencia` o de un `ir a` no puede ir nada: en el grafo tampoco tienen salida. Para seguir después de un
`si`, ponlo en el primer `paso` de una `secuencia`.

## Valores
- `sí`, `no`, números con punto decimal (`2.5`), `infinito`, `-infinito` e `indefinido`.
- Texto entre comillas dobles. Dentro, `\n` es un salto de línea, `\t` un tabulador, `\"` unas comillas, `\\` una barra y `\x01` un
  carácter por su número.
- `vector(x, y, z)`, `rotación(pitch, yaw, roll)`, `color(rojo, verde, azul, alfa)` y `ninguno` para un objeto vacío.
- El nombre de una variable, o una consulta: `IsDoorOpen()`.
- Un dato de un evento: `BeginOverlap.OtherActor`.
- El resultado de una acción anterior: se le pone una etiqueta, `@empujar Push(…)`, y se usa `@empujar.Result`. La vuelta de un
  `repetir` etiquetado es `@bucle.Index`.

El editor pone etiquetas `@nodo5` solo donde hacen falta. Se pueden cambiar por otras, pero el grafo no guarda esos nombres.

## Aplicar, corregir y deshacer
- El texto se aplica con **Mayús+F7**, y también solo al cambiar de vista o de panel, guardar, comprobar o probar. Todo lo escrito es un único
  paso de deshacer del grafo.
- Los nodos que siguen en el texto conservan su sitio en el lienzo y sus puntos de ruptura. Los nuevos se colocan junto al anterior.
- Si hay errores no se aplica nada. La lista «Problemas del grafo» los enseña con línea y columna, y **F8** y **Mayús+F8** van de uno a
  otro. Se puede salir del texto: lo escrito se conserva y las otras vistas enseñan el último grafo válido, sin dejar cambiarlo hasta
  corregir el texto o descartarlo (Grafo > Texto y problemas > Descartar lo escrito).
- **Ctrl+Z** deshace primero lo escrito y, cuando no queda nada, los cambios del grafo.

Código: `Scripting/Public/Graph/GraphText.h`.
