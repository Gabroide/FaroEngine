// Object.cpp — UObject y NewObject (ver Object.h).
#include "Object/Object.h"

#include <format>
#include <unordered_map>

#include "Assert.h"
#include "Object/GarbageCollector.h"

FARO_DEFINE_LOG_CATEGORY(LogObject, Log);

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UObject);

    UObject::~UObject()
    {
        if (ObjectIndex >= 0)
        {
            // Solo pasa si alguien hizo `delete` a mano: el recolector desregistra antes de
            // destruir. Liberar la ranura evita que un puntero débil devuelva memoria muerta.
            FARO_LOG(LogObject, Error, "El objeto {} se destruyó a mano; usa MarkPendingKill y deja que lo libere el recolector.",
                     Name);
            FUObjectArray::Get().Free(ObjectIndex);
            ObjectIndex = -1;
        }
    }

    FString UObject::GetPathName() const
    {
        if (Outer == nullptr)
        {
            return Name.ToString();
        }
        FString Path = Outer->GetPathName();
        Path.AppendChar('.');
        Path.Append(Name.ToString().View());
        return Path;
    }

    void UObject::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Collector.AddReferencedObject(Outer);
    }

    UObject* NewObjectInternal(UObject* Object, UObject* Outer, FName Name)
    {
        check(Object != nullptr);
        checkf(!FGarbageCollector::IsCollecting(), "No se pueden crear objetos durante una recolección.");

        if (Name.IsNone())
        {
            // "Clase_N" con un contador por clase: nombres legibles en voz alta y estables
            // dentro de una sesión ("AActor_3" se entiende mejor que una dirección de memoria).
            static std::unordered_map<uint32, int32> CountersByClass;
            const UClass& Class = Object->GetClass();
            const int32 Number = CountersByClass[Class.GetName().GetIndex()]++;
            Name = FName(std::string_view(std::format("{}_{}", Class.GetName(), Number)));
        }

        Object->Name = Name;
        Object->Outer = Outer;
        Object->ObjectIndex = FUObjectArray::Get().Allocate(Object);
        Object->PostInitProperties();
        return Object;
    }

    UObject* NewObject(const UClass& Class, UObject* Outer, FName Name)
    {
        if (!Class.IsChildOf(UObject::StaticClass()))
        {
            FARO_LOG(LogObject, Error, "No se puede crear un objeto de la clase {}: no deriva de UObject.", Class.GetName());
            return nullptr;
        }
        void* Instance = Class.ConstructInstance();
        if (Instance == nullptr)
        {
            FARO_LOG(LogObject, Error, "No se puede crear un objeto de la clase {}: es abstracta o no tiene constructor por defecto.",
                     Class.GetName());
            return nullptr;
        }
        // ConstructInstance da la dirección del objeto completo; la reflexión sabe ajustarla a
        // la parte UObject aunque haya herencia múltiple.
        UObject* Object = static_cast<UObject*>(Class.CastToAncestor(Instance, UObject::StaticClass()));
        return NewObjectInternal(Object, Outer, Name);
    }
}
