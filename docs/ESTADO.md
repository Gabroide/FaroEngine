# Estado del proyecto

> Fuente de verdad entre sesiones. Claude lo actualiza al cerrar cada etapa. Máx. 150 líneas:
> si crece, resume las etapas antiguas en una línea cada una.

## Etapa actual
Ninguna en curso. Siguiente: **03C**.

## Etapas completadas
- **00** — Solución (11 proyectos), `Faro.props`, convenciones y documentación base.
- **01A** — Core I: tipos, aserciones, registro, memoria, matemáticas y framework de pruebas.
- **01B** — Core II: FString, FName, FText (JSON es/en), lector JSON y reflexión sin generador.
- **01C** — Core III: TArray reflejado, serialización JSON y binaria versionada, VFS.
- **02A** — Plataforma I: ventana Win32 PMv2, preferencias de accesibilidad en vivo, bucle, job system, UIA mínima.
- **02B** — Plataforma II: Raw Input, XInput, Input Mapping con contextos, remapeo y opciones accesibles.
- **03A** — Editor I: ventana Win32 con menú, barra de herramientas y de estado; 5 paneles en zonas con
  pestañas (Viewport, World Outliner, Detalles, Content Browser, Output Log); separadores accesibles
  (UIA RangeValue); F6, Ctrl+Tab, Alt+Mayús+flechas; distribución guardada en JSON. 89 pruebas pasan
  en las tres configuraciones. Revisión a11y hecha; pendiente prueba manual con lectores y FastPass.
- **03B** — Editor II: registro central de Comandos (menús, barra, atajos, paleta y ayuda F1 salen de él),
  atajos en `Saved/Config/EditorShortcuts.json` con conflictos detectados y anunciados, paleta
  Ctrl+Mayús+P con búsqueda difusa, Ctrl+1..5, Esc al viewport, Mayús+F10/Aplicación, visor de texto F1.
  100 pruebas pasan en las tres configuraciones. Revisión a11y hecha (Medias corregidas).

## Archivos clave por módulo
- Raíz: `FaroEngine.sln`, `Faro.props` (reglas comunes, rutas `Binaries/` e `Intermediate/`), `.editorconfig`.
- Cada biblioteca: `Modulo/Modulo.vcxproj`, `Modulo/Public/ModuloModule.h`, `Modulo/Private/ModuloModule.cpp`.
- Core/Public: `FaroBuild.h`, `CoreTypes.h`, `Assert.h`, `Log.h`, `Memory.h`, `LinearAllocator.h`, `PoolAllocator.h`,
  `Math/*.h` (`FaroMath.h`), `Paths.h`, `String/{FaroString,Name,Text,TextLocalization}.h`, `Json/Json.h`,
  `Reflection/*.h` (`Reflection.h`; macros en `ReflectionMacros.h`), `Containers/Array.h`,
  `Serialization/Serialization.h` (+`MemoryArchive.h`), `FileSystem/VirtualFileSystem.h`, `Delegate.h`,
  `Async/JobSystem.h`. Core/Private refleja la misma estructura (`Utf.h/.cpp` internos).
- Platform/Public: `Window.h`, `SystemSettings.h`, `PlatformTime.h`, `FrameTimer.h`, `PlatformLog.h` (`LogPlatform`),
  `InputKeys.h` (`FKey`, `EKeys`), `InputState.h`, `InputDevice.h`.
- Engine/Public: `EngineLoop.h`, `Input/InputMapping.h` (`LogInput`).
- AccessibilityKit/Public: `AccessibleWindowRoot.h`, `AccessibleSplitter.h`, `AccessibleControls.h`.
- Content: `Content/Localization/es.json`, `en.json` (espacios `Plataforma`, `Editor`, `Accesibilidad`…).
- Editor/Private: `EditorMain.cpp` (bucle; define `LogEditor`), `EditorContext.h` (`FEditorContext`,
  `FormatText`), `EditorMainWindow.h/.cpp`, `Layout/EditorLayout.h/.cpp` (modelo puro), `Panels/EditorPanel.h/.cpp`
  (base + fábrica), `Panels/{Viewport,Outliner(+Details),ContentBrowser,OutputLog}Panel.cpp`, `Editor.manifest`.
  Distribución en `Saved/Config/EditorLayout.json` junto al exe. `EditorCommandSetup.cpp` (registro de
  órdenes y menús, F1, paleta), `Commands/EditorCommands.h/.cpp` (lógica pura), `Commands/CommandPalette`,
  `Dialogs/TextViewerDialog`.
