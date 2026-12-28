# Guía de grafos

Un grafo dice qué hace un actor cuando ocurre algo, sin escribir C++. Se puede ver de tres maneras, y las tres son el mismo grafo:

- **Árbol**: cada evento con sus pasos debajo, por orden. Lo más cómodo con lector de pantalla.
- **Lienzo**: cajas unidas por cables.
- **Texto**: se escribe como un programa corto. La sintaxis completa está en [Grafos como texto](GRAFOS-TEXTO.md).

**Ctrl+T** pasa de una a otra, y **Ctrl+Mayús+T** va directamente al texto o vuelve de él.

## Ideas básicas
- **Evento**: cuándo ocurre. Es donde empieza todo.
- **Nodo**: un paso, como llamar a una función o esperar.
- **Pin**: una entrada o una salida de un nodo. Los de ejecución dicen qué va después; los de datos llevan un valor.
- **Cable**: une dos pines que encajan.
- **Variable**: un valor que el grafo recuerda.
- **Clase**: a qué tipo de actor pertenece el grafo. De ella salen las funciones que puede llamar.

### Los eventos del motor
| Se escribe | Cuándo ocurre |
|---|---|
| `BeginPlay` | Al empezar a jugar. |
| `Tick` | En cada fotograma. |
| `EndPlay` | Al terminar de jugar. |
| `BeginOverlap` | Al entrar algo en la zona del actor. |
| `EndOverlap` | Al salir algo de la zona. |
| `Hit` | Al chocar. |

Además puedes crear eventos propios.

### Lo que sabe hacer cualquier actor
| Función | Qué hace |
|---|---|
| `AnnounceToPlayer(Message, bInterrupt)` | Le dice algo a quien juega, por su lector o por el narrador. |
| `ShowSubtitle(Speaker, Text, bSound)` | Escribe un subtítulo. `bSound` es sí para un ruido. |
| `GetActorLocation()` y `SetActorLocation(NewLocation)` | Lee o cambia la posición. |
| `GetActorRotation()` y `SetActorRotation(NewRotation)` | Lee o cambia el giro. |
| `Destroy()` | Quita el actor. |

Una clase de C++ añade las suyas con `FARO_FUNCTION`: ver la [referencia](API.md).

## Tu primer grafo, con texto
1. **Ctrl+7** lleva al panel Grafo.
2. En el menú Grafo, elige **Nuevo grafo** y la clase `AActor`.
3. Pulsa **Ctrl+Mayús+T** para verlo como texto y escribe esto debajo de la primera línea:

```grafo
grafo de AActor

evento BeginPlay
    AnnounceToPlayer(Message: "Has llegado a la isla.", bInterrupt: no)
fin
```

4. Pulsa **Mayús+F7** para aplicarlo. Si hay un error, **F8** va hasta él y lo lee.
5. Pulsa **F7** para comprobarlo.
6. Pulsa **F5** para probarlo. Se usa un actor aparte: el nivel no cambia. Lo que se diría a quien juega queda en el Output Log, **Ctrl+5**.
7. Pulsa **Mayús+F5** para terminar la prueba y **Ctrl+S** para guardar.

## El mismo grafo, con el árbol o el lienzo
Con teclado:
1. **Ctrl+E** abre el buscador de nodos. Escribe «empezar» y elige «Al empezar a jugar».
2. **Ctrl+Intro** añade el siguiente, ya conectado. Escribe «anunciar» y elige «Anunciar al jugador».
3. Ve al pin «Mensaje» con flecha abajo y pulsa **Intro** para escribir el texto.

Con ratón: botón derecho en el vacío para añadir un nodo y arrastrar de un pin a otro para conectarlos. También vale un clic en cada pin.

Para conectar dos nodos que ya existen sin ratón, elige un pin y pulsa **Ctrl+Mayús+Intro**: sale una lista con los pines que encajan.
**Ctrl+G** va al otro extremo de un cable y **Ctrl+I** lo cuenta todo del nodo elegido.

## Decidir y recordar
Una variable lógica recuerda si algo ya ha pasado:

```grafo
grafo de AActor

variable YaSaludado: lógico = no

evento BeginOverlap
    si YaSaludado entonces
        ShowSubtitle(Speaker: "Loro", Text: "¡Otra vez tú!", bSound: no)
        AnnounceToPlayer(Message: "El loro dice: ¡otra vez tú!", bInterrupt: no)
    si no
        YaSaludado = sí
        AnnounceToPlayer(Message: "Un loro te mira desde la barandilla.", bInterrupt: no)
    fin
fin
```

Un subtítulo no se lee en voz alta, porque normalmente lo que escribe ya suena. Si no hay voz grabada, anúncialo también, como aquí.

## Esperar, repetir y crear eventos
```grafo
grafo de AActor

evento BeginPlay
    lanzar Avisar(Texto: "La plataforma sube en dos segundos.")
    esperar 2
    SetActorLocation(NewLocation: vector(0, 0, 200))
    lanzar Avisar(Texto: "La plataforma está arriba.")
fin

evento Avisar(Texto: texto)
    AnnounceToPlayer(Message: Avisar.Texto, bInterrupt: no)
fin
```

- Un evento con datos, como `Avisar`, solo se crea en el texto.
- `esperar` no detiene el juego: solo lo que viene detrás de ella en ese evento.
- `repetir desde 1 hasta 5` hace todas las vueltas seguidas, en el mismo instante.
- Detrás de un `si` no puede ir nada. Para seguir después, usa una `secuencia`:

```grafo
grafo de AActor

variable Abierta: lógico = no

evento BeginOverlap
    secuencia
    paso
        si Abierta entonces
            AnnounceToPlayer(Message: "La puerta ya está abierta.", bInterrupt: no)
        si no
            Abierta = sí
        fin
    paso
        ShowSubtitle(Speaker: "Puerta", Text: "chirrido", bSound: sí)
    fin
fin
```

## Encontrar un fallo
1. Ve al nodo que te interesa y pulsa **F9**: es un punto de ruptura. La prueba se parará justo antes.
2. **F5** empieza la prueba. Al pararse dice el nodo y los valores que va a usar.
3. **F10** da un paso. **F5** continúa.
4. **Ctrl+F5** lanza el evento que elijas, por ejemplo `BeginOverlap`, sin tener que provocarlo.
5. La lista «Variables de la prueba» enseña cuánto vale cada una.

Problemas frecuentes:

| Qué pasa | Por qué |
|---|---|
| «El grafo lleva demasiado tiempo sin terminar» | Hay un bucle que no acaba nunca. Pon una `esperar` dentro. |
| Dos pines no encajan | Son de tipos distintos. En el lienzo llevan un aspa; en la lista de Ctrl+Mayús+Intro no salen. |
| El grafo se ha quedado de solo lectura | Hay errores en el texto. Corrígelos con F8, o usa Grafo > Texto y problemas > Descartar lo escrito. |

## Lo que todavía no se puede
- No hay nodos para sumar, comparar ni convertir valores. Hazlo en una función de C++ y llámala desde el grafo.
- Un grafo aún no se coloca en el nivel ni funciona en el juego terminado. Se prueba en su panel, y desde C++ con `SpawnGraphActor`.
- Una clase de grafo no puede partir de otra.
