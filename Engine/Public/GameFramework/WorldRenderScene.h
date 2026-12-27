// WorldRenderScene.h — el puente entre el mundo (actores y componentes) y el renderer.
//
// GatherWorldRenderScene recorre los actores del mundo y produce una descripción PLANA de lo que
// hay que dibujar: mallas con su matriz, luces ya volcadas en Renderer::FSceneLighting y la cámara
// activa. No crea recursos de GPU ni depende de un dispositivo: quien tenga el FRenderDevice
// (viewport del editor, Runtime) carga las mallas por su ruta y dibuja. Separarlo así permite
// probar la conexión mundo → renderer sin GPU y deja la integración con el editor para después.
#pragma once

#include "Camera.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Array.h"
#include "Lighting.h"
#include "ParticleRenderer.h"

namespace Faro
{
    class UWorld;
    class UCameraComponent;

    struct FWorldRenderScene
    {
        TArray<FStaticMeshRenderItem> Meshes;
        TArray<FSkeletalMeshRenderItem> SkeletalMeshes; // cada una con su pose de este fotograma (13A)
        TArray<Renderer::FParticleSprite> Particles; // las de todos los efectos, sin ordenar (13C)
        // Parte de los valores por defecto (sol, cielo); las luces del mundo los sustituyen.
        Renderer::FSceneLighting Lighting;
        // ¿Había alguna luz direccional activa? Si no, Lighting.Sun es el sol por defecto.
        bool bHasSunFromWorld = false;
        bool bHasCamera = false;
        Renderer::FCamera Camera;
        // Para anunciar "Vista desde la cámara de Jugador_1".
        FName CameraOwnerName;
    };

    // PreferredCamera (opcional): se usa si está activa. Si no, la primera cámara activa que se
    // encuentre (actores en el orden de sus niveles, componentes en orden de creación).
    [[nodiscard]] FWorldRenderScene GatherWorldRenderScene(const UWorld& World, const UCameraComponent* PreferredCamera = nullptr);
}
