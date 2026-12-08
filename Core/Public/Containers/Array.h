// Array.h — TArray, la lista dinámica del motor.
//
// Por qué un alias y no una clase propia: std::vector ya es contiguo, rápido y bien conocido;
// envolverlo solo añadiría código que mantener. El alias da el nombre al estilo Unreal y deja
// un único punto donde cambiar la implementación si algún día hace falta (por ejemplo, para
// pasar sus reservas por FMemory).
//
// Límite: TArray<bool> NO se puede reflejar. std::vector<bool> guarda bits empaquetados y no
// tiene direcciones de elementos, que es lo que la reflexión necesita. Usa TArray<int32>.
#pragma once

#include <type_traits>
#include <vector>

namespace Faro
{
    template <typename T>
    using TArray = std::vector<T>;

    // TIsTArray<T>::value es true si T es un TArray; ElementType da el tipo de sus elementos.
    template <typename T>
    struct TIsTArray : std::false_type
    {
    };

    template <typename T, typename TAllocator>
    struct TIsTArray<std::vector<T, TAllocator>> : std::true_type
    {
        using ElementType = T;
    };
}
