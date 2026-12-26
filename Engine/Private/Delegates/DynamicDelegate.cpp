// DynamicDelegate.cpp — validación y llamada de los delegados dinámicos (ver DynamicDelegate.h).
#include "Delegates/DynamicDelegate.h"

#include <format>

namespace Faro::DynamicDelegate
{
    bool ValidateBinding(const UObject* Object, FName FunctionName, std::span<const EPropertyType> ParameterTypes)
    {
        if (!IsValid(Object))
        {
            FARO_LOG(LogObject, Warning, "No se puede enlazar la función {}: el objeto no existe o se está destruyendo.", FunctionName);
            return false;
        }
        const FFunction* Function = Object->GetClass().FindFunction(FunctionName);
        if (Function == nullptr)
        {
            const EDynamicEventMatch Match = Object->MatchDynamicEvent(FunctionName, ParameterTypes);
            if (Match == EDynamicEventMatch::Ok)
            {
                return true;
            }
            if (Match == EDynamicEventMatch::WrongParameters)
            {
                FARO_LOG(LogObject, Warning, "No se puede enlazar {}.{}: los parámetros del evento no son los que envía el delegado.",
                         Object->GetName(), FunctionName);
                return false;
            }
            FARO_LOG(LogObject, Warning, "No se puede enlazar {}.{}: la clase {} no tiene esa función reflejada.", Object->GetName(),
                     FunctionName, Object->GetClass().GetName());
            return false;
        }
        const auto& Expected = Function->GetParameterTypes();
        if (Expected.size() != ParameterTypes.size())
        {
            FARO_LOG(LogObject, Warning, "No se puede enlazar {}.{}: la función recibe {} parámetros y el delegado envía {}.",
                     Object->GetName(), FunctionName, Expected.size(), ParameterTypes.size());
            return false;
        }
        for (size_t Index = 0; Index < Expected.size(); ++Index)
        {
            if (Expected[Index] != ParameterTypes[Index])
            {
                FARO_LOG(LogObject, Warning, "No se puede enlazar {}.{}: el parámetro {} espera {} y el delegado envía {}.",
                         Object->GetName(), FunctionName, Index + 1, GetPropertyTypeDisplayName(Expected[Index]).ToString(),
                         GetPropertyTypeDisplayName(ParameterTypes[Index]).ToString());
                return false;
            }
        }
        return true;
    }

    bool Invoke(const FDynamicBinding& Binding, std::span<const FValue> Arguments)
    {
        UObject* Object = Binding.Object.Get();
        if (Object == nullptr)
        {
            return false;
        }
        const UClass& Class = Object->GetClass();
        const FFunction* Function = Class.FindFunction(Binding.FunctionName);
        if (Function == nullptr)
        {
            return Object->InvokeDynamicEvent(Binding.FunctionName, Arguments);
        }
        if (Function->GetOwner() == nullptr)
        {
            return false;
        }
        // La reflexión necesita la dirección de la parte del objeto que declara la función: se
        // parte del objeto completo (dynamic_cast<void*>) y se baja hasta esa base.
        void* Container = Class.CastToAncestor(dynamic_cast<void*>(Object), *Function->GetOwner());
        if (Container == nullptr)
        {
            return false;
        }
        const EReflectionResult Result = Function->Invoke(Container, Arguments);
        if (!Succeeded(Result))
        {
            FARO_LOG(LogObject, Warning, "Falló la llamada dinámica a {}: {}", DescribeBinding(Binding),
                     GetResultDescription(Result).ToString());
            return false;
        }
        return true;
    }

    FString DescribeBinding(const FDynamicBinding& Binding)
    {
        const UObject* Object = Binding.Object.Get(true);
        if (Object == nullptr)
        {
            return FString(std::string_view(std::format("(objeto destruido).{}", Binding.FunctionName)));
        }
        return FString(std::string_view(std::format("{}.{}", Object->GetName(), Binding.FunctionName)));
    }
}
