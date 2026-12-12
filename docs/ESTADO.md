# Estado del proyecto

> Fuente de verdad entre sesiones. Claude lo actualiza al cerrar cada etapa. Máx. 150 líneas:
> si crece, resume las etapas antiguas en una línea cada una.

## Etapa actual
Ninguna en curso. Siguiente: **05B**.

## Etapas completadas
- **00–01C** — Solución y `Faro.props`; Core: tipos, registro, memoria, matemáticas, pruebas, cadenas, FText, JSON, reflexión, serialización, VFS.
- **02A–02B** — Plataforma: ventana PMv2, ajustes de accesibilidad en vivo, bucle, job system, UIA mínima, Raw Input, XInput, Input Mapping.
- **03A–03C** — Editor: ventana Win32, paneles en zonas, Comandos/atajos/paleta, anuncios con verbosidad e historial,
  Preferencias, F1 contextual, tabla de atajos exportada. Revisión a11y hecha.
- **04A–04C** — Renderer: D3D11, swap chain flip, shaders con recarga en caliente, glTF/OBJ, PBR, cámara en órbita,
  sol con sombras, cielo/niebla, vistas Alt+1..4, post-proceso (daltonismo, anti-parpadeo), alto contraste del
  viewport, 16 órdenes en Ver > Modos visuales, medida de rendimiento. Revisión a11y hecha.
- **05A** — Framework I: `UObject` con GC de marcado y barrido desde raíces, `TWeakObjectPtr`, `UWorld` con nivel
  persistente y subniveles, `AActor` (BeginPlay/Tick/EndPlay/Destroy, spawn diferido, grupos de tick), niveles en
  JSON. 156 pruebas pasan en las tres configs. Sin interfaz.

## Archivos clave por módulo
- Raíz: `FaroEngine.sln`, `Faro.props` (reglas comunes, rutas `Binaries/` e `Intermediate/`), `.editorconfig`.
- ThirdParty: `ThirdParty.vcxproj` (lib, sin avisos), `cgltf/cgltf.h`, `stb/stb_image.h`, `ThirdPartyImpl_*.c`.
- Cada biblioteca: `Modulo/Modulo.vcxproj`, `Modulo/Public/ModuloModule.h`, `Modulo/Private/ModuloModule.cpp`.
- Core/Public: `FaroBuild.h`, `CoreTypes.h`, `Assert.h`, `Log.h`, `Memory.h`, `LinearAllocator.h`, `PoolAllocator.h`,
  `Math/*.h` (`FaroMath.h`), `Paths.h`, `String/{FaroString,Name,Text,TextLocalization}.h`, `Json/Json.h`,
  `Reflection/*.h`, `Containers/Array.h`, `Serialization/Serialization.h` (+`MemoryArchive.h`),
  `FileSystem/VirtualFileSystem.h`, `Delegate.h`, `Async/JobSystem.h`.
- Engine/Public: `Object/{Object,GarbageCollector,WeakObjectPtr}.h`, `GameFramework/{Actor,Level,World}.h`
  (guardar/cargar en `Private/GameFramework/LevelSerialization.cpp`).
- Platform/Public: `Window.h`, `SystemSettings.h`, `PlatformTime.h`, `FrameTimer.h`, `PlatformLog.h`, `InputKeys.h`,
  `InputState.h`, `InputDevice.h`. Engine/Public: `EngineLoop.h`, `Input/InputMapping.h`.
- Renderer/Public: `RendererModule.h` (`LogRenderer`), `RenderDevice.h`, `GpuResources.h`, `SwapChain.h`,
  `ShaderLibrary.h`, `DemoScene.h`, `SceneViewport.h`, `TextureData.h`, `MeshData.h` (+`Private/MeshImport.cpp`),
  `Material.h`, `Camera.h`, `StaticMesh.h`, `MeshScene.h`, `Lighting.h`, `ShadowMap.h`, `ColorVision.h`,
  `PostProcess.h`. Shaders `Content/Shaders/{Basic,MeshPBR,ShadowDepth,Sky,PostProcess}.hlsl` →
  `Binaries/<p>/<c>/Shaders/<Nombre>_VS.cso`/`_PS.cso` (bloque `CustomBuild` en `Renderer.vcxproj`; copiarlo).
