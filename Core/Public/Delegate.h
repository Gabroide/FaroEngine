// Delegate.h — delegado multidifusión: "avísame cuando pase X".
//
// Por qué existe: la plataforma detecta cosas (cambio de alto contraste, de DPI, de tamaño de
// ventana) que interesan a módulos que la plataforma no conoce (Renderer, Editor, UI del juego).
// Con un delegado, quien detecta el cambio no depende de quien lo escucha: cada interesado se
// suscribe con Add y se da de baja con Remove usando el identificador devuelto.
//
// Uso:
//     TMulticastDelegate<int32, int32> OnResized;
//     FDelegateHandle Handle = OnResized.Add([](int32 W, int32 H) { ... });
//     OnResized.Broadcast(800, 600);
//     OnResized.Remove(Handle);
//
// No es seguro entre hilos: se usa desde el hilo principal (el de la ventana y el bucle).
#pragma once

#include <functional>
#include <utility>
#include <vector>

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

    template <typename... TArgs>
    class TMulticastDelegate
    {
    public:
        using FFunction = std::function<void(TArgs...)>;

        FDelegateHandle Add(FFunction Function)
        {
            FDelegateHandle Handle{++LastId};
            Bindings.push_back({Handle, std::move(Function)});
            return Handle;
        }

        // Devuelve true si la suscripción existía. Se puede llamar durante un Broadcast.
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

        void Clear() noexcept { Bindings.clear(); }
        [[nodiscard]] bool IsBound() const noexcept { return !Bindings.empty(); }
        [[nodiscard]] size_t Num() const noexcept { return Bindings.size(); }

        // Llama a todos los suscriptores en orden de suscripción. Se trabaja sobre una copia para
        // que un suscriptor pueda darse de baja (o dar de alta a otro) sin invalidar el recorrido.
        void Broadcast(TArgs... Args) const
        {
            const std::vector<FBinding> Snapshot = Bindings;
            for (const FBinding& Binding : Snapshot)
            {
                Binding.Function(Args...);
            }
        }

    private:
        struct FBinding
        {
            FDelegateHandle Handle;
            FFunction Function;
        };

        std::vector<FBinding> Bindings;
        uint64 LastId = 0;
    };
}
