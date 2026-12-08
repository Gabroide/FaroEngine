# Estado del proyecto

> Fuente de verdad entre sesiones. Claude lo actualiza al cerrar cada etapa. Máx. 150 líneas:
> si crece, resume las etapas antiguas en una línea cada una.

## Etapa actual
Ninguna en curso. Siguiente: **03A**.

## Etapas completadas
- **00** — Solución (11 proyectos), `Faro.props`, convenciones y documentación base.
- **01A** — Core I: tipos, aserciones, registro, memoria, matemáticas y framework de pruebas.
- **01B** — Core II: FString, FName, FText (JSON es/en), lector JSON y reflexión sin generador.
- **01C** — Core III: TArray reflejado, serialización JSON y binaria versionada, VFS.
- **02A** — Plataforma I: ventana Win32 PMv2, preferencias de accesibilidad en vivo, bucle, job system, UIA mínima.
- **02B** — Plataforma II: teclado y ratón por Raw Input + `WM_CHAR`, XInput en caliente, Input Mapping
  (acciones, contextos con prioridad, modificadores, doble toque), remapeo persistido en JSON y opciones
  accesibles (mantener→conmutar, repetición, tolerancia de doble clic). 79 pruebas pasan en las tres.

## Archivos clave por módulo
- Raíz: `FaroEngine.sln`, `Faro.props` (reglas comunes, rutas `Binaries/` e `Intermediate/`), `.editorconfig`.
- Cada biblioteca: `Modulo/Modulo.vcxproj`, `Modulo/Public/ModuloModule.h`, `Modulo/Private/ModuloModule.cpp`.
- Core/Public: `FaroBuild.h`, `CoreTypes.h`, `Assert.h`, `Log.h`, `Memory.h`, `LinearAllocator.h`,
  `PoolAllocator.h` (plantilla, solo cabecera), `Math/*.h` (`FaroMath.h` las incluye todas).
- Core/Public: `Paths.h`, `String/FaroString.h`, `String/Name.h`, `String/Text.h`,
  `String/TextLocalization.h`, `Json/Json.h`, `Reflection/*.h` (`Reflection.h` las incluye todas;
  macros en `ReflectionMacros.h`), `Containers/Array.h`, `Serialization/Serialization.h` (incluye
  `JsonSerializer.h`, `BinarySerializer.h`; además `MemoryArchive.h`), `FileSystem/VirtualFileSystem.h`.
- Core/Private: `Assert.cpp`, `Log.cpp`, `Memory.cpp`, `LinearAllocator.cpp`, `Math/*.cpp`, `Paths.cpp`,
  `String/*.cpp` (+ `Utf.h/.cpp` internos), `Json/Json.cpp`, `Reflection/*.cpp`,
  `Serialization/JsonSerializer.cpp` (define `LogSerialization`), `Serialization/BinarySerializer.cpp`,
  `FileSystem/VirtualFileSystem.cpp`.
- Core: `Delegate.h`, `Async/JobSystem.h` (+ `Private/Async/JobSystem.cpp`).
- Platform/Public: `Window.h`, `SystemSettings.h`, `PlatformTime.h`, `FrameTimer.h`, `PlatformLog.h`
  (categoría `LogPlatform`, definida en `PlatformModule.cpp`).
- Engine/Public: `EngineLoop.h`. AccessibilityKit/Public: `AccessibleWindowRoot.h`.
- Content: `Content/Localization/es.json`, `en.json` (espacio `Plataforma`).
- Editor: `Editor/Private/EditorMain.cpp`, `Editor/Private/Editor.manifest` (Per-Monitor v2, Common Controls v6, UTF-8).
- Platform/Public: `InputKeys.h` (`FKey`, `EKeys`), `InputState.h`, `InputDevice.h`.
- Engine/Public: `Input/InputMapping.h` (categoría `LogInput`, definida en `InputMapping.cpp`).
- Runtime: `Runtime/Private/RuntimeMain.cpp` (ventana + bucle + panel GDI provisional), `Runtime.manifest`,
  `InputDemo.h/.cpp` (demo de entrada; ajustes en `Saved/Config/Input.json` junto al exe).