- Content/Meshes: `Muestra.gltf/.bin`, `Muestra_Torre.png` (generados por `tools/generar_muestra_gltf.py`).
- AccessibilityKit/Public: `AccessibleWindowRoot.h`, `AccessibleSplitter.h`, `AccessibleControls.h`, `Announcer.h`.
- Content: `Localization/es.json`, `en.json` (espacios `Plataforma`, `Editor`, `Accesibilidad`, `Renderer`, `Runtime`…).
- Editor/Private: `EditorMain.cpp` (bucle `PeekMessage` + `Tick` + `MsgWaitForMultipleObjectsEx`), `EditorContext.h`,
  `EditorMainWindow.h/.cpp` (`Tick`), `Layout/EditorLayout`, `Panels/EditorPanel` (virtual `Tick(dt)` → espera en ms),
  `Panels/{Viewport,Outliner,ContentBrowser,OutputLog}Panel.cpp` (Viewport tiene su FRenderDevice), `EditorCommandSetup.cpp`,
  `Commands/{EditorCommands,CommandPalette}`, `Dialogs/{TextViewer,Preferences}Dialog`, `Preferences/{EditorPreferences,EditorTheme}`.
  Config en `Saved/Config/{EditorLayout,EditorAccessibility}.json`. `Editor.exe --exportar-atajos <archivo.md>`.
- Runtime: `RuntimeMain.cpp` (ventana hija de escena + franja de estado GDI, F5 pausa), `InputDemo.h/.cpp`.
- Tests/Private: `TestsMain.cpp`, `TestFramework.h/.cpp`, `*Tests.cpp` (… `RendererTests`, `MeshTests`, `LightingTests` con WARP). Tests compila
  directamente `EditorLayout.cpp`, `EditorCommands.cpp`, `EditorPreferences.cpp` y `Announcer.cpp`.

## APIs públicas relevantes
- `FARO_DEBUG/DEVELOPMENT/RELEASE` (0/1), `FARO_CONFIG_NAME`. `int8`…`uint64`, `check`, `ensure`, `verify`.
- `FARO_DECLARE/DEFINE_LOG_CATEGORY`, `FARO_LOG(Cat, Nivel, Fmt, ...)`; sinks consola, archivo, memoria.
- `FMemory`, `FLinearAllocator`, `TPoolAllocator<T>`. Matemáticas en `Faro::` (`FVector*`, `FQuat`, `FMatrix44` filas
  y V·M, `FTransform`, `FColor` BGRA, `FLinearColor::ContrastRatio`). Pruebas `FARO_TEST/EXPECT/EXPECT_NEAR`.
- `FString`, `FName`, `FText` (`FARO_TEXT(Ns, Clave, Fuente)`), `FTextLocalization`, `FJsonValue`, `FPaths`.
- Reflexión `FARO_CLASS/STRUCT/PROPERTY/FUNCTION/ENUM`; `FJsonSerializer`, `FBinarySerializer`; `FVirtualFileSystem`.
- `TArray<T>` (= `std::vector`), `TMulticastDelegate<Args...>` (`Add`, `Remove`, `Broadcast`), `FJobSystem`.
- `FPlatformTime`, `FFrameTimer`, `FWindow` (`SetMessageHook`, `AddSystemMenuCommand`, eventos), `FSystemSettings`,
  `FEngineLoop` (`OnPreTick/OnFixedTick/OnTick/OnPostTick/OnRender`), `FKey`, `FInputDevice`, `FInputMapper`.
- AccessibilityKit: `FAccessibleWindowRoot` (`SetName/SetDescription/Announce/HandleMessage`), `FAccessibleSplitter`,
  `SetAccessibleName`, `SetAccessibleHelpText`, `SetContextHelp`, `Announce(FAnnounceRequest)`, `PlayCue`, `FAnnouncer`.
- Renderer (`Faro::Renderer`): `TComPtr<T>`; `FRenderDevice` (`Initialize(FRenderDeviceDesc{bDebugLayer, bUseWarp})`,
  `GetDevice/GetContext/GetFactory`, `HandleDeviceLost`, `SimulateDeviceLost`, `GetGeneration`, `FlushDebugMessages`,
  `ReportLiveObjects` → nº vivos o -1, `OnDeviceLost/OnDeviceRestored`); `FGpuBuffer` (`EBufferUsage`, `Update`),
  `FTexture2D`, `FSampler`, `FRenderTarget` (`Create`, `CreateFromTexture`, `Bind`, `Clear`, `ReadPixels`),
  `FPipelineState(FPipelineStateDesc)`; `FSwapChain` (`Create`, `Resize`, `Present` → `EPresentResult`);
  `FShaderLibrary` (`Initialize`, `Load(FShaderProgramDesc)`, `PollHotReload`, `OnShaderReloaded`), `FShaderProgram`;
  `FDemoScene` (`Tick(dt, bAnimate)`, `Render`, `MakeViewMatrix`, `MakePerspective`), `FSceneStyle`;
  `FSceneViewport` (`Initialize(…, MeshPath)`, `Resize`, `Tick`, `RenderFrame`, `GetMeshScene`, `IsShowingMesh`).
