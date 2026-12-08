# Estado del proyecto

> Fuente de verdad entre sesiones. Claude lo actualiza al cerrar cada etapa. Máx. 150 líneas:
> si crece, resume las etapas antiguas en una línea cada una.

## Etapa actual
Ninguna en curso. Siguiente: **01C**.

## Etapas completadas
- **00** — Solución, convenciones y documentación base. 11 proyectos, `Faro.props`, `.editorconfig`,
  Editor (ventana vacía), Runtime y Tests (`--quiet`, "0 pruebas"). Compila limpio en Debug, Development y Release.
- **01A** — Core I: tipos, aserciones, registro con sinks, memoria (fugas en Debug, lineal, pool),
  matemáticas y mini framework de pruebas. 27 pruebas pasan en las tres configuraciones.
- **01B** — Core II: FString (UTF-8), FName, FText con tablas JSON (es, en), lector JSON, reflexión
  sin generador (clases, structs, enums, propiedades con metadatos, funciones). 44 pruebas pasan.

## Archivos clave por módulo
- Raíz: `FaroEngine.sln`, `Faro.props` (reglas comunes, rutas `Binaries/` e `Intermediate/`), `.editorconfig`.
- Cada biblioteca: `Modulo/Modulo.vcxproj`, `Modulo/Public/ModuloModule.h`, `Modulo/Private/ModuloModule.cpp`.
- Core/Public: `FaroBuild.h`, `CoreTypes.h`, `Assert.h`, `Log.h`, `Memory.h`, `LinearAllocator.h`,
  `PoolAllocator.h` (plantilla, solo cabecera), `Math/*.h` (`FaroMath.h` las incluye todas).
- Core/Public: `Paths.h`, `String/FaroString.h`, `String/Name.h`, `String/Text.h`,
  `String/TextLocalization.h`, `Json/Json.h`, `Reflection/*.h` (`Reflection.h` las incluye todas;
  macros en `ReflectionMacros.h`).
- Core/Private: `Assert.cpp`, `Log.cpp`, `Memory.cpp`, `LinearAllocator.cpp`, `Math/*.cpp`, `Paths.cpp`,
  `String/*.cpp` (+ `Utf.h/.cpp` internos), `Json/Json.cpp`, `Reflection/*.cpp`.
- Content: `Content/Localization/es.json`, `en.json`.
- Editor: `Editor/Private/EditorMain.cpp`, `Editor/Private/Editor.manifest` (Per-Monitor v2, Common Controls v6, UTF-8).
- Runtime: `Runtime/Private/RuntimeMain.cpp`.
- Tests/Private: `TestsMain.cpp` (`--quiet`, `--leak`, filtro), `TestFramework.h/.cpp`,
  `MathTests.cpp`, `MemoryTests.cpp`, `LogTests.cpp`, `StringTests.cpp` (+JSON), `TextTests.cpp`,
  `ReflectionTests.cpp` (clases de ejemplo de uso de las macros).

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

## Deuda técnica / pendientes
- El registro sigue usando `std::string` internamente (acepta `FString`/`FName`/`FText` en el formato).
- `FARO_IMPLEMENT_*` dentro de una `.lib` no se ejecuta si nadie referencia ese `.obj`.
- Reflexión: sin serialización ni GC; structs no pueden ser parámetro/retorno de funciones reflejadas.
- `Tests.exe` aún no crea `FFileLogSink`; ningún ejecutable escribe archivo de registro todavía.
- `FTransform` con escala no uniforme y rotación no compone ni invierte exactamente (no hay cizalla).
- `FLinearAllocator` y `TPoolAllocator` no son seguros entre hilos (uno por hilo o por fotograma).
- El título del editor es un literal: pasarlo a `FText` (ya existe).
- Sin archivos `.vcxproj.filters`: en el explorador de soluciones los archivos se ven sin carpetas.
- Editor y Runtime aún no usan ningún módulo.