- Tests/Private: `TestsMain.cpp` (`--quiet`, `--leak`, filtro), `TestFramework.h/.cpp`,
  `MathTests.cpp`, `MemoryTests.cpp`, `LogTests.cpp`, `StringTests.cpp` (+JSON), `TextTests.cpp`,
  `ReflectionTests.cpp` (clases de ejemplo de uso de las macros), `SerializationTests.cpp` (+VFS),
  `JobSystemTests.cpp` (+delegados), `TimeTests.cpp` (+SystemSettings), `InputTests.cpp`.
  Tests enlaza Core, Platform y Engine.

## APIs públicas relevantes
- `FARO_DEBUG` / `FARO_DEVELOPMENT` / `FARO_RELEASE` (siempre definidas, 0 o 1) y `FARO_CONFIG_NAME`.
- Tipos globales `int8`…`uint64`, `UTF8CHAR`, `FORCEINLINE`, `FORCENOINLINE`.
- `check`, `checkf`, `verify`, `ensure`, `ensuref` (formato `std::format`).
- `FARO_DECLARE_LOG_CATEGORY` / `FARO_DEFINE_LOG_CATEGORY(Nombre, Nivel)` / `FARO_LOG(Cat, Nivel, Fmt, ...)`.
  Niveles `ELogVerbosity`: Fatal, Error, Warning, Log, Verbose. Categorías de Core: `LogCore`, `LogMemory`.
- `FLog::AddSink/RemoveSink/FlushAll/FormatForReading`; sinks `FConsoleLogSink`, `FFileLogSink`,
  `FMemoryLogSink` (`GetRecords`, `GetRevision`).
- `FMemory::Malloc/Free/New/Delete/ReportLeaks/ForEachLiveAllocation`; macros `FARO_MALLOC`,
  `FARO_NEW`, `FARO_DELETE`. `FLinearAllocator` (`Allocate`, `New`, `NewArray`, `Reset`), `TPoolAllocator<T>`.
- Matemáticas en `Faro::`: `FMath`, `FVector2/3/4`, `FRotator`, `FQuat`, `FMatrix44`, `FTransform`,
  `FColor` (BGRA, sRGB), `FLinearColor` (`ContrastRatio` WCAG).
- Pruebas: `FARO_TEST(Grupo, Nombre)`, `FARO_EXPECT`, `FARO_EXPECT_NEAR(a, b[, tol])`.
- `FString` (`Len` en bytes, `CharCount`, `ToWide/FromWide`, `Printf`, `Find`, `Split`, `ToLower`...),
  `INDEX_NONE`. `FName` (sin distinguir mayúsculas, `Find`, `IsNone`). `FText::FromKey/AsCultureInvariant`,
  `FARO_TEXT(Ns, Clave, Fuente)`. `FTextLocalization` (`SetCurrentCulture`, `LoadCulturesFromDirectory`,
  `GetRevision`). `FJsonValue::Parse`. `FPaths::GetExecutableDir/FindEngineContentDir`.
- Reflexión: `FARO_CLASS(T[, Base])`, `FARO_STRUCT(T[, Base])`, `FARO_PROPERTY(Cat, Tipo, Nombre, .Meta...)`,
  `FARO_FUNCTION(Cat, Nombre, .Meta...)`, `FARO_ENUM(T, Base, ...)`, `FARO_IMPLEMENT_CLASS/STRUCT/ENUM`.
  `UStruct`/`UClass` (`GetProperties`, `FindProperty`, `FindFunction`, `IsChildOf`), `UEnum`,
  `StaticEnum<T>()`, `FProperty` (`GetValue/SetValue`, `GetDisplayName`), `FFunction::Invoke`,
  `FPropertyMeta` (DisplayName, Tooltip, Units, Min, Max, Range, Step, ReadOnly), `FValue`,
  `EReflectionResult` + `GetResultDescription`, `FObjectRef::From(obj)`, `FReflectionRegistry`.
- `TArray<T>` (= `std::vector`), `TIsTArray`. Propiedades `EPropertyType::Array`: `GetInner()`,
  `GetArrayNum/ResizeArray/GetArrayElementPtr`. `FProperty::LoadValue` (ignora ReadOnly).
