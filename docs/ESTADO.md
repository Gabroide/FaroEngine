# Estado del proyecto

> Fuente de verdad entre sesiones. Claude lo actualiza al cerrar cada etapa. Máx. 150 líneas:
> si crece, resume las etapas antiguas en una línea cada una.

## Etapa actual
Ninguna en curso. Siguiente: **04B**.

## Etapas completadas
- **00–01C** — Solución y `Faro.props`; Core: tipos, registro, memoria, matemáticas, pruebas, cadenas, FText, JSON, reflexión, serialización, VFS.
- **02A–02B** — Plataforma: ventana PMv2, ajustes de accesibilidad en vivo, bucle, job system, UIA mínima, Raw Input, XInput, Input Mapping.
- **03A–03C** — Editor: ventana Win32, paneles en zonas, Comandos/atajos/paleta, anuncios con verbosidad e historial,
  Preferencias, F1 contextual, tabla de atajos exportada. Revisión a11y hecha.
- **04A** — Renderer I: dispositivo D3D11 (capa de depuración, WARP, pérdida de dispositivo), swap chain flip en
  ventana hija, búferes/texturas/samplers/render targets/estados, shaders con fxc (Custom Build) y recarga en
  caliente, escena de demostración (triángulo + cubo) en el viewport del editor y en el Runtime (franja GDI
  inferior). Pausa de animación propia. 118 pruebas pasan en las tres configs. Revisión a11y hecha (Alta y Medias).

## Archivos clave por módulo
- Raíz: `FaroEngine.sln`, `Faro.props` (reglas comunes, rutas `Binaries/` e `Intermediate/`), `.editorconfig`.
- Cada biblioteca: `Modulo/Modulo.vcxproj`, `Modulo/Public/ModuloModule.h`, `Modulo/Private/ModuloModule.cpp`.
- Core/Public: `FaroBuild.h`, `CoreTypes.h`, `Assert.h`, `Log.h`, `Memory.h`, `LinearAllocator.h`, `PoolAllocator.h`,
  `Math/*.h` (`FaroMath.h`), `Paths.h`, `String/{FaroString,Name,Text,TextLocalization}.h`, `Json/Json.h`,
  `Reflection/*.h`, `Containers/Array.h`, `Serialization/Serialization.h` (+`MemoryArchive.h`),
  `FileSystem/VirtualFileSystem.h`, `Delegate.h`, `Async/JobSystem.h`.
- Platform/Public: `Window.h`, `SystemSettings.h`, `PlatformTime.h`, `FrameTimer.h`, `PlatformLog.h`, `InputKeys.h`,
  `InputState.h`, `InputDevice.h`. Engine/Public: `EngineLoop.h`, `Input/InputMapping.h`.
- Renderer/Public: `RendererModule.h` (`LogRenderer`), `RenderDevice.h`, `GpuResources.h`, `SwapChain.h`,
  `ShaderLibrary.h`, `DemoScene.h`, `SceneViewport.h`. Shaders en `Content/Shaders/*.hlsl` → `Binaries/<p>/<c>/Shaders/
  <Nombre>_VS.cso` y `_PS.cso` (bloque `CustomBuild` en `Renderer.vcxproj`; copiarlo para añadir un shader).
- AccessibilityKit/Public: `AccessibleWindowRoot.h`, `AccessibleSplitter.h`, `AccessibleControls.h`, `Announcer.h`.
- Content: `Localization/es.json`, `en.json` (espacios `Plataforma`, `Editor`, `Accesibilidad`, `Renderer`, `Runtime`…).
- Editor/Private: `EditorMain.cpp` (bucle `PeekMessage` + `Tick` + `MsgWaitForMultipleObjectsEx`), `EditorContext.h`,
  `EditorMainWindow.h/.cpp` (`Tick`), `Layout/EditorLayout`, `Panels/EditorPanel` (virtual `Tick(dt)` → espera en ms),
  `Panels/{Viewport,Outliner,ContentBrowser,OutputLog}Panel.cpp` (Viewport tiene su FRenderDevice), `EditorCommandSetup.cpp`,
  `Commands/{EditorCommands,CommandPalette}`, `Dialogs/{TextViewer,Preferences}Dialog`, `Preferences/{EditorPreferences,EditorTheme}`.
  Config en `Saved/Config/{EditorLayout,EditorAccessibility}.json`. `Editor.exe --exportar-atajos <archivo.md>`.
