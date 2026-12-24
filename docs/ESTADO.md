# Estado del proyecto

> Fuente de verdad entre sesiones; se actualiza al cerrar cada etapa. Máx. 150 líneas (resumir las antiguas).

## Etapa actual
Ninguna en curso. Siguiente: **08A**.

## Etapas completadas
- **00–02B** — Solución, Core (tipos, memoria, matemáticas, cadenas, JSON, reflexión, VFS) y Plataforma (ventana, bucle, jobs, entrada).
- **03A–03C** — Editor Win32: paneles, Comandos/atajos/paleta, anuncios, Preferencias, F1 contextual. Revisión a11y.
- **04A–04C** — Renderer D3D11: shaders en caliente, glTF/OBJ, PBR, sombras, cielo, vistas, post-proceso accesible. Revisión a11y.
- **05A–05C** — Framework: UObject+GC, mundo, actores, componentes, delegados, GameMode/Pawn/Character. Revisión a11y.
- **06A–06C** — Viewport: selección por IDs, gizmos, edición por teclado, actores UIA, descripciones habladas, sonidos. Revisión a11y.
- **07A–07B** — Detalles por reflexión; deshacer/rehacer de todo cambio y panel Historial (Ctrl+6). Revisión a11y.
- **07C** — World Outliner: jerarquía, carpetas, renombrar (F2), ocultar (Ctrl+H), bloquear (Ctrl+L), cortar/pegar y
  arrastrar para reparentar, selección múltiple sincronizada con el viewport; Detalles edita varios actores
  («Valores múltiples»). Todo deshacible. Revisión a11y. 233 pruebas.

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
- AccessibilityKit/Public: `AccessibleWindowRoot.h`, `AccessibleScene.h`, `Accessible{Splitter,Expander,Controls}.h`, `Announcer.h`.
- Content: `Localization/es.json`, `en.json` (espacios `Plataforma`, `Editor`, `Accesibilidad`, `Renderer`, `Runtime`…).
- Editor/Private/Viewport (06A–06C, puros, también en Tests): `ViewportView.h`, `Gizmo`, `EditorWorld`, `KeyboardEdit`,
  `SceneDescription`. AccessibilityKit `AccessibleScene.h`; Audio `AudioCues.h` (XAudio2, provisional hasta 10).
  Renderer: `OverlayRenderer.h` (`Overlay.hlsl`), `PickingPass.h` (`Picking.hlsl`).
- Editor/Private/Details (07A, puros, también en Tests): `DetailsModel`, `ColorText`. Engine/Public `PropertyUnits.h`.
- Editor/Private/Transactions (07B, puros, también en Tests): `ActorSnapshot`, `TransactionHistory`.
  Editor/Private/Outliner (07C, puro, también en Tests): `OutlinerModel`; panel en `Panels/OutlinerPanel.cpp`.
- Editor/Private: `EditorMain.cpp` (bucle `PeekMessage` + `Tick` + `MsgWaitForMultipleObjectsEx`), `EditorContext.h`,
  `EditorMainWindow.h/.cpp` (`Tick`), `Layout/EditorLayout`, `Panels/EditorPanel` (virtual `Tick(dt)` → espera en ms),
  `Panels/{Viewport,Outliner,Details,ContentBrowser,OutputLog,History}Panel.cpp` (Viewport tiene su FRenderDevice), `EditorCommandSetup.cpp`,
  `Commands/{EditorCommands,CommandPalette}`, `Dialogs/{TextViewer,Preferences,FindActor,Transform,Color,AssetPicker}Dialog`, `Preferences/{EditorPreferences,EditorTheme}`.
  Config en `Saved/Config/{EditorLayout,EditorAccessibility}.json`. `Editor.exe --exportar-atajos <archivo.md>`.
- Runtime: `RuntimeMain.cpp` (ventana hija de escena + franja GDI, F5 pausa, F7 estado), `InputDemo.h/.cpp`, `GameDemo.h/.cpp`.
- Tests/Private: `TestsMain.cpp`, `TestFramework.h/.cpp`, `*Tests.cpp` (… `RendererTests`, `MeshTests`, `LightingTests` con WARP). Tests compila
  directamente `EditorLayout.cpp`, `EditorCommands.cpp`, `EditorPreferences.cpp` y `Announcer.cpp`.

## APIs públicas relevantes
- `FARO_DEBUG/DEVELOPMENT/RELEASE` (0/1), `check`, `ensure`, `verify`, `FARO_LOG(Cat, Nivel, Fmt, ...)`; sinks consola, archivo, memoria.
- `FMemory`, `FLinearAllocator`, `TPoolAllocator<T>`. Matemáticas en `Faro::` (`FVector*`, `FQuat`, `FMatrix44` filas
  y V·M, `FTransform`, `FColor` BGRA, `FLinearColor::ContrastRatio`). Pruebas `FARO_TEST/EXPECT/EXPECT_NEAR`.
