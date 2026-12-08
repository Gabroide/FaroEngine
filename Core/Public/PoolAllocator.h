// PoolAllocator.h — asignador de bloques del mismo tamaño ("pool").
//
// Para objetos pequeños que se crean y destruyen a menudo (partículas, nodos, eventos): todos
// los huecos tienen el tamaño de T y viven en un único bloque contiguo. Los huecos libres forman
// una lista enlazada guardada DENTRO de los propios huecos (no gasta memoria extra), así que
// reservar y liberar son dos asignaciones de punteros. Capacidad fija: New devuelve nullptr
// cuando se llena.
#pragma once

#include <cstddef>
#include <new>
#include <utility>

#include "Assert.h"
#include "CoreTypes.h"
#include "Memory.h"

namespace Faro
{
    template <typename T>
    class TPoolAllocator
    {
    public:
        explicit TPoolAllocator(int32 InCapacity)
            : Capacity(InCapacity)
        {
            check(Capacity > 0);
            Slots = static_cast<FSlot*>(FMemory::Malloc(sizeof(FSlot) * static_cast<size_t>(Capacity),
                                                        alignof(FSlot), __FILE__, __LINE__));
            // Encadenamos todos los huecos: 0 → 1 → 2 → ... → nullptr.
            for (int32 Index = 0; Index < Capacity; ++Index)
            {
                Slots[Index].NextFree = Index + 1 < Capacity ? &Slots[Index + 1] : nullptr;
            }
            FirstFree = Slots;
        }

        ~TPoolAllocator()
        {
            // Destruir el pool con objetos vivos dejaría sus destructores sin llamar.
            (void)ensuref(UsedCount == 0, "El pool se destruye con {} objetos sin liberar.", UsedCount);
            FMemory::Free(Slots);
        }

        TPoolAllocator(const TPoolAllocator&) = delete;
        TPoolAllocator& operator=(const TPoolAllocator&) = delete;

        template <typename... TArgs>
        [[nodiscard]] T* New(TArgs&&... Args)
        {
            if (FirstFree == nullptr)
            {
                return nullptr;
            }
            FSlot* Slot = FirstFree;
            FirstFree = Slot->NextFree;
            ++UsedCount;
            return ::new (static_cast<void*>(Slot->Storage)) T(std::forward<TArgs>(Args)...);
        }

        void Delete(T* Object)
        {
            if (Object == nullptr)
            {
                return;
            }
            checkf(Owns(Object), "Se intenta liberar en un pool un objeto que no pertenece a él.");
            Object->~T();
            FSlot* Slot = reinterpret_cast<FSlot*>(Object);
            Slot->NextFree = FirstFree;
            FirstFree = Slot;
            --UsedCount;
        }

        [[nodiscard]] bool Owns(const T* Object) const noexcept
        {
            const auto* Address = reinterpret_cast<const std::byte*>(Object);
            const auto* Begin = reinterpret_cast<const std::byte*>(Slots);
            const auto* End = reinterpret_cast<const std::byte*>(Slots + Capacity);
            return Address >= Begin && Address < End && (Address - Begin) % sizeof(FSlot) == 0;
        }

        [[nodiscard]] int32 GetUsedCount() const noexcept { return UsedCount; }
        [[nodiscard]] int32 GetCapacity() const noexcept { return Capacity; }

    private:
        // Un hueco es o bien un objeto vivo o bien un enlace al siguiente hueco libre.
        union FSlot
        {
            FSlot* NextFree;
            alignas(T) std::byte Storage[sizeof(T)];
        };

        FSlot* Slots = nullptr;
        FSlot* FirstFree = nullptr;
        int32 Capacity = 0;
        int32 UsedCount = 0;
    };
}
