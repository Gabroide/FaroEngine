// GarbageCollector.cpp — FUObjectArray, FReferenceCollector y FGarbageCollector (ver GarbageCollector.h).
#include "Object/GarbageCollector.h"

#include "Profiler.h"
#include "Assert.h"
#include "PlatformTime.h"

namespace Faro
{
    namespace
    {
        bool GIsCollecting = false;
    }

    // --- FUObjectArray ----------------------------------------------------------------------------

    FUObjectArray& FUObjectArray::Get()
    {
        // Nunca se destruye: los objetos que queden al salir del programa (si nadie llamó a
        // DestroyAllObjects) podrían consultarlo desde sus destructores en el cierre estático.
        static FUObjectArray* Instance = new FUObjectArray();
        return *Instance;
    }

    UObject* FUObjectArray::Resolve(int32 Index, uint32 Serial) const noexcept
    {
        if (Index < 0 || static_cast<size_t>(Index) >= Slots.size() || Serial == 0)
        {
            return nullptr;
        }
        const FSlot& Slot = Slots[static_cast<size_t>(Index)];
        return Slot.Serial == Serial ? Slot.Object : nullptr;
    }

    uint32 FUObjectArray::GetSerial(int32 Index) const noexcept
    {
        if (Index < 0 || static_cast<size_t>(Index) >= Slots.size())
        {
            return 0;
        }
        return Slots[static_cast<size_t>(Index)].Serial;
    }

    bool FUObjectArray::IsRegistered(const UObject* Object) const noexcept
    {
        if (Object == nullptr)
        {
            return false;
        }
        // Se busca por contenido de la tabla, no leyendo Object->ObjectIndex: si Object fuese un
        // puntero colgante, leer su memoria ya sería el error que queremos detectar.
        for (const FSlot& Slot : Slots)
        {
            if (Slot.Object == Object)
            {
                return true;
            }
        }
        return false;
    }

    TArray<UObject*> FUObjectArray::GetLiveObjects() const
    {
        TArray<UObject*> Result;
        Result.reserve(static_cast<size_t>(NumLive));
        for (const FSlot& Slot : Slots)
        {
            if (Slot.Object != nullptr)
            {
                Result.push_back(Slot.Object);
            }
        }
        return Result;
    }

    int32 FUObjectArray::Allocate(UObject* Object)
    {
        int32 Index;
        if (!FreeSlots.empty())
        {
            // Reutilizar ranuras mantiene la tabla compacta; la serie distingue al nuevo inquilino.
            Index = FreeSlots.back();
            FreeSlots.pop_back();
        }
        else
        {
            Index = static_cast<int32>(Slots.size());
            Slots.emplace_back();
        }
        Slots[static_cast<size_t>(Index)].Object = Object;
        ++NumLive;
        return Index;
    }

    void FUObjectArray::Free(int32 Index)
    {
        check(Index >= 0 && static_cast<size_t>(Index) < Slots.size());
        FSlot& Slot = Slots[static_cast<size_t>(Index)];
        check(Slot.Object != nullptr);
        Slot.Object = nullptr;
        // Al avanzar la serie, todo TWeakObjectPtr que apuntaba aquí caduca de golpe.
        ++Slot.Serial;
        if (Slot.Serial == 0)
        {
            Slot.Serial = 1; // 0 está reservado para "vacío".
        }
        FreeSlots.push_back(Index);
        --NumLive;
    }

    // --- FReferenceCollector ----------------------------------------------------------------------

    void FReferenceCollector::AddReferencedObject(UObject*& Object)
    {
        if (Object == nullptr)
        {
            return;
        }
#if FARO_DEBUG
        // En Debug se comprueba cada referencia: un puntero que no está en la tabla es memoria
        // liberada o basura. Cuesta O(n) por referencia, por eso solo en Debug.
        checkf(FUObjectArray::Get().IsRegistered(Object),
               "AddReferencedObjects declaró un puntero que no es un objeto vivo (puntero colgante).");
#endif
        if (Object->IsPendingKill())
        {
            // La referencia apuntaba a algo que se va a destruir: se corta aquí, antes de liberarlo.
            Object = nullptr;
            ++NumCleared;
            return;
        }
        if (!Object->HasFlag(EObjectFlags::Reachable))
        {
            Object->Flags = Object->Flags | EObjectFlags::Reachable;
            Pending.push_back(Object);
        }
    }

