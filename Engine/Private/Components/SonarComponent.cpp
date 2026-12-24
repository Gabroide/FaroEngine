// SonarComponent.cpp — rayos y clasificación de obstáculos (ver SonarComponent.h).
#include "Components/SonarComponent.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Components/CharacterMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/World.h"

namespace Faro
{
    FARO_IMPLEMENT_ENUM(ESonarObstacle);
    FARO_IMPLEMENT_CLASS(USonarComponent);

    namespace
    {
        // Altura del rayo más bajo: por debajo están los resaltes que nadie nota al andar.
        constexpr float LowestRay = 5.0f;
        // Separación entre las muestras del suelo. Un hueco más estrecho no se traga a un personaje.
        constexpr float FloorSampleStep = 50.0f;

        struct FTracer
        {
            const Physics::FCollisionWorld& World;
            const AActor* Owner;
            std::optional<float> PlaneZ; // Suelo plano del movimiento de personaje: no tiene cuerpo físico.

            [[nodiscard]] bool Trace(const FVector3& Start, const FVector3& End, Physics::FHitResult& OutHit) const
            {
                TArray<Physics::FHitResult> Hits;
                World.RaycastAll(Start, End, Hits, Physics::MakeTraceFilter(Physics::ECollisionChannel::Pawn));
                for (const Physics::FHitResult& Hit : Hits)
                {
                    const UPrimitiveComponent* Component = ComponentOf(Hit);
                    if (Component == nullptr || Component->GetOwner() != Owner)
                    {
                        OutHit = Hit;
                        return true;
                    }
                }
                return false;
            }
            [[nodiscard]] UPrimitiveComponent* ComponentOf(const Physics::FHitResult& Hit) const
            {
                const Physics::FCollisionBodyDesc* Body = World.FindBody(Hit.Body);
                return Body != nullptr ? static_cast<UPrimitiveComponent*>(Body->UserData) : nullptr;
            }
            // Suelo entre Above por encima de Point y Below por debajo.
            [[nodiscard]] bool FindFloor(const FVector3& Point, float Above, float Below, float& OutZ, FVector3& OutNormal) const
            {
                Physics::FHitResult Hit;
                const bool bHit = Trace(Point + FVector3(0, 0, Above), Point - FVector3(0, 0, Below), Hit);
                if (PlaneZ && *PlaneZ >= Point.Z - Below && *PlaneZ <= Point.Z + Above && (!bHit || Hit.Position.Z <= *PlaneZ))
                {
                    OutZ = *PlaneZ;
                    OutNormal = FVector3(0.0f, 0.0f, 1.0f);
                    return true;
                }
                OutZ = Hit.Position.Z;
                OutNormal = Hit.Normal;
                return bHit;
            }
        };

        FString DescribeMeters(float Centimeters)
        {
            const int32 Tens = static_cast<int32>(Centimeters / 10.0f + 0.5f);
            if (Tens < 10)
            {
                return FormatText(FARO_TEXT("Sonar", "Centimetros", "{} centímetros"), Tens * 10);
            }
            if (Tens == 10)
            {
                return FARO_TEXT("Sonar", "UnMetro", "1 metro").ToString();
            }
            // El separador decimal depende del idioma: va en el texto traducido.
            return Tens % 10 == 0 ? FormatText(FARO_TEXT("Sonar", "Metros", "{} metros"), Tens / 10)
                                  : FormatText(FARO_TEXT("Sonar", "MetrosDecimal", "{},{} metros"), Tens / 10, Tens % 10);
        }

        FString DescribeAngle(float Angle)
        {
            const float Unwound = FMath::UnwindDegrees(Angle);
            const float Size = std::abs(Unwound);
            const bool bRight = Unwound > 0.0f;
            if (Size <= 22.5f)
            {
                return FARO_TEXT("Sonar", "Delante", "delante").ToString();
            }
            if (Size <= 67.5f)
            {
                return (bRight ? FARO_TEXT("Sonar", "DelanteDerecha", "delante a la derecha")
                               : FARO_TEXT("Sonar", "DelanteIzquierda", "delante a la izquierda"))
                    .ToString();
            }
            if (Size <= 112.5f)
            {
                return (bRight ? FARO_TEXT("Sonar", "Derecha", "a la derecha") : FARO_TEXT("Sonar", "Izquierda", "a la izquierda")).ToString();
            }
            if (Size <= 157.5f)
            {
                return (bRight ? FARO_TEXT("Sonar", "DetrasDerecha", "detrás a la derecha")
                               : FARO_TEXT("Sonar", "DetrasIzquierda", "detrás a la izquierda"))
                    .ToString();
            }
            return FARO_TEXT("Sonar", "Detras", "detrás").ToString();
        }
    }

