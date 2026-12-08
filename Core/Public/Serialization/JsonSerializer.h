// JsonSerializer.h — guarda y carga cualquier struct o clase reflejada en JSON legible.
//
// Por qué JSON además del binario: es el formato "de trabajo" (configuración, niveles en
// edición, control de versiones). Se lee y se compara a simple vista, y un lector de pantalla
// lo recorre línea a línea sin sorpresas.
//
// Formato (un campo por propiedad reflejada, en el orden de declaración):
//   {
//       "$Type": "FMyStruct",              ← solo en la raíz, para detectar errores de tipo
//       "Health": 75.5,                    ← números, sí/no y cadenas tal cual
//       "Mode": "Hard",                    ← enumeraciones por NOMBRE (sobrevive a reordenarlas)
//       "Location": [1, 2, 3],             ← FVector3 / FRotator / FLinearColor como listas
//       "Title": {"Namespace": "...", "Key": "...", "Source": "..."},  ← FText traducible
//       "Note": "texto",                   ← FText invariante (sin clave) como cadena
//       "Stats": { ... },                  ← structs anidados como objetos
//       "Items": [ {...}, {...} ]          ← TArray como listas
//   }
// Los int64 que no caben exactos en un double (más de 2^53) se guardan como cadena.
//
// Al cargar: los campos que faltan conservan su valor actual (por defecto); los campos que
// sobran se ignoran con un aviso en el registro. Así un archivo antiguo o más nuevo sigue
// cargando. Un valor del tipo equivocado es un error y la carga se detiene, con una frase que
// dice qué propiedad falló: "La propiedad Items[2].Name esperaba un texto."
#pragma once

#include <string_view>

#include "Json/Json.h"
#include "Reflection/Struct.h"
#include "Reflection/Value.h"
#include "String/FaroString.h"

namespace Faro
{
    class FJsonSerializer
    {
    public:
        // Instance apunta a un objeto de tipo Type (o derivado si se pasa el tipo base: solo
        // se guardan las propiedades de Type y sus bases).
        [[nodiscard]] static FJsonValue StructToJson(const UStruct& Type, const void* Instance, bool bWriteTypeName = true);
        [[nodiscard]] static bool JsonToStruct(const FJsonValue& Json, const UStruct& Type, void* Instance,
                                               FString* OutError = nullptr);

        template <Reflection::CReflectedStruct T>
        [[nodiscard]] static FString ToString(const T& Object, bool bPretty = true)
        {
            return StructToJson(T::StaticStruct(), &Object).ToString(bPretty);
        }

        template <Reflection::CReflectedStruct T>
        [[nodiscard]] static bool FromString(std::string_view Text, T& Object, FString* OutError = nullptr)
        {
            FJsonValue Json;
            if (!FJsonValue::Parse(Text, Json, OutError))
            {
                return false;
            }
            return JsonToStruct(Json, T::StaticStruct(), &Object, OutError);
        }
    };
}
