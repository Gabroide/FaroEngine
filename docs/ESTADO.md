# Estado del proyecto

> Fuente de verdad entre sesiones. Claude lo actualiza al cerrar cada etapa. Máx. 150 líneas:
> si crece, resume las etapas antiguas en una línea cada una.

## Etapa actual
Ninguna en curso. Siguiente: **04A**.

## Etapas completadas
- **00–01C** — Solución y `Faro.props`; Core: tipos, registro, memoria, matemáticas, pruebas, cadenas, FText, JSON, reflexión, serialización, VFS.
- **02A–02B** — Plataforma: ventana PMv2, ajustes de accesibilidad en vivo, bucle, job system, UIA mínima, Raw Input, XInput, Input Mapping.
- **03A** — Editor I: ventana Win32, menú, barras, 5 paneles en zonas con pestañas, separadores UIA, F6, distribución JSON.
- **03B** — Editor II: registro de Comandos (menús, barra, atajos, paleta Ctrl+Mayús+P), atajos JSON con conflictos.
- **03C** — Editor III: anuncios con verbosidad, señales e historial (Ctrl+Mayús+H); Preferencias (Ctrl+Coma); F1
  contextual y Ctrl+F1 atajos; tabla de atajos exportada por el editor. 110 pruebas pasan en las tres configs.
  Revisión a11y hecha (Altas y Medias corregidas).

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
- AccessibilityKit/Public: `AccessibleWindowRoot.h`, `AccessibleSplitter.h`, `AccessibleControls.h`, `Announcer.h`
  (Private: `Announcer.cpp` puro, `AnnounceOutput.cpp` UIA + sonido).
- Content: `Content/Localization/es.json`, `en.json` (espacios `Plataforma`, `Editor`, `Accesibilidad`…).
- Editor/Private: `EditorMain.cpp` (bucle; define `LogEditor`), `EditorContext.h` (`FEditorContext`,
  `FormatText`), `EditorMainWindow.h/.cpp`, `Layout/EditorLayout.h/.cpp` (modelo puro), `Panels/EditorPanel.h/.cpp`
  (base + fábrica), `Panels/{Viewport,Outliner(+Details),ContentBrowser,OutputLog}Panel.cpp`, `Editor.manifest`.
  Distribución en `Saved/Config/EditorLayout.json` junto al exe. `EditorCommandSetup.cpp` (registro de
  órdenes y menús, F1, paleta), `Commands/EditorCommands.h/.cpp` (lógica pura), `Commands/CommandPalette`,
  `Dialogs/TextViewerDialog`, `Dialogs/PreferencesDialog`, `Preferences/EditorPreferences` (puro) y
  `Preferences/EditorTheme` (Win32). Preferencias en `Saved/Config/EditorAccessibility.json`.
  `Editor.exe --exportar-atajos <archivo.md>` escribe la tabla de atajos sin abrir ventana.
- Runtime: `RuntimeMain.cpp` (ventana + bucle + panel GDI provisional), `Runtime.manifest`, `InputDemo.h/.cpp`
  (ajustes en `Saved/Config/Input.json`).
- Tests/Private: `TestsMain.cpp` (`--quiet`, `--leak`, filtro), `TestFramework.h/.cpp`, `*Tests.cpp` (Math, Memory,
  Log, String, Text, Reflection, Serialization, JobSystem, Time, Input, EditorLayout, EditorCommands, Announcer,
  EditorPreferences). Tests enlaza Core, Platform y Engine, y compila directamente `EditorLayout.cpp`,
  `EditorCommands.cpp`, `EditorPreferences.cpp` y `AccessibilityKit/Private/Announcer.cpp`.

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
  `SetAccessibleHelpText(hwnd, texto[, hijo])`, `SetContextHelp/GetContextHelp` (ayuda F1 sin descripción UIA),
  `ClearAccessibleProperties`, `ShutdownAccessibleControls`. Anuncios: `Announce(FAnnounceRequest[, raíz])` y
  `Announce(texto, prioridad, importancia)`, `SetAnnounceTarget`, `PlayCue`; `FAnnounceRequest` (Text, Detail,
  `EAnnounceImportance` Essential/Normal/Detail, Priority, `EAnnounceCue`, ActivityId, bRecord);
  `FAnnouncer::Get` (`SetVerbosity` con `EVerbosity` reflejado, `SetSoundsEnabled`, `Process`, `GetHistory`).
