// LinearAllocator.h — asignador lineal ("bump allocator"), pensado para datos de un fotograma.
//
// Reserva un bloque grande una vez y entrega trozos avanzando un puntero: reservar es sumar un
// número, y liberar es volver el puntero al principio con Reset() al acabar el fotograma.
// No se puede liberar un trozo suelto ni se llaman destructores: por eso New<T> exige tipos
// trivialmente destructibles (vectores, matrices, structs de datos planos).
//
// Uso típico:
//   FLinearAllocator FrameMemory(1024 * 1024);
//   cada fotograma: FrameMemory.Reset(); ... auto* Items = FrameMemory.NewArray<FVector3>(Count);
#pragma once

#include <new>
#include <type_traits>
#include <utility>

#include "CoreTypes.h"

namespace Faro
{
    class FLinearAllocator
    {
    public:
        explicit FLinearAllocator(size_t InCapacityBytes);
        ~FLinearAllocator();
        FLinearAllocator(const FLinearAllocator&) = delete;
        FLinearAllocator& operator=(const FLinearAllocator&) = delete;

        // Devuelve nullptr si no queda sitio: el llamante decide si es un error o si recurre a
        // otra memoria. Alignment debe ser potencia de dos.
        [[nodiscard]] void* Allocate(size_t Size, size_t Alignment = alignof(std::max_align_t)) noexcept;

        template <typename T, typename... TArgs>
        [[nodiscard]] T* New(TArgs&&... Args)
        {
            static_assert(std::is_trivially_destructible_v<T>,
                          "FLinearAllocator no llama destructores: usa solo tipos trivialmente destructibles.");
            void* Memory = Allocate(sizeof(T), alignof(T));
            return Memory != nullptr ? ::new (Memory) T(std::forward<TArgs>(Args)...) : nullptr;
        }

        // Reserva Count elementos inicializados por valor (ceros para tipos numéricos).
        template <typename T>
        [[nodiscard]] T* NewArray(size_t Count)
        {
            static_assert(std::is_trivially_destructible_v<T>,
                          "FLinearAllocator no llama destructores: usa solo tipos trivialmente destructibles.");
            void* Memory = Allocate(sizeof(T) * Count, alignof(T));
            if (Memory == nullptr)
            {
                return nullptr;
            }
            T* Array = static_cast<T*>(Memory);
            for (size_t Index = 0; Index < Count; ++Index)
            {
                ::new (Array + Index) T();
            }
            return Array;
        }

        // Invalida TODO lo reservado hasta ahora. En Debug rellena con 0xCD para que un puntero
        // antiguo que se siga usando dé valores absurdos y el error se note enseguida.
        void Reset() noexcept;

        [[nodiscard]] size_t GetUsedBytes() const noexcept { return Offset; }
        [[nodiscard]] size_t GetCapacityBytes() const noexcept { return Capacity; }
        // Máximo uso alcanzado desde la creación: sirve para ajustar la capacidad.
        [[nodiscard]] size_t GetPeakBytes() const noexcept { return Peak; }

    private:
        uint8* Buffer = nullptr;
        size_t Capacity = 0;
        size_t Offset = 0;
        size_t Peak = 0;
    };
}
