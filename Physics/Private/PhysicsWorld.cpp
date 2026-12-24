// PhysicsWorld.cpp — pasos de la simulación, reposo y eventos (ver PhysicsWorld.h).
#include "PhysicsWorld.h"

#include <algorithm>
#include <numeric>

#include "ContactSolver.h"
#include "MassProperties.h"

namespace Faro::Physics
{
    FARO_IMPLEMENT_ENUM(EBodyType);

    namespace
    {
        constexpr float WaterDensity = 0.001f; // kg/cm³
        // Los contactos se buscan un poco antes de tocarse (cm): así los de una caja apoyada no aparecen y
        // desaparecen con cada micra, y el arranque en caliente siempre tiene de dónde partir.
        constexpr float ContactMargin = 2.0f;
        // Un punto es "el mismo" que en el paso anterior si no se ha movido más que esto (cm).
        constexpr float PointMatchDistance = 2.0f;
        // Reposo: cm/s (también en el borde, por el giro) y segundos seguidos por debajo.
        constexpr float SleepSpeed = 5.0f;
        constexpr float SleepDelay = 0.5f;

        struct FRigidBody
        {
            FCollisionBodyId Id;
            EBodyType Type = EBodyType::Static;
            const void* Owner = nullptr;
            bool bUsed = false;
            bool bAwake = false;
            bool bEnableGravity = true;
            // Añadido, recolocado o cambiado desde fuera: hay que volver a buscar sus contactos.
            bool bDirty = false;
            bool bHasTarget = false;
            FMassProperties Mass;
            // Radio de la forma si es redonda; 0 en las demás.
            float ShapeRadius = 0.0f;
            float Friction = 0.0f;
            float Restitution = 0.0f;
            float LinearDamping = 0.0f;
            float AngularDamping = 0.0f;
            // Distancia del centro de masas al punto más lejano: convierte giro en velocidad.
            float OuterRadius = 0.0f;
            FPose Pose;
            FPose PreviousPose;
            FPose Target;
            FVector3 LinearVelocity;
            FVector3 AngularVelocity;
            FVector3 Force;
            FVector3 Torque;
            float SleepTime = 0.0f;
            // Esfera interior con la que se vigila que un cuerpo rápido no atraviese una pared.
            std::shared_ptr<const FSphereShape> Core;

            [[nodiscard]] bool IsDynamic() const noexcept { return Type == EBodyType::Dynamic; }
            [[nodiscard]] bool IsMovingKinematic() const noexcept
            {
                return Type == EBodyType::Kinematic && (LinearVelocity != FVector3::Zero || AngularVelocity != FVector3::Zero);
            }
            [[nodiscard]] bool IsActive() const noexcept { return bDirty || (IsDynamic() && bAwake) || IsMovingKinematic(); }
            [[nodiscard]] FVector3 GetCenterOfMass() const noexcept { return Pose.TransformPoint(Mass.CenterOfMass); }
        };

        // Par de cuerpos cercanos que se recuerda de un paso a otro.
        struct FPair
        {
            FBodyPair Bodies;
            FCollisionBodyId IdA;
            FCollisionBodyId IdB;
            bool bBlocking = false;
            // Ya se ha avisado de que se tocan (o se solapan).
            bool bTouching = false;
            TArray<FPersistentContact> Contacts;
        };

        // Velocidad de giro que lleva de una orientación a otra en Seconds.
        FVector3 GetAngularVelocityBetween(const FQuat& From, const FQuat& To, float Seconds)
        {
            FQuat Delta = (To * From.Inverse()).GetNormalized();
            if (Delta.W < 0.0f)
            {
                Delta = FQuat(-Delta.X, -Delta.Y, -Delta.Z, -Delta.W); // El camino corto.
            }
            const FVector3 Axis(Delta.X, Delta.Y, Delta.Z);
            const float Sine = Axis.Length();
            if (Sine < 1.0e-6f)
            {
                return FVector3::Zero;
            }
            return Axis * (2.0f * std::atan2(Sine, Delta.W) / (Sine * Seconds));
        }

