// WeakObjectPtr.h — TWeakObjectPtr: puntero a un UObject que NO lo mantiene vivo.
//
// Guarda (índice, número de serie) en vez de la dirección. Para obtener el objeto mira la ranura
// del array global: si la serie cambió, el objeto se liberó (y quizá otro ocupa la ranura) y
// devuelve nullptr. Nunca lee la memoria del objeto liberado, así que no puede colgar.
//
// Uso típico: el objetivo de una torreta, el último actor que te golpeó... referencias que no
// deben impedir que ese actor se destruya.
#pragma once

#include <concepts>

#include "Object/GarbageCollector.h"
#include "Object/Object.h"

namespace Faro
{
    template <typename T>
        requires std::derived_from<T, UObject>
    class TWeakObjectPtr
    {
    public:
        TWeakObjectPtr() = default;
        TWeakObjectPtr(T* Object) { Set(Object); } // Implícito a propósito: Weak = Actor;
        TWeakObjectPtr& operator=(T* Object)
        {
            Set(Object);
            return *this;
        }

        // nullptr si se liberó o (por defecto) si está marcado para destruir: un actor destruido
        // ya no es un objetivo válido aunque la recolección aún no lo haya liberado.
        [[nodiscard]] T* Get(bool bEvenIfPendingKill = false) const
        {
            UObject* Object = FUObjectArray::Get().Resolve(Index, Serial);
            if (Object == nullptr || (!bEvenIfPendingKill && Object->IsPendingKill()))
            {
                return nullptr;
            }
            return static_cast<T*>(Object);
        }

        [[nodiscard]] bool IsValid() const { return Get() != nullptr; }
        // ¿Apuntó alguna vez a un objeto que ya no existe? (Distingue "caducado" de "vacío".)
        [[nodiscard]] bool IsStale() const { return Serial != 0 && Get(true) == nullptr; }
        void Reset() noexcept
        {
            Index = -1;
            Serial = 0;
        }

        [[nodiscard]] T* operator->() const { return Get(); }
        [[nodiscard]] explicit operator bool() const { return IsValid(); }

    private:
        void Set(T* Object)
        {
            if (Object == nullptr || Object->GetObjectIndex() < 0)
            {
                Reset();
                return;
            }
            Index = Object->GetObjectIndex();
            Serial = FUObjectArray::Get().GetSerial(Index);
        }

        int32 Index = -1;
        uint32 Serial = 0;
    };
}