- Runtime: `RuntimeMain.cpp` (ventana hija de escena + franja de estado GDI, F5 pausa), `InputDemo.h/.cpp`.
- Tests/Private: `TestsMain.cpp`, `TestFramework.h/.cpp`, `*Tests.cpp` (… `RendererTests` con WARP). Tests compila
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
  `FSceneViewport` (`Initialize`, `Resize`, `Tick`, `RenderFrame(estilo, vsync)`).
- Editor (privado): `FEditorLayout`, `FEditorPanel` (`Tick`), `FEditorContext` (`Announce`, `bViewportAnimationPaused`),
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
- Renderer (04A): recursos sin puntero al dispositivo (reciben `ID3D11Device*`); quien tenga GPU se suscribe a
  `OnDeviceLost/Restored`; `FShaderLibrary` guarda el bytecode y recrea en el sitio (punteros estables). Swap chain
  BGRA UNORM sin sRGB (colores del sistema exactos), flip-discard, 2 búferes, `DXGI_MWA_NO_ALT_ENTER`. Shaders con
  entradas fijas `VSMain/PSMain`, `vs_5_0/ps_5_0`, `/WX`. Recarga en caliente solo si `FARO_RELEASE == 0`, sondeo
  cada 0,5 s, conserva el programa anterior si falla. Fugas: `ReportLiveObjects` cuenta mensajes `Live …` de la
  capa de depuración salvo dispositivo y contexto. Viewport: superficie enfocable con marco GDI + ventana hija
  `HTTRANSPARENT` con la swap chain, metida el grosor del foco. Editor solo dibuja en bucle si anima; si no, espera
  mensajes (0,5 s si hay recarga de shaders). Fallo de recuperación: reintento cada 3 s. Alto contraste en el
  shader: solo primer plano/fondo del sistema, cuadros y bordes de cara como forma.

## Deuda técnica / pendientes
- El registro usa `std::string` internamente. `FARO_IMPLEMENT_*` en una `.lib` no se ejecuta si nadie usa ese `.obj`.
- Reflexión sin GC; structs/listas no son parámetro de funciones reflejadas. Serialización sin polimorfismo.
- `/Game` sin montar. `TArray` no pasa por `FMemory`. Ningún exe escribe archivo de registro.
- `FTransform` con escala no uniforme + rotación no es exacto. Asignadores y delegados no seguros entre hilos.
- Sin archivos `.vcxproj.filters`.
- Runtime: texto de la franja en GDI (hasta DirectWrite) y se recorta si la ventana es pequeña; F11/Alt+Intro, F2-F5
  no son Comandos; no usa `FAnnouncer`; textos anteriores a 04A y `Describe` aún no son `FText`. Sin prueba con lectores.
- Entrada: sin UI de remapeo (12D); nombres en `FString`; letras por VK; sin acordes; un jugador.
- Editor (03A–03C): órdenes futuras "no disponible"; sin paneles flotantes ni arrastrar pestañas; Content Browser
  lee del disco en el hilo de UI; idioma no cambia en vivo; solo contexto Global; paleta y visor sin `WM_DPICHANGED`;
  esquema oscuro parcial; preferencias sin desplazamiento a 200 % + texto grande; `WM_SETTINGCHANGE` no anuncia el
  alto contraste; señales sin límite de frecuencia.
- Renderer (04A): escena de demostración sin cámara (flechas del viewport sin uso, pero `DLGC_WANTARROWS`); sin
  mallas ni materiales; un dispositivo por viewport (no compartido); el editor no anima en bucles modales (menús,
  separadores); cambiar "reducir animaciones" no se anuncia; la ventana de imagen añade un elemento UIA con nombre;
  hueco del marco de foco solo se recalcula en `OnLayout`; franja del Runtime se mide cada fotograma (FPS).
  Sin MSAA ni sRGB. Pérdida de dispositivo probada solo simulada.
- Pendiente (03A–04A): prueba manual con NVDA/JAWS/Narrador, FastPass, alto contraste, solo ratón y DPI mixto;
  ver el giro con animaciones activadas (en el equipo de desarrollo están reducidas).
