// RenderComponents.cpp — componentes que alimentan al renderer: malla estática, cámara, luz y
// brazo de cámara (ver sus cabeceras en Components/).
#include <cmath>

#include "Components/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/World.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UStaticMeshComponent);
    FARO_IMPLEMENT_CLASS(UCameraComponent);
    FARO_IMPLEMENT_CLASS(ULightComponent);
    FARO_IMPLEMENT_CLASS(USpringArmComponent);
    FARO_IMPLEMENT_ENUM(ECameraProjectionMode);
    FARO_IMPLEMENT_ENUM(ELightType);

    // --- UStaticMeshComponent ---------------------------------------------------------------------

    bool UStaticMeshComponent::ShouldRender() const
    {
        return HasMesh() && IsActive() && IsRegistered() && IsVisibleInHierarchy();
    }

    FStaticMeshRenderItem UStaticMeshComponent::MakeRenderItem() const
    {
        FStaticMeshRenderItem Item;
        Item.MeshPath = MeshPath;
        Item.WorldMatrix = GetComponentTransform().ToMatrixWithScale();
        Item.bCastShadow = bCastShadow;
        if (const AActor* Owner = GetOwner())
        {
            Item.OwnerName = Owner->GetName();
        }
        Item.ComponentName = GetName();
        return Item;
    }

    // --- UCameraComponent -------------------------------------------------------------------------

    Renderer::FCamera UCameraComponent::GetCameraView() const
    {
        Renderer::FCamera Camera;
        Camera.Position = GetComponentLocation();
        // Guiñada y cabeceo se sacan del vector "delante" del mundo, no del FRotator: así no
        // dependen de cómo se compuso la rotación (padres, brazo de cámara...) y coinciden por
        // construcción con la convención de FCamera (X delante, Y derecha, Z arriba).
        const FVector3 Forward = GetForwardVector();
        Camera.Yaw = FMath::RadiansToDegrees(std::atan2(Forward.Y, Forward.X));
        Camera.Pitch = FMath::RadiansToDegrees(FMath::Asin(Forward.Z));
        Camera.Projection = ProjectionMode == ECameraProjectionMode::Orthographic ? Renderer::ECameraProjection::Orthographic
                                                                                 : Renderer::ECameraProjection::Perspective;
        Camera.FieldOfViewY = FieldOfView;
        Camera.OrthoHeight = OrthoHeight;
        Camera.NearZ = NearClip;
        Camera.FarZ = FarClip > NearClip ? FarClip : NearClip + 1.0f;
        return Camera;
    }

    // --- ULightComponent --------------------------------------------------------------------------

    FText GetLightTypeDisplayName(ELightType Type)
    {
        switch (Type)
        {
        case ELightType::Directional:
            return FARO_TEXT("Componente", "LightType.Directional", "direccional");
        case ELightType::Point:
            return FARO_TEXT("Componente", "LightType.Point", "puntual");
        case ELightType::Spot:
            return FARO_TEXT("Componente", "LightType.Spot", "foco");
        }
        return FText();
    }

    bool ULightComponent::IsLightEnabled() const
    {
        return IsActive() && IsRegistered() && IsVisibleInHierarchy() && Intensity > 0.0f;
    }

    void ULightComponent::ApplyToLighting(Renderer::FSceneLighting& Lighting, bool& bSunAssigned) const
    {
        if (!IsLightEnabled())
        {
            return;
        }
        if (LightType == ELightType::Directional)
        {
            if (bSunAssigned)
            {
                if (!bWarnedExtraSun)
                {
                    bWarnedExtraSun = true;
                    FARO_LOG(LogWorld, Warning, "Hay más de una luz direccional: {} se ignora (el renderer solo admite un sol).",
                             GetPathName());
                }
                return;
            }
            bSunAssigned = true;
            Lighting.Sun.Direction = GetLightDirection();
            Lighting.Sun.Color = LightColor;
            Lighting.Sun.Intensity = Intensity;
            Lighting.Sun.bCastShadows = bCastShadows;
            return;
        }

        Renderer::FLocalLight Light;
        Light.Type = LightType == ELightType::Spot ? Renderer::ELocalLightType::Spot : Renderer::ELocalLightType::Point;
        Light.Position = GetComponentLocation();
        Light.Direction = GetLightDirection();
        Light.Color = LightColor;
        Light.Intensity = Intensity;
        Light.Range = AttenuationRadius;
        // El interior nunca puede superar al exterior (el sombreador dividiría por cero o al revés).
        Light.OuterConeDegrees = OuterConeAngle;
        Light.InnerConeDegrees = InnerConeAngle < OuterConeAngle ? InnerConeAngle : OuterConeAngle * 0.9f;
        Light.bEnabled = true;
        Lighting.LocalLights.push_back(Light);
    }

    // --- USpringArmComponent ----------------------------------------------------------------------

    namespace
    {
        bool GSpringArmReduceMotion = false;
    }

    USpringArmComponent::USpringArmComponent()
    {
        // Hace tick para el retardo, después del movimiento del fotograma (como en Unreal).
        bCanEverTick = true;
        TickGroup = ETickGroup::PostPhysics;
    }

    void USpringArmComponent::SetReduceMotion(bool bReduce) noexcept
    {
        GSpringArmReduceMotion = bReduce;
    }

    bool USpringArmComponent::ShouldReduceMotion() noexcept
    {
        return GSpringArmReduceMotion;
    }

    bool USpringArmComponent::IsLocationLagActive() const noexcept
    {
        return bEnableCameraLag && CameraLagSpeed > 0.0f && !GSpringArmReduceMotion && bLagInitialized;
    }

    bool USpringArmComponent::IsRotationLagActive() const noexcept
    {
        return bEnableCameraRotationLag && CameraRotationLagSpeed > 0.0f && !GSpringArmReduceMotion && bLagInitialized;
    }

    FVector3 USpringArmComponent::GetDesiredOrigin() const
    {
        return GetComponentLocation() + TargetOffset;
    }

    FTransform USpringArmComponent::GetDesiredSocketTransform() const
    {
        const FTransform& World = GetComponentTransform();
        const FVector3 End = GetDesiredOrigin() - World.Rotation.GetAxisX() * TargetArmLength + World.Rotation.RotateVector(SocketOffset);
        return FTransform(World.Rotation, End, World.Scale3D);
    }

    FTransform USpringArmComponent::GetSocketTransform() const
    {
        const FTransform& World = GetComponentTransform();
        const FQuat Rotation = IsRotationLagActive() ? LaggedRotation : World.Rotation;
        const FVector3 Origin = IsLocationLagActive() ? LaggedOrigin : GetDesiredOrigin();
        const FVector3 End = Origin - Rotation.GetAxisX() * TargetArmLength + Rotation.RotateVector(SocketOffset);
        return FTransform(Rotation, End, World.Scale3D);
    }

    void USpringArmComponent::ResetLag()
    {
        LaggedOrigin = GetDesiredOrigin();
        LaggedRotation = GetComponentQuat();
        bLagInitialized = true;
        UpdateChildTransforms();
    }

    void USpringArmComponent::PostEditChangeProperty(FName PropertyName)
    {
        Super::PostEditChangeProperty(PropertyName);
        ResetLag();
    }

    void USpringArmComponent::OnRegister()
    {
        Super::OnRegister();
        ResetLag();
    }

    void USpringArmComponent::TickComponent(float DeltaSeconds)
    {
        Super::TickComponent(DeltaSeconds);
        if (!bLagInitialized)
        {
            ResetLag();
            return;
        }
        const FVector3 DesiredOrigin = GetDesiredOrigin();
        const FQuat DesiredRotation = GetComponentQuat();
        // Interpolación exponencial simple: cada fotograma recorre una fracción (dt · velocidad)
        // de lo que falta. Sin retardo activo, se sigue actualizando para que activarlo después no
        // dé un salto desde una posición antigua.
        const float LocationAlpha = FMath::Clamp(DeltaSeconds * CameraLagSpeed, 0.0f, 1.0f);
        const float RotationAlpha = FMath::Clamp(DeltaSeconds * CameraRotationLagSpeed, 0.0f, 1.0f);
        LaggedOrigin = IsLocationLagActive() ? FMath::Lerp(LaggedOrigin, DesiredOrigin, LocationAlpha) : DesiredOrigin;
        LaggedRotation = IsRotationLagActive() ? FQuat::Slerp(LaggedRotation, DesiredRotation, RotationAlpha) : DesiredRotation;
        UpdateChildTransforms();
    }
}
