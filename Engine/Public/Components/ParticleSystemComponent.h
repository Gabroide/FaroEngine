// ParticleSystemComponent.h — UParticleSystemComponent: un efecto de partículas en el mundo (etapa 13C).
//
// Se pone en un actor, se elige un efecto hecho en el panel Efectos y sale de donde esté el componente. Las partículas
// quedan en el mundo: si el actor se mueve, deja un rastro.
//
// ACCESIBILIDAD: obedece «reducir animaciones» (SetReduceMotion) y limita siempre los destellos (ver ParticleSystem.h).
// Un efecto solo se ve: si informa de algo, como un fuego que quema, hay que decirlo también con sonido o con texto.
#pragma once

#include <functional>
#include <memory>

#include "Components/SceneComponent.h"
#include "Effects/ParticleSystem.h"

namespace Faro
{
    class UParticleSystemComponent : public USceneComponent
    {
        FARO_CLASS(UParticleSystemComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UParticleSystemComponent", "efecto de partículas"),
                           FARO_TEXT("Tipos", "UParticleSystemComponent.Description", "Fuego, chispas o humo. Se ve pero no suena: si avisa de algo, añade también un sonido."))
    public:
        UParticleSystemComponent();

        FARO_PROPERTY("Efecto", FString, ParticleSystemPath,
                      .AssetExtensions("fasset").AssetTypes("ParticleSystem")
                      .Tooltip(FARO_TEXT("Componente", "ParticleSystemPath.Tooltip", "Efecto hecho en el panel Efectos.")));

        // El que se pone a mano manda sobre ParticleSystemPath. Empieza desde el principio.
        void SetParticleSystem(std::shared_ptr<const FParticleSystem> InSystem);

        FARO_FUNCTION("Efecto", StartEffect)
        void StartEffect();
        // Dejan de nacer partículas; las que hay terminan su vida.
        FARO_FUNCTION("Efecto", StopEffect)
        void StopEffect();

        [[nodiscard]] const FParticleSystemInstance& GetInstance() const noexcept { return Instance; }
        [[nodiscard]] bool ShouldRender() const;

        // De dónde se leen los assets: el registro en el editor, lo cocinado en el Runtime.
        using FSystemLoader = std::function<std::shared_ptr<const FParticleSystem>(const FString& Path, FString& OutError)>;
        static void SetLoader(FSystemLoader Loader);
        // Lo indica el anfitrión según FSystemSettings::ShouldReduceMotion (global para todos los efectos).
        static void SetReduceMotion(bool bReduce) noexcept;

    protected:
        void BeginPlay() override;
        void TickComponent(float DeltaSeconds) override;

    private:
        FParticleSystemInstance Instance;
    };
}