        // Pasa los impulsos de los contactos viejos a los puntos nuevos que estén en el mismo sitio.
        void InheritImpulses(FPersistentContact& New, const TArray<FPersistentContact>& OldContacts)
        {
            for (const FPersistentContact& Old : OldContacts)
            {
                if (Old.Manifold.TriangleA != New.Manifold.TriangleA || Old.Manifold.TriangleB != New.Manifold.TriangleB)
                {
                    continue;
                }
                std::array<bool, FContactManifold::MaxPoints> Taken{};
                for (int32 Index = 0; Index < New.Manifold.PointCount; ++Index)
                {
                    const size_t Slot = static_cast<size_t>(Index);
                    float BestDistance = PointMatchDistance * PointMatchDistance;
                    int32 Best = -1;
                    for (int32 Candidate = 0; Candidate < Old.Manifold.PointCount; ++Candidate)
                    {
                        const size_t OldSlot = static_cast<size_t>(Candidate);
                        const float Distance = (Old.LocalPoints[OldSlot] - New.LocalPoints[Slot]).LengthSquared();
                        if (!Taken[OldSlot] && Distance < BestDistance)
                        {
                            BestDistance = Distance;
                            Best = Candidate;
                        }
                    }
                    if (Best >= 0)
                    {
                        const size_t OldSlot = static_cast<size_t>(Best);
                        Taken[OldSlot] = true;
                        New.NormalImpulses[Slot] = Old.NormalImpulses[OldSlot];
                        New.FrictionImpulses[Slot] = Old.FrictionImpulses[OldSlot];
                    }
                }
                return;
            }
        }
    }

    struct FPhysicsWorld::FImpl
    {
        FCollisionWorld Collision;
        // Mismo índice que en Collision.
        TArray<FRigidBody> Bodies;
        // Ordenados por cuerpos.
        TArray<FPair> Pairs;
        TArray<FHitEvent> Hits;
        TArray<FOverlapEvent> Overlaps;
        FContactSolver Solver;
        FVector3 Gravity{0.0f, 0.0f, -980.0f};
        double Accumulator = 0.0;

        // Memoria de trabajo que se conserva para no pedirla en cada paso.
        TArray<float> Margins;
        TArray<FBodyPair> Candidates;
        TArray<FSolverBody> SolverBodies;
        TArray<int32> Parents;
        TArray<FContactManifold> Manifolds;

        FRigidBody& At(int32 Index) { return Bodies[static_cast<size_t>(Index)]; }

        FRigidBody* Find(FCollisionBodyId Id) { return Collision.FindBody(Id) ? &At(Id.Index) : nullptr; }

        static void Wake(FRigidBody& Body)
        {
            if (Body.IsDynamic())
            {
                Body.bAwake = true;
                Body.SleepTime = 0.0f;
            }
        }

        // El cuerpo ha cambiado desde fuera: lo que se apoyaba en él puede tener que caer.
        void Touch(FRigidBody& Body)
        {
            Body.bDirty = true;
            Wake(Body);
            for (const FPair& Pair : Pairs)
            {
                if (Pair.bBlocking && (Pair.Bodies.IndexA == Body.Id.Index || Pair.Bodies.IndexB == Body.Id.Index))
                {
                    Wake(At(Pair.Bodies.IndexA));
                    Wake(At(Pair.Bodies.IndexB));
                }
            }
        }

        // --- Contactos ------------------------------------------------------------------------------

