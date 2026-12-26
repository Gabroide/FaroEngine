# Estado del proyecto

> Fuente de verdad entre sesiones; se actualiza al cerrar cada etapa. Máx. 150 líneas (resumir las antiguas).

## Etapa actual
Ninguna en curso. Siguiente: **12D** (ver `docs/etapas/`).

## Etapas completadas
- **00–05C** — Solución, Core, Plataforma, editor Win32 (paneles, Comandos/atajos/paleta, anuncios, Preferencias), Renderer D3D11 y framework (UObject+GC, mundo, actores, GameMode). Revisión a11y.
- **06A–08B** — Viewport (ratón, teclado, UIA, descripciones), Detalles, deshacer con Historial (Ctrl+6), World Outliner, assets con GUID (Ctrl+Mayús+O/U/J), Content Browser y cocinado. Revisión a11y.
- **09A–09C** — Physics: formas, consultas, cuerpos rígidos, canales y eventos. **09C** — Personaje con cápsula (paredes, rampas, escalones, techos, empuje), sonar accesible (F8 en el Runtime) y colisiones visibles, descritas y editables en el editor (Ctrl+Mayús+X, Actores > Colisión). Revisión a11y.
- **10–11A** — **10** Audio: XAudio2 con voces virtuales, sonido 3D para auriculares, mezclador por grupos, streaming OGG, Sound Cues, componentes de sonido y baliza, preescucha y volúmenes en editor y Runtime. Revisión a11y. **11A** — Scripting C++: módulo de juego (DLL) generado por el editor en `Game/`, compilación con MSBuild en segundo plano, recarga en caliente que conserva actores e historial (Ctrl+Alt+F11) y errores recorribles en el Output Log (F8). Revisión a11y.
- **11B–11E** — Grafos visuales: modelo, compilador a bytecode, VM con esperas, depurador y clases de grafo; panel Grafo (Ctrl+7) con lienzo Direct2D, árbol accesible (Ctrl+T) y texto editable (Ctrl+Mayús+T, guía en `GRAFOS-TEXTO.md`), con una sola selección, comprobación, deshacer propio y prueba con depurador. Revisión a11y.
- **12A–12C** — **12A** UI de juego: once widgets con Direct2D/DirectWrite, foco con teclado, mando y ratón, y menú de pausa de prueba en el Runtime (Esc o Start). Revisión a11y. **12B** — Widgets en el árbol UIA, narrador integrado con SAPI (F6; Ctrl o LT lo callan) y `AnnounceToPlayer` para C++ y grafos. Revisión a11y. **12C** — Panel Interfaz (Ctrl+8): diseñador de menús con lienzo, árbol y Detalles sincronizados, solo con teclado o solo con ratón; comprobación (F7), eventos enlazados a grafos (Ctrl+Intro) y prueba en el lienzo (F5). Revisión a11y. 445 pruebas.

## Archivos clave por módulo
- Raíz: `FaroEngine.sln`, `Faro.props` (reglas comunes), `.editorconfig`. ThirdParty: `cgltf/`, `stb/`, `ThirdPartyImpl_*.c`.
- Core/Public: `FaroBuild.h`, `CoreTypes.h`, `Assert.h`, `Log.h`, `Memory.h`, `LinearAllocator.h`, `PoolAllocator.h`, `Math/*.h` (`FaroMath.h`), `Paths.h`, `String/{FaroString,Name,Text,TextLocalization}.h`, `Json/Json.h`,
  `Reflection/*.h`, `Containers/Array.h`, `Serialization/Serialization.h` (+`MemoryArchive.h`), `FileSystem/VirtualFileSystem.h`, `Delegate.h`, `Async/JobSystem.h`.
- Engine/Public: `Object/{Object,GarbageCollector,WeakObjectPtr}.h`, `GameFramework/{Actor,Level,World}.h` (guardar/cargar en `Private/GameFramework/LevelSerialization.cpp`), `GameFramework/WorldRenderScene.h`, `Components/{ActorComponent,SceneComponent,StaticMeshComponent,CameraComponent,LightComponent,SpringArmComponent}.h`
  (los cuatro últimos en `Private/Components/RenderComponents.cpp`), `Delegates/DynamicDelegate.h`, `TimerManager.h`, `GameplayTags/GameplayTags.h`, `GameFramework/{Pawn,Character,Controller,GameModeBase,GameStateBase,HUD}.h` (en `Private/GameFramework/{GameFramework,Pawn}.cpp`), `Components/CharacterMovementComponent.h`.
