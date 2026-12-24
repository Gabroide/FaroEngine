// CollisionWorld.cpp — altas, bajas y consultas del mundo de colisión (ver CollisionWorld.h).
#include "CollisionWorld.h"

#include <algorithm>
#include <utility>

#include "Assert.h"

namespace Faro::Physics
{
    namespace
    {
        // Orden de los impactos. El índice del cuerpo desempata para que el resultado no dependa del árbol.
        bool ComesBefore(const FHitResult& L, const FHitResult& R)
        {
            if (L.Time != R.Time)
            {
                return L.Time < R.Time;
            }
            if (L.PenetrationDepth != R.PenetrationDepth)
            {
                return L.PenetrationDepth > R.PenetrationDepth;
            }
            return L.Body.Index < R.Body.Index;
        }
    }

    FCollisionBodyId FCollisionWorld::AddBody(const FCollisionBodyDesc& Desc)
    {
        if (!Desc.Shape)
        {
            return {};
        }
        int32 Index = static_cast<int32>(Bodies.size());
        if (FreeSlots.empty())
        {
            Bodies.emplace_back();
        }
        else
        {
            Index = FreeSlots.back();
            FreeSlots.pop_back();
        }
        FBody& Body = Bodies[static_cast<size_t>(Index)];
        Body.Desc = Desc;
        Body.Desc.Pose.Rotation = Desc.Pose.Rotation.GetNormalized();
        Body.Proxy = Tree.Insert(Desc.Shape->ComputeBounds(Body.Desc.Pose), Index);
        return {Index, Body.Generation};
    }

    const FCollisionBodyDesc* FCollisionWorld::FindBody(FCollisionBodyId Id) const
    {
        if (Id.Index < 0 || Id.Index >= static_cast<int32>(Bodies.size()))
        {
            return nullptr;
        }
        const FBody& Body = Bodies[static_cast<size_t>(Id.Index)];
        return Body.Proxy != FDynamicBvh::InvalidIndex && Body.Generation == Id.Generation ? &Body.Desc : nullptr;
    }

    bool FCollisionWorld::RemoveBody(FCollisionBodyId Id)
    {
        if (!FindBody(Id))
        {
            return false;
        }
        FBody& Body = Bodies[static_cast<size_t>(Id.Index)];
        Tree.Remove(Body.Proxy);
        Body.Proxy = FDynamicBvh::InvalidIndex;
        Body.Desc = {};
        ++Body.Generation;
        FreeSlots.push_back(Id.Index);
        return true;
    }

    bool FCollisionWorld::SetPose(FCollisionBodyId Id, const FPose& Pose)
    {
        if (!FindBody(Id))
        {
            return false;
        }
        FBody& Body = Bodies[static_cast<size_t>(Id.Index)];
        Body.Desc.Pose = {Pose.Position, Pose.Rotation.GetNormalized()};
        Tree.Move(Body.Proxy, Body.Desc.Shape->ComputeBounds(Body.Desc.Pose));
        return true;
    }

    bool FCollisionWorld::SetFilter(FCollisionBodyId Id, const FCollisionFilter& Filter)
    {
        if (!FindBody(Id))
        {
            return false;
        }
        Bodies[static_cast<size_t>(Id.Index)].Desc.Filter = Filter;
        return true;
    }

    bool FCollisionWorld::SetShape(FCollisionBodyId Id, FShapePtr Shape)
    {
        if (!FindBody(Id) || !Shape)
        {
            return false;
        }
        FBody& Body = Bodies[static_cast<size_t>(Id.Index)];
        Body.Desc.Shape = std::move(Shape);
        Tree.Move(Body.Proxy, Body.Desc.Shape->ComputeBounds(Body.Desc.Pose));
        return true;
    }

    void FCollisionWorld::FindPairs(TArray<FBodyPair>& OutPairs, std::span<const float> Margins) const
    {
        check(Margins.size() == Bodies.size());
        OutPairs.clear();
        for (int32 Index = 0; Index < static_cast<int32>(Bodies.size()); ++Index)
        {
            const FBody& Body = Bodies[static_cast<size_t>(Index)];
            const float Margin = Margins[static_cast<size_t>(Index)];
            if (Body.Proxy == FDynamicBvh::InvalidIndex || Margin < 0.0f)
            {
                continue;
            }
            Tree.Query(Body.Desc.Shape->ComputeBounds(Body.Desc.Pose).Expand(Margin),
                       [&](int32 Proxy)
                       {
                           const int32 Other = Tree.GetUserData(Proxy);
                           const FCollisionBodyDesc& OtherDesc = GetBodyOfProxy(Proxy).Desc;
                           if (Other != Index && !(Body.Desc.bStatic && OtherDesc.bStatic) &&
                               Body.Desc.Filter.Accepts(OtherDesc.Filter))
                           {
                               OutPairs.push_back({std::min(Index, Other), std::max(Index, Other)});
                           }
                           return true;
                       });
        }
        // Se ordena por cuerpo y no por hoja: así el resultado no depende de cómo se construyó el árbol.
        // Los dos cuerpos pueden haber encontrado el mismo par, cada uno con su margen.
        std::sort(OutPairs.begin(), OutPairs.end());
        OutPairs.erase(std::unique(OutPairs.begin(), OutPairs.end()), OutPairs.end());
    }

