// ParticleSystemComponent.cpp — ver ParticleSystemComponent.h.
#include "Components/ParticleSystemComponent.h"

#include "Profiler.h"
#include "GameFramework/World.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UParticleSystemComponent);

    namespace
    {
        bool bReduceParticleMotion = false;

        UParticleSystemComponent::FSystemLoader& GetLoader()
        {
            static UParticleSystemComponent::FSystemLoader Loader;
            return Loader;
        }

        // Cada componente con la suya: dos hogueras iguales no deben arder a la vez.
        uint32 NextSeed() noexcept
        {
            static uint32 Last = 0;
            return ++Last;
        }
    }

    UParticleSystemComponent::UParticleSystemComponent()
    {
        bCanEverTick = true;
        TickGroup = ETickGroup::PostPhysics; // con el actor ya en su sitio de este fotograma
    }

    void UParticleSystemComponent::SetLoader(FSystemLoader Loader) { GetLoader() = std::move(Loader); }
    void UParticleSystemComponent::SetReduceMotion(bool bReduce) noexcept { bReduceParticleMotion = bReduce; }

    void UParticleSystemComponent::SetParticleSystem(std::shared_ptr<const FParticleSystem> InSystem) { Instance.SetSystem(std::move(InSystem), NextSeed()); }

    void UParticleSystemComponent::StartEffect()
    {
        Instance.Restart();
        Instance.SetEmitting(true);
    }
    void UParticleSystemComponent::StopEffect() { Instance.SetEmitting(false); }

    bool UParticleSystemComponent::ShouldRender() const { return Instance.GetSystem() != nullptr && IsActive() && IsRegistered() && IsVisibleInHierarchy(); }

    void UParticleSystemComponent::BeginPlay()
    {
        Super::BeginPlay();
        if (Instance.GetSystem() != nullptr || ParticleSystemPath.IsEmpty())
        {
            return;
        }
        FString Error;
        if (std::shared_ptr<const FParticleSystem> Loaded = GetLoader() ? GetLoader()(ParticleSystemPath, Error) : nullptr)
        {
            SetParticleSystem(std::move(Loaded));
        }
        else
        {
            FARO_LOG(LogWorld, Warning, "{}: no se puede leer el efecto {}. {}", GetPathName(), ParticleSystemPath, Error);
        }
    }

    void UParticleSystemComponent::TickComponent(float DeltaSeconds)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Particles);
        Super::TickComponent(DeltaSeconds);
        Instance.Update(DeltaSeconds, GetComponentTransform(), bReduceParticleMotion);
    }
}