- Runtime: `RuntimeMain.cpp` (ventana + bucle + panel GDI provisional), `Runtime.manifest`, `InputDemo.h/.cpp`
  (ajustes en `Saved/Config/Input.json`).
- Tests/Private: `TestsMain.cpp` (`--quiet`, `--leak`, filtro), `TestFramework.h/.cpp`, `*Tests.cpp` (Math, Memory,
  Log, String, Text, Reflection, Serialization, JobSystem, Time, Input, EditorLayout, EditorCommands). Tests
  enlaza Core, Platform y Engine, y compila `EditorLayout.cpp` y `Commands/EditorCommands.cpp` directamente.

## APIs públicas relevantes
- `FARO_DEBUG` / `FARO_DEVELOPMENT` / `FARO_RELEASE` (siempre definidas, 0 o 1) y `FARO_CONFIG_NAME`.
- Tipos globales `int8`…`uint64`, `UTF8CHAR`, `FORCEINLINE`. `check`, `checkf`, `verify`, `ensure`, `ensuref`.
- `FARO_DECLARE/DEFINE_LOG_CATEGORY`, `FARO_LOG(Cat, Nivel, Fmt, ...)`; `ELogVerbosity` (Fatal…Verbose).
  `FLog::AddSink/RemoveSink/FlushAll/FormatForReading`; sinks `FConsoleLogSink`, `FFileLogSink`,
  `FMemoryLogSink` (`GetRecords`, `GetRevision`, `Clear`).
- `FMemory` + `FARO_MALLOC/NEW/DELETE`; `FLinearAllocator`, `TPoolAllocator<T>`.
- Matemáticas en `Faro::`: `FMath`, `FVector2/3/4`, `FRotator`, `FQuat`, `FMatrix44`, `FTransform`,
  `FColor` (BGRA, sRGB), `FLinearColor` (`ContrastRatio` WCAG).
- Pruebas: `FARO_TEST(Grupo, Nombre)`, `FARO_EXPECT`, `FARO_EXPECT_NEAR(a, b[, tol])`.
- `FString` (`Len` en bytes, `CharCount`, `ToWide/FromWide`, `Printf`, `Find`, `Contains`, `Split`, `ToLower`),
  `INDEX_NONE`. `FName`. `FText::FromKey/AsCultureInvariant`, `FARO_TEXT(Ns, Clave, Fuente)`.
  `FTextLocalization` (`SetCurrentCulture`, `LoadCulturesFromDirectory`, `GetRevision`). `FJsonValue`.
  `FPaths::GetExecutableDir/FindEngineContentDir`.
- Reflexión: `FARO_CLASS`, `FARO_STRUCT`, `FARO_PROPERTY(Cat, Tipo, Nombre, .Meta...)`, `FARO_FUNCTION`,
  `FARO_ENUM(T, Base, ...)`, `FARO_IMPLEMENT_*`. `UStruct`/`UClass`, `UEnum`, `StaticEnum<T>()`, `FProperty`,
  `FFunction::Invoke`, `FPropertyMeta`, `FValue`, `EReflectionResult`, `FObjectRef`, `FReflectionRegistry`.
- `TArray<T>` (= `std::vector`); propiedades Array (`GetInner`, `GetArrayNum/ResizeArray/GetArrayElementPtr`).
- `FJsonSerializer::ToString/FromString<T>`, `StructToJson/JsonToStruct`. `FBinarySerializer::Save/Load`.
  `FMemoryWriter/FMemoryReader`. Errores como frases con la ruta (`Items[1].Count`).
- `FVirtualFileSystem::Get()` (monta /Engine): `Mount/IsMounted/Resolve/Exists/Read*/Write*`.
- `TMulticastDelegate<Args...>` (`Add` → `FDelegateHandle`, `Remove`, `Broadcast`, `Clear`).
- `FJobSystem` (`Get`, `Schedule(F, {requisitos})`, `Wait`, `WaitAll`, `ParallelFor`).
- `FPlatformTime`, `FFrameTimer` (`BeginFrame`, `ConsumeFixedStep`, `GetFixedAlpha`, `GetTimeToWait`).
- `FWindow` (`Create`, `PumpMessages`, `SetFullscreen`, `GetDpiScale`, `SetTitle`, `SetMessageHook`, `OnMessage`,
  `AddSystemMenuCommand`; eventos `OnResized/OnDpiChanged/OnFullscreenChanged/OnPaint/OnClosed`).
