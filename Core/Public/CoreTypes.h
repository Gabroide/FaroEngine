// CoreTypes.h — tipos básicos del motor.
//
// Por qué alias propios en lugar de `int`, `long`...: el tamaño de `long` cambia entre
// plataformas y compiladores; `int32` dice exactamente cuántos bits tiene, igual que en
// Unreal. Los declaramos en el espacio global (no en `Faro::`) porque se usan en todas partes
// y escribir `Faro::int32` en cada línea no aporta nada.
#pragma once

#include <cstddef>
#include <cstdint>

#include "FaroBuild.h"

// Enteros con signo de tamaño fijo.
using int8 = std::int8_t;
using int16 = std::int16_t;
using int32 = std::int32_t;
using int64 = std::int64_t;

// Enteros sin signo de tamaño fijo.
using uint8 = std::uint8_t;
using uint16 = std::uint16_t;
using uint32 = std::uint32_t;
using uint64 = std::uint64_t;

// Caracteres. `UTF8CHAR` deja claro que el texto va en UTF-8 (las cadenas propias, FString y
// FText, llegan en una etapa posterior; hasta entonces usamos std::string en UTF-8).
using ANSICHAR = char;
using UTF8CHAR = char8_t;
using WIDECHAR = wchar_t;

static_assert(sizeof(float) == 4, "Faro supone float de 32 bits (IEEE 754).");
static_assert(sizeof(double) == 8, "Faro supone double de 64 bits (IEEE 754).");
static_assert(sizeof(void*) == 8, "Faro solo compila para x64.");

// Obliga a insertar la función en línea. Úsalo solo en funciones diminutas y muy llamadas
// (operaciones de vectores, por ejemplo): en el resto, el compilador decide mejor que nosotros.
#define FORCEINLINE __forceinline

// Evita que el compilador inserte la función en línea (útil en rutas de error poco frecuentes,
// para no engordar el código del camino rápido).
#define FORCENOINLINE __declspec(noinline)