- Platform/Public: `Window.h`, `SystemSettings.h`, `PlatformTime.h`, `FrameTimer.h`, `PlatformLog.h`, `InputKeys.h`, `InputState.h`, `InputDevice.h`. Engine/Public: `EngineLoop.h`, `Input/InputMapping.h`.
- Renderer/Public: `RendererModule.h` (`LogRenderer`), `RenderDevice.h`, `GpuResources.h`, `SwapChain.h`, `ShaderLibrary.h`, `DemoScene.h`, `SceneViewport.h`, `TextureData.h`, `MeshData.h` (+`Private/MeshImport.cpp`), `Material.h`, `Camera.h`, `StaticMesh.h`, `MeshScene.h`, `Lighting.h`, `ShadowMap.h`, `ColorVision.h`,
  `PostProcess.h`. Shaders `Content/Shaders/{Basic,MeshPBR,ShadowDepth,Sky,PostProcess}.hlsl` → `Binaries/<p>/<c>/Shaders/<Nombre>_VS.cso`/`_PS.cso` (bloque `CustomBuild` en `Renderer.vcxproj`; copiarlo).
- Content/Meshes: `Muestra.gltf/.bin`, `Muestra_Torre.png` (generados por `tools/generar_muestra_gltf.py`). AccessibilityKit/Public: `AccessibleWindowRoot.h`, `AccessibleScene.h`, `Accessible{Splitter,Expander,Controls}.h`, `Announcer.h`.
- Content: `Localization/es.json`, `en.json` (espacios `Plataforma`, `Editor`, `Accesibilidad`, `Renderer`, `Runtime`…).
- Editor/Private/Viewport (06A–06C, puros, también en Tests): `ViewportView.h`, `Gizmo`, `EditorWorld`, `KeyboardEdit`, `SceneDescription`. AccessibilityKit `AccessibleScene.h`. Renderer: `OverlayRenderer.h` (`Overlay.hlsl`), `PickingPass.h` (`Picking.hlsl`).
- Editor/Private, puros, también en Tests: `Details` (07A: `DetailsModel`, `ColorText`; Engine/Public `PropertyUnits.h`), `Transactions` (07B: `ActorSnapshot`, `TransactionHistory`), `Outliner` (07C: `OutlinerModel`; panel en `Panels/OutlinerPanel.cpp`).
- Assets (08A): Core `Guid.h`; Audio `SoundData.h`; Engine/Public `Assets/{Asset,AssetPayloads,AssetRegistry,AssetImporter}.h`; Editor/Private `EditorAssets.cpp` (órdenes, vigilancia, anuncios), `Dialogs/ImportDialog`; Tests `AssetTests.cpp`.
- Content Browser (08B): Engine/Public `Assets/{AssetCooker,AssetMesh}.h`; Editor/Private `Content/{ContentModel,AssetThumbnail,ContentShell}` (el modelo, puro, también en Tests), `Panels/ContentBrowserPanel.cpp`, `Dialogs/NameDialog`; Tests `ContentTests.cpp`.
- Physics (09A): Public `{Aabb,CollisionShape,DynamicBvh,Collision,CollisionWorld}.h`; Private `Gjk`, `ConvexHull`, `PhysicsMath.h` (`double`); Tests `CollisionTests.cpp`.
- Physics (09B): Public `{PhysicsWorld,CollisionProfile}.h`; Private `ContactSolver`, `MassProperties`; Engine `Components/{PrimitiveComponent,ShapeComponents}.h`
  (en `Private/Components/PhysicsComponents.cpp`), `UWorld::SimulatePhysics`; Tests `PhysicsTests.cpp`, `PhysicsComponentTests.cpp`. 09C: Engine `Components/SonarComponent.h`; Editor `Viewport/CollisionView` (puro, también en Tests); Tests `{CharacterPhysics,Sonar,CollisionView}Tests.cpp`.
- Audio (10): Public `{AudioEngine,AudioMixer,AudioSpatial,SoundCue,SoundData,SoundReader}.h`, Private `BinauralEffect`; Engine `Components/AudioComponent.h`, `Assets/SoundLibrary.h`; Editor `EditorAudio.cpp`,
  `Sound/{SoundCueModel,SoundEdit}` (puros, también en Tests), `Dialogs/{ModalDialog,VolumeDialog,SoundCueDialog}`; Runtime `VolumeControl`; Tests `{Audio,AudioComponent,SoundEdit}Tests.cpp`.