- `FSystemSettings::Get()` (`IsHighContrast`, `ShouldReduceMotion`, `GetTextScale`, `Refresh`, `Describe`, `OnChanged`).
- `FEngineLoop` (`RunFrame/Run/RequestExit`, eventos `OnPreTick/OnFixedTick/OnTick/OnPostTick/OnRender`).
- `FKey`, `EKeys::*`, `FInputState`, `FInputDevice` (`Attach`, `Poll`, `EndFrame`, eventos de mando y foco).
- `FInputMapper` (`AddAction`, `AddContext`, `Update`, `Remap`, `ResetRemaps`, `Save/LoadSettings`),
  `FInputAction`, `FInputMappingContext::Map`, `FInputModifiers`, `EInputTrigger`, `FInputUserSettings`.
- `AccessibilityKit::FAccessibleWindowRoot` (`SetName`, `SetDescription`, `Announce(texto, prioridad, actividad)`,
  `HandleMessage`). `FAccessibleSplitter` (`Create(FSplitterDesc)`, `SetName`, `SetHelpText`, `SetInverted`,
  `SetSteps`, `SetRange(min, max, valor)`, `OnValueRequested`). `SetAccessibleName(hwnd, nombre)`,
  `SetAccessibleHelpText(hwnd, texto[, hijo])`, `ClearAccessibleProperties`, `ShutdownAccessibleControls`.
- Editor (privado): `FEditorLayout` (reflejado; `MakeDefault`, `Sanitize`, `MovePanel`, `SetPanelVisible`,
  `SelectPanel`, `ComputeGeometry`, `ResizeZone`), `EDockZone`, `EEditorPanelId`, `ESplitterId`,
  `FEditorPanel` (`OnCreate/OnLayout/OnMessage/GetDescription`, `CreateChild`, `CreateLabel`),
  `CreateEditorPanel`, `FEditorContext`, `FormatText(FText, args…)`. Comandos: `FKeyChord` (`Parse`,
  `ToDisplayString`, `ToConfigString`), `IsReservedChord`, `FCommandInfo` (Id, Label, Description,
  DefaultChord, Context, bAllowRepeat, bTextInputPassThrough, bNativeChord, Execute, CanExecute, IsChecked),
  `FCommandRegistry` (`Register`, menús `AddMenu/AddMenuCommand/AddSubmenu`, `FindByChord`, `Execute`,
  `FindConflicts`, `ApplySettings` → `FShortcutReport`, `MakeSettings`, `Search`, `GetDisplayPath`,
  `GetTooltip`), `FuzzyMatchScore`, `RunCommandPalette`, `ShowTextViewer`.

## Decisiones de diseño
- Toolset v145 (VS 2026), Windows SDK 10.0. 8 módulos como bibliotecas estáticas; GUID fijos (`F4A7000N-…`).
- `Faro.props` en PropertySheets tras `Microsoft.Cpp.props`; `PlatformToolset`, `ConfigurationType` y
  `CharacterSet` en cada `.vcxproj`. Rutas de cabeceras: solo los `Public/` de dependencias declaradas.
- `/utf-8`, `/Zc:preprocessor`, `UNICODE`, `WIN32_LEAN_AND_MEAN`, `NOMINMAX`; cabeceras `<...>` externas;
  avisos como errores también en enlazador y bibliotecario.
- Namespace `Faro::<Modulo>` para funciones libres; tipos de Core en `Faro::`; tipos enteros globales.
- Checks en Debug y Development; seguimiento de memoria solo en Debug.
- Ejes X delante, Y derecha, Z arriba; cm; grados; matrices por filas con vectores fila.
- Registro como frases en español legibles en voz alta. Texto UTF-8; UTF-16 solo en la frontera Win32.
  Idioma por defecto "es".