    void FCollisionWorld::ComputeContacts(TArray<FBodyContact>& OutContacts, float MaxDistance) const
    {
        OutContacts.clear();
        TArray<FBodyPair> Pairs;
        FindPairs(Pairs, TArray<float>(Bodies.size(), MaxDistance));

        TArray<FContactManifold> Manifolds;
        for (const auto& [IndexA, IndexB] : Pairs)
        {
            const FBody& A = Bodies[static_cast<size_t>(IndexA)];
            const FBody& B = Bodies[static_cast<size_t>(IndexB)];
            Collide(*A.Desc.Shape, A.Desc.Pose, *B.Desc.Shape, B.Desc.Pose, Manifolds, MaxDistance);
            for (const FContactManifold& Manifold : Manifolds)
            {
                OutContacts.push_back({{IndexA, A.Generation}, {IndexB, B.Generation}, Manifold});
            }
        }
    }

    template <typename TTest>
    bool FCollisionWorld::CastSingle(const FVector3& Center, const FVector3& Delta, const FVector3& HalfExtent,
                                     const FQueryFilter& Filter, FHitResult& OutHit, TTest&& Test) const
    {
        bool bFound = false;
        float MaxTime = 1.0f;
        FHitResult Best;
        Tree.Cast(Center, Delta, HalfExtent,
                  [&](int32 Proxy)
                  {
                      FHitResult Hit;
                      if (PassesFilter(Proxy, Filter) && Test(GetBodyOfProxy(Proxy).Desc, Hit, MaxTime))
                      {
                          Hit.Body = GetIdOfProxy(Proxy);
                          if (!bFound || ComesBefore(Hit, Best))
                          {
                              Best = Hit;
                              MaxTime = Hit.Time;
                              bFound = true;
                          }
                      }
                      return MaxTime;
                  });
        if (bFound)
        {
            OutHit = Best;
            OutHit.Distance = Best.Time * Delta.Length();
        }
        return bFound;
    }

    template <typename TTest>
    bool FCollisionWorld::CastAll(const FVector3& Center, const FVector3& Delta, const FVector3& HalfExtent,
                                  const FQueryFilter& Filter, TArray<FHitResult>& OutHits, TTest&& Test) const
    {
        OutHits.clear();
        Tree.Cast(Center, Delta, HalfExtent,
                  [&](int32 Proxy)
                  {
                      FHitResult Hit;
                      if (PassesFilter(Proxy, Filter) && Test(GetBodyOfProxy(Proxy).Desc, Hit, 1.0f))
                      {
                          Hit.Body = GetIdOfProxy(Proxy);
                          Hit.Distance = Hit.Time * Delta.Length();
                          OutHits.push_back(Hit);
                      }
                      return 1.0f;
                  });
        std::sort(OutHits.begin(), OutHits.end(), ComesBefore);
        return !OutHits.empty();
    }

    bool FCollisionWorld::RaycastSingle(const FVector3& Start, const FVector3& End, FHitResult& OutHit, const FQueryFilter& Filter) const
    {
        const FVector3 Delta = End - Start;
        return CastSingle(Start, Delta, FVector3::Zero, Filter, OutHit, [&](const FCollisionBodyDesc& Body, FHitResult& Hit, float MaxTime)
                          { return Raycast(*Body.Shape, Body.Pose, Start, Delta, Hit, MaxTime); });
    }

    bool FCollisionWorld::RaycastAll(const FVector3& Start, const FVector3& End, TArray<FHitResult>& OutHits,
                                     const FQueryFilter& Filter) const
    {
        const FVector3 Delta = End - Start;
        return CastAll(Start, Delta, FVector3::Zero, Filter, OutHits, [&](const FCollisionBodyDesc& Body, FHitResult& Hit, float MaxTime)
                       { return Raycast(*Body.Shape, Body.Pose, Start, Delta, Hit, MaxTime); });
    }

    bool FCollisionWorld::SweepSingle(const FConvexShape& Shape, const FPose& Start, const FVector3& End, FHitResult& OutHit,
                                      const FQueryFilter& Filter) const
    {
        const FVector3 Delta = End - Start.Position;
        const FAabb Bounds = Shape.ComputeBounds(Start).Expand(SweepSkin);
        return CastSingle(Bounds.GetCenter(), Delta, Bounds.GetHalfExtent(), Filter, OutHit,
                          [&](const FCollisionBodyDesc& Body, FHitResult& Hit, float MaxTime)
                          { return Sweep(Shape, Start, Delta, *Body.Shape, Body.Pose, Hit, MaxTime); });
    }

    bool FCollisionWorld::SweepAll(const FConvexShape& Shape, const FPose& Start, const FVector3& End, TArray<FHitResult>& OutHits,
                                   const FQueryFilter& Filter) const
    {
        const FVector3 Delta = End - Start.Position;
        const FAabb Bounds = Shape.ComputeBounds(Start).Expand(SweepSkin);
        return CastAll(Bounds.GetCenter(), Delta, Bounds.GetHalfExtent(), Filter, OutHits,
                       [&](const FCollisionBodyDesc& Body, FHitResult& Hit, float MaxTime)
                       { return Sweep(Shape, Start, Delta, *Body.Shape, Body.Pose, Hit, MaxTime); });
    }

    bool FCollisionWorld::OverlapAll(const FCollisionShape& Shape, const FPose& Pose, TArray<FCollisionBodyId>& OutBodies,
                                     const FQueryFilter& Filter) const
    {
        OutBodies.clear();
        Tree.Query(Shape.ComputeBounds(Pose),
                   [&](int32 Proxy)
                   {
                       const FCollisionBodyDesc& Body = GetBodyOfProxy(Proxy).Desc;
                       if (PassesFilter(Proxy, Filter) && Overlap(Shape, Pose, *Body.Shape, Body.Pose))
                       {
                           OutBodies.push_back(GetIdOfProxy(Proxy));
                       }
                       return true;
                   });
        std::sort(OutBodies.begin(), OutBodies.end(),
                  [](const FCollisionBodyId& L, const FCollisionBodyId& R) { return L.Index < R.Index; });
        return !OutBodies.empty();
    }
}