- Scripting (11A): Public `{GameModule,GameModuleTemplate,GameModuleBuilder,GameModuleLoader,BuildOutput}.h`; Editor `EditorScripting.cpp`, `Scripting/GameReload` (puro, también en Tests); `tools/{exportar_simbolos.ps1,FaroExports.targets}`; Tests `ScriptingTests.cpp`.
- Grafos (11B): Scripting/Public/Graph `{GraphTypes,Graph,GraphProgram,GraphCompiler,GraphVM,GraphDebugger,GraphClass}.h`; textos en el espacio `Grafo`; Tests `GraphTests.cpp`.
- Grafos (11C): Scripting `Graph/GraphAsset.h`; Editor/Private `Graph/{GraphCanvas,GraphCatalog}` (puros, también en Tests), `Panels/GraphPanel.cpp` (dibujo y panel), `EditorGraph.cpp` (órdenes y menús), `Dialogs/GraphDialogs`; Tests `GraphCanvasTests.cpp`. (11D): `Graph/{GraphTree,GraphSession}`; Tests `GraphTreeTests.cpp`. (11E): Scripting `Graph/GraphText.h` (`Private/Graph/GraphText{Reader,Writer}.cpp`); la vista está en `GraphPanel.cpp`; Tests `GraphTextTests.cpp`.
- Editor/Private: `EditorMain.cpp` (bucle `PeekMessage` + `Tick` + `MsgWaitForMultipleObjectsEx`), `EditorContext.h`, `EditorMainWindow.h/.cpp` (`Tick`), `Layout/EditorLayout`, `Panels/EditorPanel` (virtual `Tick(dt)` → espera en ms),
  `Panels/{Viewport,Outliner,Details,ContentBrowser,OutputLog,History}Panel.cpp` (Viewport tiene su FRenderDevice), `EditorCommandSetup.cpp`, `Commands/{EditorCommands,CommandPalette}`, `Dialogs/{TextViewer,Preferences,FindActor,Transform,Color,AssetPicker}Dialog`, `Preferences/{EditorPreferences,EditorTheme}`.
  Config en `Saved/Config/{EditorLayout,EditorAccessibility}.json`. `Editor.exe --exportar-atajos <archivo.md>`.
- Runtime: `RuntimeMain.cpp` (ventana hija de escena + franja GDI, F5 pausa, F7 estado), `InputDemo.h/.cpp`, `GameDemo.h/.cpp`. UI (12A): Renderer/Public `UIRenderer.h`; Engine/Public `UI/{Widget,PanelWidgets,ControlWidgets,WidgetNavigation}.h`; Runtime `MenuDemo.h/.cpp`; Tests `WidgetTests.cpp`. (12B): AccessibilityKit/Public `{AccessibleElements,Narrator}.h` (voz en `Private/NarratorSapi.cpp`); Engine/Public `Accessibility/GameAnnouncer.h`; Runtime `{WidgetAccessibility,GameSpeech}` (el primero, también en Tests); Tests `{WidgetAccessibility,Narrator}Tests.cpp`. (12C): Engine `UI/WidgetAsset.h`; Scripting `Graph/WidgetGraphBinding.h`; Editor/Private `Widgets/WidgetDesigner` (puro, también en Tests), `Panels/WidgetPanel.cpp`, `EditorWidgets.cpp` (órdenes); el Editor compila también `WidgetAccessibility.cpp` del Runtime; Tests `{WidgetDesigner,WidgetGraph}Tests.cpp`.
- Tests/Private: `TestsMain.cpp`, `TestFramework.h/.cpp`, `*Tests.cpp` (… `RendererTests`, `MeshTests`, `LightingTests` con WARP). Tests compila directamente `EditorLayout.cpp`, `EditorCommands.cpp`, `EditorPreferences.cpp` y `Announcer.cpp`.

## APIs públicas relevantes
- `FARO_DEBUG/DEVELOPMENT/RELEASE` (0/1), `check`, `ensure`, `verify`, `FARO_LOG(Cat, Nivel, Fmt, ...)`; sinks consola, archivo, memoria.
- `FMemory`, `FLinearAllocator`, `TPoolAllocator<T>`. Matemáticas en `Faro::` (`FVector*`, `FQuat`, `FMatrix44` filas
  y V·M, `FTransform`, `FColor` BGRA, `FLinearColor::ContrastRatio`). Pruebas `FARO_TEST/EXPECT/EXPECT_NEAR`.
