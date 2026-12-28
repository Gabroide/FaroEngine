# Referencia de la API

Cómo programar un juego de Faro en C++, qué hay exportado en C, y el índice de todas las cabeceras públicas. El detalle de cada función está en su
cabecera, comentado en español; aquí se explica por dónde empezar y dónde buscar.

- [Primeros pasos en C++](#primeros-pasos-en-c)
- [Lo que más se usa](#lo-que-más-se-usa)
- [API de C](#api-de-c)
- [Índice de cabeceras](#índice-de-cabeceras)

## Primeros pasos en C++

### Crear el módulo
1. En el editor, **Código > Crear módulo de juego**. Crea la carpeta `Game` en tu proyecto, con un actor de ejemplo.
2. **Código > Abrir en Visual Studio**, o usa el editor que prefieras: todo lo que haya en `Game/Source` se compila.
3. **Ctrl+Alt+F11** compila y recarga. Los actores del nivel conservan lo que hayas cambiado en Detalles.
4. Si hay errores, **F8** los recorre y los lee.
5. **Actores > Añadir actor de juego** coloca tu clase en el nivel, y **Alt+P** la prueba.

El juego en su propia ventana y el empaquetado todavía no cargan este código: funciona dentro del editor.

### Un actor completo
Una estrella que da puntos al tocarla. `Estrella.h`:

```cpp
#pragma once

#include "GameFramework/Actor.h"

namespace Faro
{
    class USphereComponent;

    class AEstrella : public AActor
    {
        FARO_CLASS(AEstrella, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AEstrella", "estrella"),
                           FARO_TEXT("Tipos", "AEstrella.Description", "Da puntos al tocarla y desaparece."))
    public:
        AEstrella();

        FARO_PROPERTY("Estrella", int32, Points, .DisplayName(FARO_TEXT("AEstrella", "Points", "Puntos"))) = 10;

    protected:
        void BeginPlay() override;

    private:
        USphereComponent* Zone = nullptr; // lo mantiene vivo la lista de componentes del actor
    };
}
```

`Estrella.cpp`:

```cpp
#include "Estrella.h"

#include "Components/ShapeComponents.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(AEstrella);

    AEstrella::AEstrella()
    {
        Zone = CreateDefaultSubobject<USphereComponent>("Zona");
        Zone->CollisionProfile = Physics::ECollisionProfile::Trigger; // se entra en ella sin chocar
        SetRootComponent(Zone);
    }

    void AEstrella::BeginPlay()
    {
        Super::BeginPlay();
        Zone->OnBeginOverlap.Add([this](UPrimitiveComponent*, UPrimitiveComponent*)
        {
            AnnounceToPlayer(FString::Printf("Estrella: {} puntos.", Points), false);
            Destroy();
        });
    }
}
```

Las pruebas del motor (`Tests/Private/DocsTests.cpp`) compilan y ejecutan este mismo actor, salvo su nombre accesible.

### Las macros
| Macro | Dónde va | Para qué |
|---|---|---|
| `FARO_CLASS(Clase, Base)` | Al principio de la clase | La da a conocer al editor, al guardado y a los grafos. |
| `FARO_IMPLEMENT_CLASS(Clase)` | En un solo `.cpp` | La registra. Sin ella, el editor no la ve. |
| `FARO_ACCESSIBILITY(Nombre, Descripción)` | Detrás de `FARO_CLASS` | Cómo se llama y qué es, para quien usa un lector. |
| `FARO_PROPERTY(Categoría, Tipo, Nombre, …)` | En la clase | Sale en Detalles y se guarda. Admite `.DisplayName`, `.Tooltip`, `.Units`, `.Range`, `.Step`… |
| `FARO_FUNCTION(Categoría, Nombre, …)` | Antes de la función | La pueden llamar los grafos. |
| `FARO_ENUM` y `FARO_STRUCT` | En vez de `enum` y dentro de un `struct` | Lo mismo para enumeraciones y estructuras. |
| `FARO_TEXT(Espacio, Clave, Texto)` | Donde haya un texto visible | Lo hace traducible. |

### Reglas que conviene saber
- Prefijos: `A` actores, `U` objetos, `F` estructuras, `E` enumeraciones, `I` interfaces y `T` plantillas.
- Centímetros, grados y segundos. X delante, Y derecha, Z arriba.
- Un `UObject` no se borra con `delete`: un actor se quita con `Destroy()`, y de lo demás se ocupa el recolector de memoria. Para guardar un
  puntero a algo que puede desaparecer, usa `TWeakObjectPtr`.
- El mundo, los actores y la interfaz se usan solo desde el hilo principal.
- No hay excepciones: las funciones que pueden fallar devuelven `bool` y explican el motivo en un `FString& OutError`, escrito para leerse en voz alta.
- La DLL del juego y el editor tienen que estar compilados con la misma configuración. Si no, el editor la rechaza y lo dice.

## Lo que más se usa

| Quiero… | Se usa | Cabecera |
|---|---|---|
| Hacer algo en cada fotograma | `AActor::Tick` | `GameFramework/Actor.h` |
| Crear un actor durante la partida | `UWorld::SpawnActor<T>` | `GameFramework/World.h` |
| Hacer algo más tarde | `FTimerManager` | `TimerManager.h` |
| Saber qué ha entrado en una zona | `UPrimitiveComponent::OnBeginOverlap` | `Components/PrimitiveComponent.h` |
| Saber contra qué se ha chocado | `UPrimitiveComponent::OnHit` | `Components/PrimitiveComponent.h` |
| Decir algo a quien juega | `AnnounceToPlayer` | `Accessibility/GameAnnouncer.h` |
| Escribir un subtítulo | `ShowSubtitle` | `UI/Subtitles.h` |
| Reproducir un sonido en un sitio | `UAudioComponent` | `Components/AudioComponent.h` |
| Guiar de oído | `UAudioBeaconComponent` | `Components/AudioComponent.h` |
| Describir lo que hay alrededor | `USonarComponent` | `Components/SonarComponent.h` |
| Hacer menús | `UWidget` y `FWidgetNavigator` | `UI/Widget.h` |
| Guardar la partida | `USaveGame` | `SaveGame/SaveGame.h` |
| Escribir en el registro | `FARO_LOG` | `Log.h` |

### Accesibilidad desde el código
- **Todo lo que pasa se dice.** Usa `AnnounceToPlayer` para lo que se ve y no suena, y subtítulo para lo que suena y no se ve.
- **No interrumpas** salvo en un peligro: `bInterrupt` corta lo que se esté diciendo.
- **Da nombre** a cada clase, propiedad y control. Una propiedad sin `DisplayName` se lee con el nombre del código, en inglés.
- **Un control sin nombre** se avisa en el registro al enseñar la pantalla, y Ctrl+F7 lo encuentra en lo guardado.

## API de C
El motor **no tiene una API de C para complementos**. Las clases se comparten en C++, por eso el juego y el editor deben compilarse igual.

Solo hay una función con enlace de C. La exporta la DLL del juego y la escribe la macro `FARO_IMPLEMENT_GAME_MODULE()`, que va una sola vez por juego:

```c
const char* FaroGameModuleInfo(void);
```

Devuelve el texto `FaroGameModule`, la versión de la interfaz y la configuración, separados por espacios: por ejemplo, `FaroGameModule 1 Development`.
El editor la llama antes de usar nada de la DLL y, si no coincide con la suya, no la carga. El texto es constante: no hay que liberarlo.

No hace falta llamarla ni escribirla a mano. Está en `GameModule.h`, del módulo Scripting.

## Índice de cabeceras
La ruta es la que se escribe en `#include`. Los módulos están ordenados de abajo arriba: cada uno solo usa los de antes que necesita. Los detalles de
diseño están en [ARQUITECTURA.md](ARQUITECTURA.md).

<!-- indice: inicio -->

### Core: tipos, matemáticas, textos, reflexión, archivos y tareas

| Cabecera | Para qué sirve |
|---|---|
| `Assert.h` | Aserciones del motor: check, checkf, verify y ensure. |
| `Async/JobSystem.h` | Sistema de trabajos sencillo con hilos de trabajo. |
| `Containers/Array.h` | TArray, la lista dinámica del motor. |
| `CoreModule.h` | Identidad del módulo Core. |
| `CoreTypes.h` | Tipos básicos del motor. |
| `Delegate.h` | Delegados: "llama a esto cuando pase X", sin que quien avisa conozca a quien escucha. |
| `FaroBuild.h` | Identidad de la configuración de compilación. |
| `FileSystem/VirtualFileSystem.h` | Rutas virtuales /Game/... y /Engine/... mapeadas a carpetas reales. |
| `Guid.h` | Identificador único global de 128 bits (FGuid). |
| `Json/Json.h` | Lector y escritor de JSON mínimo (árbol de valores en memoria). |
| `LinearAllocator.h` | Asignador lineal ("bump allocator"), pensado para datos de un fotograma. |
| `Log.h` | Registro de mensajes con categorías, niveles y destinos ("sinks"). |
| `Math/Color.h` | Colores. |
| `Math/FaroMath.h` | Incluye todo el módulo de matemáticas de una vez. |
| `Math/MathUtility.h` | Constantes y funciones matemáticas escalares (FMath). |
| `Math/Matrix44.h` | Matriz 4x4 de floats. |
| `Math/Quat.h` | Cuaternión de rotación. |
| `Math/Rotator.h` | Rotación expresada como tres ángulos en GRADOS (la forma "humana"). |
| `Math/Transform.h` | Escala, rotación y traslación de un objeto (lo que muestra el panel Detalles). |
| `Math/Vector2.h` | Vector de 2 componentes (coordenadas de pantalla, UV, tamaños 2D). |
| `Math/Vector3.h` | Vector de 3 componentes: posiciones (cm), direcciones, escalas. |
| `Math/Vector4.h` | Vector de 4 componentes: coordenadas homogéneas (W = 1 punto, W = 0 dirección) y datos que se envían a la GPU en grupos de cuatro floats. |
| `Memory.h` | Reserva de memoria del motor, con seguimiento de fugas en Debug. |
| `Paths.h` | Rutas básicas del motor. |
| `PoolAllocator.h` | Asignador de bloques del mismo tamaño ("pool"). |
| `Profiler.h` | Perfilador de CPU y GPU por sistema (etapa 15A). |
| `Reflection/Enum.h` | UEnum: la descripción en tiempo de ejecución de una enumeración FARO_ENUM. |
| `Reflection/Function.h` | FFunction, la descripción de una función miembro reflejada. |
| `Reflection/ObjectRef.h` | FObjectRef: un objeto cualquiera visto a través de la reflexión. |
| `Reflection/Property.h` | FProperty, la descripción de una variable miembro reflejada. |
| `Reflection/PropertyMeta.h` | Metadatos de propiedades y funciones reflejadas. |
| `Reflection/Reflection.h` | Incluye todo el sistema de reflexión. |
| `Reflection/ReflectionMacros.h` | Macros FARO_CLASS, FARO_STRUCT, FARO_ENUM, FARO_PROPERTY y FARO_FUNCTION. |
| `Reflection/Registry.h` | FReflectionRegistry: catálogo de todos los tipos reflejados. |
| `Reflection/Struct.h` | UStruct y UClass: la descripción en tiempo de ejecución de un tipo reflejado. |
| `Reflection/Value.h` | Tipos de propiedad reflejables y FValue, el valor genérico. |
| `Serialization/BinarySerializer.h` | Formato binario versionado para assets cocinados. |
| `Serialization/JsonSerializer.h` | Guarda y carga cualquier struct o clase reflejada en JSON legible. |
| `Serialization/MemoryArchive.h` | Escritura y lectura de bytes en memoria (base del formato binario). |
| `Serialization/Serialization.h` | Punto de entrada de la serialización: incluye los dos formatos y declara lo que comparten. |
| `String/FaroString.h` | FString, la cadena de texto del motor. |
| `String/Name.h` | FName, nombre internado. |
| `String/Text.h` | FText, texto visible y localizable. |
| `String/TextLocalization.h` | Tablas de traducción de FText. |

### Platform: ventanas, tiempo y dispositivos de entrada

| Cabecera | Para qué sirve |
|---|---|
| `FrameTimer.h` | Delta time, paso fijo y limitador de FPS. |
| `InputDevice.h` | Lee teclado, ratón y mandos y rellena un FInputState. |
| `InputKeys.h` | Identificador único de cada tecla, botón o eje de cualquier dispositivo. |
| `InputState.h` | Fotografía del estado de todos los dispositivos de entrada. |
| `PlatformLog.h` | Categoría de registro del módulo Platform. |
| `PlatformModule.h` | Identidad del módulo Platform. |
| `PlatformTime.h` | Reloj de alta precisión y espera precisa. |
| `SystemSettings.h` | Preferencias de accesibilidad del sistema y aviso cuando cambian. |
| `Window.h` | Ventana principal del motor (Win32). |

### Renderer: dibujo con Direct3D 11

| Cabecera | Para qué sirve |
|---|---|
| `AnimationClip.h` | Clip de animación: cómo cambia cada hueso con el tiempo, y retarget (13A). |
| `Camera.h` | Cámaras en perspectiva y ortográfica, y control en órbita. |
| `ColorVision.h` | Simulación y corrección de daltonismo (etapa 04C). |
| `DemoScene.h` | Escena de demostración de la etapa 04A: un triángulo y un cubo girando. |
| `GpuProfiler.h` | Cuánto tarda la GPU en cada pasada (etapa 15A). |
| `GpuResources.h` | Recursos de GPU encapsulados: búferes, texturas, samplers, render targets y estados de la tubería. |
| `Lighting.h` | Luces de la escena, cielo y niebla (etapa 04C). |
| `Material.h` | Materiales PBR metálico/rugosidad e instancias de material parametrizables. |
| `MeshData.h` | Formato interno de mallas en la CPU e importadores glTF 2.0 y OBJ. |
| `MeshScene.h` | Escena con una malla estática, su material base y una cámara en órbita (04B). |
| `OverlayRenderer.h` | Dibujo de la superposición del editor (etapa 06A). |
| `ParticleRenderer.h` | Dibujo de partículas (etapa 13C). |
| `PickingPass.h` | Selección con el ratón mediante un búfer de identificadores (etapa 06A). |
| `PostProcess.h` | Pasada final sobre la imagen ya dibujada (etapa 04C). |
| `RenderDevice.h` | Dispositivo Direct3D 11 del motor. |
| `RendererModule.h` | Identidad del módulo Renderer y su categoría de registro. |
| `SceneViewport.h` | Una ventana donde se dibuja la escena: swap chain + escena + recuperación. |
| `ShaderLibrary.h` | Carga de shaders HLSL compilados y recarga en caliente. |
| `ShadowMap.h` | Mapa de sombras de la luz direccional (etapa 04C). |
| `SkeletalMesh.h` | Malla con esqueleto y clips, leída de un glTF (13A). |
| `Skeleton.h` | Esqueleto de una malla animada: jerarquía de huesos y poses (13A). |
| `StaticMesh.h` | Malla estática lista para dibujar: datos de CPU + recursos de GPU + materiales. |
| `SwapChain.h` | Cadena de intercambio DXGI en modelo "flip" sobre una ventana. |
| `TextureData.h` | Texturas en la CPU: carga desde disco o memoria y generación de mipmaps. |
| `UIRenderer.h` | Dibujo 2D de la interfaz de juego con Direct2D y DirectWrite. |

### Audio: reproducción, mezcla y sonido 3D

| Cabecera | Para qué sirve |
|---|---|
| `AudioEngine.h` | El motor de audio: reproduce, sitúa en el espacio y mezcla, con XAudio2. |
| `AudioMixer.h` | Grupos de sonido y sus volúmenes. |
| `AudioModule.h` | Identidad del módulo Audio. |
| `AudioSpatial.h` | La parte del sonido 3D que son solo cuentas: sin dispositivo y con pruebas. |
| `SoundCue.h` | Sound Cue: una receta para que un sonido no sea siempre igual. |
| `SoundData.h` | Sonidos en la CPU e importadores WAV y OGG Vorbis. |
| `SoundReader.h` | Lee un sonido por trozos, esté o no comprimido. |

### Physics: formas, consultas y simulación

| Cabecera | Para qué sirve |
|---|---|
| `Aabb.h` | Caja alineada con los ejes (Axis-Aligned Bounding Box). |
| `Collision.h` | Fase estrecha: contactos exactos entre dos formas y consultas contra una forma. |
| `CollisionProfile.h` | Canales, respuestas y perfiles de colisión. |
| `CollisionShape.h` | Formas de colisión: esfera, caja, cápsula, convexa y malla de triángulos. |
| `CollisionWorld.h` | Conjunto de cuerpos colocados, con búsqueda de contactos y consultas. |
| `DynamicBvh.h` | Árbol dinámico de cajas (Bounding Volume Hierarchy) para la fase amplia. |
| `PhysicsModule.h` | Identidad del módulo Physics. |
| `PhysicsWorld.h` | Simulación de cuerpos rígidos: gravedad, choques, fricción, rebote y reposo. |

### Engine: objetos, mundo, actores, componentes, interfaz y proyectos

| Cabecera | Para qué sirve |
|---|---|
| `Accessibility/GameAccessibilitySettings.h` | Lo que cada jugador elige para poder jugar a su manera (12D). |
| `Accessibility/GameAnnouncer.h` | Lo que usa un juego para contar con palabras lo que pasa (12B). |
| `Accessibility/ProjectValidator.h` | Busca en un proyecto lo que dejaría fuera a algún jugador (12D). |
| `Animation/AnimStateMachine.h` | Qué animación suena en cada momento (etapa 13B). |
| `Assets/Asset.h` | Un asset y sus dos representaciones en disco: .fasset (binario) y .fasset.json (texto). |
| `Assets/AssetCooker.h` | Cocinado: prepara los assets para el Runtime. |
| `Assets/AssetImporter.h` | Crea assets a partir de archivos de origen y los reimporta cuando cambian. |
| `Assets/AssetMesh.h` | De un asset de malla a los datos que dibuja el renderer. |
| `Assets/AssetPayloads.h` | Qué hay dentro de los datos de cada tipo de asset. |
| `Assets/AssetRegistry.h` | Catálogo de los assets de los puntos de montaje. |
| `Assets/SkeletalMeshLibrary.h` | Mallas con esqueleto ya leídas, por su ruta (13A). |
| `Assets/SoundLibrary.h` | De "la ruta de un sonido o de un cue" a lo que reproduce el motor de audio. |
| `Cinematics/LevelSequence.h` | Una cinemática: qué pasa y en qué momento (etapa 13D). |
| `Components/ActorComponent.h` | UActorComponent: una pieza de comportamiento que se añade a un actor. |
| `Components/AnimationComponent.h` | UAnimationComponent: mueve la malla con esqueleto del actor según una máquina de estados (Animation/AnimStateMachine.h) y reparte sus avisos (etapa 13B). |
| `Components/AudioComponent.h` | UAudioComponent (un sonido en un punto de la escena) y UAudioBeaconComponent (una baliza que suena cada cierto tiempo para orientarse de oído). |
| `Components/CameraComponent.h` | UCameraComponent: un punto de vista desde el que se dibuja la escena. |
| `Components/CharacterMovementComponent.h` | Movimiento de un personaje: andar, subir escalones y rampas, saltar, caer y agacharse, chocando con el mundo físico. |
| `Components/LightComponent.h` | ULightComponent: una luz direccional (sol), puntual o de foco. |
| `Components/ParticleSystemComponent.h` | UParticleSystemComponent: un efecto de partículas en el mundo (etapa 13C). |
| `Components/PrimitiveComponent.h` | UPrimitiveComponent: base de los componentes con cuerpo físico. |
| `Components/SceneComponent.h` | USceneComponent: un componente con posición que se engancha a otros. |
| `Components/SequenceComponent.h` | USequenceComponent: reproduce una cinemática en el juego (etapa 13D). |
| `Components/ShapeComponents.h` | Componentes con forma simple: caja, esfera y cápsula. |
| `Components/SkeletalMeshComponent.h` | USkeletalMeshComponent: una malla con esqueleto que reproduce y mezcla clips. |
| `Components/SonarComponent.h` | USonarComponent: "¿qué tengo alrededor?", para juegos que se juegan sin ver. |
| `Components/SpringArmComponent.h` | USpringArmComponent: un "palo" que mantiene a sus hijos a una distancia. |
| `Components/StaticMeshComponent.h` | UStaticMeshComponent: dibuja una malla estática (glTF u OBJ) en su sitio. |
| `Delegates/DynamicDelegate.h` | Delegados "dinámicos": se enlazan a un UObject y al NOMBRE de una de sus funciones reflejadas (FARO_FUNCTION), no a un puntero a función de C++. |
| `Effects/ParticleSystem.h` | Partículas simuladas en la CPU (etapa 13C): fuego, chispas, humo. |
| `EngineLoop.h` | Bucle principal del motor. |
| `EngineModule.h` | Identidad del módulo Engine. |
| `GameFramework/Actor.h` | AActor: un objeto que vive en un nivel, tiene posición y participa en el juego. |
| `GameFramework/CameraActor.h` | ACameraActor: una cámara puesta en el nivel (etapa 13D). |
| `GameFramework/Character.h` | ACharacter: un pawn con cuerpo, cámara en tercera persona y movimiento de personaje (andar, saltar, caer, agacharse). |
| `GameFramework/Controller.h` | AController (la "voluntad" que mueve un pawn) y APlayerController (la de un jugador humano: lee la entrada del Input Mapping de la etapa 02B). |
| `GameFramework/GameModeBase.h` | AGameModeBase (las reglas de la partida) y APlayerStart (dónde aparece un jugador). |
| `GameFramework/GameStateBase.h` | AGameStateBase y APlayerState: el estado de la partida y el de cada jugador. |
| `GameFramework/HUD.h` | AHUD: la información en pantalla de un jugador. |
| `GameFramework/Level.h` | ULevel: un conjunto de actores que se carga y descarga junto. |
| `GameFramework/Pawn.h` | APawn: un actor que se puede "poseer" (controlar) por un controlador. |
| `GameFramework/World.h` | UWorld: el contenedor de todo lo que existe en una partida (o en el viewport del editor). |
| `GameFramework/WorldRenderScene.h` | El puente entre el mundo (actores y componentes) y el renderer. |
| `GameplayTags/GameplayTags.h` | Etiquetas jerárquicas: "Estado.Aturdido", "Dano.Fuego", "Objeto.Llave.Roja". |
| `Input/InputConfig.h` | Las acciones y las teclas de un juego, en un archivo y no en el código (12D). |
| `Input/InputMapping.h` | Input Mapping al estilo de Enhanced Input de Unreal. |
| `Input/InputRemapping.h` | Cambiar una tecla pulsando la nueva (12D). |
| `Object/GarbageCollector.h` | Array global de objetos y recolector de basura de marcado y barrido. |
| `Object/Object.h` | UObject: la base de todo objeto de juego con identidad (actores, niveles, mundos...). |
| `Object/WeakObjectPtr.h` | TWeakObjectPtr: puntero a un UObject que NO lo mantiene vivo. |
| `Project/ProjectActors.h` | Las piezas con que se montan los juegos de las plantillas (etapa 14A). |
| `Project/ProjectFile.h` | Un proyecto de juego en disco (etapa 14A). |
| `Project/ProjectGame.h` | Una partida de un proyecto (etapa 14A): carga su nivel y aplica sus reglas. |
| `Project/ProjectPackager.h` | De un proyecto a una carpeta que se puede repartir (etapa 14C). |
| `Project/ProjectSaveGame.h` | Lo que se guarda de una partida de las plantillas (etapa 15A). |
| `Project/ProjectTemplates.h` | El nivel inicial de cada plantilla (etapa 14A). |
| `PropertyUnits.h` | Unidades de las propiedades reflejadas, en palabras completas. |
| `SaveGame/SaveGame.h` | Partidas guardadas (etapa 15A). |
| `TimerManager.h` | FTimerManager: "llama a esto dentro de N segundos" (una vez o en bucle). |
| `UI/ControlWidgets.h` | Widgets con contenido propio: botón, texto, imagen, deslizador, casilla, lista desplegable y barra de progreso. |
| `UI/OptionsMenu.h` | FOptionsMenu: menú de opciones de accesibilidad listo para cualquier juego (12D). |
| `UI/PanelWidgets.h` | Widgets que colocan a otros. |
| `UI/Subtitles.h` | Subtítulos: qué se oye, quién lo dice y de dónde viene (12D). |
| `UI/Widget.h` | UWidget: la base de la interfaz de juego (el equivalente a UMG). |
| `UI/WidgetAsset.h` | Una interfaz diseñada en el editor, guardada como asset (etapa 12C). |
| `UI/WidgetNavigation.h` | FWidgetNavigator: foco, teclado, mando y ratón de una pantalla de widgets, y sus pasadas de colocación y dibujo. |

### Scripting: código del juego en C++ y grafos

| Cabecera | Para qué sirve |
|---|---|
| `BuildOutput.h` | De las líneas de MSBuild a errores que se entienden al oírlos (etapa 11A). |
| `GameModule.h` | Lo que declara la DLL de un juego para que el editor la acepte (etapa 11A). |
| `GameModuleBuilder.h` | Compila un módulo de juego con MSBuild sin bloquear el editor (etapa 11A). |
| `GameModuleLoader.h` | Carga y descarga la DLL de un juego (etapa 11A). |
| `GameModuleTemplate.h` | Crea los archivos de un módulo de juego nuevo (etapa 11A). |
| `Graph/Graph.h` | FGraph: el modelo de un grafo visual (nodos, pines, conexiones y variables). |
| `Graph/GraphAsset.h` | Un grafo con lo que necesita su vista, y su forma en disco (asset de tipo Graph). |
| `Graph/GraphClass.h` | Clases de grafo: una clase C++ de actor más un grafo que le añade comportamiento. |
| `Graph/GraphCompiler.h` | Convierte un FGraph en un FGraphProgram. |
| `Graph/GraphDebugger.h` | FGraphDebugger: puntos de ruptura, paso a paso y observación de valores. |
| `Graph/GraphProgram.h` | FGraphProgram: un grafo ya compilado, listo para que lo ejecute FGraphInstance. |
| `Graph/GraphText.h` | El grafo como pseudocódigo que se puede leer, editar y devolver (etapa 11E). |
| `Graph/GraphTypes.h` | Tipos y valores que circulan por los pines de un grafo. |
| `Graph/GraphVM.h` | FGraphInstance: la ejecución de un programa de grafo sobre un objeto concreto. |
| `Graph/WidgetGraphBinding.h` | Conecta los eventos de una interfaz (UI/WidgetAsset.h) con los de un grafo (etapa 12C). |
| `ScriptingModule.h` | Identidad del módulo Scripting. |

### AccessibilityKit: lectores de pantalla, narrador y anuncios

| Cabecera | Para qué sirve |
|---|---|
| `AccessibilityKitModule.h` | Identidad del módulo AccessibilityKit. |
| `AccessibleControls.h` | Utilidades de accesibilidad para controles Win32 estándar. |
| `AccessibleElements.h` | Árbol UI Automation para una interfaz dibujada por el motor (los widgets, 12B). |
| `AccessibleExpander.h` | Cabecera de sección que se pliega y se despliega (etapa 07A). |
| `AccessibleScene.h` | Proveedor UI Automation para una ventana que dibuja una escena con objetos (el viewport del editor, etapa 06C). |
| `AccessibleSplitter.h` | Separador entre paneles, manejable con ratón, teclado y lector de pantalla. |
| `AccessibleWindowRoot.h` | Elemento UI Automation mínimo para una ventana dibujada por el motor. |
| `Announcer.h` | Anuncios al lector de pantalla con verbosidad, historial y señales sonoras. |
| `Narrator.h` | Narrador integrado: lee en voz alta los anuncios y el foco a quien juega sin lector de pantalla. |

<!-- indice: fin -->
