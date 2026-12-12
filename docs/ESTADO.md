# Estado del proyecto

> Fuente de verdad entre sesiones. Claude lo actualiza al cerrar cada etapa. Máx. 150 líneas:
> si crece, resume las etapas antiguas en una línea cada una.

## Etapa actual
Ninguna en curso. Siguiente: **06B**.

## Etapas completadas
- **00–01C** — Solución y `Faro.props`; Core: tipos, registro, memoria, matemáticas, pruebas, cadenas, FText, JSON, reflexión, serialización, VFS.
- **02A–02B** — Plataforma: ventana PMv2, ajustes de accesibilidad en vivo, bucle, job system, UIA mínima, Raw Input, XInput, Input Mapping.
- **03A–03C** — Editor: ventana Win32, paneles en zonas, Comandos/atajos/paleta, anuncios con verbosidad e historial,
  Preferencias, F1 contextual, tabla de atajos exportada. Revisión a11y hecha.
- **04A–04C** — Renderer: D3D11, swap chain flip, shaders con recarga en caliente, glTF/OBJ, PBR, cámara en órbita,
  sol con sombras, cielo/niebla, vistas Alt+1..4, post-proceso (daltonismo, anti-parpadeo), alto contraste del
  viewport, 16 órdenes en Ver > Modos visuales, medida de rendimiento. Revisión a11y hecha.
- **05A–05C** — Framework: `UObject` con GC, `UWorld`, `AActor`, niveles JSON, componentes, delegados, temporizadores,
  Gameplay Tags; GameMode, controladores, HUD, Pawn/Character; nivel en tercera persona en el Runtime. Revisión a11y.
- **06A** — Viewport I: mundo del editor, selección por búfer de IDs (clic, Ctrl+clic, recuadro), gizmos mover/rotar/
  escalar (local/mundo, rejilla), cámara con ratón (vuelo, órbita, desplazar), todo como Comandos. Revisión a11y. 192 pruebas.

## Archivos clave por módulo
- Raíz: `FaroEngine.sln`, `Faro.props` (reglas comunes, rutas `Binaries/` e `Intermediate/`), `.editorconfig`.
- ThirdParty: `ThirdParty.vcxproj` (lib, sin avisos), `cgltf/cgltf.h`, `stb/stb_image.h`, `ThirdPartyImpl_*.c`.
- Cada biblioteca: `Modulo/Modulo.vcxproj`, `Modulo/Public/ModuloModule.h`, `Modulo/Private/ModuloModule.cpp`.
- Core/Public: `FaroBuild.h`, `CoreTypes.h`, `Assert.h`, `Log.h`, `Memory.h`, `LinearAllocator.h`, `PoolAllocator.h`,
  `Math/*.h` (`FaroMath.h`), `Paths.h`, `String/{FaroString,Name,Text,TextLocalization}.h`, `Json/Json.h`,
  `Reflection/*.h`, `Containers/Array.h`, `Serialization/Serialization.h` (+`MemoryArchive.h`),
  `FileSystem/VirtualFileSystem.h`, `Delegate.h`, `Async/JobSystem.h`.
- Engine/Public: `Object/{Object,GarbageCollector,WeakObjectPtr}.h`, `GameFramework/{Actor,Level,World}.h`
  (guardar/cargar en `Private/GameFramework/LevelSerialization.cpp`), `GameFramework/WorldRenderScene.h`,
  `Components/{ActorComponent,SceneComponent,StaticMeshComponent,CameraComponent,LightComponent,SpringArmComponent}.h`
  (los cuatro últimos en `Private/Components/RenderComponents.cpp`), `Delegates/DynamicDelegate.h`, `TimerManager.h`,
  `GameplayTags/GameplayTags.h`, `GameFramework/{Pawn,Character,Controller,GameModeBase,GameStateBase,HUD}.h`
  (en `Private/GameFramework/{GameFramework,Pawn}.cpp`), `Components/CharacterMovementComponent.h`.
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
- Editor/Private/Viewport (06A, puros, también en Tests): `ViewportView.h`, `Gizmo.h/.cpp`, `EditorWorld.h/.cpp`.
  Renderer: `OverlayRenderer.h` (`Overlay.hlsl`), `PickingPass.h` (`Picking.hlsl`).
- Editor/Private: `EditorMain.cpp` (bucle `PeekMessage` + `Tick` + `MsgWaitForMultipleObjectsEx`), `EditorContext.h`,
  `EditorMainWindow.h/.cpp` (`Tick`), `Layout/EditorLayout`, `Panels/EditorPanel` (virtual `Tick(dt)` → espera en ms),
  `Panels/{Viewport,Outliner,ContentBrowser,OutputLog}Panel.cpp` (Viewport tiene su FRenderDevice), `EditorCommandSetup.cpp`,
  `Commands/{EditorCommands,CommandPalette}`, `Dialogs/{TextViewer,Preferences}Dialog`, `Preferences/{EditorPreferences,EditorTheme}`.
  Config en `Saved/Config/{EditorLayout,EditorAccessibility}.json`. `Editor.exe --exportar-atajos <archivo.md>`.
