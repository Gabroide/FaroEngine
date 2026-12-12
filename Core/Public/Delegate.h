// Delegate.h — delegados: "llama a esto cuando pase X", sin que quien avisa conozca a quien escucha.
//
// Hay dos sabores en Core (los "dinámicos", que se enlazan por NOMBRE de función reflejada y no
// mantienen vivo al objeto, están en Engine: Delegates/DynamicDelegate.h, porque necesitan UObject):
//
//  - TDelegate<R(Args...)>: UN solo destinatario que puede devolver un valor. Sirve para
//    "pregúntale a alguien" (p. ej. un temporizador que llama a una función, o un filtro que
//    decide si algo se acepta). Enlazar otro destinatario sustituye al anterior.
//
//        TDelegate<int32(int32)> Doble;
//        Doble.BindLambda([](int32 X) { return X * 2; });
//        int32 R = Doble.Execute(21);          // 42 (comprueba que está enlazado)
//
//  - TMulticastDelegate<Args...>: VARIOS destinatarios, sin valor de vuelta. Sirve para "avisa a
//    todos los interesados" (cambio de alto contraste, de DPI, de tamaño de ventana...).
//
//        TMulticastDelegate<int32, int32> OnResized;
//        FDelegateHandle Handle = OnResized.Add([](int32 W, int32 H) { ... });
//        OnResized.AddRaw(this, &FMiVista::OnResize);
//        OnResized.Broadcast(800, 600);
//        OnResized.Remove(Handle);
//        OnResized.RemoveAll(this);            // Baja de todo lo que enlazó este objeto.
//
// Peligro de BindRaw/AddRaw: guardan un puntero crudo. Si el objeto se destruye sin darse de baja,
// la siguiente llamada usa memoria liberada. Quien se suscribe con un puntero crudo debe llamar a
// Unbind/RemoveAll en su destructor. Para UObject, usa los delegados dinámicos (punteros débiles).
//
// No son seguros entre hilos: se usan desde el hilo principal (el de la ventana y el bucle).
#pragma once

#include <functional>
#include <type_traits>
#include <utility>
#include <vector>

#include "Assert.h"
#include "CoreTypes.h"

namespace Faro
{
    // Identificador de una suscripción. El valor 0 significa "ninguna".
    struct FDelegateHandle
    {
        uint64 Id = 0;

        [[nodiscard]] bool IsValid() const noexcept { return Id != 0; }
        void Reset() noexcept { Id = 0; }
        friend bool operator==(const FDelegateHandle&, const FDelegateHandle&) = default;
    };

    template <typename TSignature>
    class TDelegate; // Solo existe la especialización para firmas de función: TDelegate<R(Args...)>.

    template <typename TReturn, typename... TArgs>
    class TDelegate<TReturn(TArgs...)>
    {
    public:
        using FFunction = std::function<TReturn(TArgs...)>;

        TDelegate() = default;

        [[nodiscard]] static TDelegate CreateLambda(FFunction Function)
        {
            TDelegate Delegate;
            Delegate.BindLambda(std::move(Function));
            return Delegate;
        }
        template <typename TObject>
        [[nodiscard]] static TDelegate CreateRaw(TObject* Object, TReturn (TObject::*Method)(TArgs...))
        {
            TDelegate Delegate;
            Delegate.BindRaw(Object, Method);
            return Delegate;
        }

        // Una lambda o cualquier invocable. También sirve para funciones libres o estáticas.
        void BindLambda(FFunction InFunction)
        {
            Function = std::move(InFunction);
            BoundObject = nullptr;
        }
        void BindStatic(TReturn (*InFunction)(TArgs...)) { BindLambda(InFunction); }

        // Método de un objeto C++ por puntero crudo (ver el aviso de la cabecera).
        template <typename TObject>
        void BindRaw(TObject* Object, TReturn (TObject::*Method)(TArgs...))
        {
            check(Object != nullptr);
            Function = [Object, Method](TArgs... Args) -> TReturn { return (Object->*Method)(std::forward<TArgs>(Args)...); };
            BoundObject = Object;
        }
        template <typename TObject>
        void BindRaw(const TObject* Object, TReturn (TObject::*Method)(TArgs...) const)
        {
            check(Object != nullptr);
            Function = [Object, Method](TArgs... Args) -> TReturn { return (Object->*Method)(std::forward<TArgs>(Args)...); };
            BoundObject = Object;
        }