    // --- FGarbageCollector ------------------------------------------------------------------------

    bool FGarbageCollector::IsCollecting() noexcept
    {
        return GIsCollecting;
    }

    void FGarbageCollector::CollectPeriodically(float DeltaSeconds)
    {
        static float Elapsed = 0.0f; // de todo el programa, como los objetos
        Elapsed += DeltaSeconds;
        if (Elapsed >= PeriodSeconds)
        {
            Elapsed = 0.0f;
            Collect();
        }
    }

    FGarbageCollectionStats FGarbageCollector::Collect()
    {
        FARO_PROFILE_SCOPE(EProfileTrack::GarbageCollection);
        checkf(!GIsCollecting, "Recolección de basura reentrante.");
        GIsCollecting = true;
        const double StartSeconds = FPlatformTime::Seconds();

        FUObjectArray& Array = FUObjectArray::Get();
        FGarbageCollectionStats Stats;
        FReferenceCollector Collector;

        // 1. Marcado desde las raíces.
        for (FUObjectArray::FSlot& Slot : Array.Slots)
        {
            if (Slot.Object == nullptr)
            {
                continue;
            }
            Slot.Object->Flags = Slot.Object->Flags & ~EObjectFlags::Reachable;
        }
        for (FUObjectArray::FSlot& Slot : Array.Slots)
        {
            UObject* Object = Slot.Object;
            if (Object != nullptr && Object->IsRooted() && !Object->IsPendingKill() &&
                !Object->HasFlag(EObjectFlags::Reachable))
            {
                Object->Flags = Object->Flags | EObjectFlags::Reachable;
                Collector.Pending.push_back(Object);
            }
        }
        while (!Collector.Pending.empty())
        {
            UObject* Object = Collector.Pending.back();
            Collector.Pending.pop_back();
            Object->AddReferencedObjects(Collector);
        }

        // 2. Barrido de lo que no se alcanzó.
        std::vector<UObject*> Unreachable;
        for (FUObjectArray::FSlot& Slot : Array.Slots)
        {
            UObject* Object = Slot.Object;
            if (Object == nullptr)
            {
                continue;
            }
            if (Object->HasFlag(EObjectFlags::Reachable))
            {
                Object->Flags = Object->Flags & ~EObjectFlags::Reachable;
                ++Stats.NumReachable;
            }
            else
            {
                Unreachable.push_back(Object);
            }
        }
        Stats.NumClearedReferences = Collector.NumCleared;
        Stats.NumFreed = FreeObjects(Unreachable);

        GIsCollecting = false;
        const double Milliseconds = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;
        FARO_LOG(LogObject, Verbose, "Recolección de basura: {} objetos vivos, {} liberados, {} referencias anuladas, {:.2f} ms.",
                 Stats.NumReachable, Stats.NumFreed, Stats.NumClearedReferences, Milliseconds);
        return Stats;
    }

    int32 FGarbageCollector::DestroyAllObjects()
    {
        checkf(!GIsCollecting, "DestroyAllObjects durante una recolección.");
        GIsCollecting = true;
        std::vector<UObject*> All = FUObjectArray::Get().GetLiveObjects();
        const int32 NumFreed = FreeObjects(All);
        GIsCollecting = false;
        return NumFreed;
    }

    int32 FGarbageCollector::FreeObjects(std::vector<UObject*>& Objects)
    {
        FUObjectArray& Array = FUObjectArray::Get();
        // Tres pasadas (ver la cabecera): avisar a todos, desregistrar a todos, destruir a todos.
        for (UObject* Object : Objects)
        {
            Object->BeginDestroy();
        }
        for (UObject* Object : Objects)
        {
            Array.Free(Object->ObjectIndex);
            Object->ObjectIndex = -1;
        }
        for (UObject* Object : Objects)
        {
            delete Object;
        }
        return static_cast<int32>(Objects.size());
    }
}
