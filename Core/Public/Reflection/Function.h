// Function.h — FFunction, la descripción de una función miembro reflejada.
//
// Guarda un "thunk": una función generada por plantilla que convierte los argumentos FValue a
// los tipos reales, llama a la función C++ y empaqueta el resultado. Así el editor (o el
// scripting) puede invocar cualquier función reflejada conociendo solo su nombre.
#pragma once

#include <initializer_list>
#include <span>
#include <vector>

#include "CoreTypes.h"
#include "Reflection/Property.h"
#include "Reflection/PropertyMeta.h"
#include "Reflection/Value.h"

namespace Faro
{
    class FFunction
    {
    public:
        // Container apunta a una instancia de la clase dueña.
        using FInvokeFunction = EReflectionResult (*)(void* Container, std::span<const FValue> Arguments, FValue* OutResult);

        FFunction(FName InName, FName InCategory, FInvokeFunction InInvoke, bool bInHasReturnValue,
                  EPropertyType InReturnType, std::vector<EPropertyType> InParameterTypes, bool bInIsConst,
                  FFunctionMeta InMeta);

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        [[nodiscard]] FName GetCategory() const noexcept { return Category; }
        [[nodiscard]] const UStruct* GetOwner() const noexcept { return Owner; }
        [[nodiscard]] bool HasReturnValue() const noexcept { return bHasReturnValue; }
        [[nodiscard]] EPropertyType GetReturnType() const noexcept { return ReturnType; }
        [[nodiscard]] const std::vector<EPropertyType>& GetParameterTypes() const noexcept { return ParameterTypes; }
        [[nodiscard]] int32 GetParameterCount() const noexcept { return static_cast<int32>(ParameterTypes.size()); }
        [[nodiscard]] bool IsConst() const noexcept { return bIsConst; }
        [[nodiscard]] const FFunctionMeta& GetMeta() const noexcept { return Meta; }

        [[nodiscard]] FText GetDisplayName() const;
        // Nombre del parámetro Index: el de los metadatos o "Parámetro N".
        [[nodiscard]] FText GetParameterDisplayName(int32 Index) const;

        // OutResult recibe el valor devuelto (monostate si la función es void). Puede ser nullptr.
        EReflectionResult Invoke(void* Container, std::span<const FValue> Arguments, FValue* OutResult = nullptr) const
        {
            return InvokeFunction(Container, Arguments, OutResult);
        }

    private:
        friend class UStruct;

        FName Name;
        FName Category;
        FInvokeFunction InvokeFunction;
        bool bHasReturnValue;
        EPropertyType ReturnType;
        std::vector<EPropertyType> ParameterTypes;
        bool bIsConst;
        FFunctionMeta Meta;
        const UStruct* Owner = nullptr;
    };
}
