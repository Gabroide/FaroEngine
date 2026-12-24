// CollisionWorld.h — conjunto de cuerpos colocados, con búsqueda de contactos y consultas.
//
// Une las dos fases: el árbol de cajas (DynamicBvh.h) propone candidatos y la fase estrecha
// (Collision.h) los confirma. No mueve nada: de eso se encarga FPhysicsWorld (PhysicsWorld.h).
//
// No es seguro entre hilos: no se puede modificar mientras otro hilo consulta.
#pragma once

#include <span>

#include "Collision.h"
#include "DynamicBvh.h"

namespace Faro::Physics
{
    // Identifica un cuerpo. La generación evita que el identificador de un cuerpo quitado sirva, por
    // accidente, para el que reutilice su hueco.
    struct FCollisionBodyId
    {
        int32 Index = -1;
        uint32 Generation = 0;

        [[nodiscard]] constexpr bool IsValid() const noexcept { return Index >= 0; }
        [[nodiscard]] constexpr bool operator==(const FCollisionBodyId&) const noexcept = default;
    };

    // Filtro por bits: dos cuerpos colisionan si cada uno acepta alguna de las categorías del otro.
    struct FCollisionFilter
    {
        uint32 Category = 1;
        uint32 Mask = 0xFFFFFFFFu;
        // Parte de Mask que además choca; con el resto solo hay solape (ver CollisionProfile.h).
        uint32 BlockMask = 0xFFFFFFFFu;

        [[nodiscard]] constexpr bool Accepts(const FCollisionFilter& Other) const noexcept
        {
            return (Mask & Other.Category) != 0 && (Other.Mask & Category) != 0;
        }
        [[nodiscard]] constexpr bool Blocks(const FCollisionFilter& Other) const noexcept
        {
            return Accepts(Other) && (BlockMask & Other.Category) != 0 && (Other.BlockMask & Category) != 0;
        }
    };

    struct FCollisionBodyDesc
    {
        FShapePtr Shape;
        FPose Pose;
        FCollisionFilter Filter;
        // Dos cuerpos estáticos no se comprueban entre sí: el escenario no choca consigo mismo.
        bool bStatic = false;
        // Libre para quien crea el cuerpo (por ejemplo, su componente).
        void* UserData = nullptr;
    };

    struct FQueryFilter
    {
        // Categorías que se buscan.
        uint32 Mask = 0xFFFFFFFFu;
        // Si no es 0, solo cuentan los cuerpos que bloquean esta categoría.
        uint32 BlockedCategory = 0;
        // Cuerpo que se salta: casi siempre, quien hace la consulta.
        FCollisionBodyId Ignored;
    };

    struct FHitResult : FShapeHit
    {
        FCollisionBodyId Body;
        // Centímetros recorridos hasta el impacto.
        float Distance = 0.0f;
    };

    // Dos cuerpos cercanos que se aceptan entre sí, aún sin confirmar. IndexA < IndexB.
    struct FBodyPair
    {
        int32 IndexA = -1;
        int32 IndexB = -1;

        [[nodiscard]] constexpr auto operator<=>(const FBodyPair&) const noexcept = default;
    };

    struct FBodyContact
    {
        FCollisionBodyId BodyA;
        FCollisionBodyId BodyB;
        FContactManifold Manifold;
    };

    class FCollisionWorld
    {
    public:
        // Devuelve un identificador no válido si Desc no trae forma.
        FCollisionBodyId AddBody(const FCollisionBodyDesc& Desc);
        // Devuelve false si el cuerpo ya no existe.
        bool RemoveBody(FCollisionBodyId Id);
        bool SetPose(FCollisionBodyId Id, const FPose& Pose);
        bool SetFilter(FCollisionBodyId Id, const FCollisionFilter& Filter);
        // Cambia la forma sin cambiar de identificador. Devuelve false también si Shape es nullptr.
        bool SetShape(FCollisionBodyId Id, FShapePtr Shape);
        // nullptr si el cuerpo ya no existe. El puntero deja de valer al añadir cuerpos.
        [[nodiscard]] const FCollisionBodyDesc* FindBody(FCollisionBodyId Id) const;
        [[nodiscard]] int32 GetBodyCount() const noexcept { return Tree.GetProxyCount(); }

