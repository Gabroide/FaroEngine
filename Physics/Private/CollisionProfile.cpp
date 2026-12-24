// CollisionProfile.cpp — perfiles predefinidos y su traducción a filtros (ver CollisionProfile.h).
#include "CollisionProfile.h"

#include <algorithm>

namespace Faro::Physics
{
    FARO_IMPLEMENT_ENUM(ECollisionResponse);
    FARO_IMPLEMENT_ENUM(ECollisionChannel);
    FARO_IMPLEMENT_ENUM(ECollisionProfile);

    namespace
    {
        constexpr uint32 ChannelBit(ECollisionChannel Channel) noexcept { return 1u << static_cast<uint32>(Channel); }
    }

    FCollisionResponses GetProfileResponses(ECollisionProfile Profile)
    {
        FCollisionResponses Result;
        switch (Profile)
        {
        case ECollisionProfile::NoCollision:
            break; // Todo a Ignore, que es el valor inicial.
        case ECollisionProfile::BlockAll:
            Result.SetAll(ECollisionResponse::Block);
            break;
        case ECollisionProfile::BlockAllDynamic:
            Result.Channel = ECollisionChannel::WorldDynamic;
            Result.SetAll(ECollisionResponse::Block);
            break;
        case ECollisionProfile::OverlapAll:
            Result.SetAll(ECollisionResponse::Overlap);
            break;
        case ECollisionProfile::PhysicsActor:
            Result.Channel = ECollisionChannel::PhysicsBody;
            Result.SetAll(ECollisionResponse::Block);
            break;
        case ECollisionProfile::Pawn:
            Result.Channel = ECollisionChannel::Pawn;
            Result.SetAll(ECollisionResponse::Block);
            Result.Set(ECollisionChannel::Visibility, ECollisionResponse::Ignore);
            break;
        case ECollisionProfile::Trigger:
            // Un disparador es invisible: ni tapa la vista ni empuja la cámara.
            Result.Channel = ECollisionChannel::WorldDynamic;
            Result.SetAll(ECollisionResponse::Overlap);
            Result.Set(ECollisionChannel::Visibility, ECollisionResponse::Ignore);
            Result.Set(ECollisionChannel::Camera, ECollisionResponse::Ignore);
            break;
        }
        return Result;
    }

    ECollisionResponse GetCombinedResponse(const FCollisionResponses& A, const FCollisionResponses& B) noexcept
    {
        return std::min(A.Get(B.Channel), B.Get(A.Channel));
    }

    FCollisionFilter MakeFilter(const FCollisionResponses& Responses) noexcept
    {
        FCollisionFilter Filter;
        Filter.Category = ChannelBit(Responses.Channel);
        Filter.Mask = 0;
        Filter.BlockMask = 0;
        for (size_t Index = 0; Index < CollisionChannelCount; ++Index)
        {
            const uint32 Bit = 1u << Index;
            Filter.Mask |= Responses.Responses[Index] != ECollisionResponse::Ignore ? Bit : 0u;
            Filter.BlockMask |= Responses.Responses[Index] == ECollisionResponse::Block ? Bit : 0u;
        }
        return Filter;
    }

    FQueryFilter MakeTraceFilter(ECollisionChannel Channel, FCollisionBodyId Ignored) noexcept
    {
        FQueryFilter Filter;
        Filter.BlockedCategory = ChannelBit(Channel);
        Filter.Ignored = Ignored;
        return Filter;
    }
}