- `FString`, `FName`, `FText` (`FARO_TEXT(Ns, Clave, Fuente)`), `FTextLocalization`, `FJsonValue`, `FPaths`.
- Reflexión `FARO_CLASS/STRUCT/PROPERTY/FUNCTION/ENUM`; `FJsonSerializer`, `FBinarySerializer`; `FVirtualFileSystem`.
- `TArray<T>` (= `std::vector`), `TMulticastDelegate<Args...>`, `FJobSystem`, `FPlatformTime`, `FFrameTimer`, `FWindow`, `FSystemSettings`, `FEngineLoop`, `FKey`, `FInputDevice`, `FInputMapper`.
- AccessibilityKit: `FAccessibleWindowRoot` (`SetName/SetDescription/Announce/HandleMessage`), `FAccessibleSplitter`, `SetAccessibleName`, `SetAccessibleHelpText`, `SetContextHelp`, `Announce(FAnnounceRequest)`, `PlayCue`, `FAnnouncer`.
- Renderer (`Faro::Renderer`): `TComPtr<T>`, `FRenderDevice` (`OnDeviceLost/Restored`), `FGpuBuffer`, `FTexture2D`, `FSampler`,
  `FRenderTarget`, `FPipelineState`, `FSwapChain`, `FShaderLibrary`, `FDemoScene`, `FSceneViewport`, `FTextureData`, `FMeshData`/`ImportMesh`, `FMaterial[Instance]`, `FCamera`/`FOrbitCamera`, `FStaticMesh`,
  `FMeshScene`, `FSceneLighting`/`PackLighting`, `FShadowMap`, `FPostProcess`, `EViewPreset`, `FSceneStyle`. Ver ARQUITECTURA.md.
- Engine 05A–05C: `UObject`, `NewObject<T>`, `Cast<T>`, `IsValid`, `FGarbageCollector`, `TWeakObjectPtr<T>`; `UWorld` (`SpawnActor<T>`,
  `SaveLevelToJson`…), `ULevel`, `AActor`, componentes, `TDynamicDelegate`, `FTimerManager`, `FGameplayTag`; `AGameModeBase`,
  `APlayerController`, `AHUD`, `APawn`, `ACharacter`, `UCharacterMovementComponent`. Core: `TDelegate`, `FARO_ACCESSIBILITY`.
- 06A: `FOverlayRenderer`, `FPickingPass::Pick`, `FSceneViewport::SetOverlay/PickInstances`; `FViewportView`, `HitTestGizmo`, `FGizmoDrag`, `ApplyGizmoDelta`, `BuildGizmoGeometry`, `SnapValue`; `FEditorWorld`,
  `FEditorSelection`; contexto `ViewportEdit/CanViewportEdit/IsViewportEditChecked/IsViewportCapturingInput` (`EViewportEditAction`).
- Editor 06B–06C: funciones puras de `KeyboardEdit.h` y `SceneDescription.h`; `FAccessibleScene` + `ISceneItemSource`.
- Editor 07A: `FDetailsModel` (`SetActor`, `SetFromText/Bool/Choice/Color`, `StepNumber`, `ResetToDefault`, `Filter`), `RunColorDialog`,
  `RunAssetPickerDialog`, `FAccessibleExpander`, `FEditorPanel::HandleEscape/OnPaint`; contexto `GetSelectedActors/OnActorEdited/
  DetailsAction`. `UObject::PostEditChangeProperty` (tras escribir por reflexión), `FPropertyMeta::AssetExtensions`.
- Editor 07B: `FTransactionHistory` (`Begin/End/Cancel`, `Undo/Redo/GoTo`, `GetRevision`), `FScopedTransaction`, `MakeChangeLabel`,
  `FEditorPanel::OwnsTextUndo`, `FCommandInfo::{Subject,DisabledText}`, `ULevel::SortActors`; contexto `History/GoToHistory/
  CommitPendingEdits/bInputRepeat`. Todo cambio nuevo del nivel debe ir dentro de un `FScopedTransaction`.
- Editor 07C: `FOutlinerModel`, `FOutlinerRef`; `AActor::{ActorLabel,FolderPath,bHiddenInEditor,bLockedInEditor}`; `FPropertyMeta::HideInDetails`;
  `FEditorWorld::{GetVisibleActors,GetTopmost,GetFolders}`; contexto `World/SelectActors/OutlinerAction`.
- 08A: `FGuid`, `FormatText` (ahora en Core, `Text.h`), `FVirtualFileSystem::{MakeVirtual,GetMountPoints}`; `FAsset`, `Save/LoadAsset`,
  `Read/Write{Mesh,Material,Texture,Sound}Payload`, `FAssetRegistry` (`Scan`, `Find`, `GetDependencies`, `GetReferencers`),
  `FAssetImporter` (`Import`, `Reimport`), `FAssetSourceMonitor`, `Audio::FSoundData`; editor `NotifyWhenReady` (anuncio tras
  volver el foco), `Theme::{PaintDialogFocus,UpdateDialogFocus}` (marco de foco en diálogos).
