// WorldRenderScene.cpp — GatherWorldRenderScene (ver WorldRenderScene.h).
#include "GameFramework/WorldRenderScene.h"

#include "Components/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "GameFramework/World.h"

namespace Faro
{
    namespace
    {
        bool IsUsableCamera(const UCameraComponent* Camera)
        {
            return Camera != nullptr && IsValid(Camera) && !Camera->IsBeingDestroyed() && Camera->IsActive() && Camera->IsRegistered();
        }
    }

    FWorldRenderScene GatherWorldRenderScene(const UWorld& World, const UCameraComponent* PreferredCamera)
    {
        FWorldRenderScene Scene;
        const UCameraComponent* ChosenCamera = IsUsableCamera(PreferredCamera) ? PreferredCamera : nullptr;

        for (const AActor* Actor : World.GetAllActors())
        {
            for (const UActorComponent* Component : Actor->GetComponents())
            {
                if (Component == nullptr || Component->IsBeingDestroyed())
                {
                    continue;
                }
                if (const auto* Mesh = Cast<const UStaticMeshComponent>(Component))
                {
                    if (Mesh->ShouldRender())
                    {
                        Scene.Meshes.push_back(Mesh->MakeRenderItem());
                    }
                }
                else if (const auto* Skeletal = Cast<const USkeletalMeshComponent>(Component))
                {
                    if (Skeletal->ShouldRender())
                    {
                        Scene.SkeletalMeshes.push_back(Skeletal->MakeRenderItem());
                    }
                }
                else if (const auto* Effect = Cast<const UParticleSystemComponent>(Component))
                {
                    if (Effect->ShouldRender())
                    {
                        Effect->GetInstance().AppendSprites(Scene.Particles);
                    }
                }
                else if (const auto* Light = Cast<const ULightComponent>(Component))
                {
                    Light->ApplyToLighting(Scene.Lighting, Scene.bHasSunFromWorld);
                }
                else if (const auto* Camera = Cast<const UCameraComponent>(Component))
                {
                    if (ChosenCamera == nullptr && IsUsableCamera(Camera))
                    {
                        ChosenCamera = Camera;
                    }
                }
            }
        }

        if (ChosenCamera != nullptr)
        {
            Scene.bHasCamera = true;
            Scene.Camera = ChosenCamera->GetCameraView();
            if (const AActor* Owner = ChosenCamera->GetOwner())
            {
                Scene.CameraOwnerName = Owner->GetName();
            }
        }
        return Scene;
    }
}
