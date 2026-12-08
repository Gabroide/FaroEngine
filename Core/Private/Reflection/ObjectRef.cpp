// ObjectRef.cpp — acceso cómodo a objetos reflejados (ver ObjectRef.h).
#include "Reflection/ObjectRef.h"

namespace Faro
{
    void* FObjectRef::GetContainerFor(const FProperty& Property) const
    {
        if (!IsValid() || Property.GetOwner() == nullptr)
        {
            return nullptr;
        }
        return Type->CastToAncestor(Instance, *Property.GetOwner());
    }

    void* FObjectRef::GetContainerFor(const FFunction& Function) const
    {
        if (!IsValid() || Function.GetOwner() == nullptr)
        {
            return nullptr;
        }
        return Type->CastToAncestor(Instance, *Function.GetOwner());
    }

    EReflectionResult FObjectRef::GetPropertyValue(FName PropertyName, FValue& OutValue) const
    {
        const FProperty* const Property = IsValid() ? Type->FindProperty(PropertyName) : nullptr;
        void* const Container = Property != nullptr ? GetContainerFor(*Property) : nullptr;
        if (Container == nullptr)
        {
            return EReflectionResult::NotFound;
        }
        OutValue = Property->GetValue(Container);
        return EReflectionResult::Ok;
    }

    EReflectionResult FObjectRef::SetPropertyValue(FName PropertyName, const FValue& Value) const
    {
        const FProperty* const Property = IsValid() ? Type->FindProperty(PropertyName) : nullptr;
        void* const Container = Property != nullptr ? GetContainerFor(*Property) : nullptr;
        if (Container == nullptr)
        {
            return EReflectionResult::NotFound;
        }
        return Property->SetValue(Container, Value);
    }

    FObjectRef FObjectRef::GetStructProperty(FName PropertyName) const
    {
        const FProperty* const Property = IsValid() ? Type->FindProperty(PropertyName) : nullptr;
        if (Property == nullptr || Property->GetType() != EPropertyType::Struct || Property->GetStructType() == nullptr)
        {
            return {};
        }
        void* const Container = GetContainerFor(*Property);
        if (Container == nullptr)
        {
            return {};
        }
        return FObjectRef(Property->GetValuePtr(Container), *Property->GetStructType());
    }

    EReflectionResult FObjectRef::Invoke(FName FunctionName, std::span<const FValue> Arguments, FValue* OutResult) const
    {
        const FFunction* const Function = IsValid() ? Type->FindFunction(FunctionName) : nullptr;
        void* const Container = Function != nullptr ? GetContainerFor(*Function) : nullptr;
        if (Container == nullptr)
        {
            return EReflectionResult::NotFound;
        }
        return Function->Invoke(Container, Arguments, OutResult);
    }
}