- 08B: `FAssetRegistry::{MoveAsset,MoveFolder,DeleteAsset,DeleteFolder,GetFolders,FindByReference}`, `CookAssets`, `FCookedAssets`;
  `FMeshScene::{AddMesh,FindMesh}` y malla por elemento en `SetInstances`; `RunNameDialog`, `RunConfirmDialog`, `MoveToRecycleBin`; contexto
  `Assets/PlaceAsset/ContentAction/OnAssetsChanged`. `Editor.exe --cocinar <carpeta>`; `Runtime.exe --contenido <carpeta> [--malla /Game/X]`.
- 09A (`Faro::Physics`): `F{Sphere,Box,Capsule,ConvexHull,TriangleMesh}Shape::Create` (nullptr si no es válida), `FPose`, `Collide`, `Overlap`, `Raycast`,
  `Sweep`, `FContactManifold`; `FCollisionWorld` (`AddBody/RemoveBody/SetPose`, `ComputeContacts`, `Raycast/Sweep{Single,All}`, `OverlapAll`), `FCollisionFilter`.
- 09B: `FPhysicsWorld` (`AddBody`, `Simulate`, `SetKinematicTarget`, `AddForce/Impulse`, `GetHitEvents/OverlapEvents`), `EBodyType`, `ECollision{Channel,Response,Profile}`,
  `MakeFilter`, `MakeTraceFilter`; `UPrimitiveComponent` (`OnHit`, `OnBeginOverlap`, `OnEndOverlap`, `SetCollisionProfile/Response`), `U{Box,Sphere,Capsule}Component`, `UWorld::GetPhysicsWorld`.
- 09C: `FPhysicsWorld::SetShape`, `UPrimitiveComponent::BuildCollisionShape`; `ACharacter::GetCapsule`, `BodyRadius`; `UCharacterMovementComponent` (`MaxWalkableSlope`, `MaxStepHeight`, `PushForce`, `bUseGroundPlane`,
  `OnHitWall`, `OnStandUpBlocked`); `USonarComponent` (`Ping`, `Scan`, `DescribeHit/Scan`), `FSonarHit`, `ESonarObstacle`; editor `DescribeCollision`, `BuildCollisionOutline`, `Add/Remove/CopyCollision`.
- 10 (`Faro::Audio`): `FAudioEngine` (`Play`, `Update`), `FAudioMixSettings`, `EAudioGroup`, `FAttenuation`, `FSoundCue`; `UAudioComponent`, `UAudioBeaconComponent`, `FSoundLibrary`, `UWorld::UpdateAudioListener`; `FPropertyMeta::AssetTypes`;
  editor `FModalDialog`, `Add/Remove/Copy/DescribeAudio`, `PumpAudio`. `Runtime.exe --musica </Game/X>` (con `--contenido`).
- 11A (`Faro::Scripting`): `FARO_IMPLEMENT_GAME_MODULE`, `CreateGameModule`, `FindGameProject`, `FGameModuleBuilder`, `ParseBuildErrors`, `FGameModule`; Core `FARO_GAME_MODULE`, `FARO_DECLARE_ENGINE_LOG_CATEGORY`, `UStruct::GetIdentity`; editor `ReloadGameModule`,
  `FTransactionHistory::RecreateAround`; contexto `OnGameCodeUnloading/Reloaded`, `PlaceActorOfClass`, `ShowLogMessage`, `Get/SetPanelFocus`.
- 11B (`Faro::Scripting`): `FGraph` (`Add…`, `CanConnect`, `Connect`, `SetPinDefault`, `DescribeNode`), `CompileGraph` (mensajes con nodo y pin), `FGraphInstance` (`RunEvent`, `Get/SetVariable`, `OnRuntimeError`), `FGraphDebugger::Get()`,
  `UGraphClass::Compile`, `UGraphComponent`, `SpawnGraphActor[Deferred]`, `FindGraphClass`; Engine `UObject::{Match,Invoke}DynamicEvent`; `AActor` refleja `Get/SetActorLocation`, `Get/SetActorRotation` y `Destroy`.
