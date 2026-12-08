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