        void UpdatePair(FPair& Pair)
        {
            FRigidBody& A = At(Pair.Bodies.IndexA);
            FRigidBody& B = At(Pair.Bodies.IndexB);
            const FCollisionBodyDesc& DescA = *Collision.FindBody(A.Id);
            const FCollisionBodyDesc& DescB = *Collision.FindBody(B.Id);
            const bool bBlocking = DescA.Filter.Blocks(DescB.Filter);
            if (bBlocking != Pair.bBlocking)
            {
                EndPair(Pair); // Cambió el perfil de uno: se empieza de cero.
                Pair.bTouching = false;
                Pair.Contacts.clear();
                Pair.bBlocking = bBlocking;
            }
            if (!bBlocking)
            {
                const bool bOverlapping = Overlap(*DescA.Shape, A.Pose, *DescB.Shape, B.Pose);
                if (bOverlapping != Pair.bTouching)
                {
                    Overlaps.push_back({Pair.IdA, Pair.IdB, bOverlapping});
                    Pair.bTouching = bOverlapping;
                }
                return;
            }
            const TArray<FPersistentContact> Old = std::move(Pair.Contacts);
            Pair.Contacts.clear();
            if (!A.IsDynamic() && !B.IsDynamic())
            {
                return; // Nada que empujar.
            }
            const float Margin = FMath::Max(Margins[static_cast<size_t>(A.Id.Index)], 0.0f) +
                                 FMath::Max(Margins[static_cast<size_t>(B.Id.Index)], 0.0f);
            Collide(*DescA.Shape, A.Pose, *DescB.Shape, B.Pose, Manifolds, Margin);
            Pair.Contacts.reserve(Manifolds.size());
            for (const FContactManifold& Manifold : Manifolds)
            {
                FPersistentContact& Contact = Pair.Contacts.emplace_back();
                Contact.Manifold = Manifold;
                for (int32 Index = 0; Index < Manifold.PointCount; ++Index)
                {
                    const size_t Slot = static_cast<size_t>(Index);
                    Contact.LocalPoints[Slot] = A.Pose.InverseTransformPoint(Manifold.Points[Slot].PointOnA);
                }
                InheritImpulses(Contact, Old);
            }
            Pair.bTouching = Pair.bTouching && !Pair.Contacts.empty();
        }

        void EndPair(const FPair& Pair)
        {
            if (!Pair.bBlocking && Pair.bTouching)
            {
                Overlaps.push_back({Pair.IdA, Pair.IdB, false});
            }
        }

        void UpdatePairs(float Step)
        {
            Margins.assign(Bodies.size(), -1.0f);
            for (const FRigidBody& Body : Bodies)
            {
                if (Body.bUsed && Body.IsActive())
                {
                    // Un cuerpo rápido mira más lejos, para frenar justo en la superficie y no ya hundido.
                    const float Reach = FMath::Min(Body.LinearVelocity.Length() * Step, 0.5f * Body.Mass.InnerRadius);
                    Margins[static_cast<size_t>(Body.Id.Index)] = 0.5f * ContactMargin + Reach;
                }
            }
            Collision.FindPairs(Candidates, Margins);

            // Las dos listas están ordenadas: se recorren a la vez.
            TArray<FPair> Next;
            Next.reserve(Pairs.size() + Candidates.size());
            size_t OldIndex = 0;
            const auto RetireUntil = [&](const FBodyPair* Limit)
            {
                for (; OldIndex < Pairs.size() && (Limit == nullptr || Pairs[OldIndex].Bodies < *Limit); ++OldIndex)
                {
                    FPair& Pair = Pairs[OldIndex];
                    if (At(Pair.Bodies.IndexA).IsActive() || At(Pair.Bodies.IndexB).IsActive())
                    {
                        WakeOnSupportLost(Pair);
                        EndPair(Pair);
                    }
                    else
                    {
                        Next.push_back(std::move(Pair)); // Ninguno se ha movido: todo sigue igual.
                    }
                }
            };
            for (const FBodyPair& Candidate : Candidates)
            {
                if (const void* Owner = At(Candidate.IndexA).Owner; Owner != nullptr && Owner == At(Candidate.IndexB).Owner)
                {
                    continue;
                }
                RetireUntil(&Candidate);
                if (OldIndex < Pairs.size() && Pairs[OldIndex].Bodies == Candidate)
                {
                    Next.push_back(std::move(Pairs[OldIndex++]));
                }
                else
                {
                    FPair& Pair = Next.emplace_back();
                    Pair.Bodies = Candidate;
                    Pair.IdA = At(Candidate.IndexA).Id;
                    Pair.IdB = At(Candidate.IndexB).Id;
                }
                FPair& Pair = Next.back();
                const bool bHadContacts = !Pair.Contacts.empty();
                UpdatePair(Pair);
                if (bHadContacts && Pair.Contacts.empty())
                {
                    WakeOnSupportLost(Pair);
                }
            }
            RetireUntil(nullptr);
            Pairs = std::move(Next);
        }

