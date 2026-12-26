// DynamicDelegate.h — delegados "dinámicos": se enlazan a un UObject y al NOMBRE de una de sus
// funciones reflejadas (FARO_FUNCTION), no a un puntero a función de C++.
//
// Por qué existen además de TDelegate/TMulticastDelegate (Core/Delegate.h):
//  1. Se pueden describir con datos: "objeto Puerta_1, función Abrir". Eso es lo que guardará un
//     nivel, lo que mostrará el editor y lo que el scripting podrá enlazar sin compilar C++.
//  2. No mantienen vivo al objeto ni dejan punteros colgando: guardan un TWeakObjectPtr. Si el
//     objeto se destruye, la llamada simplemente no ocurre (y el enlace se purga solo).
//  3. Se validan al enlazar: si la función no existe o sus parámetros no encajan con la firma del
//     delegado, BindUFunction/AddUFunction devuelven false y lo registran (un error de nombre se
//     descubre al enlazar, no cuando el jugador pulsa el botón).
// El precio es la velocidad: cada llamada busca la función por nombre y empaqueta los argumentos
// en FValue. Para eventos de juego (abrir una puerta, recoger un objeto) sobra; para algo que se
// llama miles de veces por fotograma, usa los delegados de Core.
//
// Uso:
//   class UPuerta : public UObject
//   {
//       FARO_CLASS(UPuerta, UObject)
//   public:
//       FARO_FUNCTION("Puerta", Abrir, .Params({"Velocidad"}))
//       void Abrir(float Velocidad);
//   };
//
//   TDynamicMulticastDelegate<float> OnPalancaAccionada;
//   OnPalancaAccionada.AddUFunction(Puerta, "Abrir");
//   OnPalancaAccionada.Broadcast(2.0f);
//
// Si la clase no tiene esa función, se busca un evento de grafo con ese nombre (UObject::MatchDynamicEvent).
//
// Los tipos de los argumentos deben ser reflejables (Value.h) y no structs.
#pragma once

#include <array>
#include <span>

#include "Containers/Array.h"
#include "Object/Object.h"
#include "Object/WeakObjectPtr.h"
#include "Reflection/Value.h"
#include "String/Text.h"

namespace Faro
{
    // Un enlace: objeto (débil) + nombre de función.
    struct FDynamicBinding
    {
        TWeakObjectPtr<UObject> Object;
        FName FunctionName;

        [[nodiscard]] bool IsAlive() const { return Object.IsValid(); }
        friend bool operator==(const FDynamicBinding& A, const FDynamicBinding& B)
        {
            return A.Object.Get(true) == B.Object.Get(true) && A.FunctionName == B.FunctionName;
        }
    };

    namespace DynamicDelegate
    {
        // ¿Tiene Object una función reflejada FunctionName cuyos parámetros son ParameterTypes?
        // Si no, registra por qué (con nombres legibles) y devuelve false.
        [[nodiscard]] bool ValidateBinding(const UObject* Object, FName FunctionName, std::span<const EPropertyType> ParameterTypes);
        // Llama a la función; false si el objeto ya no existe o la llamada falla.
        bool Invoke(const FDynamicBinding& Binding, std::span<const FValue> Arguments);
        // "Puerta_1.Abrir" (o "(objeto destruido).Abrir").
        [[nodiscard]] FString DescribeBinding(const FDynamicBinding& Binding);
    }

    // Un único destinatario, sin valor de vuelta.
    template <typename... TArgs>
    class TDynamicDelegate
    {
    public:
        bool BindUFunction(UObject* Object, FName FunctionName)
        {
            if (!DynamicDelegate::ValidateBinding(Object, FunctionName, ParameterTypes))
            {
                return false;
            }
            Binding.Object = Object;
            Binding.FunctionName = FunctionName;
            return true;
        }
        void Unbind() noexcept { Binding = FDynamicBinding(); }