- 11C: `FGraphDocument`, `Read/WriteGraphPayload`, `EAssetType::Graph`; `FGraphCanvas` (gestos → `FGraphGestureResult`, `StepNode/StepPin`, `GetCursor`, `ToggleCursor`, `Undo/Redo`), `MakeGraphCatalog`; contexto `GraphAction/CanGraphAction` (`EGraphAction`), `EditGraph`, `NewGraph`, `ConfirmCloseGraph`, `ShowPanel`; `ISceneItemSource::{CanSceneItemsHaveFocus,GetFocusedSceneItem}`. 11E: `WriteGraphText`, `ReadGraphText` (texto + grafo de partida), `FindNodeInText`; `FGraphCanvas::{ReplaceDocument,SetLock,IsLocked}`. 12A: `UWidget` (`Slot`, `AccessibleName/Description`, `GetAccessibleInfo`), `UPanelWidget::Add<T>`, `FWidgetNavigator` (`SetRoot`, `Update`, `DoAction`, `Layout`, `Paint`), `FWidgetTheme`, `FUIDrawList`, `FSceneViewport::SetUI`, `FInputDemo::SetUIInput`. 12B: `FAccessibleElements` (`Sync`, `AttachCanvas`) + `IElementTreeSource`, `FNarrator` (`SetMode`, `Say`, `Silence`, `SetPaused`), `ENarratorMode`, `IsScreenReaderRunning`, `EAnnouncePriority::Urgent`; `AnnounceToPlayer`, `SetGameAnnounceHandler`, `AActor::AnnounceToPlayer`; `FWidgetNavigator::{PerformOn,GetVisibleRect}`; Runtime `FGameSpeech`. 12C: `FWidgetAssetData`, `Read/WriteWidgetPayload`, `Read/WriteWidgetTree`, `EAssetType::Widget`, `GetWidgetAccessibilityProblem`; `GetWidgetEvents`, `ConnectWidgetEvents`, `CheckWidgetBindings`; `FWidgetDesigner`; `FDetailsModel::SetObject`, `FCommandInfo::DisabledReason`, `FWidgetElementSource::SetView`, `FUIRenderer::RenderToWindow`, `FPropertyMeta::Inline`; contexto `DesignAction/CanDesignAction` (`EDesignAction`), `EditWidget`, `NewWidget`, `ReadGraph/AddGraphEvent/ShowGraphEvent`.
- Editor (privado): `FEditorLayout`, `FEditorPanel` (`Tick`), `FEditorContext` (`Announce`, `bViewportAnimationPaused`,
  `ViewportCamera(EViewportCameraAction)`, `HasViewportCamera`, `IsViewportOrthographic`, `IsViewportViewActive`, `Preferences`, `SavePreferences`, `RedrawViewport`, `DescribeViewportPerformance`),
  `FKeyChord`, `FCommandInfo`, `FCommandRegistry`, `RunCommandPalette`, `ShowTextViewer`,
  `FEditorPreferences`, `Theme::` (`GetColor`, `ShouldReduceMotion`, `DrawFocusFrame`…), `RunPreferencesDialog`.

## Decisiones de diseño
- Toolset v145, SDK 10.0; bibliotecas estáticas, GUID fijos; `Faro.props` tras `Microsoft.Cpp.props`; solo `Public/` de dependencias declaradas. `/utf-8`, `/Zc:preprocessor`, `UNICODE`, avisos como errores también al enlazar.
- Ejes X delante, Y derecha, Z arriba; cm; grados; matrices por filas. UTF-8 (UTF-16 solo en la frontera Win32); idioma "es".
- Reflexión por `__COUNTER__` + sobrecargas `FaroMember(TMemberIndex<N>)`. Serialización: enums por nombre.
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
  teclas son de la vista; flechas = paso a la selección; Alt orbita; grupos en `FEditorWorld`; hijos UIA en orden del nivel, `UseComThreading`, caché 250 ms, eventos solo en `SyncAccessibility`; sonidos apagados de serie. Ver ARQUITECTURA.md.
- Detalles (07A): modelo puro (filas = objeto débil + ruta) y panel que solo crea controles nativos; se reutilizan si coincide
  la firma; la selección se consulta en `Tick`. Intro o salir aplica, Esc descarta; valor no válido no atrapa el foco.
- Transacciones (07B): instantánea binaria de los actores tocados, antes y después; identidad por nombre (deshacer un
  borrado crea otro objeto); orden, grupos y selección incluidos; repetición de tecla = un paso; 200 cambios en memoria.
- Outliner (07C): modelo puro + TreeView nativo con selección múltiple propia (TVIS_SELECTED) y estados escritos en el
  texto; nombre visible (`ActorLabel`) distinto de la identidad (`GetName`), sin repetir; al eliminar un padre los hijos
  quedan en la raíz sin moverse; enganches restaurados tras recrear; mover varios = solo los de arriba (`GetTopmost`).