        // Se ha roto un contacto. El que dormía sobre el otro tiene que comprobar si se cae.
        void WakeOnSupportLost(const FPair& Pair)
        {
            if (Pair.bBlocking)
            {
                for (const int32 Index : {Pair.Bodies.IndexA, Pair.Bodies.IndexB})
                {
                    if (FRigidBody& Body = At(Index); !Body.bAwake)
                    {
                        Wake(Body);
                    }
                }
            }
        }

        // --- Reposo ---------------------------------------------------------------------------------

        // Grupo ("isla") de un cuerpo: conjuntos disjuntos con compresión de caminos.
        int32 FindIsland(int32 Index)
        {
            while (Parents[static_cast<size_t>(Index)] != Index)
            {
                int32& Parent = Parents[static_cast<size_t>(Index)];
                Parent = Parents[static_cast<size_t>(Parent)];
                Index = Parent;
            }
            return Index;
        }

        void BuildIslands()
        {
            Parents.resize(Bodies.size());
            std::iota(Parents.begin(), Parents.end(), 0);
            for (const FPair& Pair : Pairs)
            {
                if (Pair.Contacts.empty())
                {
                    continue;
                }
                FRigidBody& A = At(Pair.Bodies.IndexA);
                FRigidBody& B = At(Pair.Bodies.IndexB);
                if (A.IsDynamic() && B.IsDynamic())
                {
                    Parents[static_cast<size_t>(FindIsland(A.Id.Index))] = FindIsland(B.Id.Index);
                }
                // Lo que se mueve bajo un cuerpo, o acaba de cambiar, no lo deja dormir.
                else if (A.IsMovingKinematic() || B.IsMovingKinematic() || (A.bDirty && !A.IsDynamic()) || (B.bDirty && !B.IsDynamic()))
                {
                    Wake(A);
                    Wake(B);
                }
            }
            // Con uno despierto, despierta todo el grupo: no se puede resolver media pila.
            TArray<bool> IslandAwake(Bodies.size(), false);
            for (const FRigidBody& Body : Bodies)
            {
                if (Body.bUsed && Body.IsDynamic() && Body.bAwake)
                {
                    IslandAwake[static_cast<size_t>(FindIsland(Body.Id.Index))] = true;
                }
            }
            for (FRigidBody& Body : Bodies)
            {
                if (Body.bUsed && Body.IsDynamic() && !Body.bAwake && IslandAwake[static_cast<size_t>(FindIsland(Body.Id.Index))])
                {
                    Wake(Body);
                }
            }
        }

        void UpdateSleep(float Step)
        {
            TArray<float> IslandTime(Bodies.size(), SleepDelay);
            for (FRigidBody& Body : Bodies)
            {
                if (!Body.bUsed || !Body.IsDynamic() || !Body.bAwake)
                {
                    continue;
                }
                const float Speed = Body.LinearVelocity.Length() + Body.AngularVelocity.Length() * Body.OuterRadius;
                Body.SleepTime = Speed < SleepSpeed ? Body.SleepTime + Step : 0.0f;
                float& Time = IslandTime[static_cast<size_t>(FindIsland(Body.Id.Index))];
                Time = FMath::Min(Time, Body.SleepTime);
            }
            for (FRigidBody& Body : Bodies)
            {
                if (Body.bUsed && Body.IsDynamic() && Body.bAwake &&
                    IslandTime[static_cast<size_t>(FindIsland(Body.Id.Index))] >= SleepDelay)
                {
                    Body.bAwake = false;
                    Body.LinearVelocity = FVector3::Zero;
                    Body.AngularVelocity = FVector3::Zero;
                    Body.PreviousPose = Body.Pose;
                }
            }
        }

        // --- Movimiento -----------------------------------------------------------------------------

