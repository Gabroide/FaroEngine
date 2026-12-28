# Arquitectura

```
Core ← Platform ← Renderer, Audio, Physics ← Engine ← Scripting
ThirdParty (cgltf, stb_image, stb_vorbis) ← Renderer, Audio
Core ← AccessibilityKit
Engine + Scripting + AccessibilityKit ← Editor, Runtime
Core ← Tests (y el resto según lo que se pruebe)
```

## Decisiones
(cada etapa documenta aquí sus decisiones importantes)

- **Toolset v145 (Visual Studio 2026)**: es el único instalado. El formato sigue siendo `.sln` + `.vcxproj`.
- **Bibliotecas estáticas** para los 8 módulos. Las referencias entre `.lib` hacen que el ejecutable enlace
  también las dependencias transitivas.
- **`Faro.props`** se importa en el grupo PropertySheets, después de `Microsoft.Cpp.props`, para
  sustituir los valores predeterminados. `PlatformToolset`, `ConfigurationType` y `CharacterSet` quedan
  en cada `.vcxproj` porque deben conocerse antes de ese import.
- Cada proyecto añade a su ruta de cabeceras solo los `Public/` de sus dependencias, directas y
  transitivas. Así una dependencia no declarada falla al compilar.
- `Core/Public/FaroBuild.h` define siempre `FARO_DEBUG`, `FARO_DEVELOPMENT` y `FARO_RELEASE` (cada una vale 0 o 1),
  comprueba que solo una vale 1 y define `FARO_CONFIG_NAME`.
- Namespace `Faro::<Módulo>` para funciones libres de cada módulo.

### Etapa 01A — Core I
- **`/Zc:preprocessor`** en `Faro.props`: preprocesador conforme, necesario para `__VA_OPT__`.
- **Tipos** (`int32`, `uint8`...) en el espacio global, como en Unreal. Los tipos de Core
  (`FVector3`, `FLog`, `FMemory`...) viven en `namespace Faro`.
- **Aserciones**: `check`/`checkf`/`verify` activas en Debug y Development; en Release `check`
  desaparece y `ensure` solo evalúa. `ensure` informa una vez por punto del código.
- **Registro**: categorías globales con nivel atómico; formato `std::format` comprobado al compilar;
  sinks no poseídos por `FLog` (quien los registra los mantiene vivos). Un sink que registra
  mientras recibe se descarta (sin recursión). Hasta que exista `FString`, texto `std::string` UTF-8.
- **Memoria**: solo se sigue lo que pasa por `FMemory` (no se sustituye el `operator new` global).
  En Debug, cabecera oculta delante de cada bloque y lista enlazada de reservas vivas.
- **Matemáticas**: float, centímetros, grados en `FRotator`, ejes X delante / Y derecha / Z arriba
  (zurdo, como D3D). Matrices por filas con vectores fila (`V · M`, `A * B` = A y luego B).
  Cuaterniones: `A * B` = B y luego A. Fórmulas de rotador iguales a Unreal.

### Etapa 01B — Core II: cadenas, localización y reflexión
- **`FString`** (`String/FaroString.h`): UTF-8 sobre `std::string`. `Len()` y los índices son bytes;
  `CharCount()` cuenta caracteres. UTF-16 solo en la frontera con Win32 (`ToWide`/`FromWide`), con
  conversión propia que cambia lo inválido por U+FFFD. Mayúsculas Unicode con `LCMapStringEx`
  invariante (vía rápida para ASCII). Formateable con `std::format` y `FARO_LOG`.
- **`FName`**: índice a una tabla global (`deque` + mapa en minúsculas, `shared_mutex`). Compara
  enteros y no distingue mayúsculas; conserva la primera grafía vista. `FName::Find` busca sin añadir.
- **`FText`**: guarda (espacio de nombres, clave, texto fuente) y resuelve la traducción en cada
  `ToString()`, así un cambio de idioma se ve sin reconstruir nada. Sin traducción → texto fuente
  (español). `FTextLocalization` carga `Content/Localization/<idioma>.json` (dos niveles:
  espacio de nombres → clave → texto); una tabla inválida se rechaza entera y la anterior se
  conserva. `GetRevision()` permite a la interfaz saber cuándo refrescar.
- **JSON** (`Json/Json.h`): lector propio por descenso recursivo, solo lectura, errores en frases
  con línea y columna. Se evita una dependencia de `ThirdParty/` hasta la serialización.
- **`FPaths`** mínimo: carpeta del `.exe` y búsqueda de `Content/` hacia arriba.
- **Reflexión sin generador** (`Reflection/`): `FARO_CLASS(Tipo[, Base])`/`FARO_STRUCT` guardan
  `__COUNTER__`; cada `FARO_PROPERTY`/`FARO_FUNCTION` define una sobrecarga estática
  `FaroMember(TMemberIndex<N>, UStruct&)`. Al crearse el `UClass` (estática local de
  `StaticClass()`, segura entre hilos), `TStructBuilder` prueba los índices 0..255 con
  `if constexpr (requires ...)` y llama a las que existen. `FaroMember(FHideInheritedMembers)`
  oculta las de la base para que una derivada no registre como suyas las heredadas.
- **Acceso a miembros** con punteros a miembro en plantillas (`AccessMember<&T::X>`), no con
  `offsetof`: es válido con herencia y tablas virtuales. Cada `UStruct` guarda una función
  `CastToSuper`, así `CastToAncestor` ajusta el puntero con herencia múltiple.
  `FObjectRef::From(obj)` usa `GetClass()` (virtual) y `dynamic_cast<void*>` para ver la clase real.
- **Valores genéricos**: `FValue` = `std::variant` de los tipos admitidos (bool, int32, int64, float,
  double, FString, FName, FText, FVector3, FRotator, FLinearColor). Enumeraciones como int64; structs
  por `GetStructProperty`. `SetValue` comprueba tipos, respeta `ReadOnly` y ajusta a `Min`/`Max`
  (resultado `Clamped`) para todos los clientes, no solo el editor. Conversión numérica sin pérdidas
  silenciosas (2,5 no se acepta como entero).
- **Funciones**: un *thunk* por función convierte `FValue` → parámetros, llama y empaqueta el
  resultado. Llamadas virtuales se resuelven en la clase real.
- **Metadatos de accesibilidad** (`FPropertyMeta`): DisplayName, Tooltip, Units (en palabras), Min,
  Max, Step, ReadOnly. Sin DisplayName se deriva del identificador (`MaxHealth` → "Max Health",
  sin la `b` de los bool) y se busca en las tablas con la clase como espacio de nombres.
  Categorías en el espacio `Categorias`; resultados (`GetResultDescription`) y tipos en `Reflexion`.
- **Registro**: `FReflectionRegistry` lista clases, structs y enumeraciones (orden alfabético) y
  clases derivadas. `FARO_IMPLEMENT_CLASS/STRUCT/ENUM` en un `.cpp` fuerzan el registro al arrancar.
- **Limitaciones**: 256 miembros reflejados por tipo; sin funciones sobrecargadas ni parámetros por
  referencia no constante; structs no pueden ser parámetro ni retorno; `FARO_ENUM` solo en ámbito
  de espacio de nombres y con literales enteros; el tipo de `FARO_PROPERTY` sin comas (usar `using`).
  En una `.lib`, un `.obj` que nadie referencia no se enlaza y su `FARO_IMPLEMENT_*` no se ejecuta:
  se resolverá con la inicialización de módulos.

### Etapa 01C — Core III: serialización y sistema de archivos
- **`TArray<T>`** (`Containers/Array.h`) es un alias de `std::vector`. La reflexión lo admite como
  `EPropertyType::Array`: la `FProperty` guarda `FArrayOps` (Num, Resize, GetElement, sin tipo) y
  una propiedad **interior** compartida (`GetInner()`) cuyo acceso es la identidad. Así un elemento
  se lee, escribe y serializa con el mismo código que una variable suelta, y las listas de listas
  salen por recursión. `TArray<bool>` no se admite (`std::vector<bool>` no tiene direcciones).
- **`FProperty::LoadValue`**: como `SetValue` pero sin `ReadOnly` (solo lectura = no editable a
  mano, no "imposible de cargar"). Sigue validando tipos, enumeraciones y rangos.
- **JSON** (`Serialization/JsonSerializer.h`): `FJsonValue` ahora también se construye y se escribe
  (sangría de 4 espacios, orden de declaración, `to_chars` para que los números se relean
  idénticos). Raíz con `$Type`; enumeraciones por nombre; vectores, rotadores y colores como
  listas; `FText` como cadena (invariante) u objeto `{Namespace, Key, Source}`; `int64` mayores de
  2^53 como cadena. Campos ausentes conservan el valor; campos desconocidos se ignoran con aviso
  en `LogSerialization`; un tipo incorrecto detiene la carga con la ruta (`Items[1].Count`).
- **Binario** (`Serialization/BinarySerializer.h`): cabecera `FARB` + `FormatVersion` (del motor) +
  `ContentVersion` (de quien guarda) + `$Type`. Cada campo lleva nombre, tipo y tamaño, así se
  saltan los campos que ya no existen y se detectan archivos dañados. `FMemoryReader` nunca lee
  fuera del búfer: un archivo truncado falla limpio. Little-endian nativo (solo x64).