- Editor (privado): `FEditorLayout` (reflejado; `MakeDefault`, `Sanitize`, `MovePanel`, `SetPanelVisible`,
  `SelectPanel`, `ComputeGeometry`, `ResizeZone`), `EDockZone`, `EEditorPanelId`, `ESplitterId`,
  `FEditorPanel` (`OnCreate/OnLayout/OnMessage/GetDescription`, `CreateChild`, `CreateLabel`),
  `CreateEditorPanel`, `FEditorContext`, `FormatText(FText, args…)`. Comandos: `FKeyChord` (`Parse`,
  `ToDisplayString`, `ToConfigString`), `IsReservedChord`, `FCommandInfo` (Id, Label, Description,
  DefaultChord, Context, bAllowRepeat, bTextInputPassThrough, bNativeChord, Execute, CanExecute, IsChecked),
  `FCommandRegistry` (`Register`, menús `AddMenu/AddMenuCommand/AddSubmenu`, `FindByChord`, `Execute`,
  `FindConflicts`, `ApplySettings` → `FShortcutReport`, `MakeSettings`, `Search`, `GetDisplayPath`,
  `GetTooltip`, `GetTopMenuName`, `DescribeShortcuts(EShortcutListFormat)`), `FuzzyMatchScore`, `RunCommandPalette`,
  `ShowTextViewer`. `FEditorContext::Announce`. `FEditorPreferences` (`Sanitize`, `ShouldReduceMotion`),
  `EEditorColorScheme`, `GetSchemePalette`, `ResolveColorScheme`; `Theme::` (`Apply`, `GetColor/GetBrush`,
  `GetFocusThickness`, `ApplyToWindowTree`, `HandleCtlColor`, `DrawFocusFrame`); `RunPreferencesDialog`.

## Decisiones de diseño
- Toolset v145, SDK 10.0; 8 bibliotecas estáticas, GUID fijos; `Faro.props` tras `Microsoft.Cpp.props`; solo
  `Public/` de dependencias declaradas. `/utf-8`, `/Zc:preprocessor`, `UNICODE`, avisos como errores también al enlazar.
- `Faro::<Modulo>` para funciones libres; checks en Debug/Development; memoria rastreada solo en Debug.
- Ejes X delante, Y derecha, Z arriba; cm; grados; matrices por filas. Registro en frases legibles en voz
  alta; UTF-8 (UTF-16 solo en la frontera Win32); idioma por defecto "es".
- Reflexión por `__COUNTER__` + sobrecargas `FaroMember(TMemberIndex<N>)` (ver `ARQUITECTURA.md`).
- Serialización: enums por nombre; binario con campos etiquetados; ausentes conservan valor.
- Rutas virtuales UTF-8 que empiezan por el punto de montaje; se rechazan `..` y `:`.
- Job system en Core: cola única con mutex; `Wait` ayuda a vaciar la cola.
- `FFrameTimer` lógica pura; paso fijo 60 Hz, tope 8 pasos, delta máx. 0,25 s. Pantalla completa sin bordes.
- Platform no depende de AccessibilityKit: la UIA entra por `FWindow::SetMessageHook`.
- Entrada: dispositivos en Platform, Input Mapping en Engine; Raw Input sin `RIDEV_NOLEGACY`; repetición
  propia; zona muerta por asignación; remapeos por (contexto, acción, ranura).
- Editor: Win32 propio, bucle `PreTranslateMessage` → `IsDialogMessageW` → despacho → `TrackFocus`; orden Z =
  orden de Tab; el foco pasa al destino antes de ocultar el origen; controles nombrados con anotación dinámica;
  separador con RangeValue; fuente = `lfMessageFont` × tamaño de texto × preferencia; Output Log sondea cada 250 ms.
- Comandos (03B): id Win32 = 41000 + índice; atajos JSON invariantes, localizados en pantalla; conflicto: pierde
  el comando que cambió el usuario; Alt+F4 y Mayús+F10 nativos. Diálogos modales propios con `IsDialogMessage`.
- Anuncios (03C): decisión pura (`FAnnouncer::Process`) separada de la salida UIA; el historial guarda también lo
  callado. Mínima = solo esenciales. Ventanas modales anuncian por su raíz. Señales = `MessageBeep` del sistema.
- Preferencias (03C): alto contraste de Windows siempre manda sobre el esquema; tema = estado de proceso
  (`Theme::`); pestañas y barra conservan aspecto y resaltado del sistema. F1 = ayuda contextual, Ctrl+F1 =
  lista; atajos v2 con migración (no reescribe si el archivo trae problemas).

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
- El Runtime aún no usa `FAnnouncer` (sin verbosidad). Textos del Runtime y `Describe` aún no son `FText`.
- Editor (03A/03B): órdenes futuras "no disponible"; sin paneles flotantes ni arrastrar pestañas; Content Browser
  lee del disco en el hilo de UI; idioma no cambia en vivo; remapeo solo editando el JSON; solo contexto Global;
  paleta y visor sin `WM_DPICHANGED`; marco de foco pintado dentro del elemento y guiado por hot item (ratón);
  posible exceso de anuncios al mantener F6/Alt+Mayús+flechas; comprobar Alt+Mayús vs. cambio de idioma.
- Editor (03C): esquema oscuro parcial (menús, botones, combos, pestañas y barra siguen a Windows; casillas sin
  tema en oscuro); "reducir animaciones" sin animaciones que reducir; preferencias sin desplazamiento a 200 % +
  texto grande y con la fuente del editor al cambiar de monitor; `WM_SETTINGCHANGE` rehace la fuente siempre,
  no anuncia el cambio de alto contraste ni actualiza el diálogo abierto; Cancelar tras Aplicar no se anuncia;
  "Ctrl+5" fijo en el aviso de errores; señales sin límite de frecuencia; historial con la hora delante.
- Pendiente (03A–03C): prueba manual con NVDA/JAWS/Narrador, FastPass, alto contraste, solo ratón y DPI mixto.