        void SolveContacts(float Step)
        {
            SolverBodies.assign(Bodies.size(), {});
            for (const FRigidBody& Body : Bodies)
            {
                if (!Body.bUsed)
                {
                    continue;
                }
                FSolverBody& Out = SolverBodies[static_cast<size_t>(Body.Id.Index)];
                Out.CenterOfMass = Body.GetCenterOfMass();
                Out.LinearVelocity = Body.LinearVelocity;
                Out.AngularVelocity = Body.AngularVelocity;
                Out.bMoves = Body.IsMovingKinematic();
                if (Body.IsDynamic() && Body.bAwake)
                {
                    Out.bMoves = true;
                    Out.InverseMass = 1.0f / Body.Mass.Mass;
                    Out.InverseInertia = RotateInertia(Body.Mass.InverseInertia, Body.Pose.Rotation);
                    Out.LinearAcceleration = Body.Force * Out.InverseMass + (Body.bEnableGravity ? Gravity : FVector3::Zero);
                    Out.AngularAcceleration = Out.InverseInertia * Body.Torque;
                    Out.LinearDamping = Body.LinearDamping;
                    Out.AngularDamping = Body.AngularDamping;
                }
            }
            Solver.Clear();
            for (FPair& Pair : Pairs)
            {
                const FRigidBody& A = At(Pair.Bodies.IndexA);
                const FRigidBody& B = At(Pair.Bodies.IndexB);
                if (!A.bAwake && !B.bAwake)
                {
                    continue;
                }
                // Hielo contra goma resbala bastante: media geométrica. En el rebote manda el que más bota.
                const FContactMaterial Material{FMath::Sqrt(A.Friction * B.Friction), FMath::Max(A.Restitution, B.Restitution),
                                                A.ShapeRadius, B.ShapeRadius};
                for (FPersistentContact& Contact : Pair.Contacts)
                {
                    Solver.Add(Contact, Pair.Bodies.IndexA, Pair.Bodies.IndexB, Material);
                }
            }
            Solver.Solve(SolverBodies, Step);
        }

        void MoveBodies(bool bLastStep)
        {
            for (FRigidBody& Body : Bodies)
            {
                if (!Body.bUsed)
                {
                    continue;
                }
                Body.PreviousPose = Body.Pose;
                Body.bDirty = false;
                const FSolverBody& Solved = SolverBodies[static_cast<size_t>(Body.Id.Index)];
                if (!Solved.bMoves)
                {
                    continue;
                }
                const FVector3 OldCenter = Body.GetCenterOfMass();
                FVector3 Center = OldCenter + Solved.DeltaPosition;
                if (Body.IsDynamic())
                {
                    Body.LinearVelocity = Solved.LinearVelocity;
                    Body.AngularVelocity = Solved.AngularVelocity;
                    Center = StopAtWalls(Body, OldCenter, Center);
                }
                Body.Pose.Rotation = (Solved.DeltaRotation * Body.Pose.Rotation).GetNormalized();
                Body.Pose.Position = Center - Body.Pose.Rotation.RotateVector(Body.Mass.CenterOfMass);
                if (Body.bHasTarget && bLastStep)
                {
                    Body.Pose = Body.Target; // Sin el redondeo de haber sumado pasos.
                }
                Collision.SetPose(Body.Id, Body.Pose);
            }
        }

        // Lo muy rápido podría pasar de un lado a otro de una pared en un solo paso. Se barre su esfera
        // interior y, si choca con algo no dinámico, se deja ahí: el paso siguiente ya verá el contacto.
        FVector3 StopAtWalls(const FRigidBody& Body, const FVector3& From, const FVector3& To) const
        {
            if (!Body.Core || FVector3::Distance(From, To) < 0.5f * Body.Mass.InnerRadius)
            {
                return To;
            }
            const FCollisionFilter& Filter = Collision.FindBody(Body.Id)->Filter;
            FQueryFilter Query;
            Query.Mask = Filter.Mask;
            Query.Ignored = Body.Id;
            TArray<FHitResult> Found;
            Collision.SweepAll(*Body.Core, {From, FQuat::Identity}, To, Found, Query);
            for (const FHitResult& Hit : Found)
            {
                const FRigidBody& Other = Bodies[static_cast<size_t>(Hit.Body.Index)];
                if (!Hit.bStartPenetrating && !Other.IsDynamic() && Collision.FindBody(Hit.Body)->Filter.Blocks(Filter))
                {
                    return From + (To - From) * Hit.Time;
                }
            }
            return To;
        }