- Assets (08A): git guarda el JSON y el binario se regenera (si difieren manda el texto más reciente); identidad por GUID y origen por
  archivo + pieza; todo en memoria antes de escribir; vigilancia por consulta cada 1,5 s; `/Game` provisional en `Content/Game`.
- Content Browser (08B): modelo puro + controles nativos; `MeshPath` = ruta virtual con `.fasset`; renombrar conserva el GUID, actualiza los
  actores fuera del historial y recuerda rutas antiguas en la sesión; eliminar va a la Papelera; colecciones por GUID en `Saved/Config`.
- Colisiones (09A): forma = núcleo + radio, escala al crearla; normal de A a B y separación negativa = penetración; malla = superficie de dos caras; barrido por avance conservador.
- Física (09B): subpasos con contactos blandos; reposo por islas; gana la respuesta menos restrictiva; se simula entre DuringPhysics y PostPhysics y los
  eventos salen al final; `OnHit` una vez por contacto; el cuerpo solo existe al jugar; los componentes de un mismo actor no chocan. Personaje (09C): cápsula cinemática que barre, no cuerpo dinámico; posición = pies; suelo plano activo de serie. Ver ARQUITECTURA.md.
- Audio (10): sonido pedido ≠ voz real (gana la prioridad); X3DAudio + retardo y filtros propios, sin HRTF; estéreo a mono si es 3D; Accesibilidad es un grupo aparte; volúmenes en su propio diálogo. Ver ARQUITECTURA.md.
- Scripting (11A): el ejecutable exporta el motor con un `.def` generado y la DLL enlaza contra él; tipos únicos por nombre decorado; recargar = fotografiar, destruir, cambiar la DLL y rehacer, con vuelta atrás. Todo tipo reflejado del motor necesita su `FARO_IMPLEMENT_*`; quien guarde clases o propiedades fuera del nivel las suelta en `OnGameCodeUnloading`.
- Grafos (11B): una clase de grafo no es un `UClass`: actor de la clase C++ padre + `UGraphComponent`; todo lo externo se guarda por nombre (sobrevive a la recarga); `Delay` no detiene lo que sigue; la pausa del depurador no bloquea el hilo y pone en cola los demás eventos. Ver ARQUITECTURA.md.
- Árbol y prueba (11D): filas puras sobre la selección del modelo; `FGraphSession` prueba en un mundo temporal; F10 solo se toma a Windows en pausa. Texto (11E): el asset guarda el grafo, no el texto; al leer se empareja con los nodos de antes (conserva Id, sitio y rupturas); con errores no se aplica nada y las otras vistas quedan de solo lectura; palabras clave siempre en español. Ver ARQUITECTURA.md.
- Lienzo (11C): modelo puro y panel que dibuja y anuncia; las órdenes actúan sobre la selección del modelo (la 11D las comparte); cursor ≠ selección, y el cursor es el foco UIA; historial del grafo aparte del del nivel; ninguna orden del grafo usa Insertar. Ver ARQUITECTURA.md. UI de juego (12A): modo retenido; los widgets producen una lista de dibujo y solo el navegador sabe de entrada; se dibuja antes del post-proceso; la raíz la mantiene viva su dueño (`AddToRoot`). Accesibilidad de juego (12B): `Sync` compara el árbol por fotograma en vez de avisar cada widget; el foco va al lector por UIA y al narrador por voz; toda la voz del Runtime pasa por `FGameSpeech`. Diseñador (12C): modelo puro con historial propio, y ratón y teclado acaban en las mismas funciones; Detalles edita el widget elegido hasta que se vuelve al nivel; la prueba usa una copia y el puente UIA del Runtime; enlaces por nombre. Ver ARQUITECTURA.md.