- Runtime: `RuntimeMain.cpp` (ventana hija de escena + franja GDI, F5 pausa, F7 estado), `InputDemo.h/.cpp`, `GameDemo.h/.cpp`.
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
- Renderer (`Faro::Renderer`): `TComPtr<T>`, `FRenderDevice` (pérdida simulada, `OnDeviceLost/Restored`), `FGpuBuffer`,
  `FTexture2D`, `FSampler`, `FRenderTarget`, `FPipelineState`, `FSwapChain`, `FShaderLibrary` (recarga en caliente),
  `FDemoScene`, `FSceneViewport`. Detalle en ARQUITECTURA.md.
- Renderer 04B–04C: `FTextureData`, `FMeshData`/`ImportMesh`, `FMaterial[Instance]`, `FCamera`/`FOrbitCamera`, `FStaticMesh`,
  `FMeshScene`, `FSceneLighting`/`PackLighting`, `FShadowMap`, `FPostProcess`, `EViewPreset`, `FSceneStyle`. Ver ARQUITECTURA.md.
- Engine 05A: `UObject` (`IsA`, `AddToRoot`, `MarkPendingKill`, `AddReferencedObjects`), `NewObject<T>`, `Cast<T>`,
  `IsValid`, `FGarbageCollector::Collect`, `TWeakObjectPtr<T>`; `UWorld` (`CreateWorld/DestroyWorld`, `BeginPlay`, `Tick`,
  `SpawnActor[Deferred]<T>`, `FinishSpawning`, subniveles, `SaveLevelToJson/File`, `LoadLevelFromJson`), `ULevel`, `AActor`.
- Engine 05B: `UActorComponent`, `USceneComponent` (`SetRelative*/SetWorld*`, `AttachToComponent`, `GetSocketTransform`),
  `AActor::CreateDefaultSubobject<T>/AddComponent/SetRootComponent/FindComponentByClass`; `GatherWorldRenderScene`;
  `USpringArmComponent::SetReduceMotion`; `TDynamicDelegate`; `FTimerManager` (`UWorld::GetTimerManager`); `FGameplayTag`.
  Core: `TDelegate<R(Args...)>`, `TMulticastDelegate::AddRaw/RemoveAll`, `FARO_ACCESSIBILITY`, `UStruct::GetDescription`.
- Engine 05C: `UWorld::SetGameModeClass/GetAuthGameMode/GetGameState/GetFirstPlayerController`; `AGameModeBase` (clases
  `const UClass*`, `StartPlay`, `Login`, `RestartPlayer`, `FindPlayerStart`), `APlayerStart`, `AGameStateBase`, `APlayerState`,
  `AController` (`Possess/UnPossess`, `Get/SetControlRotation`, `AddYaw/PitchInput`), `APlayerController` (`SetInputMapper`,
  `SetInputEnabled`, `CenterView`, `GetViewCamera`, `bMouseLookEnabled`), `AHUD::BuildLines`, `APawn` (`AddMovementInput`,
  `ConsumeMovementInputVector`), `ACharacter` (`Jump`, `Crouch/UnCrouch`), `UCharacterMovementComponent` (eventos
  `OnJumped/OnLanded/OnCrouchChanged/OnHitBoundary`), `AActor::IsTransient`. Renderer: `FMeshScene::SetExternalView/SetInstances`.
- Renderer 06A: `FOverlayRenderer`/`FOverlayBatch`/`FOverlayVertex`, `FPickingPass::Pick`/`FPickRect`,
  `FSceneViewport::SetOverlay/PickInstances/HasPicking`, `FMeshScene::SetInstancesOnly/SetShadowFocus`.
- Editor 06A: `FViewportView` (`Project`, `ScreenRay`, `WorldPerPixel`), `HitTestGizmo`, `FGizmoDrag`, `ApplyGizmoDelta`,
  `BuildGizmoGeometry`, `AddThickLine/AddBoxOutline/AddScreenRectangle`, `SnapValue`; `FEditorWorld`, `FEditorSelection`;
  contexto `ViewportEdit/CanViewportEdit/IsViewportEditChecked/IsViewportCapturingInput` (`EViewportEditAction`).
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
- Renderer (04A–04C): recursos reciben `ID3D11Device*` y se suscriben a pérdida de dispositivo; swap chain BGRA UNORM
  flip-discard sin sRGB; shaders `/WX` con recarga si `FARO_RELEASE == 0`; viewport = superficie enfocable + hija
  `HTTRANSPARENT`. Importadores a ejes/cm del motor; CPU (`Load`) separada de GPU. Escena → textura → post-proceso.
  Alto contraste anula luces/sombras/cielo/niebla. Daltonismo Machado/Fidaner; anti-parpadeo ≤ 1/0,7 s. Vistas
  ortográficas alineadas al mundo. Modos visuales reflejados en `FEditorPreferences`. Detalle en ARQUITECTURA.md.
