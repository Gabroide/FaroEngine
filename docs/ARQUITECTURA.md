# Arquitectura

```
Core ← Platform ← Renderer, Audio, Physics ← Engine ← Scripting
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
- **Textos con formato**: `Faro::Editor::FormatText(FText, args…)` usa `std::vformat` sobre la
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
  `GetFont`) y copia la fuente, porque el editor la recrea al aplicar.
- **Ayuda contextual**: `AccessibilityKit::SetContextHelp/GetContextHelp` guarda texto por HWND sin exponerlo
  como descripción UIA (no se lee en cada foco); `SetAccessibleHelpText` también lo registra. F1 sube por los
  padres del foco y añade panel y atajos vigentes.
- **Lista de atajos generada**: `FCommandRegistry::DescribeShortcuts(PlainText | Markdown)`; el editor la
  exporta con `--exportar-atajos <archivo>` para `docs/ACCESIBILIDAD.md`. `FShortcutSettings::Version` = 2 con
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
