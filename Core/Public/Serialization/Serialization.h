// Serialization.h — punto de entrada de la serialización: incluye los dos formatos y
// declara lo que comparten.
//
// Dos formatos, un mismo recorrido de la reflexión:
//  - JSON (JsonSerializer.h): legible, para trabajar y versionar.
//  - Binario (BinarySerializer.h): compacto y versionado, para assets cocinados.
#pragma once

#include "Log.h"
#include "Reflection/Property.h"
#include "Reflection/Struct.h"

FARO_DECLARE_ENGINE_LOG_CATEGORY(LogSerialization);

namespace Faro::Serialization
{
    // Dirección que espera Property->GetValuePtr: la parte de Instance (de tipo Type) que
    // corresponde a la clase que declaró la propiedad. Con herencia simple es el mismo
    // puntero, pero no se da por hecho (ver UStruct::CastToAncestor).
    [[nodiscard]] inline void* GetPropertyContainer(const UStruct& Type, void* Instance, const FProperty& Property)
    {
        return Type.CastToAncestor(Instance, *Property.GetOwner());
    }

    [[nodiscard]] inline const void* GetPropertyContainer(const UStruct& Type, const void* Instance, const FProperty& Property)
    {
        return Type.CastToAncestor(const_cast<void*>(Instance), *Property.GetOwner());
    }
}

#include "Serialization/BinarySerializer.h"
#include "Serialization/JsonSerializer.h"