- Reflexión por `__COUNTER__` + sobrecargas `FaroMember(TMemberIndex<N>)` (ver `ARQUITECTURA.md`).
- Serialización: enums por nombre; binario con campos etiquetados; ausentes conservan valor.
- Rutas virtuales UTF-8 que empiezan por el punto de montaje; se rechazan `..` y `:`.
- Job system en Core: cola única con mutex; `Wait` ayuda a vaciar la cola.
- `FFrameTimer` lógica pura; paso fijo 60 Hz, tope 8 pasos, delta máx. 0,25 s. Pantalla completa sin bordes.
- Platform no depende de AccessibilityKit: la UIA entra por `FWindow::SetMessageHook`.
- Entrada: dispositivos en Platform, Input Mapping en Engine; Raw Input sin `RIDEV_NOLEGACY`; repetición
  propia; zona muerta por asignación; remapeos por (contexto, acción, ranura).
- Editor: Win32 propio (no `FWindow`), bucle `PreTranslateMessage` → `IsDialogMessageW` → despacho →
  `TrackFocus`. Pestañas y paneles hermanos (sin ventana por zona); orden Z = orden de Tab visual.
  Los cambios de distribución mueven el foco al destino antes de ocultar el origen. Controles comunes
  nombrados con anotación dinámica + etiqueta visible previa. Separador propio con RangeValue; ratón,
  teclado y UIA comparten límites (`OnValueRequested` → `SetRange`). Fuente = `lfMessageFont` a los PPP
  del monitor × tamaño de texto de Windows. Output Log sondea `FMemoryLogSink` cada 250 ms.
- Comandos (03B): id Win32 = 41000 + índice; estado de menú en `WM_INITMENUPOPUP` y de barra en
  `TrackFocus`. Atajos en JSON invariante ("Ctrl+Shift+P"), en pantalla localizados. Conflicto con el
  archivo: pierde el atajo el comando que cambió el usuario. Alt+letra, Tab, flechas, F10 reservados;
  Alt+F4 y Mayús+F10 nativos (se muestran, no se interceptan). Diálogos modales propios con bucle
  `IsDialogMessage` y dueño desactivado.

## Deuda técnica / pendientes
- El registro sigue usando `std::string` internamente (acepta `FString`/`FName`/`FText` en el formato).
- `FARO_IMPLEMENT_*` dentro de una `.lib` no se ejecuta si nadie referencia ese `.obj`.
- Reflexión: sin GC; structs y listas no pueden ser parámetro/retorno de funciones reflejadas.
- Serialización: sin polimorfismo ni referencias a objetos; `TArray<bool>` no reflejable; errores en `FString`.
- `/Game` aún no lo monta nadie. `TArray` no pasa por `FMemory`. Ningún exe escribe archivo de registro.
- `FTransform` con escala no uniforme y rotación no compone ni invierte exactamente (no hay cizalla).
- `FLinearAllocator`, `TPoolAllocator` y `TMulticastDelegate` no son seguros entre hilos. Job system sin
  prioridades ni robo de trabajo.
- Sin archivos `.vcxproj.filters`: en el explorador de soluciones los archivos se ven sin carpetas.
- El panel del Runtime es GDI provisional (hasta el Renderer). Runtime sin prueba manual con lectores (02B).
- F11/Alt+Intro y F2/F3/F4 del Runtime no son Comandos registrados (F2-F4 están en el menú de sistema).
- Entrada: sin UI de remapeo (12D); nombres de teclas/acciones en `FString`, no `FText`; letras por VK
  (AZERTY); sin acordes ni pulsación larga; un solo jugador.
- `Announce` sin niveles de verbosidad ni cola propia. Textos del Runtime y `Describe` aún no son `FText`.
- Editor (03A/03B): órdenes de etapas futuras responden "no disponible".
  Sin paneles flotantes ni arrastrar pestañas. Outliner y Details vacíos (no hay mundo). Content Browser lee
  `/Engine` del disco en el hilo de UI. El idioma no cambia en vivo (textos fijados al crear).
  Mover/mostrar/restablecer anuncian además del foco (dos mensajes). Separador: valor en DIP sin unidad.
  Pendiente: prueba manual con NVDA/JAWS/Narrador, Accessibility Insights FastPass, alto contraste y DPI
  mixto; comprobar que Alt+Mayús no choca con el cambio de idioma de entrada.
- Editor (03B): remapeo solo editando el JSON (sin UI); descripciones no cambian de idioma en vivo; solo
  contexto Global en uso; recuento de la paleta sin región viva; paleta sin `WM_DPICHANGED`; aviso de orden no
  disponible tras cerrar la paleta; marco de foco pintado encima (parpadeo); posible exceso de anuncios al
  mantener F6/Alt+Mayús+flechas. Pendiente prueba manual con lectores, solo ratón y DPI mixto.
