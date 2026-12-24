// CollisionProfile.h — canales, respuestas y perfiles de colisión.
//
// Cada cuerpo pertenece a UN canal (qué es) y tiene una respuesta para cada canal (qué hace al
// encontrarse con algo de ese canal). Entre dos cuerpos gana la respuesta menos restrictiva: si uno
// bloquea y el otro solo se solapa, se solapan. Así ningún objeto puede obligar a otro a chocar.
//
// Un PERFIL es una combinación con nombre. En el editor se elige el perfil y no canal por canal: es
// una sola lista, más fácil de recorrer con teclado y de entender al oírla.
#pragma once

#include <array>

#include "CollisionWorld.h"
#include "Reflection/Reflection.h"

namespace Faro::Physics
{
    // Ordenadas de menos a más restrictiva: la respuesta común a dos cuerpos es el mínimo.
    FARO_ENUM(ECollisionResponse, uint8, Ignore, Overlap, Block);

    // Los dos últimos no son objetos sino preguntas: "¿se ve?" y "¿estorba a la cámara?". Se usan con
    // MakeTraceFilter.
    FARO_ENUM(ECollisionChannel, uint8, WorldStatic, WorldDynamic, Pawn, PhysicsBody, Visibility, Camera);
    inline constexpr size_t CollisionChannelCount = 6;

    FARO_ENUM(ECollisionProfile, uint8, NoCollision, BlockAll, BlockAllDynamic, OverlapAll, PhysicsActor, Pawn, Trigger);

    struct FCollisionResponses
    {
        ECollisionChannel Channel = ECollisionChannel::WorldStatic;
        std::array<ECollisionResponse, CollisionChannelCount> Responses{};

        [[nodiscard]] constexpr ECollisionResponse Get(ECollisionChannel To) const noexcept
        {
            return Responses[static_cast<size_t>(To)];
        }
        constexpr void Set(ECollisionChannel To, ECollisionResponse Response) noexcept
        {
            Responses[static_cast<size_t>(To)] = Response;
        }
        constexpr void SetAll(ECollisionResponse Response) noexcept { Responses.fill(Response); }
    };

    [[nodiscard]] FCollisionResponses GetProfileResponses(ECollisionProfile Profile);
    // La respuesta que se aplica de verdad entre dos cuerpos.
    [[nodiscard]] ECollisionResponse GetCombinedResponse(const FCollisionResponses& A, const FCollisionResponses& B) noexcept;
    // Traduce los canales a los bits que entiende FCollisionWorld.
    [[nodiscard]] FCollisionFilter MakeFilter(const FCollisionResponses& Responses) noexcept;
    // Para rayos y barridos: solo encuentra los cuerpos que BLOQUEAN ese canal.
    [[nodiscard]] FQueryFilter MakeTraceFilter(ECollisionChannel Channel, FCollisionBodyId Ignored = {}) noexcept;
}
