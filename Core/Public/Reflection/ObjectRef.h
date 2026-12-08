// ObjectRef.h — FObjectRef: un objeto cualquiera visto a través de la reflexión.
//
// Junta el puntero a la instancia con su descripción (UStruct/UClass) y hace los ajustes de
// puntero que necesita la herencia. Es la forma cómoda de usar la reflexión:
//
//   FObjectRef Ref = FObjectRef::From(Player);
//   Ref.SetPropertyValue("Health", FValue(50.0f));
//   Ref.Invoke("Heal", {FValue(10.0f)});
//
// Con una clase FARO_CLASS, From() usa GetClass() (virtual): aunque tengas un puntero a la base,
// se ven también las propiedades de la clase real del objeto.
#pragma once

#include <initializer_list>
#include <span>

#include "Reflection/Struct.h"
#include "Reflection/Value.h"

namespace Faro
{
    class FObjectRef
    {
    public:
        FObjectRef() = default;
        // Instance debe apuntar a un objeto de tipo exactamente Type (no a una de sus bases).
        FObjectRef(void* InInstance, const UStruct& InType) : Instance(InInstance), Type(&InType) {}

        template <typename T>
            requires Reflection::CReflectedStruct<T>
        [[nodiscard]] static FObjectRef From(T& Object)
        {
            if constexpr (requires { Object.GetClass(); })
            {
                // dynamic_cast<void*> da la dirección del objeto completo (la clase real).
                return FObjectRef(dynamic_cast<void*>(&Object), Object.GetClass());
            }
            else
            {
                return FObjectRef(&Object, T::StaticStruct());
            }
        }

        [[nodiscard]] bool IsValid() const noexcept { return Instance != nullptr && Type != nullptr; }
        [[nodiscard]] void* GetInstance() const noexcept { return Instance; }
        [[nodiscard]] const UStruct* GetType() const noexcept { return Type; }

        // Puntero a la parte del objeto que declara Property (ajustado por la herencia).
        [[nodiscard]] void* GetContainerFor(const FProperty& Property) const;
        [[nodiscard]] void* GetContainerFor(const FFunction& Function) const;

        EReflectionResult GetPropertyValue(FName PropertyName, FValue& OutValue) const;
        EReflectionResult SetPropertyValue(FName PropertyName, const FValue& Value) const;
        // Referencia a una propiedad de tipo struct, para leer o escribir sus campos.
        [[nodiscard]] FObjectRef GetStructProperty(FName PropertyName) const;

        EReflectionResult Invoke(FName FunctionName, std::span<const FValue> Arguments, FValue* OutResult = nullptr) const;
        EReflectionResult Invoke(FName FunctionName, std::initializer_list<FValue> Arguments = {},
                                 FValue* OutResult = nullptr) const
        {
            return Invoke(FunctionName, std::span<const FValue>(Arguments.begin(), Arguments.size()), OutResult);
        }

    private:
        void* Instance = nullptr;
        const UStruct* Type = nullptr;
    };
}