- `FString`, `FName`, `FText` (`FARO_TEXT(Ns, Clave, Fuente)`), `FTextLocalization`, `FJsonValue`, `FPaths`.
- Reflexión `FARO_CLASS/STRUCT/PROPERTY/FUNCTION/ENUM`; `FJsonSerializer`, `FBinarySerializer`; `FVirtualFileSystem`.
- `TArray<T>` (= `std::vector`), `TMulticastDelegate<Args...>`, `FJobSystem`, `FPlatformTime`, `FFrameTimer`, `FWindow`, `FSystemSettings`, `FEngineLoop`, `FKey`, `FInputDevice`, `FInputMapper`.
- AccessibilityKit: `FAccessibleWindowRoot` (`SetName/SetDescription/Announce/HandleMessage`), `FAccessibleSplitter`,
  `SetAccessibleName`, `SetAccessibleHelpText`, `SetContextHelp`, `Announce(FAnnounceRequest)`, `PlayCue`, `FAnnouncer`.
- Renderer (`Faro::Renderer`): `TComPtr<T>`, `FRenderDevice` (`OnDeviceLost/Restored`), `FGpuBuffer`, `FTexture2D`, `FSampler`,
  `FRenderTarget`, `FPipelineState`, `FSwapChain`, `FShaderLibrary`, `FDemoScene`, `FSceneViewport`, `FTextureData`, `FMeshData`/`ImportMesh`, `FMaterial[Instance]`, `FCamera`/`FOrbitCamera`, `FStaticMesh`,
  `FMeshScene`, `FSceneLighting`/`PackLighting`, `FShadowMap`, `FPostProcess`, `EViewPreset`, `FSceneStyle`. Ver ARQUITECTURA.md.
- Engine 05A: `UObject` (`IsA`, `AddToRoot`, `MarkPendingKill`, `AddReferencedObjects`), `NewObject<T>`, `Cast<T>`,
  `IsValid`, `FGarbageCollector::Collect`, `TWeakObjectPtr<T>`; `UWorld` (`CreateWorld/DestroyWorld`, `BeginPlay`, `Tick`,
  `SpawnActor[Deferred]<T>`, `FinishSpawning`, subniveles, `SaveLevelToJson/File`, `LoadLevelFromJson`), `ULevel`, `AActor`.
- Engine 05B: `UActorComponent`, `USceneComponent` (`SetRelative*/SetWorld*`, `AttachToComponent`, `GetSocketTransform`),
  `AActor::CreateDefaultSubobject<T>/AddComponent/SetRootComponent/FindComponentByClass`; `GatherWorldRenderScene`;
  `USpringArmComponent::SetReduceMotion`; `TDynamicDelegate`; `FTimerManager` (`UWorld::GetTimerManager`); `FGameplayTag`.
  Core: `TDelegate<R(Args...)>`, `TMulticastDelegate::AddRaw/RemoveAll`, `FARO_ACCESSIBILITY`, `UStruct::GetDescription`.
- Engine 05C: `UWorld::SetGameModeClass/GetAuthGameMode/GetFirstPlayerController`; `AGameModeBase`, `APlayerStart`, `AGameStateBase`,
  `APlayerState`, `AController` (`Possess`), `APlayerController` (`SetInputMapper`), `AHUD::BuildLines`, `APawn` (`AddMovementInput`),
  `ACharacter` (`Jump`, `Crouch`), `UCharacterMovementComponent` (eventos), `AActor::IsTransient`; `FMeshScene::SetInstances`.
- 06A: `FOverlayRenderer`, `FPickingPass::Pick`, `FSceneViewport::SetOverlay/PickInstances`; `FViewportView`, `HitTestGizmo`, `FGizmoDrag`, `ApplyGizmoDelta`, `BuildGizmoGeometry`, `SnapValue`; `FEditorWorld`,
  `FEditorSelection`; contexto `ViewportEdit/CanViewportEdit/IsViewportEditChecked/IsViewportCapturingInput` (`EViewportEditAction`).
- Editor 06B: `SortForTraversal/StepTraversal`, `FilterActorsByName`, `FNudgeSteps/ApplyNudge`, `FWorldBox`, `ComputeFloor/
  SurfaceOffset`, `TryParse/FormatEditorNumber`, `Describe*To`; `FEditorWorld::Duplicate/Group/UngroupActors`, `ExpandToGroups`.