        // Falso también si el objeto enlazado ya se destruyó.
        [[nodiscard]] bool IsBound() const { return Binding.IsAlive(); }
        [[nodiscard]] const FDynamicBinding& GetBinding() const noexcept { return Binding; }
        [[nodiscard]] FString Describe() const { return DynamicDelegate::DescribeBinding(Binding); }

        bool ExecuteIfBound(TArgs... Args) const
        {
            if (!IsBound())
            {
                return false;
            }
            const std::array<FValue, sizeof...(TArgs)> Values{Reflection::MakeValue(Args)...};
            return DynamicDelegate::Invoke(Binding, Values);
        }

    private:
        static constexpr std::array<EPropertyType, sizeof...(TArgs)> ParameterTypes{
            Reflection::GetPropertyType<std::remove_cvref_t<TArgs>>()...};
        FDynamicBinding Binding;
    };

    // Varios destinatarios. El orden de llamada es el de enlace.
    template <typename... TArgs>
    class TDynamicMulticastDelegate
    {
    public:
        // Falso si la función no encaja o si ese mismo enlace ya existía (no se duplica).
        bool AddUFunction(UObject* Object, FName FunctionName)
        {
            if (!DynamicDelegate::ValidateBinding(Object, FunctionName, ParameterTypes))
            {
                return false;
            }
            FDynamicBinding NewBinding;
            NewBinding.Object = Object;
            NewBinding.FunctionName = FunctionName;
            if (Contains(NewBinding))
            {
                return false;
            }
            Bindings.push_back(NewBinding);
            return true;
        }

        bool RemoveUFunction(const UObject* Object, FName FunctionName)
        {
            const size_t Removed = std::erase_if(Bindings, [Object, FunctionName](const FDynamicBinding& Binding)
                                                 { return Binding.Object.Get(true) == Object && Binding.FunctionName == FunctionName; });
            return Removed > 0;
        }
        // Quita todos los enlaces de este objeto.
        int32 RemoveAll(const UObject* Object)
        {
            return static_cast<int32>(
                std::erase_if(Bindings, [Object](const FDynamicBinding& Binding) { return Binding.Object.Get(true) == Object; }));
        }
        void Clear() noexcept { Bindings.clear(); }

        // Cuenta solo los enlaces cuyo objeto sigue vivo.
        [[nodiscard]] int32 Num() const
        {
            int32 Count = 0;
            for (const FDynamicBinding& Binding : Bindings)
            {
                Count += Binding.IsAlive() ? 1 : 0;
            }
            return Count;
        }
        [[nodiscard]] bool IsBound() const { return Num() > 0; }
        [[nodiscard]] bool Contains(const FDynamicBinding& Binding) const
        {
            for (const FDynamicBinding& Existing : Bindings)
            {
                if (Existing == Binding)
                {
                    return true;
                }
            }
            return false;
        }
        [[nodiscard]] const TArray<FDynamicBinding>& GetBindings() const noexcept { return Bindings; }

        // Llama a todos los vivos y purga los enlaces a objetos destruidos. Recorre una copia:
        // un destinatario puede quitar (o añadir) enlaces sin romper el recorrido; los añadidos
        // esperan al siguiente Broadcast. Devuelve a cuántos llamó.
        int32 Broadcast(TArgs... Args)
        {
            std::erase_if(Bindings, [](const FDynamicBinding& Binding) { return Binding.Object.IsStale(); });
            const TArray<FDynamicBinding> Snapshot = Bindings;
            const std::array<FValue, sizeof...(TArgs)> Values{Reflection::MakeValue(Args)...};
            int32 Called = 0;
            for (const FDynamicBinding& Binding : Snapshot)
            {
                if (Contains(Binding) && DynamicDelegate::Invoke(Binding, Values))
                {
                    ++Called;
                }
            }
            return Called;
        }

    private:
        static constexpr std::array<EPropertyType, sizeof...(TArgs)> ParameterTypes{
            Reflection::GetPropertyType<std::remove_cvref_t<TArgs>>()...};
        TArray<FDynamicBinding> Bindings;
    };
}