        void CollectHits()
        {
            for (FPair& Pair : Pairs)
            {
                if (!Pair.bBlocking || Pair.bTouching)
                {
                    continue;
                }
                const FPersistentContact* Strongest = nullptr;
                for (const FPersistentContact& Contact : Pair.Contacts)
                {
                    if (Contact.MaxNormalImpulse > (Strongest != nullptr ? Strongest->MaxNormalImpulse : 0.0f))
                    {
                        Strongest = &Contact;
                    }
                }
                if (Strongest != nullptr)
                {
                    Pair.bTouching = true;
                    Hits.push_back({Pair.IdA, Pair.IdB,
                                    Strongest->Manifold.Points[static_cast<size_t>(Strongest->StrongestPoint)].PointOnB,
                                    Strongest->Manifold.Normal, Strongest->MaxNormalImpulse, Strongest->ApproachSpeed});
                }
            }
        }

        void Step(float DeltaSeconds, bool bLastStep)
        {
            UpdatePairs(DeltaSeconds);
            BuildIslands();
            SolveContacts(DeltaSeconds);
            MoveBodies(bLastStep);
            CollectHits();
            UpdateSleep(DeltaSeconds);
        }
    };

    FPhysicsWorld::FPhysicsWorld() : Impl(std::make_unique<FImpl>()) {}
    FPhysicsWorld::~FPhysicsWorld() = default;

    FCollisionBodyId FPhysicsWorld::AddBody(const FRigidBodyDesc& Desc)
    {
        const bool bDynamic = Desc.Type == EBodyType::Dynamic;
        if (!Desc.Shape || (bDynamic && !Desc.Shape->IsConvex()))
        {
            return {};
        }
        FRigidBody Body;
        if (Desc.Shape->IsConvex())
        {
            Body.ShapeRadius = static_cast<const FConvexShape&>(*Desc.Shape).GetRadius();
        }
        if (bDynamic)
        {
            const FConvexShape& Convex = static_cast<const FConvexShape&>(*Desc.Shape);
            Body.Mass = ComputeMassProperties(Convex, WaterDensity, Desc.Mass);
            if (!(Body.Mass.Mass > 0.0f))
            {
                return {};
            }
            Body.Core = FSphereShape::Create(0.9f * Body.Mass.InnerRadius);
            const FAabb Bounds = Desc.Shape->ComputeBounds({-Body.Mass.CenterOfMass, FQuat::Identity});
            Body.OuterRadius = FMath::Max(Bounds.Min.Length(), Bounds.Max.Length());
        }
        const FCollisionBodyId Id =
            Impl->Collision.AddBody({Desc.Shape, Desc.Pose, Desc.Filter, Desc.Type == EBodyType::Static, Desc.UserData});
        Body.Id = Id;
        Body.Type = Desc.Type;
        Body.Owner = Desc.Owner;
        Body.bUsed = true;
        Body.bAwake = bDynamic;
        Body.bDirty = true;
        Body.bEnableGravity = Desc.bEnableGravity;
        Body.Friction = FMath::Max(Desc.Friction, 0.0f);
        Body.Restitution = FMath::Clamp(Desc.Restitution, 0.0f, 1.0f);
        Body.LinearDamping = FMath::Max(Desc.LinearDamping, 0.0f);
        Body.AngularDamping = FMath::Max(Desc.AngularDamping, 0.0f);
        Body.Pose = Impl->Collision.FindBody(Id)->Pose;
        Body.PreviousPose = Body.Pose;
        if (bDynamic)
        {
            Body.LinearVelocity = Desc.LinearVelocity;
            Body.AngularVelocity = Desc.AngularVelocity;
        }
        if (static_cast<size_t>(Id.Index) >= Impl->Bodies.size())
        {
            Impl->Bodies.resize(static_cast<size_t>(Id.Index) + 1);
        }
        Impl->At(Id.Index) = std::move(Body);
        return Id;
    }

