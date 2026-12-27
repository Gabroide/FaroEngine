// GarbageCollector.h — array global de objetos y recolector de basura de marcado y barrido.
//
// POR QUÉ MARCADO Y BARRIDO (y no conteo de referencias): un actor apunta a su nivel y el nivel
// a sus actores; dos enemigos se apuntan entre sí. Con contadores esos ciclos nunca llegan a cero
// y fugan. Marcar desde las raíces los resuelve solos: lo que no se alcanza, se libera, tenga
// ciclos o no. Además "destruir" un actor es explícito (MarkPendingKill) y el recolector pone a
// nulo las referencias fuertes que quedaban hacia él: nadie se queda con un puntero colgante.
// La justificación completa está en docs/ARQUITECTURA.md.
//
// El algoritmo (FGarbageCollector::Collect):
//  1. MARCADO: se parte de los objetos con la bandera Root. De cada objeto alcanzado se piden
//     sus referencias (AddReferencedObjects) y se marcan, con una pila de trabajo (sin recursión,
//     así una cadena larga de objetos no desborda la pila). Las referencias a objetos marcados
//     para destruir se ponen a nulo y no se siguen.
//  2. BARRIDO: todo objeto registrado que no quedó marcado recibe BeginDestroy; después se
//     liberan sus ranuras (su número de serie avanza: los punteros débiles caducan) y por último
//     se destruyen. En ese orden, ningún BeginDestroy ve memoria ya liberada.
//
// Solo hilo de juego: ni el array ni el recolector son seguros entre hilos.
#pragma once

#include <type_traits>
#include <vector>

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "Object/Object.h"

namespace Faro
{
    // Tabla de todos los objetos vivos. Cada ranura guarda el puntero y un número de serie que
    // aumenta cada vez que la ranura se libera: (índice, serie) identifica un objeto concreto
    // para siempre, aunque la ranura se reutilice después.
    class FUObjectArray
    {
    public:
        [[nodiscard]] static FUObjectArray& Get();

        // Objeto de la ranura Index si su serie sigue siendo Serial; nullptr si ya no existe.
        [[nodiscard]] UObject* Resolve(int32 Index, uint32 Serial) const noexcept;
        [[nodiscard]] uint32 GetSerial(int32 Index) const noexcept;
        // ¿Apunta Object a un objeto registrado? (Comprueba punteros sospechosos en Debug.)
        [[nodiscard]] bool IsRegistered(const UObject* Object) const noexcept;

        [[nodiscard]] int32 GetNumLiveObjects() const noexcept { return NumLive; }
        // Copia de los objetos vivos (para recorrerlos aunque se creen o destruyan otros).
        [[nodiscard]] TArray<UObject*> GetLiveObjects() const;

    private:
        friend class FGarbageCollector;
        friend class UObject;
        friend UObject* NewObjectInternal(UObject* Object, UObject* Outer, FName Name);

        struct FSlot
        {
            UObject* Object = nullptr;
            uint32 Serial = 1; // Empieza en 1: la serie 0 significa "puntero débil vacío".
        };

        int32 Allocate(UObject* Object);
        void Free(int32 Index);

        std::vector<FSlot> Slots;
        std::vector<int32> FreeSlots;
        int32 NumLive = 0;
    };

    // Lo recibe AddReferencedObjects. Las referencias se pasan POR REFERENCIA para que el
    // recolector pueda ponerlas a nulo si apuntan a un objeto marcado para destruir.
    class FReferenceCollector
    {
    public:
        void AddReferencedObject(UObject*& Object);

        template <typename T>
            requires std::is_base_of_v<UObject, T> && (!std::is_same_v<T, UObject>)
        void AddReferencedObject(T*& Object)
        {
            // T*& no se convierte en UObject*&: se pasa una copia y se copia el nulo de vuelta.
            UObject* Base = Object;
            AddReferencedObject(Base);
            if (Base == nullptr)
            {
                Object = nullptr;
            }
        }

        // Las entradas que apuntaban a objetos destruidos quedan a nulo (no se borran: el
        // dueño decide si compacta su lista).
        template <typename T>
            requires std::is_base_of_v<UObject, T>
        void AddReferencedObjects(TArray<T*>& Objects)
        {
            for (T*& Object : Objects)
            {
                AddReferencedObject(Object);
            }
        }

    private:
        friend class FGarbageCollector;
        FReferenceCollector() = default;

        std::vector<UObject*> Pending; // Alcanzados y aún por recorrer.
        int32 NumCleared = 0;
    };

    // Resultado de una recolección (para el registro, las pruebas y el medidor de rendimiento).
    struct FGarbageCollectionStats
    {
        int32 NumReachable = 0;        // Objetos que siguen vivos.
        int32 NumFreed = 0;            // Objetos liberados.
        int32 NumClearedReferences = 0; // Referencias fuertes puestas a nulo (apuntaban a destruidos).
    };

    class FGarbageCollector
    {
    public:
        // Marca desde las raíces y libera lo inalcanzable. No se puede llamar dentro de otra
        // recolección ni durante el tick del mundo (lo comprueba quien la invoca).
        static FGarbageCollectionStats Collect();

        // Lo mismo, cada PeriodSeconds: lo llama el juego en cada fotograma, antes de avanzar el mundo. Sin esto, lo que se
        // destruye durante una partida larga no se libera hasta cerrarla.
        static constexpr float PeriodSeconds = 30.0f;
        static void CollectPeriodically(float DeltaSeconds);

        // Libera TODOS los objetos, raíces incluidas (al cerrar el programa y en las pruebas).
        static int32 DestroyAllObjects();

        [[nodiscard]] static bool IsCollecting() noexcept;

    private:
        static int32 FreeObjects(std::vector<UObject*>& Objects);
    };

    // Atajo legible.
    inline FGarbageCollectionStats CollectGarbage() { return FGarbageCollector::Collect(); }
}