- Editor 06C: `FAccessibleScene` + `ISceneItemSource`; `FSceneCamera`, `FSceneActorInfo`, `Describe{Offset,Distance,Scene,
  SelectionDetails,OverlapChange}`, `BoxesOverlap`, `ComputeSpatialCue`; `Audio::FAudioCues`; prefs `bViewport*Sound`.
- Editor 07A: `FDetailsModel` (`SetActor`, `SetFromText/Bool/Choice/Color`, `StepNumber`, `ResetToDefault`, `Filter`), `RunColorDialog`,
  `RunAssetPickerDialog`, `FAccessibleExpander`, `FEditorPanel::HandleEscape/OnPaint`; contexto `GetSelectedActors/OnActorEdited/
  DetailsAction`. `UObject::PostEditChangeProperty` (tras escribir por reflexión), `FPropertyMeta::AssetExtensions`.
- Editor 07B: `FTransactionHistory` (`Begin/End/Cancel`, `Undo/Redo/GoTo`, `GetRevision`), `FScopedTransaction`, `MakeChangeLabel`,
  `FEditorPanel::OwnsTextUndo`, `FCommandInfo::{Subject,DisabledText}`, `ULevel::SortActors`; contexto `History/GoToHistory/
  CommitPendingEdits/bInputRepeat`. Todo cambio nuevo del nivel debe ir dentro de un `FScopedTransaction`.
- Editor 07C: `FOutlinerModel` (`Build`, `Rename`, `CreateFolder`, `Move`, `WhyCannotMove`, `Delete`, `SetHidden/SetLocked`,
  `WhyLocked`), `FOutlinerRef`; `AActor::{ActorLabel,FolderPath,bHiddenInEditor,bLockedInEditor}`, `GetActorLabel`,
  `IsHiddenInEditor`, `GetAttachParentActor/GetAttachedActors/IsAttachedToActor`; `FPropertyMeta::HideInDetails`;
  `FEditorWorld::{GetVisibleActors,GetTopmost,GetFolders}`; `FDetailsModel::{SetActors,IsMixed,IsLocked}`; contexto
  `World/SelectActors/OutlinerAction/CanOutlinerAction/IsOutlinerChecked`.
- Editor (privado): `FEditorLayout`, `FEditorPanel` (`Tick`), `FEditorContext` (`Announce`, `bViewportAnimationPaused`,
  `ViewportCamera(EViewportCameraAction)`, `HasViewportCamera`, `IsViewportOrthographic`, `IsViewportViewActive`,
  `Preferences`, `SavePreferences`, `RedrawViewport`, `DescribeViewportPerformance`),
  `FormatText`, `FKeyChord`, `FCommandInfo`, `FCommandRegistry`, `RunCommandPalette`, `ShowTextViewer`,
  `FEditorPreferences`, `Theme::` (`GetColor`, `ShouldReduceMotion`, `DrawFocusFrame`…), `RunPreferencesDialog`.

## Decisiones de diseño
- Toolset v145, SDK 10.0; bibliotecas estáticas, GUID fijos; `Faro.props` tras `Microsoft.Cpp.props`; solo
  `Public/` de dependencias declaradas. `/utf-8`, `/Zc:preprocessor`, `UNICODE`, avisos como errores también al enlazar.
- Checks en Debug/Development; memoria rastreada solo en Debug. Ejes X delante, Y derecha, Z arriba; cm; grados; matrices por filas. UTF-8 (UTF-16 solo en la frontera Win32); idioma "es".
- Reflexión por `__COUNTER__` + sobrecargas `FaroMember(TMemberIndex<N>)`. Serialización: enums por nombre.
- Rutas virtuales UTF-8 que empiezan por el punto de montaje; se rechazan `..` y `:`.
- Job system: cola única con mutex; paso fijo 60 Hz. Platform no depende de AccessibilityKit (`FWindow::SetMessageHook`). Entrada: dispositivos en Platform, Input Mapping en Engine; Raw Input sin `RIDEV_NOLEGACY`.
- Editor: bucle `PreTranslateMessage` → `IsDialogMessageW` → despacho → `TrackFocus`; orden Z = orden de Tab;
  comandos con id Win32 41000 + índice; atajos JSON invariantes; anuncios: decisión pura (`FAnnouncer::Process`)
  separada de la salida UIA; alto contraste de Windows manda sobre el esquema; tema = estado de proceso (`Theme::`).