    FText GetSonarObstacleDisplayName(ESonarObstacle Type)
    {
        switch (Type)
        {
        case ESonarObstacle::Clear:
            return FARO_TEXT("Sonar", "Tipo.Clear", "libre");
        case ESonarObstacle::Wall:
            return FARO_TEXT("Sonar", "Tipo.Wall", "pared");
        case ESonarObstacle::Step:
            return FARO_TEXT("Sonar", "Tipo.Step", "escalón");
        case ESonarObstacle::Ramp:
            return FARO_TEXT("Sonar", "Tipo.Ramp", "rampa");
        case ESonarObstacle::Drop:
            return FARO_TEXT("Sonar", "Tipo.Drop", "desnivel");
        case ESonarObstacle::Character:
            return FARO_TEXT("Sonar", "Tipo.Character", "personaje");
        case ESonarObstacle::Movable:
            return FARO_TEXT("Sonar", "Tipo.Movable", "objeto móvil");
        }
        return FText();
    }

    FSonarHit USonarComponent::Ping(float Angle) const { return Ping(Angle, GetComponentRotation().Yaw); }

    FSonarHit USonarComponent::Ping(float Angle, float ForwardYaw) const
    {
        FSonarHit Result;
        Result.Angle = Angle;
        Result.Distance = MaxDistance;
        const float Radians = FMath::DegreesToRadians(ForwardYaw + Angle);
        FVector3 Direction(std::cos(Radians), std::sin(Radians), 0.0f);
        const FVector3 Feet = GetComponentLocation();
        Result.Location = Feet + Direction * MaxDistance;
        UWorld* World = GetWorld();
        if (World == nullptr || GetOwner() == nullptr || MaxDistance <= 0.0f)
        {
            return Result;
        }
        FTracer Tracer{World->GetPhysicsWorld().GetCollisionWorld(), GetOwner(), std::nullopt};
        if (const auto* Movement = GetOwner()->FindComponentByClass<UCharacterMovementComponent>(); Movement != nullptr && Movement->bUseGroundPlane)
        {
            Tracer.PlaneZ = Movement->GroundZ;
        }
        const float MinFloorNormalZ = std::cos(FMath::DegreesToRadians(WalkableSlope)) - 1.0e-3f;

        // De pie en una rampa se explora a lo largo de ella: si no, lo único que habría delante sería la rampa.
        float FloorZ = Feet.Z;
        FVector3 FloorNormal;
        const bool bOnFloor = Tracer.FindFloor(Feet, StepHeight, DropHeight, FloorZ, FloorNormal);
        const float Rise = bOnFloor && FloorNormal.Z >= MinFloorNormalZ
                               ? -(FloorNormal.X * Direction.X + FloorNormal.Y * Direction.Y) / FloorNormal.Z
                               : 0.0f;

        // 1. Lo más cercano, a cualquier altura del cuerpo.
        Physics::FHitResult Nearest;
        bool bFound = false;
        const FVector3 Along(Direction.X, Direction.Y, Rise);
        for (const float Height : {LowestRay, StepHeight + LowestRay, BodyHeight * 0.6f, BodyHeight * 0.95f})
        {
            const FVector3 Start = Feet + FVector3(0.0f, 0.0f, Height);
            Physics::FHitResult Hit;
            if (Tracer.Trace(Start, Start + Along * MaxDistance, Hit) && (!bFound || Hit.Time < Nearest.Time))
            {
                Nearest = Hit;
                bFound = true;
            }
        }
        if (bFound)
        {
            Result.Distance = MaxDistance * Nearest.Time;
            Result.Location = Nearest.Position;
            Result.Component = Tracer.ComponentOf(Nearest);
            Result.Type = ESonarObstacle::Wall;
            if (Result.Component != nullptr && (Cast<APawn>(Result.Component->GetOwner()) != nullptr ||
                                                Result.Component->GetCollisionResponses().Channel == Physics::ECollisionChannel::Pawn))
            {
                Result.Type = ESonarObstacle::Character;
            }
            else if (Result.Component != nullptr && Result.Component->BodyType != Physics::EBodyType::Static)
            {
                Result.Type = ESonarObstacle::Movable;
            }
            else if (!Nearest.bStartPenetrating && Nearest.Normal.Z >= MinFloorNormalZ)
            {
                Result.Type = ESonarObstacle::Ramp;
            }
            else if (!Nearest.bStartPenetrating)
            {
                // ¿Hasta dónde llega? Se mira desde arriba, justo pasado el borde.
                const float GroundZ = Feet.Z + Rise * Result.Distance;
                const FVector3 Beyond = Nearest.Position + Direction;
                Physics::FHitResult Top;
                if (Tracer.Trace({Beyond.X, Beyond.Y, GroundZ + BodyHeight}, {Beyond.X, Beyond.Y, GroundZ}, Top) && !Top.bStartPenetrating &&
                    Top.Normal.Z >= MinFloorNormalZ && Top.Position.Z - GroundZ <= StepHeight)
                {
                    Result.Type = ESonarObstacle::Step;
                    Result.Height = Top.Position.Z - GroundZ;
                }
            }
        }

        // 2. ¿Se acaba el suelo antes? Se sigue su altura muestra a muestra, para que bajar una rampa o una
        //    escalera no parezca un desnivel.
        if (bOnFloor)
        {
            float LastGood = 0.0f;
            for (float Distance = FloorSampleStep; Distance < Result.Distance; Distance += FloorSampleStep)
            {
                const auto HasFloor = [&](float At, float& OutZ) {
                    const FVector3 Point(Feet.X + Direction.X * At, Feet.Y + Direction.Y * At, FloorZ);
                    FVector3 Normal;
                    return Tracer.FindFloor(Point, StepHeight + LowestRay, DropHeight, OutZ, Normal);
                };
                float NextZ = FloorZ;
                if (HasFloor(Distance, NextZ))
                {
                    LastGood = Distance;
                    FloorZ = NextZ;
                    continue;
                }
                // El borde está entre las dos últimas muestras: se busca partiendo por la mitad.
                float Bad = Distance;
                for (int32 Iteration = 0; Iteration < 5; ++Iteration)
                {
                    const float Middle = (LastGood + Bad) * 0.5f;
                    float Ignored = 0.0f;
                    (HasFloor(Middle, Ignored) ? LastGood : Bad) = Middle;
                }
                Result.Type = ESonarObstacle::Drop;
                Result.Distance = LastGood;
                Result.Height = 0.0f;
                Result.Location = {Feet.X + Direction.X * LastGood, Feet.Y + Direction.Y * LastGood, FloorZ};
                Result.Component = nullptr;
                break;
            }
        }
        return Result;
    }

