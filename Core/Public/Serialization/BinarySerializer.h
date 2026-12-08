// BinarySerializer.h — formato binario versionado para assets cocinados.
//
// Por qué binario: carga mucho más rápida y archivos más pequeños que JSON. Por qué con
// etiquetas (nombre + tipo + tamaño por campo) en vez de volcar la memoria tal cual: un asset
// cocinado con una versión del juego debe seguir cargando aunque después se añadan, quiten o
// reordenen propiedades. El tamaño de cada campo permite saltarse los que ya no existen.
//
// Estructura del archivo (little-endian):
//   Cabecera:  "FARB" (4 bytes) · uint32 FormatVersion · uint32 ContentVersion · cadena $Type
//   Struct:    uint32 NumCampos · NumCampos × Campo
//   Campo:     cadena Nombre · uint8 EPropertyType · uint32 TamañoCarga · Carga
//   Carga:     bool=uint8 · int32/int64/float/double tal cual · cadena=uint32 longitud + UTF-8
//              FName=cadena · FText=Namespace, Key, Source (Key vacía = invariante)
//              FVector3/FRotator/FLinearColor=3 o 4 float · enumeración=cadena con el NOMBRE
//              struct=Struct · TArray=uint8 tipo de elemento + uint32 número + cargas seguidas
//
// FormatVersion es la versión del formato (la sube el motor si cambia esta estructura).
// ContentVersion la elige quien guarda (por ejemplo, la versión de un tipo de asset) y se
// devuelve al cargar para que pueda migrar datos antiguos.
#pragma once

#include <span>
#include <vector>

#include "CoreTypes.h"
#include "Reflection/Struct.h"
#include "Reflection/Value.h"
#include "String/FaroString.h"

namespace Faro
{
    class FBinarySerializer
    {
    public:
        static constexpr uint32 Magic = 0x4252'4146; // "FARB" leído como bytes en little-endian.
        static constexpr uint32 FormatVersion = 1;

        [[nodiscard]] static std::vector<uint8> Save(const UStruct& Type, const void* Instance, uint32 ContentVersion = 0);
        // OutContentVersion recibe el ContentVersion guardado (puede ser nullptr).
        [[nodiscard]] static bool Load(std::span<const uint8> Data, const UStruct& Type, void* Instance,
                                       uint32* OutContentVersion = nullptr, FString* OutError = nullptr);

        template <Reflection::CReflectedStruct T>
        [[nodiscard]] static std::vector<uint8> Save(const T& Object, uint32 ContentVersion = 0)
        {
            return Save(T::StaticStruct(), &Object, ContentVersion);
        }

        template <Reflection::CReflectedStruct T>
        [[nodiscard]] static bool Load(std::span<const uint8> Data, T& Object, uint32* OutContentVersion = nullptr,
                                       FString* OutError = nullptr)
        {
            return Load(Data, T::StaticStruct(), &Object, OutContentVersion, OutError);
        }
    };
}