- Renderer (04A–04C): recursos reciben `ID3D11Device*` y se suscriben a pérdida de dispositivo; swap chain BGRA UNORM
  flip-discard sin sRGB; shaders `/WX` con recarga si `FARO_RELEASE == 0`; viewport = superficie enfocable + hija
  `HTTRANSPARENT`. Importadores a ejes/cm del motor; CPU (`Load`) separada de GPU. Escena → textura → post-proceso.
  Alto contraste anula luces/sombras/cielo/niebla. Daltonismo Machado/Fidaner; anti-parpadeo ≤ 1/0,7 s. Vistas
  ortográficas alineadas al mundo. Modos visuales reflejados en `FEditorPreferences`. Detalle en ARQUITECTURA.md.
- Framework (05A–05C): GC de marcado y barrido fuera del tick (`AddReferencedObjects`); transformación propagada en el acto;
  temporizadores deterministas; GameMode opcional y transitorio; grupos de tick Pre/During/PostPhysics. Ver ARQUITECTURA.md.
- Viewport (06A–06C): selección por búfer de IDs; gizmo en píxeles; superposición antes del post-proceso; en un gesto las
  teclas son de la vista; flechas = paso a la selección; Alt orbita; grupos en `FEditorWorld`; hijos UIA en orden del nivel,
  `UseComThreading`, caché 250 ms, eventos solo en `SyncAccessibility`; sonidos apagados de serie. Ver ARQUITECTURA.md.
- Detalles (07A): modelo puro (filas = objeto débil + ruta) y panel que solo crea controles nativos; se reutilizan si coincide
  la firma; la selección se consulta en `Tick`. Intro o salir aplica, Esc descarta; valor no válido no atrapa el foco.
- Transacciones (07B): instantánea binaria de los actores tocados, antes y después; identidad por nombre (deshacer un
  borrado crea otro objeto); orden, grupos y selección incluidos; repetición de tecla = un paso; 200 cambios en memoria.
- Outliner (07C): modelo puro + TreeView nativo con selección múltiple propia (TVIS_SELECTED) y estados escritos en el
  texto; nombre visible (`ActorLabel`) distinto de la identidad (`GetName`), sin repetir; al eliminar un padre los hijos
  quedan en la raíz sin moverse; enganches restaurados tras recrear; mover varios = solo los de arriba (`GetTopmost`).

## Deuda técnica / pendientes
- El registro usa `std::string` internamente. `FARO_IMPLEMENT_*` en una `.lib` no se ejecuta si nadie usa ese `.obj`.
- Reflexión sin GC; structs/listas no son parámetro de funciones reflejadas. Serialización sin polimorfismo.
- `/Game` sin montar; `TArray` fuera de `FMemory`; ningún exe escribe registro; `FTransform` no uniforme inexacto; nada seguro entre hilos.
- Runtime: franja en GDI que se recorta; F2-F11 no son Comandos; sin `FAnnouncer`; textos antiguos sin `FText`.
- Entrada: sin UI de remapeo (12D); letras por VK; sin acordes. Editor (03A–03C): sin paneles flotantes; idioma no cambia en vivo; paleta/visor sin `WM_DPICHANGED`; esquema oscuro parcial.
- Renderer (04A–04C): un dispositivo por viewport; sin sRGB/MSAA/skinning; cgltf con `fopen`; carga en hilo de UI; una luz con
  sombra; luces y cielo sin UI. Bajas a11y: plurales, atajos de una letra, grupos excluyentes como casillas.
- Framework (05A–05C): referencias entre actores no se guardan; GC sin incremental; sin colisión ni física (09); un jugador;
  el Runtime dibuja todo con la muestra; «mirar con ratón» no se guarda; mnemónicos en inglés.
- Viewport (06A–06C): mallas = la muestra; nivel y grupos en memoria; modos como casillas; un cursor; rejilla fija; Ctrl+T
  solo al principal; superficie por cajas; audio sin recuperación; plurales fijos; ayuda con atajos escritos a mano.
- Detalles (07A–07C): la malla elegida no se dibuja; listas solo por el final; sin crear luces; con bloqueados no dice cuál.
- Transacciones (07B): se pierden al cerrar; nombres no cambian de idioma en vivo. Esc choca entre «Quitar la selección» y
  «Volver al viewport» (aviso al arrancar, anterior a 07B).
- Outliner (07C): el JSON del nivel no guarda enganches entre actores ni carpetas vacías; elegir en el árbol no arrastra al
  grupo; sin Mayús+Re Pág/Av Pág; el destino del arrastre solo en la barra de estado.
- Pendiente (03A–07C): prueba manual con NVDA/JAWS/Narrador, FastPass, alto contraste, solo ratón y DPI mixto;
  ver el giro con animaciones activadas (en el equipo de desarrollo están reducidas); 60 FPS con Ctrl+Mayús+R en GPU real.