- Renderer 04B–04C: `FTextureData`, `FMeshData`/`ImportMesh`, `FMaterial`/`FMaterialInstance`, `FCamera`/`FOrbitCamera`,
  `FStaticMesh`, `FMeshScene` (`LoadMesh`, `SetViewPreset`, `GetLighting`), `FSceneLighting`/`PackLighting`,
  `FShadowMap`, `GetColorVisionMatrix`, `FPostProcess`, `EViewPreset`; `FSceneStyle` con las opciones visuales;
  `FSceneViewport` (`MeasureFrameMilliseconds`, `GetAverageFramesPerSecond`). Detalle en ARQUITECTURA.md.
- Engine 05A: `UObject` (`GetName/GetOuter/GetPathName/GetTypedOuter`, `IsA`, `AddToRoot`, `MarkPendingKill`,
  virtual `AddReferencedObjects`, `PostInitProperties`, `BeginDestroy`), `NewObject<T>`/`NewObject(UClass&)`,
  `Cast<T>`, `IsValid`; `FUObjectArray`, `FReferenceCollector`, `FGarbageCollector::Collect/DestroyAllObjects`,
  `TWeakObjectPtr<T>` (`Get`, `IsStale`); `UWorld` (`CreateWorld`, `DestroyWorld`, `BeginPlay`, `Tick`,
  `SpawnActor[Deferred]<T>`, `FinishSpawning`, `FindActor`, `CreateSubLevel`, `LoadSubLevel`, `UnloadSubLevel`,
  `SaveLevelToJson/File`, `LoadLevelFromJson`, `LoadPersistentLevel`), `ULevel`, `AActor`, `ETickGroup`,
  `EEndPlayReason`. Core: `UClass::CanConstruct/ConstructInstance`.
- Editor (privado): `FEditorLayout`, `FEditorPanel` (`Tick`), `FEditorContext` (`Announce`, `bViewportAnimationPaused`,
  `ViewportCamera(EViewportCameraAction)`, `HasViewportCamera`, `IsViewportOrthographic`, `IsViewportViewActive`,
  `Preferences`, `SavePreferences`, `RedrawViewport`, `DescribeViewportPerformance`),
  `FormatText`, `FKeyChord`, `FCommandInfo`, `FCommandRegistry`, `RunCommandPalette`, `ShowTextViewer`,
  `FEditorPreferences`, `Theme::` (`GetColor`, `ShouldReduceMotion`, `DrawFocusFrame`…), `RunPreferencesDialog`.

## Decisiones de diseño
- Toolset v145, SDK 10.0; bibliotecas estáticas, GUID fijos; `Faro.props` tras `Microsoft.Cpp.props`; solo
  `Public/` de dependencias declaradas. `/utf-8`, `/Zc:preprocessor`, `UNICODE`, avisos como errores también al enlazar.
- `Faro::<Modulo>` para funciones libres; checks en Debug/Development; memoria rastreada solo en Debug.
- Ejes X delante, Y derecha, Z arriba; cm; grados; matrices por filas. Registro en frases legibles en voz
  alta; UTF-8 (UTF-16 solo en la frontera Win32); idioma por defecto "es".
- Reflexión por `__COUNTER__` + sobrecargas `FaroMember(TMemberIndex<N>)`. Serialización: enums por nombre.
- Rutas virtuales UTF-8 que empiezan por el punto de montaje; se rechazan `..` y `:`.
- Job system: cola única con mutex. `FFrameTimer` puro; paso fijo 60 Hz. Pantalla completa sin bordes.
- Platform no depende de AccessibilityKit: la UIA entra por `FWindow::SetMessageHook`.
- Entrada: dispositivos en Platform, Input Mapping en Engine; Raw Input sin `RIDEV_NOLEGACY`.
- Editor: bucle `PreTranslateMessage` → `IsDialogMessageW` → despacho → `TrackFocus`; orden Z = orden de Tab;
  comandos con id Win32 41000 + índice; atajos JSON invariantes; anuncios: decisión pura (`FAnnouncer::Process`)
  separada de la salida UIA; alto contraste de Windows manda sobre el esquema; tema = estado de proceso (`Theme::`).
- Renderer (04A): recursos reciben `ID3D11Device*`; quien tiene GPU se suscribe a `OnDeviceLost/Restored`;
  `FShaderLibrary` recrea en el sitio. Swap chain BGRA UNORM sin sRGB, flip-discard, 2 búferes. Shaders `VSMain/
  PSMain`, `/WX`; recarga en caliente si `FARO_RELEASE == 0` (sondeo 0,5 s). Viewport: superficie enfocable con
  marco GDI + hija `HTTRANSPARENT` con la swap chain. Editor dibuja en bucle solo si anima; reintento cada 3 s.
- Renderer (04B): importadores a ejes/cm del motor (`X=Z, Y=-X, Z=Y`, ×100) invirtiendo el orden de triángulos y
  el signo de la bitangente. CPU (`Load`) separada de GPU (`CreateGpu`); `unique_ptr` para punteros estables.
  Contorno de alto contraste = casco invertido. Órbita: yaw 180 = delante; alto ortográfico = el de la perspectiva
  en el objetivo. Cámara en contexto "Viewport", anuncios con actividad `Faro.CamaraViewport`.
