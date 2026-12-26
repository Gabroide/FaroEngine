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
        // Los llaman los destructores: al descargar la DLL de un juego se destruyen sus tipos y dejan
        // de figurar aquí, sin que nadie tenga que llevar la cuenta de cuáles eran (11A).
        static void Unregister(const UStruct& Struct);
        static void Unregister(const UEnum& Enum);

        // Listados ordenados alfabéticamente (orden estable y predecible para la interfaz).
        [[nodiscard]] static std::vector<const UClass*> GetAllClasses();
        [[nodiscard]] static std::vector<const UStruct*> GetAllStructs(); // Solo structs, sin clases.
        [[nodiscard]] static std::vector<const UEnum*> GetAllEnums();

        [[nodiscard]] static const UClass* FindClass(FName Name);
        [[nodiscard]] static const UStruct* FindStruct(FName Name);
        [[nodiscard]] static const UEnum* FindEnum(FName Name);

        // Buscan por la identidad que da FARO_CLASS (el nombre decorado por el compilador, que incluye
        // el espacio de nombres). Los usa el código de un módulo de juego para encontrar los tipos
        // del motor en vez de crear una copia: ver FARO_REFLECTION_RETURN_SHARED (11A).
        [[nodiscard]] static const UStruct* FindSharedStruct(const char* Identity);
        [[nodiscard]] static const UClass* FindSharedClass(const char* Identity);
        [[nodiscard]] static const UEnum* FindSharedEnum(const char* Identity);

        // Clases que derivan de Base (sin incluirla). Con bRecursive, también las nietas, etc.
        [[nodiscard]] static std::vector<const UClass*> GetDerivedClasses(const UClass& Base, bool bRecursive = true);
    };
}

FARO_DECLARE_ENGINE_LOG_CATEGORY(LogReflection);
