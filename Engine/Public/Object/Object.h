// Object.h — UObject: la base de todo objeto de juego con identidad (actores, niveles, mundos...).
//
// Un UObject aporta cuatro cosas que un objeto C++ normal no tiene:
//  1. Reflexión con la clase REAL (GetClass() es virtual): el editor y la serialización ven
//     todas sus propiedades aunque solo tengan un puntero a la base.
//  2. Nombre y "Outer" (el objeto que lo contiene: un actor está dentro de un nivel, un nivel
//     dentro de un mundo). Con ellos se forma su ruta: "MiMundo.Persistente.Faro_1".
//  3. Una ranura en el array global de objetos (FUObjectArray): índice + número de serie. Así
//     un puntero débil (TWeakObjectPtr) sabe si el objeto sigue vivo sin tocar su memoria.
//  4. Vida gestionada por el recolector de basura (GarbageCollector.h): no se hace `delete` a
//     mano. Se crea con NewObject y se libera solo cuando nadie lo alcanza desde una raíz.
//
// Cómo declarar las referencias a otros objetos (lo que el recolector sigue):
//
//   class UInventory : public UObject
//   {
//       FARO_CLASS(UInventory, UObject)
//   public:
//       void AddReferencedObjects(FReferenceCollector& Collector) override
//       {
//           Super::AddReferencedObjects(Collector);  // ¡No olvidar a la base!
//           Collector.AddReferencedObject(Owner);    // UObject*& : puede ponerlo a nulo.
//           Collector.AddReferencedObjects(Items);   // TArray<UItem*>&
//       }
//       UObject* Owner = nullptr;
//       TArray<UItem*> Items;
//   };
//
// Un puntero que NO se declara ahí no mantiene vivo al objeto y puede quedar colgando tras una
// recolección: para referencias que no deben mantener vivo a nadie, usa TWeakObjectPtr.
#pragma once

#include <concepts>
#include <span>

#include "CoreTypes.h"
#include "Log.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"
#include "String/Name.h"

FARO_DECLARE_ENGINE_LOG_CATEGORY(LogObject);

namespace Faro
{
    class FReferenceCollector;

    // Banderas de estado de un objeto (combinables).
    enum class EObjectFlags : uint32
    {
        None = 0,
        // Raíz del recolector: vivo pase lo que pase (salvo que se marque para destruir).
        Root = 1u << 0,
        // Marcado para destruir: IsValid() da falso, las referencias fuertes a él se ponen a
        // nulo en la siguiente recolección y entonces se libera.
        PendingKill = 1u << 1,
        // Uso interno del recolector durante la fase de marcado.
        Reachable = 1u << 2,
    };

    [[nodiscard]] constexpr EObjectFlags operator|(EObjectFlags A, EObjectFlags B) noexcept
    {
        return static_cast<EObjectFlags>(static_cast<uint32>(A) | static_cast<uint32>(B));
    }
    [[nodiscard]] constexpr EObjectFlags operator&(EObjectFlags A, EObjectFlags B) noexcept
    {
        return static_cast<EObjectFlags>(static_cast<uint32>(A) & static_cast<uint32>(B));
    }
    [[nodiscard]] constexpr EObjectFlags operator~(EObjectFlags A) noexcept
    {
        return static_cast<EObjectFlags>(~static_cast<uint32>(A));
    }

    // Si un objeto atiende un evento que no es una función de C++ (UObject::MatchDynamicEvent).
    enum class EDynamicEventMatch : uint8
    {
        NotFound,
        WrongParameters,
        Ok,
    };

    class UObject
    {
        FARO_CLASS(UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UObject", "objeto"),
                           FARO_TEXT("Tipos", "UObject.Description",
                                     "Base de todo objeto del juego con nombre, reflexión y recolección de basura."))
    public:
        UObject() = default;
        // Virtual: el recolector destruye a través de UObject*. Si el objeto sigue registrado
        // (alguien hizo `delete` a mano), libera su ranura y lo registra como error.
        virtual ~UObject();
        UObject(const UObject&) = delete;
        UObject& operator=(const UObject&) = delete;

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        [[nodiscard]] UObject* GetOuter() const noexcept { return Outer; }
        // "Mundo.Nivel.Actor": la cadena de Outer de fuera a dentro, separada por puntos.
        [[nodiscard]] FString GetPathName() const;

        // Primer Outer (subiendo) que es de tipo T; nullptr si no hay.
        template <typename T>
        [[nodiscard]] T* GetTypedOuter() const
        {
            for (UObject* Current = Outer; Current != nullptr; Current = Current->Outer)
            {
                if (T* Typed = dynamic_cast<T*>(Current))
                {
                    return Typed;
                }
            }
            return nullptr;
        }