- Framework (05A–05C): UObject y GC de marcado y barrido en Engine (nunca durante el tick; referencias en
  `AddReferencedObjects`); transformación mundial propagada en el acto; temporizadores deterministas; etiquetas por `FName`;
  GameMode opcional, lo que crea es transitorio; controlador consulta acciones por nombre; orden PrePhysics →
  DuringPhysics → PostPhysics. Detalle en ARQUITECTURA.md.
- Viewport (06A): mundo del editor sin jugar; selección = búfer de IDs solo al hacer clic; gizmo calculado desde el
  inicio del arrastre, en píxeles de pantalla, escala siempre local; superposición CPU → `FOverlayRenderer` antes del
  post-proceso; durante un gesto las teclas son de la vista (sin atajos, Esc cancela). Letras X/Y/Z en las asas.

## Deuda técnica / pendientes
- El registro usa `std::string` internamente. `FARO_IMPLEMENT_*` en una `.lib` no se ejecuta si nadie usa ese `.obj`.
- Reflexión sin GC; structs/listas no son parámetro de funciones reflejadas. Serialización sin polimorfismo.
- `/Game` sin montar. `TArray` no pasa por `FMemory`. Ningún exe escribe registro. Sin `.vcxproj.filters`.
- `FTransform` con escala no uniforme + rotación no es exacto. Asignadores y delegados no seguros entre hilos.
- Runtime: texto de la franja en GDI (hasta DirectWrite) y se recorta si la ventana es pequeña; F11/Alt+Intro, F2-F7
  no son Comandos; no usa `FAnnouncer`; textos anteriores a 04A y `Describe` aún no son `FText`. Sin prueba con lectores.
- Entrada: sin UI de remapeo (12D); nombres en `FString`; letras por VK; sin acordes; un jugador.
- Editor (03A–03C): órdenes futuras "no disponible"; sin paneles flotantes; Content Browser lee en el hilo de UI;
  idioma no cambia en vivo; paleta y visor sin `WM_DPICHANGED`; esquema oscuro parcial; señales sin límite.
- Renderer (04A): un dispositivo por viewport; no anima en bucles modales; "reducir animaciones" no se anuncia;
  ventana de imagen con elemento UIA propio; sin MSAA ni sRGB; pérdida de dispositivo probada solo simulada.
- Renderer (04B–04C): sin sRGB, Draco, skinning ni morph; cgltf con `fopen` (rutas no ASCII fallan); OBJ convexos;
  carga en hilo de UI; una sola luz con sombra; niebla nula en ortográfica; luces y cielo sin UI. Bajas a11y: Esc no
  cancela arrastre, plurales, atajos de una letra, grupos excluyentes como casillas, anuncios por fragmentos.
- Framework (05A–05B): referencias entre actores y enganche entre componentes no se guardan en JSON; GC sin incremental
  ni hilos (punteros olvidados solo se detectan en Debug); brazo sin colisión; un solo sol; `Relative*` a mano exige
  `UpdateComponentToWorld`; etiquetas de JSON sin traducir.
- Framework (05C): movimiento sin colisión ni física (09); suelo plano; un jugador local, sin red; el Runtime dibuja
  todas las mallas con la muestra; ratón no capturado, «mirar con ratón» no se guarda; solo ratón no retrocede.
  Bajas a11y: altura de cámara salta al agacharse; sin mallas vuelve la plataforma giratoria; mnemónicos en inglés.
- Viewport (06A): todas las mallas son la muestra; sin deshacer (borrar varios pide confirmación); nivel solo en
  memoria (sin abrir/guardar); Outliner y Detalles sin sincronizar; teclado no transforma ni vuela (06B); el gesto solo
  se cancela con Esc; Mover/Rotar/Escalar como casillas; un cursor para todas las asas; rejilla fija (10 cm, 15°, 0,25).
- Pendiente (03A–06A): prueba manual con NVDA/JAWS/Narrador, FastPass, alto contraste, solo ratón y DPI mixto;
  ver el giro con animaciones activadas (en el equipo de desarrollo están reducidas); 60 FPS con Ctrl+Mayús+R en GPU real.
