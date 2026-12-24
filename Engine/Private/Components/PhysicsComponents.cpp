// PhysicsComponents.cpp — cuerpo físico de los componentes y sus formas (ver PrimitiveComponent.h y
// ShapeComponents.h).
#include <algorithm>
#include <cmath>

#include "Components/ShapeComponents.h"
#include "GameFramework/World.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UPrimitiveComponent);
    FARO_IMPLEMENT_CLASS(UBoxComponent);
    FARO_IMPLEMENT_CLASS(USphereComponent);
    FARO_IMPLEMENT_CLASS(UCapsuleComponent);

    namespace
    {
        // Una escala negativa refleja el dibujo, pero una medida siempre es positiva.
        FVector3 AbsoluteScale(const USceneComponent& Component)
        {
            const FVector3 Scale = Component.GetComponentScale();
            return {std::abs(Scale.X), std::abs(Scale.Y), std::abs(Scale.Z)};
        }
    }

    // --- Cuerpo -----------------------------------------------------------------------------------

    Physics::FPhysicsWorld* UPrimitiveComponent::GetPhysics() const
    {
        UWorld* World = GetWorld();
        return World != nullptr ? &World->GetPhysicsWorld() : nullptr;
    }

    void UPrimitiveComponent::CreateBody()
    {
        Physics::FPhysicsWorld* Physics = GetPhysics();
        if (Physics == nullptr || Body.IsValid())
        {
            return;
        }
        if (BodyType == Physics::EBodyType::Dynamic)
        {
            bSyncingFromPhysics = true; // Se queda donde está: no hay nada que rehacer por este aviso.
            DetachFromComponent(EDetachmentRule::KeepWorld);
            bSyncingFromPhysics = false;
        }
        Physics::FRigidBodyDesc Desc;
        Desc.Shape = CreateCollisionShape();
        Desc.Pose = {GetComponentLocation(), GetComponentQuat()};
        Desc.Type = BodyType;
        Desc.Filter = Physics::MakeFilter(GetCollisionResponses());
        Desc.Mass = MassInKg;
        Desc.Friction = Friction;
        Desc.Restitution = Restitution;
        Desc.LinearDamping = LinearDamping;
        Desc.AngularDamping = AngularDamping;
        Desc.bEnableGravity = bEnableGravity;
        Desc.Owner = GetOwner();
        Desc.UserData = this;
        BodyScale = GetComponentScale();
        Body = Physics->AddBody(Desc);
        if (Body.IsValid())
        {
            GetWorld()->PhysicsComponents.push_back(this);
        }
        else
        {
            FARO_LOG(LogWorld, Warning, "{} no tiene cuerpo físico: sus medidas o su escala no son válidas.", GetName());
        }
    }

    void UPrimitiveComponent::ReleaseBody(bool bNotify)
    {
        if (Body.IsValid())
        {
            if (Physics::FPhysicsWorld* Physics = GetPhysics())
            {
                Physics->RemoveBody(Body);
                std::erase(GetWorld()->PhysicsComponents, this);
            }
            Body = {};
        }
        // Un suscriptor puede cambiar la lista: se saca siempre el último hasta vaciarla.
        while (!Overlapping.empty())
        {
            UPrimitiveComponent* Other = Overlapping.back();
            if (bNotify)
            {
                EndOverlapBetween(*this, *Other);
            }
            else
            {
                Overlapping.pop_back();
                std::erase(Other->Overlapping, this);
            }
        }
    }

    void UPrimitiveComponent::RebuildPhysicsBody()
    {
        if (!Body.IsValid())
        {
            // Pudo no haber cuerpo por unas medidas no válidas que ahora sí lo son.
            if (HasBegunPlay())
            {
                CreateBody();
            }
            return;
        }
        const FVector3 Linear = GetPhysicsLinearVelocity();
        const FVector3 Angular = GetPhysicsAngularVelocity();
        ReleaseBody(true);
        if (HasBegunPlay()) // Un suscriptor de OnEndOverlap pudo destruirlo.
        {
            CreateBody();
            SetPhysicsLinearVelocity(Linear);
            SetPhysicsAngularVelocity(Angular);
        }
    }

    void UPrimitiveComponent::UpdatePhysicsShape()
    {
        Physics::FPhysicsWorld* Physics = GetPhysics();
        if (Physics == nullptr || !Body.IsValid() || !Physics->SetShape(Body, CreateCollisionShape()))
        {
            RebuildPhysicsBody();
        }
    }

    void UPrimitiveComponent::BeginPlay()
    {
        Super::BeginPlay();
        CreateBody();
        OnTransformUpdated.AddRaw(this, &UPrimitiveComponent::HandleTransformUpdated);
    }

    void UPrimitiveComponent::EndPlay(EEndPlayReason Reason)
    {
        OnTransformUpdated.RemoveAll(this);
        // Al terminar la partida entera no se avisa: los demás también se están despidiendo.
        ReleaseBody(Reason != EEndPlayReason::EndPlayInWorld);
        Super::EndPlay(Reason);
    }

    void UPrimitiveComponent::OnUnregister()
    {
        ReleaseBody(false);
        Super::OnUnregister();
    }

    void UPrimitiveComponent::PostEditChangeProperty(FName PropertyName)
    {
        Super::PostEditChangeProperty(PropertyName);
        RebuildPhysicsBody();
    }

    // --- Posición ---------------------------------------------------------------------------------

    void UPrimitiveComponent::HandleTransformUpdated(USceneComponent*)
    {
        if (bSyncingFromPhysics)
        {
            return;
        }
        if (!GetComponentScale().Equals(BodyScale))
        {
            RebuildPhysicsBody(); // La escala forma parte de la forma, no de la posición.
            return;
        }
        Physics::FPhysicsWorld* Physics = GetPhysics();
        if (Physics == nullptr || !Body.IsValid())
        {
            return;
        }
        const Physics::FPose Pose{GetComponentLocation(), GetComponentQuat()};
        if (BodyType == Physics::EBodyType::Kinematic)
        {
            Physics->SetKinematicTarget(Body, Pose);
        }
        else
        {
            Physics->SetPose(Body, Pose);
        }
    }

    void UPrimitiveComponent::SyncFromPhysics()
    {
        const Physics::FPose Pose = GetPhysics()->GetInterpolatedPose(Body);
        // En reposo no cambia nada: ni se recalcula el subárbol ni se avisa a nadie.
        if (Pose.Position == GetComponentLocation() && Pose.Rotation.Equals(GetComponentQuat(), 1.0e-6f))
        {
            return;
        }
        bSyncingFromPhysics = true;
        SetWorldTransform(FTransform(Pose.Rotation, Pose.Position, GetComponentScale()));
        bSyncingFromPhysics = false;
    }

    // --- Colisión ---------------------------------------------------------------------------------

    void UPrimitiveComponent::SetBodyType(Physics::EBodyType NewType)
    {
        if (BodyType != NewType)
        {
            BodyType = NewType;
            RebuildPhysicsBody();
        }
    }

    Physics::FCollisionResponses UPrimitiveComponent::GetCollisionResponses() const
    {
        return bHasCustomResponses ? CustomResponses : Physics::GetProfileResponses(CollisionProfile);
    }

    void UPrimitiveComponent::SetCollisionProfile(Physics::ECollisionProfile NewProfile)
    {
        CollisionProfile = NewProfile;
        bHasCustomResponses = false;
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->SetFilter(Body, Physics::MakeFilter(GetCollisionResponses()));
        }
    }

    void UPrimitiveComponent::SetCollisionResponse(Physics::ECollisionChannel Channel, Physics::ECollisionResponse Response)
    {
        CustomResponses = GetCollisionResponses();
        CustomResponses.Set(Channel, Response);
        bHasCustomResponses = true;
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->SetFilter(Body, Physics::MakeFilter(CustomResponses));
        }
    }

    bool UPrimitiveComponent::IsOverlapping(const UPrimitiveComponent* Other) const
    {
        return std::find(Overlapping.begin(), Overlapping.end(), Other) != Overlapping.end();
    }

    void UPrimitiveComponent::BeginOverlapBetween(UPrimitiveComponent& A, UPrimitiveComponent& B)
    {
        if (A.IsOverlapping(&B))
        {
            return;
        }
        A.Overlapping.push_back(&B);
        B.Overlapping.push_back(&A);
        // El primer aviso puede deshacer el solape (una moneda que se destruye al tocarla). Entonces B no
        // recibe ni el principio ni el final: nunca uno sin el otro.
        B.PendingBegin = &A;
        A.OnBeginOverlap.Broadcast(&A, &B);
        if (B.PendingBegin == &A)
        {
            B.PendingBegin = nullptr;
            B.OnBeginOverlap.Broadcast(&B, &A);
        }
    }

    void UPrimitiveComponent::EndOverlapBetween(UPrimitiveComponent& A, UPrimitiveComponent& B)
    {
        if (!A.IsOverlapping(&B))
        {
            return;
        }
        // Primero las dos listas: dentro del aviso, ninguno de los dos figura ya como solapado.
        std::erase(A.Overlapping, &B);
        std::erase(B.Overlapping, &A);
        const bool bTellA = A.PendingBegin != &B;
        const bool bTellB = B.PendingBegin != &A;
        A.PendingBegin = bTellA ? A.PendingBegin : nullptr;
        B.PendingBegin = bTellB ? B.PendingBegin : nullptr;
        if (bTellA)
        {
            A.OnEndOverlap.Broadcast(&A, &B);
        }
        if (bTellB)
        {
            B.OnEndOverlap.Broadcast(&B, &A);
        }
    }

    // --- Dinámica ---------------------------------------------------------------------------------

    void UPrimitiveComponent::AddForce(const FVector3& Force)
    {
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->AddForce(Body, Force);
        }
    }

    void UPrimitiveComponent::AddTorque(const FVector3& Torque)
    {
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->AddTorque(Body, Torque);
        }
    }

    void UPrimitiveComponent::AddImpulse(const FVector3& Impulse)
    {
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->AddImpulse(Body, Impulse);
        }
    }

    void UPrimitiveComponent::AddImpulseAtLocation(const FVector3& Impulse, const FVector3& Location)
    {
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->AddImpulseAtLocation(Body, Impulse, Location);
        }
    }

    void UPrimitiveComponent::SetPhysicsLinearVelocity(const FVector3& Velocity)
    {
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->SetLinearVelocity(Body, Velocity);
        }
    }

    void UPrimitiveComponent::SetPhysicsAngularVelocity(const FVector3& DegreesPerSecond)
    {
        if (Physics::FPhysicsWorld* Physics = GetPhysics())
        {
            Physics->SetAngularVelocity(Body, DegreesPerSecond * (FMath::Pi / 180.0f));
        }
    }

    FVector3 UPrimitiveComponent::GetPhysicsLinearVelocity() const
    {
        const Physics::FPhysicsWorld* Physics = GetPhysics();
        return Physics != nullptr ? Physics->GetLinearVelocity(Body) : FVector3::Zero;
    }

    FVector3 UPrimitiveComponent::GetPhysicsAngularVelocity() const
    {
        const Physics::FPhysicsWorld* Physics = GetPhysics();
        return Physics != nullptr ? Physics->GetAngularVelocity(Body) * (180.0f / FMath::Pi) : FVector3::Zero;
    }

    float UPrimitiveComponent::GetMass() const
    {
        const Physics::FPhysicsWorld* Physics = GetPhysics();
        return Physics != nullptr ? Physics->GetMass(Body) : 0.0f;
    }

    bool UPrimitiveComponent::IsSimulatingPhysics() const
    {
        return Body.IsValid() && BodyType == Physics::EBodyType::Dynamic;
    }

    bool UPrimitiveComponent::IsPhysicsAwake() const
    {
        const Physics::FPhysicsWorld* Physics = GetPhysics();
        return Physics != nullptr && Physics->IsAwake(Body);
    }

    // --- Formas -----------------------------------------------------------------------------------

    void UBoxComponent::SetBoxExtent(const FVector3& NewExtent)
    {
        BoxExtent = NewExtent;
        RebuildPhysicsBody();
    }

    Physics::FShapePtr UBoxComponent::CreateCollisionShape() const
    {
        return Physics::FBoxShape::Create(BoxExtent * AbsoluteScale(*this));
    }

    void USphereComponent::SetSphereRadius(float NewRadius)
    {
        SphereRadius = NewRadius;
        RebuildPhysicsBody();
    }

    Physics::FShapePtr USphereComponent::CreateCollisionShape() const
    {
        const FVector3 Scale = AbsoluteScale(*this);
        return Physics::FSphereShape::Create(SphereRadius * std::min({Scale.X, Scale.Y, Scale.Z}));
    }

    void UCapsuleComponent::SetCapsuleSize(float NewRadius, float NewHalfHeight)
    {
        CapsuleRadius = NewRadius;
        CapsuleHalfHeight = NewHalfHeight;
        UpdatePhysicsShape();
    }

    Physics::FShapePtr UCapsuleComponent::CreateCollisionShape() const
    {
        const FVector3 Scale = AbsoluteScale(*this);
        return Physics::FCapsuleShape::Create(CapsuleRadius * std::min(Scale.X, Scale.Y), CapsuleHalfHeight * Scale.Z);
    }
}