- `FJsonValue::MakeBool/Number/String/Array/Object`, `Add`, `ToString(bPretty)`.
- `FJsonSerializer::ToString/FromString<T>`, `StructToJson/JsonToStruct`. `FBinarySerializer::Save/Load`
  (`ContentVersion`, `FormatVersion`, magia `FARB`). `FMemoryWriter/FMemoryReader`.
  `Serialization::GetPropertyContainer`. Errores como frases con la ruta (`Items[1].Count`).
- `FVirtualFileSystem::Get()` (monta /Engine), `Mount/Unmount/IsMounted/Resolve/Exists`,
  `ReadFile/ReadTextFile/WriteFile/WriteTextFile`.
- `TMulticastDelegate<Args...>` (`Add` → `FDelegateHandle`, `Remove`, `Broadcast`, `Clear`).
- `FJobSystem` (`Get`, `Schedule(F, {requisitos})` → `FJobHandle`, `Wait`, `WaitAll`, `ParallelFor`).
- `FPlatformTime::Seconds/Cycles64/SleepPrecise`. `FFrameTimer` (`Reset`, `BeginFrame`,
  `ConsumeFixedStep`, `GetFixedAlpha`, `GetTimeToWait`) con `FFrameTimerSettings`.
- `FWindow` (`Create(FWindowDesc)`, `PumpMessages`, `SetFullscreen/ToggleFullscreen`, `GetDpi/GetDpiScale`,
  `SetTitle`, `SetMessageHook`; eventos `OnResized/OnDpiChanged/OnFullscreenChanged/OnPaint/OnClosed`).
- `FSystemSettings::Get()` (`GetAccessibility`, `IsHighContrast`, `ShouldReduceMotion`, `GetTextScale`,
  `Refresh`, `Describe`, evento `OnChanged`).
- `FEngineLoop` (`RunFrame/Run/RequestExit`, eventos `OnPreTick/OnFixedTick/OnTick/OnPostTick/OnRender`).
- `AccessibilityKit::FAccessibleWindowRoot` (`SetName`, `SetDescription`, `Announce(texto, prioridad)`,
  `HandleMessage`).
- `FWindow::OnMessage` (observa sin consumir), `FWindow::AddSystemMenuCommand(etiqueta, función)`.
- `FKey` (`GetName` estable, `GetDisplayName` en español, `FromName`, `IsAxis`, `IsRelative`, `GetDevice`),
  `EKeys::*` (`Letter`, `Digit`, `Function`). `FInputState` (`GetValue`, `IsDown`, `WasPressed`,
  `GetEvents`, `GetTypedText`, `SetButton/SetAxis/AddRelative`, `ReleaseAll`, `EndFrame`).
  `FInputDevice` (`Attach`, `Poll`, `EndFrame`, `OnGamepadConnectionChanged`, `OnFocusChanged`).
- `FInputMapper` (`AddAction`, `FindAction`, `AddContext(ctx, prioridad)`, `Update(estado, ahora)`,
  `Remap(ctx, acción, ranura, tecla)`, `ResetRemaps`, `GetOptions`, `Save/LoadSettings(ruta virtual)`).
  `FInputAction` (`OnStarted/OnTriggered/OnCompleted`, `bAllowToggle`, `bRepeat`), `FInputMappingContext::Map`,
  `FInputModifiers` (DeadZone, Scale, bInvert, bToYAxis), `EInputTrigger` (Down, DoubleTap),
  `FInputUserSettings`/`FInputAccessibilityOptions`/`FInputRemap` (reflejados).

## Decisiones de diseño
- Toolset v145 (Visual Studio 2026), Windows SDK 10.0 (el último instalado).
- Los 8 módulos son bibliotecas estáticas. Los GUID de proyecto son fijos (`F4A7000N-…`).
- `Faro.props` se importa en PropertySheets, después de `Microsoft.Cpp.props`. `PlatformToolset`,
  `ConfigurationType` y `CharacterSet` van en cada `.vcxproj`.
- Las rutas de cabeceras incluyen solo los `Public/` de las dependencias declaradas (directas y transitivas).
- `/utf-8`, `/Zc:preprocessor`, `UNICODE`, `WIN32_LEAN_AND_MEAN`, `NOMINMAX`. Las cabeceras `<...>` se
  tratan como externas, sin avisos. Avisos como errores también en el enlazador y en el bibliotecario.