- **VFS** (`FileSystem/VirtualFileSystem.h`): `Mount("/Game", carpeta)`; `Get()` monta `/Engine` en
  `Content/`. El punto de montaje no distingue mayúsculas; se acepta `\`; se rechazan `..` y `:`
  para que ninguna ruta virtual salga de su carpeta. Lectura/escritura binaria y de texto (quita
  el BOM), creando carpetas al escribir.
- **Limitaciones**: sin polimorfismo (se guarda el tipo estático); sin punteros ni referencias a
  objetos; un valor de enumeración sin nombre no se puede guardar en binario.

### Etapa 02A — Plataforma I: ventana, tiempo y bucle
- **Delegados** (`Core/Public/Delegate.h`): `TMulticastDelegate<Args...>` con `Add` → `FDelegateHandle`,
  `Remove`, `Broadcast` (sobre una copia: se puede dar de baja durante el aviso). Solo hilo principal.
- **Job system** (`Core/Public/Async/JobSystem.h`): cola única protegida por un `mutex`, N hilos
  (núcleos − 1). Cada trabajo cuenta sus requisitos pendientes más una "guarda" que se retira al
  final de `Schedule`, y guarda la lista de dependientes que encola al terminar. `Wait` ejecuta
  trabajos de la cola mientras espera (no hay bloqueo mutuo al esperar dentro de un trabajo).
  `ParallelFor` por lotes. El destructor termina lo ya encolado. Global en `FJobSystem::Get()`.
- **Tiempo** (`Platform`): `FPlatformTime` (QPC; `SleepPrecise` con temporizador de alta resolución
  + espera activa de 1 ms). `FFrameTimer` es lógica pura (recibe la hora): delta con tope
  (0,25 s), acumulador de paso fijo (60 Hz, máx. 8 pasos por fotograma; el exceso se descarta),
  `GetFixedAlpha` para interpolar y `GetTimeToWait` para el limitador de FPS.
- **Ventana** (`Platform/Public/Window.h`): `FWindow` (Win32, sin `<windows.h>` en la cabecera).
  Eventos `OnResized`, `OnDpiChanged`, `OnFullscreenChanged`, `OnPaint` (redibujo durante el bucle
  modal de redimensionado), `OnClosed`. Cerrarla publica `WM_QUIT`. Categoría `LogPlatform`.
- **Bucle** (`Engine/Public/EngineLoop.h`): `FEngineLoop::RunFrame` = mensajes → PreTick →
  FixedTick ×N → Tick → PostTick → Render(alpha) → limitador. Sin Render ni CPU con la ventana
  minimizada. Tests enlaza ahora también con Platform.
- **UIA mínima** (`AccessibilityKit`): `FAccessibleWindowRoot` (proveedor `IRawElementProviderSimple`
  sobre el anfitrión del HWND, Name + HelpText/FullDescription, `Announce`). Se conecta a cualquier
  ventana con `FWindow::SetMessageHook`; así Platform no depende de AccessibilityKit.
- **Entrada** (Platform): `FKey` (16 bits: VK de teclado, 0x01xx ratón, 0x02xx mando), `FInputState`
  (lógica pura: valores, eventos del fotograma, texto, ejes relativos), `FInputDevice` (Raw Input,
  `WM_CHAR`, XInput con sondeo de huecos vacíos cada 1 s). Escucha la ventana con `FWindow::OnMessage`
  (observa sin consumir; el `MessageHook` único sigue siendo de la UIA).
- **Input Mapping** (Engine, `Engine/Public/Input/InputMapping.h`): `FInputAction`, `FInputMappingContext`,
  `FInputMapper` (pila por prioridad; a igual prioridad, el último añadido encima; un contexto que
  consume veda sus teclas a los de debajo). Orden por fotograma: `Poll` → `Update` → `EndFrame`.
  Ajustes del jugador (`FInputUserSettings`: remapeos por contexto/acción/ranura + opciones) se
  serializan por reflexión. Tests enlaza también con Engine.
- **Menú de sistema** (`FWindow::AddSystemMenuCommand`): órdenes con identificadores 0x0020, 0x0030…
  (4 bits bajos a cero, por debajo de 0xF000), atendidas en `WM_SYSCOMMAND`. Vía provisional para
  dar equivalente con ratón a los atajos hasta que existan los Comandos.

### Etapa 03A — Editor I: ventana principal y paneles
- **Editor Win32 propio, sin `FWindow`**: el editor necesita menú, controles comunes y
  `IsDialogMessage` (Tab entre controles); `FWindow` es la ventana del juego (F11, Raw Input). El
  bucle del editor: `PreTranslateMessage` (atajos globales) → `IsDialogMessageW` → despacho →
  `TrackFocus` (panel activo según el foco). COM STA inicializado en `wWinMain`.
- **Modelo de distribución puro** (`Editor/Private/Layout/EditorLayout.h`): 5 zonas (fila superior
  Izquierda|Centro|Derecha, inferior Abajo|AbajoDerecha), paneles como pestañas, 4 separadores que
  dimensionan cada uno UNA zona (valor en DIP). La zona vacía se colapsa y su espacio va a la
  flexible de su fila. `ResizeZone` traduce "agrandar este panel" al separador y signo adecuados.
  Struct reflejado → JSON en `/Saved/Config/EditorLayout.json`. Tests compila `EditorLayout.cpp`
  directamente (el Editor es un exe): incluye `Editor/Private/Layout`.
- **Paneles**: `FEditorPanel` (ventana contenedora `WS_EX_CONTROLPARENT` + `FAccessibleWindowRoot`)
  con fábrica `CreateEditorPanel`; reciben `FEditorContext` (fuente, escala, layout, sink de
  registro, `SetStatus`) y no conocen la ventana principal. Pestañas y paneles son hermanos (sin
  ventana por zona) para no añadir niveles al árbol UIA; el orden Z se rehace en `UpdateZOrder` para
  que el orden de Tab siga el visual.
- **AccessibilityKit**: `FAccessibleSplitter` (control propio: proveedor simple + RangeValue con
  `ProviderOptions_UseComThreading`; pide valores con `OnValueRequested` y el dueño responde con
  `SetRange`, así ratón, teclado y UIA comparten límites) y `AccessibleControls.h` (anotación
  dinámica `IAccPropServices` para nombrar controles comunes, también por hijo MSAA).
- **Output Log**: `FMemoryLogSink` sondeado por revisión cada 250 ms (sin `PostMessage` desde el hilo
  que registra); el panel añade solo lo nuevo por `SequenceNumber`.
- **Textos con formato**: `Faro::FormatText(FText, args…)` (en Core desde 08A) usa `std::vformat` sobre la
  traducción y, si la traducción trae marcadores erróneos, devuelve el texto sin formatear.

### Etapa 03B — Editor II: comandos y atajos
- **Registro de Comandos como única fuente** (`Editor/Private/Commands/EditorCommands.h`): lógica pura sin
  ventanas, que Tests compila directamente. Cada `FCommandInfo` lleva `Execute`/`CanExecute`/`IsChecked`
  como `std::function`; los menús son `FMenuDefinition` con elementos Comando/Submenú/Separador. El editor
  traduce índice ↔ id Win32 (`41000 + índice`), así menú, barra y paleta llaman al mismo `ExecuteCommand`.
- **Atajos**: `FKeyChord` = VK + modificadores. Se resuelven en `PreTranslateMessage` con
  `FindByChord(contexto activo, ¿cuadro de texto?)`, antes de `IsDialogMessage`. Los nativos (Alt+F4,
  Mayús+F10) no se interceptan: Windows o el control los convierten en `WM_SYSCOMMAND`/`WM_CONTEXTMENU`.
- **Archivo de atajos**: struct reflejado `FShortcutSettings` en `/Saved/Config/EditorShortcuts.json`, en
  texto invariante. `ApplySettings` devuelve los problemas como frases (registro, anuncio, F1); un
  conflicto deja sin atajo al comando que cambió el usuario, nunca a uno predeterminado.
- **Diálogos modales propios** (paleta, visor de texto) en vez de plantillas `DIALOG`: ventanas creadas en
  código con fuente y DPI del editor, bucle propio con `IsDialogMessage`, dueño desactivado y
  `FAccessibleWindowRoot` para anunciar.

### Etapa 03C — Editor III: anuncios, preferencias y ayuda
- **Anuncios en dos capas** (`AccessibilityKit/Public/Announcer.h`): `FAnnouncer::Process` decide (verbosidad ×
  importancia) y guarda el historial, sin Win32, así que Tests compila `Announcer.cpp`; la salida
  (`AccessibilityKit::Announce`, en `AnnounceOutput.cpp`) lanza `UiaRaiseNotificationEvent` por la raíz UIA
  indicada o la de destino por defecto (`SetAnnounceTarget`, la ventana principal) y la señal `MessageBeep`.
  Un `FAnnounceRequest` lleva texto, detalle (solo con verbosidad detallada), importancia, prioridad, señal,
  actividad y si se guarda. Verbosidad y historial son de proceso (`FAnnouncer::Get`).
- **Preferencias**: struct reflejado `FEditorPreferences` (`Editor/Private/Preferences`) en
  `/Saved/Config/EditorAccessibility.json`, con `Sanitize` y paletas fijas clara/oscura validadas por pruebas
  WCAG. `Theme::` (EditorTheme) es estado de proceso del hilo de UI que consultan paneles y subclases al
  pintar; con alto contraste el esquema efectivo es siempre el del sistema. `ApplyPreferences` aplica
  verbosidad, sonidos, tema, fuente y grosor del foco en vivo; el diálogo recibe callbacks (`Apply`,
  `GetFont`) y adopta la fuente nueva, porque el editor destruye la anterior al aplicar.
- **Ayuda contextual**: `AccessibilityKit::SetContextHelp/GetContextHelp` guarda texto por HWND sin exponerlo
  como descripción UIA (no se lee en cada foco); `SetAccessibleHelpText` también lo registra. F1 sube por los
  padres del foco y añade panel y atajos vigentes.
- **Lista de atajos generada**: `FCommandRegistry::DescribeShortcuts(PlainText | Markdown)`; el editor la
  exporta con `--exportar-atajos <archivo>` para `docs/ACCESIBILIDAD.md`. `FShortcutSettings::Version` = 3 con
  migración en `LoadShortcuts`.

### Etapa 04A — Renderer I: dispositivo, swap chain y shaders
- **Capas**: `FRenderDevice` (dispositivo, contexto, fábrica DXGI del mismo adaptador, capa de depuración)
  → recursos (`GpuResources.h`: búferes, texturas, samplers, render targets, estados) → `FSwapChain` →
  `FShaderLibrary` → `FDemoScene` → `FSceneViewport` (ventana + escena + recuperación). Editor y Runtime solo
  usan `FSceneViewport`, `FRenderDevice` y `FShaderLibrary`.
- **Pérdida de dispositivo**: los recursos no guardan puntero al dispositivo; reciben `ID3D11Device*` al crearse.
  `FRenderDevice::HandleDeviceLost` emite `OnDeviceLost` (todos sueltan), recrea y emite `OnDeviceRestored`
  (todos recrean). `FShaderLibrary` conserva el bytecode y recrea los objetos en el mismo `FShaderProgram`, así
  los punteros que tienen las escenas siguen valiendo. `SimulateDeviceLost` recorre el mismo camino (pruebas).
- **Shaders**: HLSL en `Content/Shaders`, entradas fijas `VSMain`/`PSMain`, compilados por un `CustomBuild` de
  `Renderer.vcxproj` con `fxc` (`/WX`; `/Zi /Od` en Debug, `/O3` en el resto) a `$(OutDir)Shaders`. La
  recarga en caliente (Debug/Development) usa `D3DCompileFromFile`; `d3dcompiler.lib` no se enlaza en Release.
- **Ventanas**: la swap chain (flip-discard) vive en una ventana hija `HTTRANSPARENT`; el elemento enfocable y
  accesible es el padre, que pinta el marco de foco con GDI alrededor (GDI no se ve sobre una swap chain flip).
- **Bucle del editor**: `PeekMessage` + `FEditorMainWindow::Tick` (cada panel devuelve cuánto puede esperar el
  bucle) + `MsgWaitForMultipleObjectsEx`. Sin animación, el editor duerme hasta el siguiente mensaje.
- **Pruebas**: WARP sin ventana, lectura de píxeles con `FRenderTarget::ReadPixels` y recuento de objetos COM
  vivos con `ReportLiveObjects` (comprobado también con una fuga provocada).

### Etapa 04B — Renderer II: mallas, texturas, materiales y cámaras
- **ThirdParty**: `ThirdParty/ThirdParty.vcxproj` (biblioteca estática) compila `cgltf.h` y `stb_image.h` en
  dos `.c` con la macro `*_IMPLEMENTATION`, sin avisos ni `/WX`. Renderer la referencia y añade
  `$(FaroRoot)ThirdParty` a las rutas; se incluye con `<...>` para que cuente como cabecera externa.
- **Formato interno**: `FMeshData` (vértices de 48 bytes con posición, normal, tangente+signo y UV; índices de
  32 bits; secciones por material; descripciones de material PBR). Los importadores (`ImportGltf`, `ImportObj`)
  convierten a ejes y unidades del motor: `X = Z`, `Y = -X`, `Z = Y`, × 100 (m → cm). La reflexión no pone la
  imagen en espejo, así que invierten el orden de cada triángulo (cara delantera horaria) y el signo de la
  bitangente. Las tangentes que falten se calculan (Lengyel, convención de glTF).
- **Texturas**: `FTextureData` (CPU) con RGBA8 o BC1–BC5/BC7 y su cadena de mipmaps; DDS con analizador propio,
  el resto con stb_image (solo PNG, JPEG, TGA y BMP). Mipmaps de caja 2×2 en la CPU para RGBA8.
  `FTexture2D::Create(Device, FTextureData)` sube todos los niveles. Sin conversión sRGB (igual que 04A).
- **Materiales**: `IMaterialInterface` con `FMaterial` (shader `MeshPBR`, parámetros por defecto, texturas
  neutras) y `FMaterialInstance` (sobrescribe parámetros por nombre; cadena de padres). Los parámetros se
  resuelven a `FMaterialParameters` y van al `cbuffer` b1; las texturas, a t0–t3. Sin luces hasta 04C: el
  shader usa una vista previa que solo depende de N·V.
- **Cámaras**: `FCamera` (perspectiva u ortográfica, yaw/pitch en grados, `MakeLookTo`) y `FOrbitCamera`
  (objetivo, distancia, encuadre de una esfera). El alto ortográfico se iguala al que ve la perspectiva a la
  distancia del objetivo, así cambiar de proyección no cambia el tamaño aparente.
- **Ciclo de vida**: `FStaticMesh` separa CPU (`Load`, una vez) y GPU (`CreateGpu`/`ReleaseGpu`, en cada
  pérdida de dispositivo). Texturas e instancias viven en `unique_ptr` (punteros estables).
  `FMeshScene` = malla + material base + cámara; `FSceneViewport` la usa si se le da una ruta de malla y
  cargó, y si no, `FDemoScene`.
- **Editor**: las órdenes de cámara son Comandos con contexto "Viewport" y llegan al panel por
  `FEditorContext::ViewportCamera`; el ratón (arrastre y rueda) se trata en la superficie y llama a las mismas
  funciones de órbita.
- **Alto contraste en mallas**: `FMeshScene::Render` hace, solo en alto contraste, una pasada previa con caras
  frontales descartadas y la malla inflada por sus normales (`OutlineWidth` en el `cbuffer` b0, calculado para 3 px en
  pantalla) que pinta el color de primer plano; después, la pasada normal. Garantiza la silueta cerrada.

### Etapa 04C — Renderer III: luces, sombras y post-proceso
- **Luces** (`Lighting.h`): `FDirectionalLight` (sol, con sombra), `FLocalLight` (puntual o foco; hasta
  `MaxLocalLights` = 4) y `FSkyFog` (cielo de tres colores = luz ambiental hemisférica + color de niebla
  exponencial). `PackLighting` llena `FLightingConstants` (cbuffer b2 de `MeshPBR.hlsl`); la atenuación
  (`ComputeLightAttenuation`, ventana × inverso del cuadrado en metros) y el cono (`ComputeSpotFactor`) son
  iguales en C++ y HLSL. BRDF de Cook-Torrance (GGX, Smith, Schlick) + Lambert.
- **Sombra**: `FShadowMap` (2048², R32 sin tipo visto como D32 y R32, sampler de comparación con borde
  "iluminado") en t4/s1. `MakeDirectionalShadowMatrix` encierra una esfera (2 radios de la malla) con una
  ortográfica. Contra el acné: sesgo por pendiente en el rasterizador + desplazamiento por la normal de 1,5
  texels + sesgo pequeño; PCF 3×3. `FPipelineStateDesc` ganó `DepthBias`/`SlopeScaledDepthBias`.
- **Fotograma de `FMeshScene`**: sombra (`ShadowDepth.hlsl`, solo profundidad) → cielo (`Sky.hlsl`, triángulo
  de pantalla con `SV_VertexID`, sin profundidad) → suelo (cuadrado bajo la malla, 12 radios) → malla.
  Programas sin formato de vértice: `FShaderLibrary` no crea input layout si `Layout` está vacío. Sombra y
  cielo son opcionales (si su shader falta, se dibuja sin ellos). `ResetLighting` coloca sol, puntual
  (linterna) y foco según el tamaño de la malla.
- **Post-proceso** (`PostProcess.h`): `FSceneViewport` dibuja la escena en una textura intermedia
  (`FRenderTarget` ahora expone `GetShaderView`/`GetTexture`) y `FPostProcess` la lleva a la swap chain con
  la matriz de daltonismo (`ColorVision.h`) y el anti-parpadeo (historial ping-pong + `CopyResource`). Sin
  post-proceso, se dibuja directo a la swap chain. El fundido se cuenta por fotogramas (`RestartSettle` al
  cambiar el contenido, `IsSettling` mientras no ha cubierto un cambio completo): el panel dibuja hasta el final.
  Historial recreado al redimensionar = no válido (ese fotograma sale tal cual).
- **Editor**: los modos visuales se guardan con retardo de 0,4 s (`PendingPreferencesSaveAt`, en `Tick` y al cerrar).
- **Opciones visuales** en `FSceneStyle`: `bSilhouettes`, `LinePixels`, `bShadows`, `bSkyAndFog`,
  `ColorVision`, `ColorVisionFilter`, `bAntiFlicker`. El renderer solo obedece; el editor las guarda en
  `FEditorPreferences` (enums reflejados `EViewportContrastMode`, `EViewportColorVision`,
  `EViewportColorFilter`, en el mismo orden que los del renderer) y el panel Viewport las traduce en
  `MakeStyle`. El contexto del editor da `Preferences`, `SavePreferences`, `RedrawViewport`,
  `IsViewportViewActive` y `DescribeViewportPerformance`.
- **Vistas**: `EViewPreset` (Free, Perspective, Top, Front, Side), `GetViewPresetPose` y `DetectViewPreset`
  (la vista actual se deduce de la órbita, no se guarda). `FMeshScene::SetViewPreset`.
- **Medida**: `FSceneViewport::MeasureFrameMilliseconds` (sin vsync, espera a la GPU con una consulta) y
  media móvil de intervalos (`GetAverageFramesPerSecond`).

## Etapa 05A — Modelo de objetos: UObject, GC, World, Level y Actor
- **Dónde**: `Engine/Public/Object/` (`Object.h`, `GarbageCollector.h`, `WeakObjectPtr.h`) y
  `Engine/Public/GameFramework/` (`Actor.h`, `Level.h`, `World.h`). No hay módulo CoreUObject aparte: el
  modelo de objetos solo lo usan Engine y quienes dependen de él.
- **Core**: `UClass` guarda una fábrica (`ConstructInstance`, `CanConstruct`) que genera `FARO_CLASS` si la
  clase no es abstracta y tiene constructor por defecto. Es lo único que se tocó de la reflexión.
- **UObject**: nombre (`Clase_N` si no se da), `Outer`, banderas (`Root`, `PendingKill`, `Reachable` interna),
  ranura en `FUObjectArray`. Se crea con `NewObject<T>(Outer, Nombre)` o `NewObject(UClass&)`; nunca `delete`.
  `PostInitProperties` tras registrar; `BeginDestroy` antes de liberar.
- **GC: marcado y barrido desde raíces** (y no conteo de referencias ni `shared_ptr`/`weak_ptr`):
  1. Los grafos de juego tienen ciclos (actor ↔ nivel, enemigos que se apuntan); el conteo los fuga.
  2. Destruir es explícito (`MarkPendingKill` / `AActor::Destroy`) y el recolector **pone a nulo** las
     referencias fuertes a lo destruido: no quedan punteros colgantes aunque alguien guardara uno.
  3. Recolectar en un punto conocido (entre fotogramas) da un coste predecible; los destructores no se
     disparan en cascada a mitad del tick.
- **Cómo se declaran las referencias**: virtual `AddReferencedObjects(FReferenceCollector&)` con referencias
  `UObject*&` y `TArray<T*>&`. Se eligió frente a propiedades reflejadas de tipo objeto porque no exige un
  tipo nuevo en `FValue`/serialización; a cambio, olvidar declarar un puntero es un error posible (en Debug
  cada referencia se valida contra la tabla y un puntero no registrado dispara un `check`). La base declara
  el `Outer`: un objeto mantiene vivo a su contenedor.
- **Algoritmo**: pila de trabajo (sin recursión); barrido en tres pasadas: `BeginDestroy` a todos,
  desregistrar a todos (la serie de la ranura avanza), `delete` a todos. `DestroyAllObjects` al cerrar.
  Solo hilo de juego.
- **Punteros débiles**: `TWeakObjectPtr` = (índice, serie); `Get()` da nulo si la serie cambió o el objeto
  está marcado para destruir (`Get(true)` lo devuelve hasta que se libere). `IsStale` distingue caducado de vacío.
- **UWorld**: raíz creada con `CreateWorld`, nivel persistente "Persistente" + `SubLevels`. `DestroyWorld`
  (EndPlay + marcar todo; libera la siguiente recolección). El GC no puede correr durante `Tick`.
- **AActor**: `Location`, `Rotation`, `Scale`, `bCanEverTick`, `TickGroup` reflejados. Ciclo:
  `SpawnActorDeferred` → `FinishSpawning` → `BeginPlay` (si el mundo juega; si no, en `UWorld::BeginPlay`) →
  `Tick` → `EndPlay(EEndPlayReason)` → GC. `SpawnActor` = las dos primeras. Nombres únicos por nivel (si se
  repite, se genera otro con aviso).
- **Tick**: instantánea de actores al empezar el fotograma; grupos `ETickGroup` en orden PrePhysics,
  DuringPhysics, PostPhysics, PostUpdateWork. Los destruidos durante el tick no hacen tick y salen de su nivel
  al terminar el grupo; los creados durante el tick juegan ya, pero hacen tick desde el fotograma siguiente;
  `UnloadSubLevel` durante el tick se aplica al terminar el fotograma.
- **Niveles en JSON** (`LevelSerialization.cpp`): `{"$Type":"FaroLevel","Version":1,"Name",…,"Actors":[{"Class",
  "Name","Properties"}]}`; propiedades por `FJsonSerializer` con la clase real (`dynamic_cast<void*>`). Carga en
  dos pasadas, todo o nada (si una propiedad falla, se deshacen los actores creados); clases desconocidas se
  omiten con aviso; versiones futuras se rechazan. `SaveLevelToFile`, `LoadPersistentLevel`, `LoadSubLevel`
  (nombre tomado del archivo; error si ya está cargado) por el VFS. Las clases deben estar registradas
  (`FARO_IMPLEMENT_CLASS` en un `.cpp` del ejecutable o ya usadas) para encontrarlas por nombre.


## Etapa 05B — Framework II: componentes, delegados, temporizadores y etiquetas
- **Dónde**: `Engine/Public/Components/` (`ActorComponent`, `SceneComponent`, `StaticMeshComponent`,
  `CameraComponent`, `LightComponent`, `SpringArmComponent`; implementación de los cuatro últimos en
  `Private/Components/RenderComponents.cpp`), `GameFramework/WorldRenderScene.h`, `Delegates/DynamicDelegate.h`,
  `TimerManager.h`, `GameplayTags/GameplayTags.h`. Core: `Delegate.h` y la reflexión (metadatos de accesibilidad).
- **Componentes**: `UObject` con `Outer` = actor; el actor los declara al GC (`OwnedComponents`, `RootComponent`).
  Se crean con `CreateDefaultSubobject<T>` (constructor) o `AddComponent(UClass&)`. El primer componente de escena
  es la raíz; uno de escena añadido en juego sin padre se engancha a la raíz. Ciclo: registro en `FinishSpawning`
  (activación automática al registrar, como Unreal, para que luces y cámaras cuenten en el editor) → `BeginPlay`
  de los componentes **antes** que el del actor → tick en su propio `TickGroup`, justo tras el actor →
  `EndPlay` **después** del actor. Por defecto los componentes no hacen tick.
- **Transformación**: relativa reflejada (`Relative*`) y mundial calculada **en el acto** al cambiar algo y
  propagada al subárbol (se prefirió a una caché perezosa: siempre al día y más simple de razonar). Mundial =
  Relativa · Enganche(padre); `GetSocketTransform` virtual (el brazo engancha en su extremo). La raíz copia su
  mundial a `Location/Rotation/Scale` del actor (lo que se guarda); `FinishSpawning` aplica esas propiedades a la
  raíz (spawn diferido y carga). Reglas `EAttachmentRule` (KeepRelative, KeepWorld, SnapToTarget) y
  `EDetachmentRule`. Sin ciclos. Al destruir un componente o actor, los hijos de otros actores se desenganchan
  conservando su sitio. Destruir actor (`MarkActorAsGarbage`) destruye sus componentes.
- **Conexión con el renderer sin GPU**: `GatherWorldRenderScene(UWorld&)` → `FWorldRenderScene` (mallas con
  ruta y matriz, `Renderer::FSceneLighting` con las luces, cámara activa). Quien tenga el dispositivo dibuja. Una
  sola `ULightComponent` con `ELightType`; la primera direccional es el sol (las demás se ignoran con aviso).
  La cámara deduce guiñada/cabeceo del vector delante (sin roll). Brazo: `extremo = origen − X·longitud +
  rot·SocketOffset`, retardo exponencial en `TickComponent` (PostPhysics), anulado por `SetReduceMotion`.
- **Niveles**: cada actor guarda `"Components": {Nombre: propiedades}`; al cargar se buscan por nombre (los
  desconocidos se omiten con aviso). El enganche no se guarda (lo crea el constructor). Formato sigue en versión 1.
- **Delegados**: Core tiene `TDelegate<R(Args...)>` (uno, con retorno) y `TMulticastDelegate` (`AddRaw`,
  `RemoveAll`); en `Broadcast` una baja tiene efecto inmediato y las altas esperan al siguiente. Los dinámicos
  (`TDynamicDelegate`, `TDynamicMulticastDelegate`) viven en Engine porque necesitan `UObject`: enlace = puntero
  débil + nombre de `FARO_FUNCTION`, validado al enlazar contra los tipos de parámetro; llamada por reflexión
  (`CastToAncestor` hasta la clase dueña de la función). Más lentos; pensados para eventos y para el editor.
- **Temporizadores**: `FTimerManager` en `UWorld`, avanzado al principio de `Tick` (no corre si el mundo no
  juega). Reloj interno en `double`; mapa ordenado por id; en cada tick se dispara repetidamente el que vence
  antes (desempate por creación) → orden determinista y recuperación de disparos con fotogramas largos (freno de
  100 000). Los creados en un disparo esperan al siguiente tick. Dueño opcional (`TWeakObjectPtr`): si muere,
  el temporizador desaparece sin dispararse. `Rate <= 0` solo borra.
- **Gameplay Tags**: `FGameplayTag`/`FGameplayTagContainer` son `FARO_STRUCT` (se guardan por reflexión). La
  jerarquía está en el nombre: `MatchesTag` sube por los padres comparando `FName` (sin mayúsculas). Registro
  `FGameplayTagsManager` (registra padres, nombre legible y descripción, carga JSON `{"Tags":[…]}`);
  `RequestTag` de un nombre no registrado devuelve inválida con aviso.
- **Metadatos de accesibilidad**: `FARO_ACCESSIBILITY(Nombre, Descripción)` declara una sobrecarga
  `FaroMember(FAccessibilityTag, UStruct&)`; como `FARO_CLASS` oculta las `FaroMember` heredadas, solo se
  encuentra la del propio tipo (no se heredan). `UStruct::GetDisplayName` la usa si existe.

## Etapa 05C — Framework III: GameMode, Pawn, Character y controlador
- **Dónde**: `Engine/Public/GameFramework/{Pawn,Character,Controller,GameModeBase,GameStateBase,HUD}.h`
  (implementación en `Private/GameFramework/GameFramework.cpp` y `Pawn.cpp`) y
  `Components/CharacterMovementComponent.h`. Runtime: `GameDemo.h/.cpp`. Renderer: `FMeshScene::SetExternalView`,
  `SetInstances` y `SetGroundScale`.
- **Arranque**: `UWorld::SetGameModeClass` (opcional; sin él no hay jugador, como en el editor y en 05A).
  `UWorld::BeginPlay` crea el GameMode **antes** de marcar el mundo como jugando, y `StartPlay` sigue el orden
  `InitGame` (GameState) → `Login` (PlayerController, PlayerState, HUD) → `PostLogin` → `RestartPlayer`
  (pawn por defecto en el primer `APlayerStart`, después `Possess`). Después llega el BeginPlay de todos.
  Las clases van en punteros `const UClass*` del GameMode. Todo lo que crea la partida es **transitorio**
  (`AActor::IsTransient`) y `SaveLevelToJson` lo omite.
- **Cuerpo y voluntad**: `AController` posee un `APawn` (uno a uno, con avisos en ambos lados) y guarda la
  rotación de control (inclinación limitada y sin alabeo). El pawn acumula `AddMovementInput` y el movimiento
  lo consume.
- **Entrada**: el controlador no es dueño del `FInputMapper`; se lo presta el anfitrión (`SetInputMapper`).
  En el grupo PrePhysics consulta por nombre las acciones Mover, Mirar, Girar, Saltar, Agacharse y CentrarCamara.
  Consulta su estado en vez de suscribirse: así no hay que desuscribirse y se respeta mantener → conmutar.
- **Orden del fotograma**: el controlador (PrePhysics) da las órdenes. El movimiento (DuringPhysics) integra.
  El personaje (PostPhysics) orienta el brazo a la rotación de control y, justo después, el brazo aplica su retardo.
- **Movimiento provisional**: la posición son los pies; suelo plano en `GroundZ`; área caminable cuadrada
  opcional con aviso al chocar con el borde; aceleración y frenada hacia la velocidad objetivo; gravedad y
  `AirControl` en el aire. Euler semiimplícito, con pasos de 0,1 s como máximo. Agacharse solo en el suelo;
  saltar agachado primero levanta al personaje. Se sustituirá por física real en la etapa 09.
- **Renderer**: mínimo para ver un mundo. La misma malla se dibuja una vez por matriz, con la cámara del juego
  y la sombra centrada en el jugador. El dibujo de escenas con varias mallas llegará con el editor de niveles.

## Etapa 06A — Viewport I: ratón, gizmos y cámara
- **Dónde**: Editor `Private/Viewport/{ViewportView.h,Gizmo.h/.cpp,EditorWorld.h/.cpp}` (puros, compilados
  también en Tests) y `Panels/ViewportPanel.cpp`. Renderer: `OverlayRenderer.h` (`Overlay.hlsl`),
  `PickingPass.h` (`Picking.hlsl`), `FSceneViewport::SetOverlay/PickInstances`, `FMeshScene::SetInstancesOnly`
  y `SetShadowFocus`.
- **Mundo del editor**: `FEditorWorld` tiene un `UWorld` que no juega (sin BeginPlay ni Tick) con faros de
  muestra; todas las mallas se dibujan con la muestra (instancias). `FEditorSelection` es una lista ordenada:
  el último es el principal (pivote del gizmo).
- **Selección**: `FPickingPass` dibuja cada instancia con su índice + 1 en R32_UINT con profundidad y copia a
  la CPU solo el rectángulo pedido (píxel o recuadro). Solo al hacer clic, no en cada fotograma.
- **Gizmos**: detección en píxeles de pantalla; arrastre calculado siempre desde el inicio (rayo contra eje,
  rayo contra plano, ángulo acumulado); si el eje apunta a la cámara o el anillo se ve de canto, se usa el
  movimiento del ratón en pantalla. Escalar siempre en ejes del actor. Rejilla: 10 cm, 15°, 0,25 (absoluta en
  ejes del mundo, por recorrido en ejes locales). Varios actores giran alrededor del pivote.
- **Superposición**: el editor construye triángulos en la CPU (líneas como tiras de cara a la cámara con
  grosor en píxeles) y `FOverlayRenderer` los dibuja sin profundidad tras la escena y antes del post-proceso.
  Dos tandas: mundo (vista-proyección) y pantalla (identidad, el recuadro).
- **Entrada**: la superficie del viewport captura el ratón; `FEditorContext::IsViewportCapturingInput` hace
  que `PreTranslateMessage` no dispare atajos durante un gesto y le reenvíe Esc. Órdenes nuevas vía
  `FEditorContext::ViewportEdit/CanViewportEdit/IsViewportEditChecked` (`EViewportEditAction`).
- **Revisión a11y**: órdenes de cámara Desplazar/Mirar (`EViewportCameraAction::Pan*`, `Look*`) reutilizan `Pan` y
  `FlyLook` con pasos equivalentes en píxeles; `SelectNext/SelectPrevious` recorren `GetAllActors` desde el principal.
  Las asas llevan la letra del eje como geometría (sin fuentes en la superposición).

## Etapa 06B — Viewport II: selección y transformación por teclado
- **Dónde**: lógica pura en Editor `Private/Viewport/KeyboardEdit.h/.cpp` (también en Tests: orden natural,
  recorrido, filtro por nombre, paso y `ApplyNudge`, apoyo en suelo/superficie con `FWorldBox`, números con coma
  o punto, frases de anuncio). Grupos y duplicados en `FEditorWorld`. Diálogos `Dialogs/{FindActor,Transform}Dialog`.
  Renderer: `EViewPreset::Bottom/Back/LeftSide`.
- **Teclas de la vista**: en el contexto «Viewport», flechas y Re Pág/Av Pág solas dan un paso a la selección con
  el gizmo activo (ejes del gizmo, mundo o actor); sin selección siguen moviendo la cámara. Orbitar/acercar pasan
  a Alt (alrededor del centro de la selección) y desplazar a Ctrl+Mayús. Soltar Alt tras estos atajos no abre la
  barra de menús.
- **Tab sin trampa**: Tab/Mayús+Tab son órdenes del registro siempre habilitadas; tras el último actor el foco sale
  al control siguiente de la ventana. El último actor recorrido se guarda solo para comparar (se busca entre los
  vivos) y se olvida al recibir el foco.
- **Grupos**: listas de actores en `FEditorWorld` (solo en memoria); elegir un miembro selecciona el grupo
  (`ApplyClickWithGroups`, `SelectWithGroup`); duplicar un grupo entero crea un grupo nuevo; un grupo de uno se
  disuelve. Duplicados con el primer nombre `Faro_N` libre, desplazados un paso en X e Y.
- **Pasos**: en `FEditorPreferences` (`ViewportTraversal`, `ViewportMove/Rotate/ScaleStep`) restringidos a listas
  fijas (`NearestStep`); paso fino = décima parte. La rejilla del ratón no afecta al teclado.
- **Transformación exacta**: solo el actor principal; un valor inválido no cierra el diálogo y devuelve el foco
  al cuadro.

## Etapa 06C — Viewport III: UIA de la escena, descripciones y audio
- **Dónde**: AccessibilityKit `Public/AccessibleScene.h` (`FAccessibleScene`, `ISceneItemSource`, `FSceneItemInfo`,
  `ESceneSelectOp`); textos puros en Editor `Private/Viewport/SceneDescription.h/.cpp` (también en Tests); audio en
  `Audio/Public/AudioCues.h` (`FAudioCues`, `FToneDesc`, `ComputePanGains`). Pruebas `SceneDescriptionTests`,
  `AccessibleSceneTests` (cliente IUIAutomation real en otro hilo; Tests compila `AccessibleScene.cpp`).
- **Escena en UIA**: la superficie del viewport es un fragmento raíz (lista, tipo localizado) cuyos hijos son los
  actores en el orden estable del nivel (no el de Tab, que depende de la cámara). AccessibilityKit no conoce
  actores: la ventana dueña implementa `ISceneItemSource` y los hijos solo guardan su id y preguntan cada vez.
- **Hilos**: `ProviderOptions_UseComThreading` en todos los proveedores de la escena; el hilo de la UI es STA
  (EditorMain), así que la fuente se consulta en el mismo hilo que edita el mundo, sin cerrojos.
- **Ids y caché**: id UIA = contador por actor (no se reutiliza); el panel guarda la lista de actores y un mapa
  id→índice (se invalidan en `SyncScene` y `SyncAccessibility`) y los datos de cada actor 250 ms.
- **Eventos**: `SyncAccessibility` (al final de `UpdateDescription`, por donde pasa todo cambio) lanza estructura,
  selección y eventos de propiedad por actor solo si cambiaron; el arrastre del gizmo no los lanza por fotograma.
- **Descripciones**: direcciones respecto a la cámara en orden fijo delante/detrás, derecha/izquierda,
  encima/debajo, una unidad por frase (la del componente mayor); solape = interpenetración > 0,5 cm en los tres
  ejes (apoyarse no cuenta); el solape se anuncia solo cuando cambia.
- **Audio provisional**: tonos senoidales XAudio2 (voz mono por tono, paneo con la matriz de salida, envolvente
  contra chasquidos), arranque perezoso, mudo sin dispositivo. Sustituido en la etapa 10 (`AudioCues` ya no existe).
  Tres preferencias apagadas de serie y subordinadas a `bUiSounds`; cada sonido acompaña a un texto.

### Etapa 07A — Detalles por reflexión
- **Modelo sin ventanas** (`Editor/Private/Details/DetailsModel.h/.cpp`, también en Tests): `FDetailsModel::SetActor`
  recorre las propiedades del actor y de sus componentes y produce filas (`FDetailsRow`: objeto débil + ruta de propiedades
  e índices). Las estructuras se aplanan (X/Y/Z, cabeceo/guiñada/alabeo, campos anidados) y las listas añaden una fila por
  elemento. La ruta se resuelve en cada lectura o escritura: si el objeto o el elemento ya no existe, falla con un
  mensaje. El panel solo crea controles, uno por `EDetailsEditor`.
- **Metadatos**: `FPropertyMeta` gana `AssetExtensions("gltf;glb;obj")`; las unidades comunes están en
  `Engine/Public/PropertyUnits.h`. Los nombres traducidos salen de la tabla (espacio = clase, clave = propiedad); una
  prueba falla si a una propiedad de actor o componente le falta el suyo en español o en inglés.
- **Aplicar un cambio**: escribir una propiedad por reflexión no ejecuta sus funciones `Set*`; después se llama a
  `UObject::PostEditChangeProperty(Nombre)`, que cada clase redefine (el actor mueve su raíz, el componente propaga su
  transformación). Deshacer (07B) no se registra aquí, sino en quien inicia el cambio.
- **Valores de serie**: se comparan con una instancia recién creada de la clase (`FDetailsDefaults`), con los componentes
  que pone su constructor.
- **Selección**: el panel pregunta en su `Tick` (`FEditorContext::GetSelectedActors`) y avisa con `OnActorEdited`; así no
  hay suscripciones que mantener al recrear paneles. Si el actor nuevo tiene la misma firma de filas, se reutilizan los
  controles.
- **`FEditorPanel::HandleEscape`**: Esc se ofrece al panel con el foco antes de buscar una orden (descartar lo escrito);
  si no lo usa, sigue siendo «volver al viewport».

### Etapa 07B — Transacciones
- **Instantáneas, no órdenes inversas** (`Editor/Private/Transactions`, también en Tests): `FActorSnapshot` guarda en binario
  las propiedades reflejadas del actor y de sus componentes. Cada transacción lleva el antes y el después de los actores
  tocados, más el orden del nivel, los grupos y la selección. Una operación nueva no necesita código propio para deshacerse
  y los decimales vuelven exactos, bit a bit.
- **Identidad por nombre**: deshacer un borrado crea otro objeto con el mismo `FName`. Nadie debe guardar punteros a actores
  entre pasos (usar `TWeakObjectPtr` o el nombre).
- **Uso**: `FScopedTransaction` alrededor del cambio, nombrando los actores que se van a tocar; si nada cambia, no queda
  paso. Las anidadas amplían la exterior. Los gestos largos (gizmo) usan `Begin`/`End`, y `Cancel` restaura el antes.
- **Tecla mantenida**: `FEditorContext::bInputRepeat` + misma clave de fusión + misma selección amplían el último paso.
- **Dueño**: el historial vive en el panel del viewport junto a `FEditorWorld`; los demás paneles lo ven por
  `FEditorContext::History` y detectan cambios comparando `GetRevision()` en su `Tick`.
- **Quién atiende Ctrl+Z**: `FEditorPanel::OwnsTextUndo` decide si es del cuadro de texto o del nivel.
- **`FCommandInfo::Subject`** añade al menú sobre qué actúa la orden; `DisabledText` dice por qué no está disponible.

### Etapa 07C — World Outliner
- **`FOutlinerModel`** (`Editor/Private/Outliner`, también en Tests): árbol, renombrar, carpetas, mover, eliminar, ocultar y
  bloquear, sin ventanas. Cada operación abre su `FScopedTransaction` y devuelve un `FOutlinerResult` con el texto que se
  anuncia. El panel (`OutlinerPanel.cpp`) solo enseña el árbol y traduce teclas y ratón a esas operaciones.
- **Datos en el actor**, como propiedades reflejadas ocultas en Detalles (`PropertyMeta::bHiddenInDetails`): `ActorLabel`
  (nombre para personas; `GetName()` sigue siendo la identidad del historial), `FolderPath` («Puerto/Muelle»),
  `bHiddenInEditor`, `bLockedInEditor`. Las carpetas vacías viven en `FEditorWorld` y en `FSceneState`.
- **Enganches en el historial**: tocar un actor toca lo que cuelga de él, y al restaurar se sueltan todos y se vuelven a
  enganchar conservando la transformación relativa: el orden en que se recrean no importa.
- **Contexto**: `FEditorContext::World` y `SelectActors` (selección sin anuncio) los pone el viewport;
  `OutlinerAction`/`CanOutlinerAction`/`IsOutlinerChecked` los pone el Outliner. Las órdenes con contexto "Outliner" usan
  `bTextInputPassThrough` para que el cuadro de nombre conserve Supr y Ctrl+X/V.
- **Transformar varios**: `FEditorWorld::GetTopmost` quita de la lista los que ya cuelgan de otro elegido (gizmo, flechas,
  apoyar y Detalles), para no moverlos dos veces.

### Etapa 08A — Assets
- **`FGuid`** (Core): identidad de un asset; la ruta puede cambiar. Las dependencias van por GUID con la última ruta conocida.
- **Formato** (`Engine/Public/Assets/Asset.h`): `.fasset` binario (cabecera delante, datos detrás) y `.fasset.json` equivalente
  sin pérdida. En git va el JSON; el binario se ignora y se regenera. Si el texto es más reciente y su hash no coincide con el
  que recuerda el binario, manda el texto. Hash sin `\r`, para que `autocrlf` no cuente como cambio.
- **Datos** (`AssetPayloads.h`): malla, material, textura y sonido; las lecturas validan tamaños e índices.
- **`FAssetRegistry`**: solo cabeceras; por GUID, ruta o tipo, dependencias, quién usa qué y dependencias rotas. Con GUID repetido
  gana la primera ruta por orden y la otra se informa.
- **`FAssetImporter`**: todo en memoria y al final se escribe, de texturas a malla. Un asset se reconoce por su origen y su pieza
  (`SubObject`), así que reimportar conserva los GUID. Las texturas en archivo propio se comparten entre mallas.
- **`FAssetSourceMonitor`**: consulta fecha y tamaño cada 1,5 s; calcula el hash solo si cambian y el archivo ya está quieto.
  También vigila `.bin` y `.mtl`. No se usan avisos del sistema, poco fiables en unidades de red.
- **`FSoundData`** (Audio): WAV propio y OGG con stb_vorbis, a PCM de 16 bits. El módulo Audio depende ahora de ThirdParty.
- **`FVirtualFileSystem::MakeVirtual`**: inversa de `Resolve`; `/Game` está de forma provisional en `Content/Game`, dentro de
  `/Engine`, y gana el montaje más profundo.
- **Errores de importación**: `FString` ya traducido (espacio `Assets`), también los de Renderer y Audio, porque el editor los anuncia.
- **Anuncios de assets**: `NotifyWhenReady` los retiene hasta que la ventana está activa y el foco asentado, y los une si hay varios.

### Etapa 08B — Content Browser y cocinado
- **Operaciones del registro**: renombrar, mover y borrar están en `FAssetRegistry`; el GUID no cambia, así que las dependencias entre
  assets siguen valiendo (solo se pone al día la última ruta conocida). El registro recuerda en la sesión las rutas antiguas (`FindByReference`) para lo que guarda rutas, como
  `UStaticMeshComponent::MeshPath` (`/Game/Casas/Torre.fasset`) y las instantáneas del historial.
- **Renombrar actualiza los actores fuera de las transacciones**: el archivo ya ha cambiado y deshacer no lo devolvería a su sitio.
- **`ContentModel`** (puro, también en Tests): árbol, filtro, colecciones y texto de referencias. El panel solo lo pasa a controles nativos.
- **Miniaturas por CPU** (`AssetThumbnail`), una por `Tick`: sin otro dispositivo D3D y sin parar el editor.
- **Varias mallas por escena**: `FMeshScene` y `FPickingPass` usan la malla de cada elemento; sin malla, la muestra.
- **Cocinado** (`AssetCooker`): copia solo los `.fasset` binarios y escribe `FaroAssets.index`; rechaza una carpeta dentro del contenido.
  El Runtime lo abre con `FCookedAssets`: lee el índice y carga por GUID, sin recorrer el disco.
- **Colecciones** en `/Saved/Config/ContentCollections.json`, por GUID: son del usuario, no del proyecto.

### Etapa 09A — Formas y detección de colisiones
- **Formas** (`CollisionShape.h`): inmutables y compartidas; pose = posición + rotación, y la escala se aplica al crearlas. Las convexas
  son un núcleo (poliedro, segmento o punto) más un radio, así que GJK y EPA solo tratan con poliedros. La malla es una superficie de dos
  caras, sin interior: un cuerpo encerrado del todo dentro no la toca.
- **`FDynamicBvh`**: árbol de cajas con margen, inserción por superficie y rotaciones AVL. Sirve para el mundo y, sin moverse, para los
  triángulos de cada malla.
- **GJK y EPA en `double`** (`PhysicsMath.h`, privado) y con posiciones relativas a uno de los cuerpos; la API sigue en `float`. Si la
  diferencia de Minkowski es plana, EPA no aplica: se sale en perpendicular.
- **Contactos** (`FContactManifold`): normal de A a B, separación negativa = penetración, de 1 a 4 puntos por recorte de caras. El prisma de
  recorte sigue la normal del contacto y no la de la cara; si no, algún punto saldría más hondo que la profundidad de EPA.
- **Mallas**: un manifold por triángulo, con su número; malla contra malla da contacto, pero sin profundidad útil.
- **Barrido por avance conservador**: no atraviesa láminas; se detiene a `SweepSkin` (0,001 cm) y lo que toca pero resbala no cuenta.
- **`FCollisionWorld`**: cuerpos con generación, filtro por categoría y máscara, resultados en orden fijo. No mueve nada (09B).

### Etapa 09B — Cuerpos rígidos, canales y eventos
- **`FPhysicsWorld`** (`PhysicsWorld.h`) posee un `FCollisionWorld` y lo mueve a paso fijo de 1/60 s, con 4 pasos por fotograma como mucho.
  Los componentes ven la pose interpolada, hasta un paso por detrás. Unidades: cm, kg, s y rad/s (grados en los componentes).
- **Solver** (`ContactSolver`, privado): impulsos secuenciales con 4 subpasos, contactos blandos, pasada de relajación y arranque en caliente.
  La relajación es lo que evita que corregir la penetración añada energía. Cada junta cede unos 0,25 cm: 10 cajas apiladas bajan unos 2,5 cm.
- **Reposo por islas**: medio segundo por debajo de 5 cm/s duerme el grupo entero. Los pares sin nadie activo se conservan sin recalcular;
  por eso un cuerpo dormido no cuesta casi nada. Mover, quitar o cambiar un cuerpo despierta a lo que lo toca.
- **Cuerpos rápidos**: margen de contacto que crece con la velocidad y barrido de una esfera interior contra lo que no es dinámico.
- **Aristas internas**: `FTriangleMeshShape` marca al crearse qué aristas sobresalen por cada lado (más de 5°). Un contacto en una arista que no
  sobresale usa la normal de la cara. Solo en `Collide`; los barridos siguen dando la normal del canto.
- **Canales** (`CollisionProfile.h`): entre dos cuerpos gana la respuesta menos restrictiva. Se traducen a bits de `FCollisionFilter`
  (`Mask` = no ignora, `BlockMask` = choca). Rayos por canal con `MakeTraceFilter`.
- **Componentes**: `UPrimitiveComponent` (abstracto) → caja, esfera y cápsula. El cuerpo vive de BeginPlay a EndPlay. Un componente dinámico
  que no es la raíz se desengancha al jugar; los del mismo actor no chocan entre sí.
- **Orden del fotograma**: DuringPhysics → simular → posiciones → solapes → choques → PostPhysics. Los eventos se guardan y se emiten al final:
  dentro se puede destruir cualquier cosa. `OnHit` avisa una vez por contacto (no en cada paso, como Unreal).

### Etapa 09C — Personaje, colisiones en el editor y sonar
- **`UCharacterMovementComponent`** no es un cuerpo dinámico: barre la cápsula (cinemática, perfil Pawn) y decide en cada choque: rampa
  (≤ `MaxWalkableSlope`), escalón (arriba, adelante y abajo, ≤ `MaxStepHeight`), pared (resbala) o cuerpo dinámico (`PushForce`).
- **Canto de un peldaño**: la cápsula da ahí una normal inclinada; un rayo justo detrás del canto dice si la superficie es suelo.
- **Suelo plano** (`bUseGroundPlane`, activo de serie): se conserva para usar un personaje sin construir un nivel. Con fosos, desactivarlo.
- **`FPhysicsWorld::SetShape`** cambia la forma sin cortar solapes: agacharse dentro de una zona no es salir y volver a entrar.
- **`CollisionView`** (Editor/Viewport, puro): contorno, descripción, añadir, quitar y copiar formas. Duplicar un actor copia las suyas.
- **`USonarComponent`**: rayos a cuatro alturas por dirección y muestras del suelo cada 50 cm siguiendo su altura, para que bajar una escalera no
  parezca un desnivel. Clasifica por tipo de cuerpo, normal y altura del borde superior.
- **Avisos del Runtime por grupos** (consulta, zona, choque, juego): uno nuevo solo sustituye a los pendientes de su grupo.

### Etapa 10 — Audio
- **`FAudioEngine`** (Audio): los sonidos pedidos existen hasta que acaban; en cada `Update` los más importantes (prioridad y volumen) reciben una voz de
  XAudio2 y los demás avanzan en silencio. Así se resuelven a la vez el límite de voces, la falta de dispositivo y su cambio en caliente.
- **Cadena**: fuente → efecto binaural (XAPO propio, solo en salida estéreo) → submezcla del grupo → maestro. `AudioMixer` son los seis volúmenes, en JSON.
- **Espacialización**: X3DAudio da el reparto entre altavoces; el retardo entre oídos y los filtros de sombra de la cabeza se calculan en
  `AudioSpatial` (puro, con pruebas). Un sonido estéreo se pasa a mono al situarlo.
- **Streaming**: el OGG largo se guarda comprimido (`bStreamOgg`) y `FSoundReader` lo decodifica en un hilo propio; el resto del motor de audio es de un solo hilo.
- **`FSoundCue`**: árbol de nodos Sonido, Aleatorio, Tono y Concatenar que se resuelve a una lista de pasos al sonar. Los pasos se encadenan en
  `Update`: puede haber un hueco de hasta un fotograma entre dos.
- **`UAudioComponent`** (Engine): atenuación, oclusión por rayo contra la física, prioridad y grupo. `UAudioBeaconComponent` añade el pitido periódico.
  `FSoundLibrary` carga sonidos y cues por ruta, del editor o del contenido cocinado. El oyente lo pone `UWorld::UpdateAudioListener`.
- **Editor**: `SoundCueModel` y `SoundEdit` puros (también en Tests); `EditorAudio.cpp` tiene la preescucha y los diálogos. `PumpAudio` mantiene vivo el
  audio dentro de los diálogos modales. `FModalDialog` es la base común de los diálogos nuevos.
- **`FPropertyMeta::AssetTypes`** limita el selector de assets a los tipos que admite la propiedad.

### Etapa 11A — Módulos de juego en C++
- **El ejecutable exporta el motor**: el motor son bibliotecas estáticas y, si la DLL del juego las enlazara, tendría otro registro de clases, otros nombres
  y otro recolector. `tools/exportar_simbolos.ps1` genera antes de enlazar un `.def` con las funciones del espacio `Faro`, y el juego enlaza contra
  `Editor.lib`. Lo activa `tools/FaroExports.targets` en Editor y Tests; `FaroHost` en el `.vcxproj` del juego dice contra cuál.
- **Tipos únicos**: `StaticClass()` va en cabeceras y la DLL lo compila otra vez. Con `FARO_GAME_MODULE` busca antes el tipo en el registro por su nombre
  decorado (`UStruct::GetIdentity`). Todo tipo reflejado del motor necesita su `FARO_IMPLEMENT_*`. `~UStruct` y `~UEnum` lo quitan del registro.
- **Variables**: una DLL solo ve las del exe con `dllimport`. Son las categorías de registro: las del motor usan `FARO_DECLARE_ENGINE_LOG_CATEGORY`.
- **Scripting**: `GameModuleTemplate` (archivos del proyecto), `GameModuleBuilder` (MSBuild en un hilo, registro en UTF-8), `BuildOutput` (errores, puro) y
  `FGameModule` (carga una copia numerada, porque Windows bloquea la DLL cargada; no descarga si queda un objeto cuya tabla virtual esté en ella).
- **Recarga** (`Editor/Private/Scripting/GameReload`, pura): `FTransactionHistory::RecreateAround` fotografía los actores, los destruye, cambia la DLL y los
  rehace; las instantáneas del historial pasan a las clases nuevas. Lo que seguía en su valor de serie toma el nuevo. Si falta una clase en uso, se vuelve
  a la DLL anterior. Quien guarde clases o propiedades fuera del nivel las suelta en `OnGameCodeUnloading`.
- **Al arrancar se compila antes de cargar**: evita usar una DLL hecha para otra versión del motor. El módulo vive en `Game/`, con su propia solución.

### Etapa 11B — Grafos: modelo, compilador y VM
- **Tres piezas**: `FGraph` (descripción, valida al conectar) → `CompileGraph` → `FGraphProgram` (inmutable y compartido) → `FGraphInstance` (una por objeto:
  variables y esperas). Recompilar no afecta a los actores ya creados.
- **Valores**: `FGraphValue` añade a `FValue` una referencia débil a objeto, sin tocar la reflexión. Solo hay dos tipos numéricos, `int64` y `double`; el tipo exacto
  y su rango los comprueba la reflexión al llamar.
- **Nodos puros**: sin pines de ejecución (leer variable, función `const` con resultado). Se recalculan para cada nodo que los usa. Los ciclos de datos se rechazan al
  conectar; los de ejecución son bucles legítimos y los corta un límite de instrucciones.
- **Bytecode de registros**: un registro por pin de datos. `PushFlow`/`PopFlow` devuelven el control a Sequence y ForLoop cuando termina una cadena.
- **Delay**: copia los valores del evento y programa un temporizador del mundo; la cadena acaba ahí y lo que sigue continúa en el acto.
- **Nombres, no punteros**: clases, funciones y propiedades se buscan al ejecutar, porque la recarga en caliente (11A) destruye sus descripciones.
- **Clase de grafo ≠ `UClass`**: se crea un actor de la clase C++ padre con un `UGraphComponent`. Crear tipos reflejados en ejecución complicaría guardado y recarga.
  `GetClass()` da la clase C++ y `FindGraphClass`, la de grafo.
- **Delegados dinámicos**: si la clase no tiene la función, preguntan a `UObject::MatchDynamicEvent`; `AActor` lo reenvía a sus componentes.
- **Depurador**: se detiene en cada nodo de ejecución con las entradas ya calculadas. Guarda la ejecución y devuelve el control; los demás eventos esperan en cola, también
  el grafo cuya llamada a C++ provocó la pausa.

### Etapa 11C — Grafos: lienzo
- **Modelo puro y panel**: `FGraphCanvas` (`Editor/Private/Graph`, también en Tests) contiene el documento, la selección, la vista, el tamaño de cada nodo y qué hace cada gesto; no
  conoce Win32. `GraphPanel.cpp` lo dibuja, abre los diálogos y anuncia. Cada gesto devuelve un `FGraphGestureResult` («conectado», «abre el
  buscador»…). La prueba de la puerta usa el mismo modelo, con coordenadas de ratón.
- **Acciones**: `EGraphAction` + `Context.GraphAction/CanGraphAction`. Actúan sobre la selección del modelo, no sobre el lienzo, para que la vista de árbol (11D) las comparta.
- **Buscador**: `MakeGraphCatalog` prueba cada nodo posible en una copia del grafo y se queda con los que se conectan de verdad: las reglas están solo en `FGraph`.
- **Cursor y selección**: `GetCursor()` es donde está el teclado y puede no estar elegido. `ISceneItemSource::{CanSceneItemsHaveFocus,GetFocusedSceneItem}` lo convierten en el foco
  UIA; el viewport no lo usa. Si ese foco ya hace hablar al lector, el panel no repite el nombre con un anuncio.
- **Deshacer propio**: instantáneas del documento (100 pasos), aparte del historial del nivel. Con el panel Grafo activo, Ctrl+Z y Ctrl+S son del grafo.
- **Escala**: el lienzo mide en unidades con letra de 12; texto, DPI y zoom son un solo factor. Direct2D dibuja a 96 PPP, una unidad por píxel.
- **Asset** (`EAssetType::Graph`, `Scripting/Graph/GraphAsset`): grafo, posiciones y comentarios. Los nodos se guardan con sus pines: si falta una función de C++, el nodo sigue
  ahí y Comprobar lo señala. Los datos dañados se rechazan enteros.

### Etapa 11D — Grafos: árbol y depurador
- **Árbol puro**: `BuildGraphTree` (`Editor/Private/Graph/GraphTree`, también en Tests) convierte el `FGraphCanvas` en filas con nivel, texto y a qué se refieren
  (`FGraphTreeRef`). El panel solo las pasa a un TreeView: si la forma no cambia, retoca los textos; si cambia, lo rehace conservando lo desplegado y la fila actual.
- **Una selección**: la del modelo. El árbol la sigue en `SyncTree` (desde `Refresh`) y la cambia con `ApplyTreeRow`; por eso las órdenes no saben desde dónde se piden.
- **Prueba** (`FGraphSession`): un mundo temporal propio con el actor del grafo y un visitante, que avanza en `Tick` del panel. En pausa deja de avanzar; editar el grafo o
  recargar el código la termina. No toca el nivel ni su historial. El Play In Editor (14B) no la usa.
- **F10**: es de Windows (barra de menús). `PreTranslateMessage` solo la toma cuando la orden se puede usar, es decir, en pausa.

### Etapa 11E — Grafos: texto
- **Conversor puro** (`Scripting/Graph/GraphText`): `WriteGraphText` y `ReadGraphText`. No conoce el editor, y ningún error deja un documento a medias: o sale uno válido o la lista de errores.
- **Leer contra un grafo de partida**: el texto no lleva posiciones ni números de nodo. `ReadGraphText` recibe el documento actual y empareja cada instrucción con su nodo de antes
  (misma función, mismo sitio en la secuencia); así conserva Id, posición y puntos de ruptura. Los nodos cuya función de C++ falta se copian tal cual.
- **`FGraphTextSpan`**: de qué nodo es cada trozo del texto. Con eso el cursor y la selección se siguen entre vistas.
- **La verdad es el documento**: el asset no guarda el texto. `FGraphCanvas::ReplaceDocument` lo aplica en un paso y `SetLock` impide cambiar el grafo mientras haya texto con errores.
- **Órdenes**: `NeedsAppliedText` decide cuáles aplican antes el texto y `WorksInText` cuáles tienen sentido en él.

### Etapa 12A — Interfaz de juego: widgets y foco
- **Modo retenido**: un árbol de `UWidget` (`Engine/UI`) que se mide, se coloca y produce una lista de dibujo (`Renderer::FUIDrawList`). Los widgets no conocen Direct2D: miden con
  `IUITextMeasurer`, y por eso las pruebas usan un medidor de medidas fijas.
- **`FUIRenderer`** dibuja la lista con Direct2D sobre la misma textura de la escena, antes del post-proceso: los filtros de daltonismo también valen para la interfaz.
- **`FWidgetNavigator`** es el único que sabe de entrada. Teclado, mando y ratón acaban en `DoAction` o `Pointer*`; la 12B usará lo mismo para la tecnología de apoyo.
- **Foco por geometría**: las flechas van al más cercano en su dirección, primero dentro del mismo `UScrollBox`; a los lados, solo en la misma fila.
- **Vida**: el dueño de la pantalla pone la raíz en el recolector; el navegador usa referencias débiles porque cualquier acción puede cerrar la pantalla.
- **Entrada**: con la interfaz abierta el juego recibe un estado neutro y, al cerrarla, espera a que se suelten los botones. `FInputDevice` descarta Raw Input mientras hay un menú de Windows abierto.
- **Ratón**: `FMenuDemo` se fía de los mensajes de la ventana y no de `WindowFromPoint`, que ve como obstáculo las capas transparentes.

### Etapa 12B — Interfaz de juego: UI Automation y narrador
- **Dos módulos que no se conocen**: AccessibilityKit define `IElementTreeSource` (árbol, datos y acciones) y Engine los widgets. Los une `FWidgetElementSource`, en el Runtime y puro (también en Tests).
- **`FAccessibleElements`** sustituye a `FAccessibleWindowRoot` en una ventana con interfaz propia. Los proveedores solo guardan un identificador; una clase con todos los patrones entrega los del rol.
- **Avisos por comparación**: `Sync` captura el árbol en cada fotograma, ya colocado, y lanza los eventos de lo que cambió: primero los valores y al final el foco. Sin clientes UIA no hace nada.
- **Ventana hija de dibujo**: UIA busca por ventanas lo que hay bajo un punto y no respeta `HTTRANSPARENT`. `AttachCanvas` le da un proveedor que devuelve los elementos de la ventana principal.
- **Acciones del lector** por `FWidgetNavigator::PerformOn`: mismo foco y mismos avisos que un clic.
- **Valor y número**: una barra con texto propio («1 de 3») no ofrece RangeValue, porque los lectores preferirían el porcentaje.
- **Narrador**: cola pura (`FNarrationQueue`), voz detrás de `ISpeechVoice` y `FNarrator` con el modo. SAPI y no WinRT: COM normal, sin C++/WinRT, y también lee las voces OneCore.
- **Detección de lector**: `SPI_GETSCREENREADER` y, aparte, el proceso `Narrator.exe`, que no activa ese aviso.
- **`AnnounceToPlayer`** vive en Engine y solo conoce un enganche; el Runtime lo conecta a `FGameSpeech`, que reparte a lector, narrador y texto en pantalla.
- **COM**: el hilo principal del Runtime es STA desde el arranque; UIA y la voz lo necesitan.

### Etapa 12C — Interfaz de juego: diseñador
- **Asset** (`UI/WidgetAsset.h`): el árbol en JSON por reflexión, los enlaces (widget, evento, evento del grafo) y el GUID del grafo. Las texturas y el grafo van como dependencias.
- **Modelo puro** (`Widgets/WidgetDesigner`, también en Tests): selección, órdenes, gestos del ratón, vista e historial propio. El panel solo dibuja, abre diálogos y anuncia. El ratón y el teclado acaban en las mismas funciones.
- **Detalles** edita un `UObject` cualquiera (`FDetailsModel::SetObject`), con un filtro de filas; sus cambios van al historial del diseñador (`BeginWidgetEdit/EndWidgetEdit`), no al del nivel.
- **Eventos** (`Graph/WidgetGraphBinding.h`, en Scripting): Engine no conoce los grafos; los enlaces se guardan por nombre y se conectan al ejecutar.
- **Prueba**: una copia del árbol con el `FWidgetNavigator` del juego y el grafo en un mundo temporal. Mientras dura, el lienzo cambia `FAccessibleScene` (lista plana) por `FAccessibleElements` con el puente del Runtime: los mismos roles y patrones UIA que en el juego. El depurador es único, así que probar aquí detiene la prueba del panel Grafo, y al revés.
- **Recarga en caliente**: el diseñador se guarda como datos antes de descargar el módulo y se rehace después; si falta un tipo, conserva los datos.

### Etapa 12D — Accesibilidad por defecto en cada juego
- **Quién hace qué**: `FOptionsMenu` solo pinta y cambia `FGameAccessibilitySettings`; el juego los aplica y los guarda. Así vale para cualquier juego y se prueba sin ventana.
- **Acciones en datos** (`Content/Config/Controles.json`, `FInputConfig`): el Runtime crea con él sus acciones, el menú enseña qué se puede cambiar y el validador lo comprueba. Los remapeos guardados se refieren a contexto, acción y ranura: cambiar el orden de las asignaciones de una acción los rompe.
- **Remapeo** (`FInputRemapSession`, puro): una tecla ocupada se intercambia, porque rechazarla obliga a buscar una libre y duplicarla deja una acción muda. Los menús y el juego no compiten. La pantalla decide qué clics cuentan (`Filter`), porque la sesión no sabe de geometría.
- **Teclas de menú fijas** detrás de las del jugador (`ApplyInterfaceBindings`): ningún remapeo deja un dispositivo sin elegir ni volver.
- **Subtítulos**: `ShowSubtitle` solo conoce un enganche, como `AnnounceToPlayer`. La dirección se calcula al dibujar, no al llegar: el jugador gira mientras se leen. No se anuncian al lector: la voz ya se oye.
- **Validador** (`ProjectValidator`, en Engine): sin interfaz, para que lo usen igual el editor, los scripts y las pruebas. Un fondo translúcido se mide en el peor caso, porque detrás puede haber cualquier cosa. Error = deja fuera a alguien; aviso = hay que mirarlo. Los niveles se cargan en un mundo propio que no juega. Como crea objetos, va siempre en el hilo principal: por eso el empaquetado lo pasa antes de empezar (`FindPackageAccessibilityErrors`) y no en el suyo.

### Etapa 13A — Animación: mallas con esqueleto
- **Datos sin GPU** (`Skeleton.h`, `AnimationClip.h`, `SkeletalMesh.h`, en Renderer): poses de transformaciones locales, mezcla hueso a hueso con Slerp y paleta `InverseBind · Global`. La geometría es una `FMeshData` con la lista `Skin`, así que `FStaticMesh` y los materiales sirven tal cual.
- **Paleta ≠ huesos**: cada entrada es una pareja de hueso y matriz de unión (máximo 256). Los antepasados de las articulaciones y los nodos con malla rígida también son huesos: un «Armature» escalado o un sombrero funcionan sin casos aparte.
- **Ejes**: la conversión de glTF es una reflexión; en un giro, el eje se convierte como un punto y además se invierte. Las curvas cúbicas se convierten en claves lineales a 60 por segundo al importar.
- **Skinning en el shader de vértices**: `MeshPBRSkinned` y `ShadowDepthSkinned` solo definen `FARO_SKINNED` e incluyen el shader de siempre (`Skinning.hlsli`, `b3`, segundo búfer de vértices). Sombra, contorno y alto contraste salen de la misma pose.
- **Retarget** (`RetargetClip`): copia el giro respecto al reposo medido en ejes del modelo, porque los ejes de cada hueso cambian de un programa a otro. Solo se desplaza hasta la cadera, escalado por su altura. Informa de los huesos sin pareja.
- **Componente** (`USkeletalMeshComponent`): `PlayBlend` mezcla dos clips en la misma fase, no en el mismo segundo; la transición parte de la pose congelada, así que se puede interrumpir sin saltos. Quién suena lo decide el juego; la máquina de estados queda para otra etapa.
- **Sin `.fasset`**: la malla se lee del glTF con `FSkeletalMeshLibrary`, que la comparte entre componentes. No se cocina ni aparece en el Content Browser, y el viewport del editor no la dibuja.
- **Respaldo en el Runtime**: `CanDrawSkinned` se consulta antes de quitar la malla anterior; si el personaje no se puede cargar o dibujar, sigue el faro y se anuncia. El HUD dice la palabra que pone el juego (`SetMovingText`), no el nombre del clip: así es traducible y no contradice al estado.

### Etapa 13B — Animación: máquina de estados y avisos
- **Datos y ejecución aparte** (`Animation/AnimStateMachine.h`, en Engine, sin malla ni GPU): `FAnimStateMachine` es lo que se guarda y `FAnimStateMachineInstance` lo que corre. El juego, la prueba del editor y las pruebas automáticas usan la misma instancia.
- **Transiciones en orden**: gana la primera que se cumple y todas sus condiciones van a la vez; un «o» son dos transiciones. Así se puede contar con palabras. Los umbrales de ida y vuelta del ejemplo son distintos (10 y 5, 400 y 370) para que no parpadee en el límite.
- **Mezcla 1D**: un estado con varias muestras mezcla las dos vecinas del parámetro con `PlayBlend`, en la misma fase. «El ritmo sigue al parámetro» ajusta la velocidad para que los pies no patinen.
- **Avisos por fase, no por segundo**: `CrossesAnimPhase` los detecta aunque el clip dé la vuelta en el mismo fotograma, y cada uno sale una sola vez por ciclo. Al mezclar solo cuentan los del clip que más pesa: si no, cada paso sonaría dos veces.
- **Componente** (`UAnimationComponent`): lee el movimiento del personaje y rellena los parámetros `Velocidad`, `VelocidadVertical`, `EnElAire` y `Agachado` si la máquina los tiene. Cada aviso suena y llama al evento del actor con su nombre, que es como llega a los grafos sin que Engine los conozca.
- **Asset** `EAssetType::AnimStateMachine`: se cocina con los sonidos que usan sus avisos. La malla se guarda por ruta, porque aún no tiene `.fasset`. `Runtime.exe --contenido <carpeta> --animacion </Game/X>`.
- **Editor**: `FAnimCanvas` (selección, historial, gestos y vista), `AnimTree` (filas) y `FAnimSession` (prueba) son puros y están también en Tests; el panel dibuja, abre diálogos y anuncia.

### Etapa 13C — Partículas por CPU
- **Datos y ejecución aparte** (`Effects/ParticleSystem.h`, en Engine): `FParticleSystem` (emisores con cuatro módulos) es lo que se guarda y `FParticleSystemInstance` lo que corre, determinista con la misma semilla y los mismos pasos. Juego, vista del editor y pruebas usan la misma.
- **El límite de destellos está en la simulación** (`FFlashLimiter`), no en el post-proceso: mide la luz del efecto y frena sus subidas. Reiniciar no lo olvida.
- **Dibujo** (`FParticleRenderer`): los vértices se calculan en la CPU mirando a la cámara y ordenados por distancia. Alfa premultiplicado: normal y aditiva van en el mismo lote, porque la aditiva es la normal sin tapar. Después de la escena y antes del post-proceso; probando la profundidad sin escribirla.
- **Componente** (`UParticleSystemComponent`): ruta del asset, `StartEffect` y `StopEffect`. `GatherWorldRenderScene` reúne las partículas; el viewport del nivel aún no las dibuja.
- **Asset** `EAssetType::ParticleSystem`. `Runtime.exe --contenido <carpeta> --efecto </Game/X>`. El fuego y las chispas de ejemplo son código (`MakeFire`, `MakeSparks`).
- **Editor**: `FEffectModel` (puro, también en Tests) tiene un `UParticleEmitterObject` por emisor, porque Detalles edita objetos. `EDetailsSource` dice si Detalles enseña el nivel, un widget o un emisor. Cambiar un valor no reinicia la vista (`ReplaceSystem`); cambiar la lista de emisores, sí.

### Etapa 13D — Secuenciador
- **Datos** (`Cinematics/LevelSequence.h`, en Engine): `FLevelSequence` tiene pistas y claves en fotogramas enteros (30 por segundo), para que dos claves no caigan casi en el mismo sitio. Los actores se buscan por su nombre interno; si falta uno, su pista no hace nada. Evaluar es una función pura del tiempo: juego, vista previa y pruebas usan la misma.
- **Componente** (`USequenceComponent`): lleva el tiempo, los sonidos, los eventos y la cámara. Omitir ejecuta los eventos que faltaban (una puerta que abre la cinemática debe quedar abierta); detener, no. La cámara se pide a `APlayerController::SetCinematicCamera`, que guarda un puntero débil.
- **Editor**: `FSequenceTimeline` (pistas, cursor, historial y gestos) y `FSequencePreview` son puros y están también en Tests. La clave elegida es la que está en el cursor: no hay dos cosas que seguir.
- **La vista previa toma prestado el nivel**: mueve los actores de verdad y los devuelve. `FTransactionHistory::SetBeforeAccess` la termina antes de fotografiar o cambiar nada, así que un cambio nunca guarda una posición prestada. La cámara va por `FEditorContext::SequenceCamera`, sin tocar la órbita del Viewport.
- **Asset** `EAssetType::LevelSequence`. `Runtime.exe --contenido <carpeta> --cinematica </Game/X>`, o `--cinematica muestra` sin contenido. El Runtime aún no carga niveles: las pistas actúan sobre los actores de su nivel de prueba que se llamen igual (`Brasero`, `CameraActor_1`...).

### Etapa 14A — Proyectos y plantillas
- **Un proyecto** (`Project/ProjectFile.h`, en Engine) es una carpeta con su `.faroproject` (JSON), `Content/` y, si tiene código, `Game/`. Abrirlo es montar `Content` en `/Game`: nada más en el motor sabe que hay proyectos.
- **Las plantillas son código** (`Project/ProjectTemplates.h`): montan un `UWorld` y lo guardan como cualquier nivel. No hay archivos de plantilla que se queden atrás al cambiar el formato.
- **Las reglas van en el nivel**, no en el proyecto: un actor `ALevelRules` dice la vista (tercera, primera persona, de lado), el suelo y los mensajes, y se edita en Detalles. `AGoalPoint` son las metas, por orden.
- **La partida** (`Project/ProjectGame.h`) no conoce ventanas ni teclas: recibe un `FInputMapper` y devuelve frases. Por eso `ProjectTests.cpp` puede jugar cada plantilla hasta el final.
- **Runtime**: `FRuntimeGame` es lo que la ventana, el menú y la franja necesitan de una partida; la implementan `FGameDemo` (nivel de prueba) y `FProjectRuntime` (`Runtime.exe --proyecto <archivo>`), que usa los assets sin cocinar.
- **Editor**: `ChooseProject` va antes que la ventana principal. Cambiar de proyecto cierra el editor y abre otro: en caliente, cada panel tendría que soltar assets, grafos y la DLL del juego anterior.
- **El nivel guardado** incluye ahora la jerarquía de componentes, los enganches entre actores y, en `Editor`, grupos y carpetas. Se escribe aparte y se renombra. Los actores de clases sin cargar se conservan tal cual (`FEditorWorld::LoadUnresolved` los recupera al cargar el código).
- **Avisos por grupos**: uno solo corta a los de su grupo. Meta, orientación, fosos, choques, inicio y consultas van aparte, para que girar justo al llegar no tape cuál es la baliza siguiente.
- **La niebla** (`FMeshScene::UpdateFog`) se mide con lo que se mira (el nivel o los alrededores del jugador), no con una malla: con la de un cubo, los bloques lejanos se borraban.


### Probar en el editor y ajustes (14B)
- **La partida** es la misma en el Runtime y en el editor: `Runtime/Private/GameScene` dibuja y `Engine/Project/ProjectGame` juega. El editor compila `GameScene.cpp` en su proyecto.
- **`FPlaySession`** (`Editor/Private/Play`) no conoce ventanas: recibe el nivel como JSON y crea otro `UWorld`. El del editor no se toca, solo se suelta de la vista (`HoldLevel`/`ReleaseLevel`); por eso no hay nada que restaurar ni historial que rehacer. Se prueba sin interfaz.
- **`FPlayView`** es la ventana, dentro del Viewport o aparte: su dispositivo, su entrada y la franja de estado. Las órdenes están en `EditorPlay.cpp`, en el contexto «Juego».
- **Ajustes**: `UEditorSettings` y `UProjectSettings` (`Editor/Private/Settings`) envuelven las estructuras que se guardan, con `.InlineByCategory()`, y `FSettingsDialog` enseña las filas de `FDetailsModel`. Para añadir uno basta la propiedad con `DisplayName` y `Tooltip`; si se elige de una lista sin ser un enum, sus valores van en `GetEditorSettingChoices`.

### Empaquetado (14C)
- **`PackageProject`** (Engine) solo junta archivos ya hechos: no sabe compilar, y las pruebas lo usan con un programa de mentira. **`FPackageJob`** (`Editor/Private/Package`) compila antes con `FGameModuleBuilder`, siempre `Runtime.vcxproj` en Release, y monta la carpeta en otro hilo con un sistema de archivos y un registro propios.
- **Reconocer un juego empaquetado**: el Runtime busca `Juego/*.faroproject` junto a su `.exe`. Si está `Juego/Cocinado`, los assets salen de ahí; si no, del registro. `FGameScene::LoadProjectMeshes` recibe funciones y no sabe de cuál de los dos vienen.
- **Nunca se borra lo ajeno**: `FaroPaquete.txt` lista lo que puso el motor. Solo se sustituye una carpeta con esa lista y sin nada más. Se monta aparte y se renombra al final, así que un fallo deja el paquete anterior entero.
- **Bibliotecas de Visual C++** copiadas junto al `.exe`, y no enlazadas de forma estática: habría que compilar todo el motor de otra manera. Se elige la versión más nueva, que es compatible con las anteriores.
- **`/Saved`** de un juego empaquetado es `%LOCALAPPDATA%/Faro/<juego>`: su carpeta puede ser de solo lectura.
- **Porcentaje de compilar**: MSBuild no lo da; se cuentan los proyectos que termina, de los diez que necesita el Runtime.

### Perfilador, partidas y estabilidad (15A)
- **CPU** (`Core/Public/Profiler.h`): `FARO_PROFILE_SCOPE(EProfileTrack::X)` suma tiempo exclusivo a un sistema; lo de dentro se descuenta de lo de fuera, así que las filas suman el fotograma. Solo mide el hilo del juego y apagado apenas cuesta: lo enciende el panel.
- **GPU** (`Renderer/Public/GpuProfiler.h`): marcas de tiempo en un anillo de cinco fotogramas, leídas sin esperar. Preguntar y esperar pararía la GPU y falsearía lo que se mide.
- **Panel**: `Editor/Private/Profiling/ProfilerModel` es puro (filas, orden, tramos y frases) y está también en Tests.
- **`USaveGame`** (`Engine/Public/SaveGame/SaveGame.h`): un UObject reflejado por ranura, en JSON dentro de `/Partidas`. Se escribe aparte y se cambia al final. La clase la dice el archivo, así que solo se crea si deriva de la esperada. `UProjectSaveGame` es la de las plantillas; `FProjectGame` comprueba todo antes de tocar nada.
- **Dónde**: empaquetado, `%LOCALAPPDATA%/Faro/<juego>/Partidas`; sin empaquetar, `<proyecto>/Saved/Partidas`. La partida dentro del editor usa otra ranura.
- **Recolector durante la partida**: `FGarbageCollector::CollectPeriodically`, cada 30 segundos y antes de avanzar el mundo. Antes solo se recogía al cerrar, y lo destruido se acumulaba.
- **`Runtime.exe --sesion <segundos>`** (`Runtime/Private/AutoSession`) juega solo con `--proyecto` o `--plantilla <ThirdPerson, AudioGame…>`: teclas al azar, menú, guardar y cargar, tamaño, minimizar y pérdida de la tarjeta gráfica (`--perdidas <n>`). Compara el segundo cuarto de la sesión con el último. Sale con 0 si todo va bien, 2 si algo crece o Direct3D avisa, y 3 si el juego se cuelga. Los avisos solo se ven en Debug.
- **Identificadores al perder el dispositivo**: el controlador deja un evento por cada pareja de sombreadores usada en un dispositivo destruido. Pasa también en un programa mínimo sin el motor, y con WARP no; `--sesion` lo descuenta.
- **Un solo contexto de Direct2D por dispositivo** (`FUIRenderer`): al cambiar de tamaño solo se cambia la textura de destino. Crear un destino nuevo cada vez dejaba un identificador de Windows sin devolver; lo descubrió una sesión de casi diez minutos.

### Etapa 15B — Auditoría final
- **Reglas que se comprueban solas**: las de las órdenes, en `FCommandRegistry::FindAccessibilityProblems` (puro; lo aplica `--exportar-atajos` al registro real); las del árbol UIA, en `tools/auditar_uia.ps1`, con la API COM nativa, porque la de .NET no reconoce los controles comunes. Trabaja con una copia del programa: no toca las preferencias del usuario.
- **Dos contextos pueden usar el mismo atajo**: en su panel manda el del panel (`FindByChord`). Solo es un fallo dentro del mismo contexto.
- **Desplazamiento de los paneles**: `FEditorPanel::NeededHeight`, que fija cada `OnLayout`; la base pone la barra, la rueda y seguir al foco. Rendimiento conserva el suyo.
- **Subtítulos en UIA**: `FWidgetElementSource::SetOverlay`, un widget suelto que se lee pero no recibe el foco.
- **Volúmenes en el menú del juego**: `FOptionsMenu::FCallbacks::Mix` es opcional; sin él no hay página Sonido.

### Etapa 15C — Documentación y juego de ejemplo
- **Lo que se puede copiar del código se genera o se comprueba**: `tools/generar_docs.py` escribe `ATAJOS.md` (con `--exportar-atajos`) y el índice de `API.md` (con
  la primera frase de cada cabecera); las pruebas `Docs.*` miran que estén al día, que los enlaces existan y que los ejemplos de grafos y de C++ funcionen.
- **El ejemplo usa solo piezas del motor**, sin C++ ni grafos propios: el Runtime no los carga todavía y el juego tiene que poder empaquetarse.
- **Sin API de C**: lo único con enlace C es `FaroGameModuleInfo`. Las clases se comparten en C++ y exigen la misma configuración.
