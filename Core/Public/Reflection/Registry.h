// Registry.h — FReflectionRegistry: catálogo de todos los tipos reflejados.
//
// Cada UStruct/UClass/UEnum se apunta aquí al construirse. FARO_IMPLEMENT_CLASS (y compañía)
// fuerzan esa construcción al arrancar el programa, para que el tipo aparezca en los listados
// aunque nadie lo haya usado todavía (el editor lista clases para el menú "Añadir actor").
#pragma once

#include <vector>

#include "Log.h"
#include "String/Name.h"

namespace Faro
{
    class UStruct;
    class UClass;
    class UEnum;

    class FReflectionRegistry
    {
    public:
        static void RegisterStruct(const UStruct& Struct);
        static void RegisterEnum(const UEnum& Enum);

        // Listados ordenados alfabéticamente (orden estable y predecible para la interfaz).
        [[nodiscard]] static std::vector<const UClass*> GetAllClasses();
        [[nodiscard]] static std::vector<const UStruct*> GetAllStructs(); // Solo structs, sin clases.
        [[nodiscard]] static std::vector<const UEnum*> GetAllEnums();

        [[nodiscard]] static const UClass* FindClass(FName Name);
        [[nodiscard]] static const UStruct* FindStruct(FName Name);
        [[nodiscard]] static const UEnum* FindEnum(FName Name);

        // Clases que derivan de Base (sin incluirla). Con bRecursive, también las nietas, etc.
        [[nodiscard]] static std::vector<const UClass*> GetDerivedClasses(const UClass& Base, bool bRecursive = true);
    };
}

FARO_DECLARE_LOG_CATEGORY(LogReflection);