        [[nodiscard]] bool IsA(const UClass& Class) const { return GetClass().IsChildOf(Class); }
        template <typename T>
        [[nodiscard]] bool IsA() const
        {
            return IsA(T::StaticClass());
        }

        // --- Raíces y destrucción ------------------------------------------------------------
        void AddToRoot() noexcept { Flags = Flags | EObjectFlags::Root; }
        void RemoveFromRoot() noexcept { Flags = Flags & ~EObjectFlags::Root; }
        [[nodiscard]] bool IsRooted() const noexcept { return HasFlag(EObjectFlags::Root); }
        // No libera nada ahora: lo hará la próxima recolección. Es la forma segura de "borrar".
        void MarkPendingKill() noexcept { Flags = Flags | EObjectFlags::PendingKill; }
        [[nodiscard]] bool IsPendingKill() const noexcept { return HasFlag(EObjectFlags::PendingKill); }
        [[nodiscard]] bool HasFlag(EObjectFlags Flag) const noexcept { return (Flags & Flag) != EObjectFlags::None; }

        // Ranura en FUObjectArray (-1 si no está registrado) y su número de serie.
        [[nodiscard]] int32 GetObjectIndex() const noexcept { return ObjectIndex; }

        // Declara al recolector los UObject a los que este objeto apunta (ver arriba). La base
        // declara el Outer: un objeto mantiene vivo a su contenedor, no al revés.
        virtual void AddReferencedObjects(FReferenceCollector& Collector);

        // El editor acaba de escribir por reflexión la propiedad PropertyName (la de primer nivel,
        // aunque se cambiara un campo interior). La reflexión escribe la variable a secas, sin pasar
        // por ningún Set...: quien tenga estado derivado de ella lo rehace aquí.
        virtual void PostEditChangeProperty(FName PropertyName) { static_cast<void>(PropertyName); }

        // Eventos con nombre que no están en la reflexión porque no son de C++: los de un grafo (11B).
        // Los delegados dinámicos preguntan aquí cuando la clase no tiene una función con ese nombre.
        [[nodiscard]] virtual EDynamicEventMatch MatchDynamicEvent(FName EventName, std::span<const EPropertyType> ParameterTypes) const
        {
            static_cast<void>(EventName);
            static_cast<void>(ParameterTypes);
            return EDynamicEventMatch::NotFound;
        }
        // Falso si nadie lo atendió.
        virtual bool InvokeDynamicEvent(FName EventName, std::span<const FValue> Arguments)
        {
            static_cast<void>(EventName);
            static_cast<void>(Arguments);
            return false;
        }

    protected:
        // Tras NewObject, con Name y Outer ya asignados (en el constructor aún no lo están).
        virtual void PostInitProperties() {}
        // Justo antes de liberar. Todos los objetos que se liberan en la misma recolección
        // siguen en memoria en este momento, pero no se debe crear ninguno nuevo.
        virtual void BeginDestroy() {}

    private:
        friend class FUObjectArray;
        friend class FGarbageCollector;
        friend class FReferenceCollector;
        friend UObject* NewObjectInternal(UObject* Object, UObject* Outer, FName Name);

        FName Name;
        UObject* Outer = nullptr;
        EObjectFlags Flags = EObjectFlags::None;
        int32 ObjectIndex = -1;
    };

    // ¿Puntero no nulo a un objeto que no está marcado para destruir?
    [[nodiscard]] inline bool IsValid(const UObject* Object) noexcept
    {
        return Object != nullptr && !Object->IsPendingKill();
    }

    template <typename T, typename TFrom>
        requires std::derived_from<T, UObject> && std::derived_from<TFrom, UObject>
    [[nodiscard]] T* Cast(TFrom* Object)
    {
        return dynamic_cast<T*>(Object);
    }

    // Registra un objeto recién construido (uso interno de NewObject).
    UObject* NewObjectInternal(UObject* Object, UObject* Outer, FName Name);

    // Crea un objeto de la clase indicada (tiene que derivar de UObject y poder construirse por
    // defecto; si no, devuelve nullptr y lo registra). Sin nombre, se genera "Clase_N".
    [[nodiscard]] UObject* NewObject(const UClass& Class, UObject* Outer = nullptr, FName Name = FName());

    template <typename T>
        requires std::derived_from<T, UObject>
    [[nodiscard]] T* NewObject(UObject* Outer = nullptr, FName Name = FName())
    {
        T* Object = new T();
        NewObjectInternal(Object, Outer, Name);
        return Object;
    }
}