    TArray<FSonarHit> USonarComponent::Scan() const { return Scan(GetComponentRotation().Yaw); }

    TArray<FSonarHit> USonarComponent::Scan(float ForwardYaw) const
    {
        TArray<FSonarHit> Hits;
        const int32 Count = FMath::Max(DirectionCount, 1);
        // En una vuelta entera, la primera y la última dirección coincidirían.
        const float Step = Count == 1 ? 0.0f : FanAngle / static_cast<float>(FanAngle >= 360.0f ? Count : Count - 1);
        const float First = -Step * static_cast<float>(FanAngle >= 360.0f ? Count / 2 : 0) - (FanAngle >= 360.0f || Count == 1 ? 0.0f : FanAngle * 0.5f);
        for (int32 Index = 0; Index < Count; ++Index)
        {
            Hits.push_back(Ping(First + Step * static_cast<float>(Index), ForwardYaw));
        }
        return Hits;
    }

    FString USonarComponent::DescribeHit(const FSonarHit& Hit)
    {
        const FString Direction = DescribeAngle(Hit.Angle);
        const FString Distance = DescribeMeters(Hit.Distance);
        if (Hit.Type == ESonarObstacle::Clear)
        {
            return FormatText(FARO_TEXT("Sonar", "FraseLibre", "{}, libre hasta {}"), Direction, Distance);
        }
        if (Hit.Type == ESonarObstacle::Step)
        {
            return FormatText(FARO_TEXT("Sonar", "FraseEscalon", "{}, escalón de {} centímetros a {}"), Direction,
                              static_cast<int32>(Hit.Height + 0.5f), Distance);
        }
        return FormatText(FARO_TEXT("Sonar", "Frase", "{}, {} a {}"), Direction, GetSonarObstacleDisplayName(Hit.Type).ToString(), Distance);
    }

    FString USonarComponent::DescribeScan(const TArray<FSonarHit>& Hits)
    {
        TArray<FSonarHit> Ordered = Hits;
        std::stable_sort(Ordered.begin(), Ordered.end(),
                         [](const FSonarHit& L, const FSonarHit& R) { return std::abs(L.Angle) + 0.01f < std::abs(R.Angle); });
        const auto Capitalized = [](const FString& Text) {
            // Las frases empiezan siempre por una dirección, y ninguna empieza por una letra acentuada.
            std::string Result = Text.ToStdString();
            if (!Result.empty() && Result[0] >= 'a' && Result[0] <= 'z')
            {
                Result[0] = static_cast<char>(Result[0] - 'a' + 'A');
            }
            return Result;
        };
        std::string Text;
        std::string Free;
        size_t FreeCount = 0;
        for (const FSonarHit& Hit : Ordered)
        {
            if (Hit.Type == ESonarObstacle::Clear)
            {
                Free += (Free.empty() ? "" : ", ") + DescribeAngle(Hit.Angle).ToStdString();
                ++FreeCount;
                continue;
            }
            Text += (Text.empty() ? "" : " ") + Capitalized(DescribeHit(Hit)) + ".";
        }
        if (FreeCount == Ordered.size())
        {
            return FARO_TEXT("Sonar", "TodoLibre", "Camino libre.").ToString();
        }
        if (FreeCount > 0)
        {
            Text += " " + FormatText(FARO_TEXT("Sonar", "Libres", "Libre: {}."), Free).ToStdString();
        }
        return FString(Text);
    }
}