        void Unbind() noexcept
        {
            Function = nullptr;
            BoundObject = nullptr;
        }
        [[nodiscard]] bool IsBound() const noexcept { return static_cast<bool>(Function); }
        // ¿Está enlazado a un método de este objeto? (Para darse de baja de forma selectiva.)
        [[nodiscard]] bool IsBoundToObject(const void* Object) const noexcept { return Object != nullptr && BoundObject == Object; }

        // Llamar a un delegado vacío es un error de programación: check en Debug/Development.
        TReturn Execute(TArgs... Args) const
        {
            checkf(IsBound(), "Se ejecutó un TDelegate sin enlazar.");
            return Function(std::forward<TArgs>(Args)...);
        }

        // Solo para delegados sin valor de vuelta: llama si está enlazado y dice si lo hizo.
        bool ExecuteIfBound(TArgs... Args) const
            requires std::is_void_v<TReturn>
        {
            if (!IsBound())
            {
                return false;
            }
            Function(std::forward<TArgs>(Args)...);
            return true;
        }

    private:
        FFunction Function;
        const void* BoundObject = nullptr;
    };

    template <typename... TArgs>
    class TMulticastDelegate
    {
    public:
        using FFunction = std::function<void(TArgs...)>;

        FDelegateHandle Add(FFunction Function) { return AddInternal(std::move(Function), nullptr); }

        // Método de un objeto C++ por puntero crudo (ver el aviso de la cabecera).
        template <typename TObject>
        FDelegateHandle AddRaw(TObject* Object, void (TObject::*Method)(TArgs...))
        {
            check(Object != nullptr);
            return AddInternal([Object, Method](TArgs... Args) { (Object->*Method)(Args...); }, Object);
        }

        // Devuelve true si la suscripción existía. Se puede llamar durante un Broadcast: la baja
        // tiene efecto inmediato (si el suscriptor aún no había sido llamado en este Broadcast,
        // ya no lo será).
        bool Remove(FDelegateHandle Handle)
        {
            for (auto It = Bindings.begin(); It != Bindings.end(); ++It)
            {
                if (It->Handle == Handle)
                {
                    Bindings.erase(It);
                    return true;
                }
            }
            return false;
        }

        // Quita todo lo que se añadió con AddRaw para este objeto. Devuelve cuántas suscripciones quitó.
        int32 RemoveAll(const void* Object)
        {
            if (Object == nullptr)
            {
                return 0;
            }
            return static_cast<int32>(std::erase_if(Bindings, [Object](const FBinding& Binding) { return Binding.Object == Object; }));
        }

        void Clear() noexcept { Bindings.clear(); }
        [[nodiscard]] bool IsBound() const noexcept { return !Bindings.empty(); }
        [[nodiscard]] size_t Num() const noexcept { return Bindings.size(); }

        // Llama a todos los suscriptores en orden de suscripción. Se recorre una copia de los
        // identificadores para que un suscriptor pueda darse de baja (o dar de alta a otro) sin
        // invalidar el recorrido; los dados de alta durante el Broadcast esperan al siguiente.
        void Broadcast(TArgs... Args) const
        {
            std::vector<FDelegateHandle> Handles;
            Handles.reserve(Bindings.size());
            for (const FBinding& Binding : Bindings)
            {
                Handles.push_back(Binding.Handle);
            }
            for (const FDelegateHandle Handle : Handles)
            {
                // Se busca de nuevo: quizá un suscriptor anterior lo dio de baja. Se copia la
                // función por si se da de baja a sí mismo mientras se ejecuta.
                for (const FBinding& Binding : Bindings)
                {
                    if (Binding.Handle == Handle)
                    {
                        const FFunction Function = Binding.Function;
                        Function(Args...);
                        break;
                    }
                }
            }
        }

    private:
        struct FBinding
        {
            FDelegateHandle Handle;
            FFunction Function;
            const void* Object = nullptr;
        };

        FDelegateHandle AddInternal(FFunction Function, const void* Object)
        {
            FDelegateHandle Handle{++LastId};
            Bindings.push_back({Handle, std::move(Function), Object});
            return Handle;
        }

        std::vector<FBinding> Bindings;
        uint64 LastId = 0;
    };
}