- Renderer (04C): escena → textura intermedia → `FPostProcess` → swap chain (directo si falta el shader). Sombra:
  esfera de 2 radios, sesgo por pendiente + desplazamiento por la normal; sombra y cielo opcionales. Sin cielo no
  hay suelo. Con alto contraste: sin luces/sombras/cielo/niebla ni corrección de daltonismo (sí simulación).
  Daltonismo: Machado 2009 + Fidaner (grises intactos). Anti-parpadeo: ≤ 1/0,7 s de cambio por canal, paso con
  dt ≤ 1/30 s, historial ping-pong; el viewport dibuja mientras `IsSettling`. Vistas Superior/Frontal/Lateral
  ortográficas y alineadas al mundo; la vista actual se deduce de la órbita. Modos visuales: enums reflejados en
  `FEditorPreferences` (categoría Viewport, mismo orden que el renderer), contexto global, guardado diferido 0,4 s.
- Framework (05A): UObject y GC en Engine (sin módulo CoreUObject). GC de marcado y barrido (ciclos; anula referencias
  a lo destruido); referencias declaradas en `AddReferencedObjects` (validadas en Debug). GC nunca durante el tick:
  instantánea por fotograma, bajas al final de cada grupo, descargas al final del fotograma. Carga de nivel todo o nada.

## Deuda técnica / pendientes
- El registro usa `std::string` internamente. `FARO_IMPLEMENT_*` en una `.lib` no se ejecuta si nadie usa ese `.obj`.
- Reflexión sin GC; structs/listas no son parámetro de funciones reflejadas. Serialización sin polimorfismo.
- `/Game` sin montar. `TArray` no pasa por `FMemory`. Ningún exe escribe archivo de registro.
- `FTransform` con escala no uniforme + rotación no es exacto. Asignadores y delegados no seguros entre hilos.
- Sin archivos `.vcxproj.filters`.
- Runtime: texto de la franja en GDI (hasta DirectWrite) y se recorta si la ventana es pequeña; F11/Alt+Intro, F2-F5
  no son Comandos; no usa `FAnnouncer`; textos anteriores a 04A y `Describe` aún no son `FText`. Sin prueba con lectores.
- Entrada: sin UI de remapeo (12D); nombres en `FString`; letras por VK; sin acordes; un jugador.
- Editor (03A–03C): órdenes futuras "no disponible"; sin paneles flotantes; Content Browser lee en el hilo de UI;
  idioma no cambia en vivo; paleta y visor sin `WM_DPICHANGED`; esquema oscuro parcial; señales sin límite.
- Renderer (04A): un dispositivo por viewport; no anima en bucles modales; "reducir animaciones" no se anuncia;
  ventana de imagen con elemento UIA propio; sin MSAA ni sRGB; pérdida de dispositivo probada solo simulada.
- Renderer (04B): sin sRGB (factores glTF lineales × texel sRGB sin convertir); sin
  Draco, skinning, morph targets ni texturas de cubo/matriz; cgltf abre búferes externos con `fopen` (rutas no ASCII
  fallan); OBJ: polígonos en abanico (solo convexos), recalcula todas las normales si falta alguna; carga en el hilo
  de UI; contorno de alto contraste no cubre mallas abiertas planas. Runtime sin control de cámara y texto de malla
  fijo. Bajas a11y: Esc no cancela el arrastre, arrastre sin escala DPI, plurales ("1 materiales", elevación negativa),
  sin aviso de tope de cámara, descripciones con "15/10 grados" fijos, atajos de una letra (P, I).
- Renderer (04C): una sola luz con sombra (sin cascadas); niebla nula en ortográfica; luces y cielo sin UI; Runtime
  sin menú visual. Bajas a11y: grupos excluyentes como casillas (no radio), +/− solo fila principal, anuncios
  compuestos por fragmentos, grosor anunciado en px lógicos, escena de respaldo ignora siluetas/grosor, opciones
  fuera del diálogo de preferencias, órdenes de cámara sin aviso si no hay malla.
- Framework (05A): referencias entre actores no se guardan en JSON; olvidar un puntero en `AddReferencedObjects`
  no se detecta fuera de Debug; GC sin incremental ni hilos; nombres únicos solo por nivel; clases buscadas por
  nombre solo si están registradas; sin componentes ni integración con editor/Runtime.
- Pendiente (03A–04C): prueba manual con NVDA/JAWS/Narrador, FastPass, alto contraste, solo ratón y DPI mixto;
  ver el giro con animaciones activadas (en el equipo de desarrollo están reducidas); 60 FPS con Ctrl+Mayús+R en GPU real.