- Namespace `Faro::<Modulo>` para funciones libres; tipos de Core en `Faro::`; tipos enteros globales.
- Checks activos en Debug y Development; seguimiento de memoria solo en Debug (solo lo que pasa por FMemory).
- Ejes X delante, Y derecha, Z arriba; cm; grados; matrices por filas con vectores fila. Detalle en `ARQUITECTURA.md`.
- Mensajes de registro como frases en español ("Aviso de LogX: …"), legibles en voz alta.
- Texto UTF-8; UTF-16 solo en la frontera Win32. Idioma por defecto "es" (textos fuente en español).
- Reflexión por `__COUNTER__` + sobrecargas `FaroMember(TMemberIndex<N>)`; acceso con punteros a
  miembro y ajuste de puntero por herencia. Detalle y límites en `ARQUITECTURA.md`.
- Serialización: enums por nombre; binario con campos etiquetados (nombre, tipo, tamaño) para
  tolerar cambios de esquema; campos ausentes conservan valor, desconocidos se ignoran con aviso.
- Rutas virtuales UTF-8 que empiezan por el punto de montaje; se rechazan `..` y `:`.
- Job system en Core (no depende del SO): cola única con mutex; `Wait` ayuda a vaciar la cola.
- `FFrameTimer` es lógica pura (recibe la hora) para poder probarlo; paso fijo 60 Hz, tope 8 pasos,
  delta máx. 0,25 s. Pantalla completa siempre sin bordes (no exclusiva) por compatibilidad con lectores.
- Platform no depende de AccessibilityKit: la UIA entra por `FWindow::SetMessageHook`.
- Entrada: dispositivos y estado en Platform; Input Mapping en Engine. Raw Input sin `RIDEV_NOLEGACY`
  (atajos del sistema y de lectores intactos). Repetición propia del motor (se ignora la del SO).
  Sin zona muerta en el dispositivo (la pone cada asignación). Mandos combinados (copiloto).
  Remapeos guardados por (contexto, acción, ranura) con nombre de tecla estable; volver a la tecla
  de diseño borra el remapeo. Contexto que consume veda sus teclas a los de menor prioridad.

## Deuda técnica / pendientes
- El registro sigue usando `std::string` internamente (acepta `FString`/`FName`/`FText` en el formato).
- `FARO_IMPLEMENT_*` dentro de una `.lib` no se ejecuta si nadie referencia ese `.obj`.
- Reflexión: sin GC; structs y listas no pueden ser parámetro/retorno de funciones reflejadas.
- Serialización: sin polimorfismo (tipo estático) ni referencias a objetos; `TArray<bool>` no
  reflejable; errores en `FString` español, no `FText`; enum sin nombre no se guarda en binario.
- `/Game` aún no lo monta nadie (llegará con los proyectos). `TArray` no pasa por `FMemory`.
- `Tests.exe` aún no crea `FFileLogSink`; ningún ejecutable escribe archivo de registro todavía.
- `FTransform` con escala no uniforme y rotación no compone ni invierte exactamente (no hay cizalla).
- `FLinearAllocator` y `TPoolAllocator` no son seguros entre hilos (uno por hilo o por fotograma).
- El título del editor es un literal: pasarlo a `FText` (ya existe).
- Sin archivos `.vcxproj.filters`: en el explorador de soluciones los archivos se ven sin carpetas.
- Editor aún no usa ningún módulo. El panel del Runtime es GDI provisional (hasta el Renderer).
- F11/Alt+Intro y F2/F3/F4 del Runtime no son Comandos registrados (F2-F4 están en el menú de sistema).
- Entrada: sin UI de remapeo (12D); nombres de teclas/acciones y mensajes en `FString`, no `FText`;
  letras por VK (no posición física: AZERTY); `FInputMapper` busca acciones linealmente; sin
  acordes (Ctrl+tecla) ni pulsación larga; un solo jugador (sin asignar mandos a jugadores).
- El Runtime no se ha probado aún a mano con teclado/ratón/mando ni lectores de pantalla (02B).
- `Announce` sin niveles de verbosidad ni cola propia; UIA de ventana con un único elemento.
- Textos del panel, título del Runtime y `FSystemSettings::Describe` aún no son `FText`.
- `TMulticastDelegate` no es seguro entre hilos. Job system sin prioridades ni robo de trabajo.