    bool FPhysicsWorld::RemoveBody(FCollisionBodyId Id)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body == nullptr)
        {
            return false;
        }
        Impl->Touch(*Body);
        std::erase_if(Impl->Pairs, [&](const FPair& Pair) { return Pair.IdA == Id || Pair.IdB == Id; });
        Impl->Collision.RemoveBody(Id);
        *Body = {};
        return true;
    }

    int32 FPhysicsWorld::Simulate(float DeltaSeconds)
    {
        Impl->Hits.clear();
        Impl->Overlaps.clear();
        Impl->Accumulator += FMath::Max(DeltaSeconds, 0.0f);
        // La tolerancia evita que un fotograma de 1/60 s exactos se quede a una millonésima de dar su paso.
        int32 Steps = static_cast<int32>(FMath::Min(static_cast<float>(Impl->Accumulator / FixedStep + 1.0e-3),
                                                    static_cast<float>(MaxStepsPerFrame + 1)));
        if (Steps > MaxStepsPerFrame)
        {
            Steps = MaxStepsPerFrame;
            Impl->Accumulator = 0.0; // El tiempo que no da tiempo a simular se pierde.
        }
        else
        {
            Impl->Accumulator = std::max(Impl->Accumulator - static_cast<double>(Steps) * FixedStep, 0.0);
        }
        if (Steps == 0)
        {
            return 0;
        }
        for (FRigidBody& Body : Impl->Bodies)
        {
            if (Body.bHasTarget)
            {
                const float Seconds = static_cast<float>(Steps) * FixedStep;
                Body.LinearVelocity = (Body.Target.Position - Body.Pose.Position) / Seconds;
                Body.AngularVelocity = GetAngularVelocityBetween(Body.Pose.Rotation, Body.Target.Rotation, Seconds);
            }
        }
        for (int32 Index = 0; Index < Steps; ++Index)
        {
            Impl->Step(FixedStep, Index + 1 == Steps);
        }
        for (FRigidBody& Body : Impl->Bodies)
        {
            Body.Force = FVector3::Zero;
            Body.Torque = FVector3::Zero;
            if (Body.bHasTarget)
            {
                Body.bHasTarget = false;
                Body.LinearVelocity = FVector3::Zero;
                Body.AngularVelocity = FVector3::Zero;
                // Ha acabado de moverse, pero sus contactos son de antes de este último paso.
                Body.bDirty = true;
            }
        }
        return Steps;
    }

    void FPhysicsWorld::SetGravity(const FVector3& NewGravity)
    {
        Impl->Gravity = NewGravity;
        for (FRigidBody& Body : Impl->Bodies)
        {
            FImpl::Wake(Body);
        }
    }

    const FVector3& FPhysicsWorld::GetGravity() const noexcept
    {
        return Impl->Gravity;
    }

    void FPhysicsWorld::SetPose(FCollisionBodyId Id, const FPose& Pose)
    {
        if (FRigidBody* Body = Impl->Find(Id))
        {
            Impl->Collision.SetPose(Id, Pose);
            Body->Pose = Impl->Collision.FindBody(Id)->Pose;
            Body->PreviousPose = Body->Pose;
            Body->bHasTarget = false;
            Impl->Touch(*Body);
        }
    }

    void FPhysicsWorld::SetKinematicTarget(FCollisionBodyId Id, const FPose& Target)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body != nullptr && Body->Type == EBodyType::Kinematic)
        {
            Body->Target = {Target.Position, Target.Rotation.GetNormalized()};
            Body->bHasTarget = true;
        }
    }

    void FPhysicsWorld::SetFilter(FCollisionBodyId Id, const FCollisionFilter& Filter)
    {
        if (FRigidBody* Body = Impl->Find(Id))
        {
            Impl->Collision.SetFilter(Id, Filter);
            Impl->Touch(*Body);
        }
    }

    bool FPhysicsWorld::SetShape(FCollisionBodyId Id, const FShapePtr& Shape)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body == nullptr || Body->IsDynamic() || !Impl->Collision.SetShape(Id, Shape))
        {
            return false;
        }
        Body->ShapeRadius = Shape->IsConvex() ? static_cast<const FConvexShape&>(*Shape).GetRadius() : 0.0f;
        Impl->Touch(*Body);
        return true;
    }

    void FPhysicsWorld::SetLinearVelocity(FCollisionBodyId Id, const FVector3& Velocity)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body != nullptr && Body->IsDynamic())
        {
            Body->LinearVelocity = Velocity;
            FImpl::Wake(*Body);
        }
    }

    void FPhysicsWorld::SetAngularVelocity(FCollisionBodyId Id, const FVector3& Velocity)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body != nullptr && Body->IsDynamic())
        {
            Body->AngularVelocity = Velocity;
            FImpl::Wake(*Body);
        }
    }

    void FPhysicsWorld::AddForce(FCollisionBodyId Id, const FVector3& Force)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body != nullptr && Body->IsDynamic())
        {
            Body->Force += Force;
            FImpl::Wake(*Body);
        }
    }

    void FPhysicsWorld::AddTorque(FCollisionBodyId Id, const FVector3& Torque)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body != nullptr && Body->IsDynamic())
        {
            Body->Torque += Torque;
            FImpl::Wake(*Body);
        }
    }

    void FPhysicsWorld::AddImpulse(FCollisionBodyId Id, const FVector3& Impulse)
    {
        if (const FRigidBody* Body = Impl->Find(Id))
        {
            AddImpulseAtLocation(Id, Impulse, Body->GetCenterOfMass());
        }
    }

    void FPhysicsWorld::AddImpulseAtLocation(FCollisionBodyId Id, const FVector3& Impulse, const FVector3& Location)
    {
        FRigidBody* Body = Impl->Find(Id);
        if (Body != nullptr && Body->IsDynamic())
        {
            Body->LinearVelocity += Impulse / Body->Mass.Mass;
            Body->AngularVelocity += RotateInertia(Body->Mass.InverseInertia, Body->Pose.Rotation) *
                                     FVector3::Cross(Location - Body->GetCenterOfMass(), Impulse);
            FImpl::Wake(*Body);
        }
    }

    void FPhysicsWorld::WakeBody(FCollisionBodyId Id)
    {
        if (FRigidBody* Body = Impl->Find(Id))
        {
            FImpl::Wake(*Body);
        }
    }

    FPose FPhysicsWorld::GetPose(FCollisionBodyId Id) const
    {
        const FRigidBody* Body = Impl->Find(Id);
        return Body != nullptr ? Body->Pose : FPose{};
    }

    FPose FPhysicsWorld::GetInterpolatedPose(FCollisionBodyId Id) const
    {
        const FRigidBody* Body = Impl->Find(Id);
        if (Body == nullptr)
        {
            return {};
        }
        const float Alpha = FMath::Clamp(static_cast<float>(Impl->Accumulator / FixedStep), 0.0f, 1.0f);
        return {Body->PreviousPose.Position + (Body->Pose.Position - Body->PreviousPose.Position) * Alpha,
                FQuat::Slerp(Body->PreviousPose.Rotation, Body->Pose.Rotation, Alpha)};
    }

    FVector3 FPhysicsWorld::GetLinearVelocity(FCollisionBodyId Id) const
    {
        const FRigidBody* Body = Impl->Find(Id);
        return Body != nullptr ? Body->LinearVelocity : FVector3::Zero;
    }

    FVector3 FPhysicsWorld::GetAngularVelocity(FCollisionBodyId Id) const
    {
        const FRigidBody* Body = Impl->Find(Id);
        return Body != nullptr ? Body->AngularVelocity : FVector3::Zero;
    }

    float FPhysicsWorld::GetMass(FCollisionBodyId Id) const
    {
        const FRigidBody* Body = Impl->Find(Id);
        return Body != nullptr ? Body->Mass.Mass : 0.0f;
    }

    bool FPhysicsWorld::IsAwake(FCollisionBodyId Id) const
    {
        const FRigidBody* Body = Impl->Find(Id);
        return Body != nullptr && Body->bAwake;
    }

    int32 FPhysicsWorld::GetAwakeBodyCount() const
    {
        return static_cast<int32>(std::count_if(Impl->Bodies.begin(), Impl->Bodies.end(), [](const FRigidBody& Body) { return Body.bAwake; }));
    }

    const TArray<FHitEvent>& FPhysicsWorld::GetHitEvents() const noexcept
    {
        return Impl->Hits;
    }

    const TArray<FOverlapEvent>& FPhysicsWorld::GetOverlapEvents() const noexcept
    {
        return Impl->Overlaps;
    }

    const FCollisionWorld& FPhysicsWorld::GetCollisionWorld() const noexcept
    {
        return Impl->Collision;
    }
}
