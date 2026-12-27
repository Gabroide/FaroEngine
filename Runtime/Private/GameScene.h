// GameScene.h — del mundo de una partida a la escena 3D (separado de RuntimeGame en la 14B).
//
// Lo usan el Runtime y la vista de juego del editor, para que el mismo nivel se vea igual en los dos: el cuerpo animado
// del personaje, las mallas del proyecto, la cámara del jugador, el suelo y las partículas.
#pragma once

#include "Assets/SoundLibrary.h"
#include "Containers/Array.h"
#include "ParticleRenderer.h"
#include "String/FaroString.h"

namespace Faro
{
    class ACharacter;
    class APlayerController;
    class UWorld;
    class USkeletalMeshComponent;
    namespace Renderer
    {
        class FMeshScene;
    }

    class FGameScene
    {
    public:
        FGameScene() = default;
        virtual ~FGameScene() = default;
        FGameScene(const FGameScene&) = delete;
        FGameScene& operator=(const FGameScene&) = delete;

        // Pasa la cámara del personaje y las mallas del mundo a la escena 3D. Devuelve las partículas, que dibuja el viewport.
        [[nodiscard]] TArray<Renderer::FParticleSprite> UpdateScene(Renderer::FMeshScene& Scene) const;

    protected:
        static constexpr const char* StepPath = "generado:paso";

        [[nodiscard]] virtual UWorld* GetWorld() const = 0;
        // Mitad del lado del suelo que se dibuja. 0: no hay suelo.
        [[nodiscard]] virtual float GetGroundHalfExtent() const = 0;
        [[nodiscard]] virtual bool IsFirstPerson() const { return false; }
        // Falso: la escena conserva su propia cámara (Simular, 14B).
        [[nodiscard]] virtual bool UsesWorldCamera() const { return true; }

        [[nodiscard]] static float MakeGroundHalfExtent(bool bGroundPlane, float WalkableHalfExtent);
        [[nodiscard]] ACharacter* GetCharacter() const;
        [[nodiscard]] APlayerController* GetPlayer() const;
        [[nodiscard]] USkeletalMeshComponent* GetBody() const; // nulo si su malla no se pudo leer
        bool BuildCharacterMesh(Renderer::FMeshScene& Scene, FString& OutError);
        // Las mallas que usa el mundo, y el personaje si lo hay.
        // Find da el GUID de una ruta (no válido si no es un asset): los assets vienen del registro o, empaquetados, ya cocinados.
        void LoadProjectMeshes(Renderer::FMeshScene& Scene, const FSoundLibrary::FPathResolver& Find, const FAssetLoader& Load);
        // La animación la elige UAnimationComponent; aquí solo se pasa a palabras.
        void UpdateStatusFromAnimation();
    };
}