        // Todos los contactos entre cuerpos, siempre en el mismo orden para el mismo estado.
        void ComputeContacts(TArray<FBodyContact>& OutContacts, float MaxDistance = 0.0f) const;

        // Pares candidatos, sin repetir y en orden. Margins tiene un valor por índice de cuerpo: los
        // centímetros que se agranda su caja o, si es negativo, "este no se ha movido". Los pares en los
        // que ninguno se ha movido se omiten: es lo que hace que un cuerpo dormido no cueste nada.
        void FindPairs(TArray<FBodyPair>& OutPairs, std::span<const float> Margins) const;

        // Las variantes "Single" dan el primer impacto; las "All", el primero con cada cuerpo, ordenados
        // del más cercano al más lejano. Las que devuelven bool dicen si hubo alguno.
        bool RaycastSingle(const FVector3& Start, const FVector3& End, FHitResult& OutHit, const FQueryFilter& Filter = {}) const;
        bool RaycastAll(const FVector3& Start, const FVector3& End, TArray<FHitResult>& OutHits, const FQueryFilter& Filter = {}) const;
        // Desplaza la forma desde Start hasta la posición End, sin girarla.
        bool SweepSingle(const FConvexShape& Shape, const FPose& Start, const FVector3& End, FHitResult& OutHit,
                         const FQueryFilter& Filter = {}) const;
        bool SweepAll(const FConvexShape& Shape, const FPose& Start, const FVector3& End, TArray<FHitResult>& OutHits,
                      const FQueryFilter& Filter = {}) const;
        // Cuerpos que tocan una forma colocada en el mundo.
        bool OverlapAll(const FCollisionShape& Shape, const FPose& Pose, TArray<FCollisionBodyId>& OutBodies,
                        const FQueryFilter& Filter = {}) const;

    private:
        struct FBody
        {
            FCollisionBodyDesc Desc;
            int32 Proxy = FDynamicBvh::InvalidIndex; // InvalidIndex = hueco libre.
            uint32 Generation = 0;
        };

        [[nodiscard]] const FBody& GetBodyOfProxy(int32 Proxy) const
        {
            return Bodies[static_cast<size_t>(Tree.GetUserData(Proxy))];
        }
        [[nodiscard]] FCollisionBodyId GetIdOfProxy(int32 Proxy) const
        {
            return {Tree.GetUserData(Proxy), GetBodyOfProxy(Proxy).Generation};
        }
        [[nodiscard]] bool PassesFilter(int32 Proxy, const FQueryFilter& Filter) const
        {
            const FCollisionFilter& Body = GetBodyOfProxy(Proxy).Desc.Filter;
            return (Body.Category & Filter.Mask) != 0 &&
                   (Filter.BlockedCategory == 0 || (Body.Mask & Body.BlockMask & Filter.BlockedCategory) != 0) &&
                   GetIdOfProxy(Proxy) != Filter.Ignored;
        }

        // Recorrido común de rayos y barridos. Test(cuerpo, impacto, tiempo máximo) prueba un cuerpo.
        template <typename TTest>
        bool CastSingle(const FVector3& Center, const FVector3& Delta, const FVector3& HalfExtent, const FQueryFilter& Filter,
                        FHitResult& OutHit, TTest&& Test) const;
        template <typename TTest>
        bool CastAll(const FVector3& Center, const FVector3& Delta, const FVector3& HalfExtent, const FQueryFilter& Filter,
                     TArray<FHitResult>& OutHits, TTest&& Test) const;

        TArray<FBody> Bodies;
        TArray<int32> FreeSlots;
        FDynamicBvh Tree;
    };
}