## Deuda técnica / pendientes
- El registro usa `std::string` internamente. `FARO_IMPLEMENT_*` en una `.lib` no se ejecuta si nadie usa ese `.obj`. Reflexión sin GC; structs/listas no son parámetro de funciones reflejadas. Serialización sin polimorfismo. `TArray` fuera de `FMemory`; ningún exe escribe registro; `FTransform` no uniforme inexacto; nada seguro entre hilos.
- Runtime: franja en GDI que se recorta; F2-F11 no son Comandos; sin `FAnnouncer`; textos antiguos sin `FText`.
- Entrada: sin UI de remapeo (12D); letras por VK; sin acordes. Editor (03A–03C): sin paneles flotantes; idioma no cambia en vivo; paleta/visor sin `WM_DPICHANGED`; esquema oscuro parcial. UI (12A–12C): el Runtime no carga interfaces diseñadas y un grafo no puede cambiar sus widgets (12C); sin guardar ajustes (tampoco los del narrador) ni cambiar sus teclas (12D); en el editor `AnnounceToPlayer` solo se oye al probar una interfaz; sin comprobar si el viewport del editor oculta sus actores a la búsqueda bajo el ratón, como pasaba en el Runtime antes de `AttachCanvas`. Bajas a11y en ACCESIBILIDAD.md.
- Renderer (04A–04C): un dispositivo por viewport; sin sRGB/MSAA/skinning; cgltf con `fopen`; carga en hilo de UI; una luz con sombra; luces y cielo sin UI. Bajas a11y: plurales, atajos de una letra, grupos excluyentes como casillas.
- Framework (05A–05C): referencias entre actores no se guardan; GC sin incremental; un jugador; el Runtime dibuja todo con la muestra; «mirar con ratón» no se guarda; mnemónicos en inglés.
- Viewport (06A–06C): sin malla propia se dibuja la muestra; nivel y grupos en memoria; Ctrl+T solo al principal; superficie por cajas. A11y: ver ACCESIBILIDAD.md.
- Detalles (07A–07C): listas solo por el final; sin crear luces; con bloqueados no dice cuál.
- Transacciones (07B): se pierden al cerrar. Esc choca entre «Quitar la selección» y «Volver al viewport» (aviso al arrancar). Outliner (07C): el JSON del nivel no guarda enganches entre actores ni carpetas vacías. Assets (08A): importa en el hilo de UI, sin progreso ni cancelar; no propone la carpeta del Content Browser; nombres repetidos llevan `_2`. Content Browser (08B): mover y eliminar no se deshacen; cocinar bloquea la ventana. A11y: ver ACCESIBILIDAD.md.
- Física (09A): malla contra malla sin profundidad; solo se barren convexas; envolvente O(n²). (09B): `UStaticMeshComponent` sin colisión propia; los barridos no corrigen las aristas internas; algo muy rápido puede cruzar una zona de
  detección sin activarla; un hijo no suma masa a su padre; sin resistencia a rodar; en Debug, 200 cuerpos no llegan a 60 FPS al caer.
- Personaje (09C): una plataforma móvil no lo arrastra en horizontal; con fosos hay que quitar `bUseGroundPlane`; la colisión añadida en el editor no se recrea al cargar el JSON del nivel; `Transaction` y `Outliner` fallan aislados (en la suite completa pasan), y `Physics.TwoHundredBodies…` mide tiempo real y puede fallar con el equipo cargado. Bajas a11y: medidas sin nombre de eje; `OnStandUpBlocked` no se repite.
- Audio (10): hueco de hasta un fotograma entre pasos de un cue; delante y detrás se parecen; un sonido no se coloca solo en el nivel, se añade a un actor. Bajas a11y: ver ACCESIBILIDAD.md.
- Scripting (11A): `Runtime.exe` no carga el módulo de juego; un solo módulo; compilar exige Visual Studio con C++; sin progreso; F8 no abre el archivo. Bajas a11y: ver ACCESIBILIDAD.md.
- Grafos (11B): los actores de grafo no se guardan con el nivel; sin nodos de operaciones, de conversión de objeto ni de propiedades de otro objeto; sin structs ni listas; una clase de grafo no hereda de otra; en pausa, quien muestre el depurador debe dejar de llamar a `UWorld::Tick`; sin probar la recarga en caliente con actores de grafo en el nivel; el Editor los crea pero no los coloca en el nivel, y el Runtime no los usa.
- Lienzo (11C): sin copiar ni duplicar nodos, ni valor inicial o cambio de nombre de variables, ni parámetros en eventos propios; los puntos de ruptura no se guardan (11D); al apagar Windows no pregunta por cambios sin guardar. Bajas a11y: ver ACCESIBILIDAD.md. Texto (11E): el valor inicial de las variables y los parámetros de los eventos propios sí se pueden escribir ahí; bajas a11y en ACCESIBILIDAD.md.
- Pendiente (03A–12C): prueba manual con NVDA/JAWS/Narrador, FastPass, alto contraste, solo ratón (el menú de 12A ya probado), mando real y DPI mixto;
  ver el giro con animaciones activadas (en el equipo de desarrollo están reducidas); 60 FPS con Ctrl+Mayús+R en GPU real.
