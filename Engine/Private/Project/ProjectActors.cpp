// ProjectActors.cpp — ver ProjectActors.h.
#include "Project/ProjectActors.h"

#include <algorithm>

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Input/InputMapping.h"

namespace Faro
{
    FARO_IMPLEMENT_ENUM(EGameView);
    FARO_IMPLEMENT_CLASS(ALevelRules);
    FARO_IMPLEMENT_CLASS(AGoalPoint);
    FARO_IMPLEMENT_CLASS(ASideScrollerController);
    FARO_IMPLEMENT_CLASS(ASideScrollerGameMode);

    ALevelRules::ALevelRules() { bCanEverTick = false; }

    AGoalPoint::AGoalPoint()
    {
        bCanEverTick = false;
        Mesh = CreateDefaultSubobject<UStaticMeshComponent>("Malla");
        Mesh->SetMeshPath("Meshes/Muestra.gltf");
        SetRootComponent(Mesh);
        Beacon = CreateDefaultSubobject<UAudioBeaconComponent>("Sonido");
        Beacon->AttachToComponent(Mesh);
        Beacon->SetRelativeLocation(FVector3(0.0f, 0.0f, 150.0f));
        Beacon->bAutoPlay = false; // la enciende la partida cuando le toca
        Beacon->FalloffDistance = 4000.0f; // tiene que oírse desde la otra punta del nivel
        Beacon->OcclusionStrength = 0.5f; // tras una pared se apaga, pero no se pierde
        Beacon->SubtitleText = FARO_TEXT("GameDemo", "SubtituloBaliza", "pitido");
    }

    ASideScrollerGameMode::ASideScrollerGameMode() { PlayerControllerClass = &ASideScrollerController::StaticClass(); }

    void ASideScrollerController::OnPossess(APawn* InPawn)
    {
        Super::OnPossess(InPawn);
        SetControlRotation(FRotator(ViewPitch, 0.0f, 0.0f));
    }

    void ASideScrollerController::ProcessPlayerInput(float DeltaSeconds)
    {
        // Saltar y agacharse son los de siempre. Lo que ha movido la vista y al personaje se cambia después.
        Super::ProcessPlayerInput(DeltaSeconds);
        SetControlRotation(FRotator(ViewPitch, 0.0f, 0.0f));
        APawn* const MyPawn = GetPawn();
        if (MyPawn == nullptr)
        {
            return;
        }
        MyPawn->ConsumeMovementInputVector();

        const auto ValueOf = [this](FName ActionName)
        {
            const FInputAction* const Action = GetInputMapper()->FindAction(ActionName);
            return Action != nullptr ? Action->GetValue().Value : FVector2(0.0f, 0.0f);
        };
        // Un gesto claro del ratón cambia el lado; volver atrás empieza a contar de nuevo, para que un temblor no lo haga.
        constexpr float TravelToTurn = 4.0f; // unos cuarenta píxeles
        const float Look = bMouseLookEnabled ? ValueOf("Mirar").X : 0.0f;
        if (Look != 0.0f)
        {
            MouseTravel = Look * MouseTravel < 0.0f ? Look : std::clamp(MouseTravel + Look, -TravelToTurn, TravelToTurn);
            const int32 Side = MouseTravel >= TravelToTurn ? 1 : MouseTravel <= -TravelToTurn ? -1 : Facing;
            if (Side != Facing)
            {
                Facing = Side;
                OnFacingChanged.Broadcast(Facing);
            }
        }
        const FVector2 Move = ValueOf("Mover");
        float Side = std::clamp(Move.X + ValueOf("Girar").X, -1.0f, 1.0f);
        if (Side != 0.0f)
        {
            Facing = Side > 0.0f ? 1 : -1;
            MouseTravel = 0.0f;
        }
        else
        {
            Side = Move.Y * static_cast<float>(Facing);
        }
        bPushingBlockedSide = Side * static_cast<float>(BlockedSide) > 0.0f;
        if (!bPushingBlockedSide)
        {
            MyPawn->AddMovementInput(FVector3(0.0f, 1.0f, 0.0f), Side);
        }
    }
}
