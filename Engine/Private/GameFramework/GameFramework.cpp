// GameFramework.cpp — clases de juego de la etapa 05C: controladores, GameMode, estados, HUD e
// inicio de jugador (ver sus cabeceras en GameFramework/). El pawn y el personaje están en Pawn.cpp.
#include <cmath>
#include <format>
#include <string>

#include "Components/CameraComponent.h"
#include "Object/GarbageCollector.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/World.h"
#include "Input/InputMapping.h"
#include "Components/CharacterMovementComponent.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(AController);
    FARO_IMPLEMENT_CLASS(APlayerController);
    FARO_IMPLEMENT_CLASS(AGameModeBase);
    FARO_IMPLEMENT_CLASS(APlayerStart);
    FARO_IMPLEMENT_CLASS(AGameStateBase);
    FARO_IMPLEMENT_CLASS(APlayerState);
    FARO_IMPLEMENT_CLASS(AHUD);

    // --- AController -------------------------------------------------------------------------

    AController::AController()
    {
        // Decide antes de que nada se mueva en el fotograma.
        TickGroup = ETickGroup::PrePhysics;
    }

    void AController::Possess(APawn* InPawn)
    {
        if (InPawn == Pawn)
        {
            return;
        }
        if (Pawn != nullptr)
        {
            UnPossess();
        }
        if (InPawn == nullptr || InPawn->IsPendingKill())
        {
            return;
        }
        // Un pawn, un controlador: si otro lo tenía, lo suelta.
        if (InPawn->Controller != nullptr)
        {
            InPawn->Controller->UnPossess();
        }
        Pawn = InPawn;
        InPawn->Controller = this;
        // La vista empieza mirando hacia donde mira el cuerpo.
        SetControlRotation(FRotator(ControlRotation.Pitch, InPawn->GetActorRotation().Yaw, 0.0f));
        InPawn->PossessedBy(this);
        OnPossess(InPawn);
        OnPossessedPawnChanged.Broadcast(InPawn);
    }

    void AController::UnPossess()
    {
        APawn* OldPawn = Pawn;
        if (OldPawn == nullptr)
        {
            return;
        }
        OnUnPossess();
        Pawn = nullptr;
        if (OldPawn->Controller == this)
        {
            OldPawn->Controller = nullptr;
            OldPawn->UnPossessed();
        }
        OnPossessedPawnChanged.Broadcast(nullptr);
    }

    void AController::OnPossess(APawn* InPawn)
    {
        static_cast<void>(InPawn);
    }

    void AController::OnUnPossess()
    {
    }

    void AController::SetControlRotation(const FRotator& NewRotation)
    {
        ControlRotation.Pitch = FMath::Clamp(NewRotation.Pitch, MinPitch, MaxPitch);
        ControlRotation.Yaw = FMath::UnwindDegrees(NewRotation.Yaw);
        ControlRotation.Roll = 0.0f; // la cámara no tiene alabeo (ver deuda de 05B)
    }

    void AController::AddYawInput(float Degrees)
    {
        if (Degrees != 0.0f)
        {
            SetControlRotation(FRotator(ControlRotation.Pitch, ControlRotation.Yaw + Degrees, 0.0f));
        }
    }

    void AController::AddPitchInput(float Degrees)
    {
        if (Degrees != 0.0f)
        {
            SetControlRotation(FRotator(ControlRotation.Pitch + Degrees, ControlRotation.Yaw, 0.0f));
        }
    }

    void AController::EndPlay(EEndPlayReason Reason)
    {
        UnPossess();
        Super::EndPlay(Reason);
    }

    void AController::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(Pawn);
        Collector.AddReferencedObject(PlayerState);
    }

    // --- APlayerController -------------------------------------------------------------------

    APlayerController::APlayerController() = default;

    void APlayerController::SetInputEnabled(bool bEnabled)
    {
        if (bInputEnabled == bEnabled)
        {
            return;
        }
        bInputEnabled = bEnabled;
        if (bEnabled)
        {
            // Mantener un botón durante la pausa no debe disparar un salto o un centrado al volver:
            // se exige soltar y pulsar de nuevo. Agacharse no se toca (ver la cabecera).
            bJumpWasActive = true;
            bCenterWasActive = true;
        }
    }

    void APlayerController::CenterView()
    {
        const APawn* MyPawn = GetPawn();
        const float Yaw = MyPawn != nullptr ? MyPawn->GetActorRotation().Yaw : GetControlRotation().Yaw;
        SetControlRotation(FRotator(DefaultViewPitch, Yaw, 0.0f));
        OnViewCentered.Broadcast();
    }

    void APlayerController::SetCinematicCamera(UCameraComponent* Camera)
    {
        if (Camera == nullptr && GetCinematicCamera() != nullptr)
        {
            // La pulsación que omite la cinemática no debe además hacer saltar al personaje.
            bJumpWasActive = true;
            bCenterWasActive = true;
        }
        CinematicCamera = Camera;
    }

    UCameraComponent* APlayerController::GetCinematicCamera() const { return CinematicCamera.Get(); }

    UCameraComponent* APlayerController::GetViewCamera() const
    {
        if (UCameraComponent* const Cinematic = CinematicCamera.Get())
        {
            return Cinematic;
        }
        const APawn* MyPawn = GetPawn();
        if (MyPawn == nullptr)
        {
            return nullptr;
        }
        for (UCameraComponent* Camera : MyPawn->GetComponentsByClass<UCameraComponent>())
        {
            if (Camera->IsActive())
            {
                return Camera;
            }
        }
        return nullptr;
    }

    void APlayerController::OnPossess(APawn* InPawn)
    {
        Super::OnPossess(InPawn);
        SetControlRotation(FRotator(DefaultViewPitch, InPawn->GetActorRotation().Yaw, 0.0f));
    }

    void APlayerController::Tick(float DeltaSeconds)
    {
        Super::Tick(DeltaSeconds);
        if (bInputEnabled && InputMapper != nullptr && GetCinematicCamera() == nullptr)
        {
            ProcessPlayerInput(DeltaSeconds);
        }
    }

    void APlayerController::ProcessPlayerInput(float DeltaSeconds)
    {
        const auto ValueOf = [this](FName ActionName) -> FInputActionValue {
            const FInputAction* Action = InputMapper->FindAction(ActionName);
            return Action != nullptr ? Action->GetValue() : FInputActionValue{};
        };
        const auto IsActive = [this](FName ActionName) {
            const FInputAction* Action = InputMapper->FindAction(ActionName);
            return Action != nullptr && Action->IsActive();
        };

        // Vista: el ratón es un desplazamiento; palanca y teclas, una velocidad (ver la cabecera).
        // Positivo en Y = mirar arriba (las asignaciones ya dan arriba como positivo).
        const float InvertY = bInvertLookY ? -1.0f : 1.0f;
        FVector2 Look = ValueOf("Mirar").Value;
        if (!bMouseLookEnabled)
        {
            Look = FVector2(0.0f, 0.0f);
        }
        Look.X = FMath::Abs(Look.X) < MouseLookDeadZone ? 0.0f : Look.X;
        Look.Y = FMath::Abs(Look.Y) < MouseLookDeadZone ? 0.0f : Look.Y;
        const FVector2 Turn = ValueOf("Girar").Value;
        AddYawInput(Look.X * MouseSensitivity + Turn.X * LookYawRate * DeltaSeconds);
        AddPitchInput((Look.Y * MouseSensitivity + Turn.Y * LookPitchRate * DeltaSeconds) * InvertY);

        const bool bCenter = IsActive("CentrarCamara");
        if (bCenter && !bCenterWasActive)
        {
            CenterView();
        }
        bCenterWasActive = bCenter;

        APawn* MyPawn = GetPawn();
        if (MyPawn == nullptr)
        {
            return;
        }

        // Movimiento relativo al giro de la vista (no a su inclinación: mirar al suelo no frena).
        const FVector2 Move = ValueOf("Mover").Value;
        if (Move.X != 0.0f || Move.Y != 0.0f)
        {
            const FRotator YawOnly(0.0f, GetControlRotation().Yaw, 0.0f);
            const FVector3 Forward = YawOnly.RotateVector(FVector3(1.0f, 0.0f, 0.0f));
            const FVector3 Right = YawOnly.RotateVector(FVector3(0.0f, 1.0f, 0.0f));
            MyPawn->AddMovementInput(Forward, Move.Y);
            MyPawn->AddMovementInput(Right, Move.X);
        }

        auto* Character = Cast<ACharacter>(MyPawn);
        if (Character == nullptr)
        {
            return;
        }
        // Saltar: en el flanco de subida (mantener pulsado no encadena saltos).
        const bool bJump = IsActive("Saltar");
        if (bJump && !bJumpWasActive)
        {
            Character->Jump();
        }
        else if (!bJump && bJumpWasActive)
        {
            Character->StopJumping();
        }
        bJumpWasActive = bJump;

        // Agacharse: sigue el estado de la acción (que ya aplica "mantener -> conmutar").
        const bool bCrouch = IsActive("Agacharse");
        if (bCrouch != bCrouchWasActive)
        {
            if (bCrouch)
            {
                Character->Crouch();
            }
            else
            {
                Character->UnCrouch();
            }
        }
        bCrouchWasActive = bCrouch;
    }

    void APlayerController::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(HUD);
    }

    // --- APlayerStart ------------------------------------------------------------------------

    APlayerStart::APlayerStart()
    {
        bCanEverTick = false;
    }

    // --- AGameModeBase -----------------------------------------------------------------------

    AGameModeBase::AGameModeBase()
    {
        bCanEverTick = false;
        GameStateClass = &AGameStateBase::StaticClass();
        PlayerControllerClass = &APlayerController::StaticClass();
        PlayerStateClass = &APlayerState::StaticClass();
        HUDClass = &AHUD::StaticClass();
        DefaultPawnClass = &ACharacter::StaticClass();
    }

    const UClass& AGameModeBase::ResolveClass(const UClass* Class, const UClass& Base)
    {
        if (Class == nullptr)
        {
            return Base;
        }
        if (!Class->IsChildOf(Base))
        {
            FARO_LOG(LogWorld, Warning, "La clase {} no deriva de {}: se usa {}.", Class->GetName(), Base.GetName(), Base.GetName());
            return Base;
        }
        return *Class;
    }

    AActor* AGameModeBase::SpawnGameActor(const UClass& Class, FName ActorName, const FVector3& SpawnLocation, const FRotator& SpawnRotation)
    {
        UWorld* World = GetWorld();
        if (World == nullptr)
        {
            return nullptr;
        }
        FActorSpawnParameters Parameters;
        Parameters.Name = ActorName;
        // Diferido: se marca como transitorio antes de que nadie lo vea.
        AActor* Actor = World->SpawnActorDeferred(Class, SpawnLocation, SpawnRotation, Parameters);
        if (Actor != nullptr)
        {
            Actor->SetTransient(true);
            World->FinishSpawning(Actor);
        }
        return Actor;
    }

    void AGameModeBase::StartPlay()
    {
        if (bMatchStarted)
        {
            return;
        }
        bMatchStarted = true;
        InitGame();
        if (APlayerController* Player = Login("Jugador"))
        {
            PostLogin(Player);
        }
        FARO_LOG(LogWorld, Log, "La partida empieza con el modo de juego {} y {} jugador.", GetClass().GetName(), GetNumPlayers());
    }

    void AGameModeBase::InitGame()
    {
        if (GameState == nullptr)
        {
            GameState = static_cast<AGameStateBase*>(SpawnGameActor(ResolveClass(GameStateClass, AGameStateBase::StaticClass()), "EstadoPartida"));
        }
    }

    APlayerController* AGameModeBase::Login(FName PlayerName)
    {
        const int32 PlayerNumber = GetNumPlayers() + 1;
        auto* Player = static_cast<APlayerController*>(SpawnGameActor(ResolveClass(PlayerControllerClass, APlayerController::StaticClass()),
                                                                      FName(FString::Printf("ControladorJugador_{}", PlayerNumber))));
        if (Player == nullptr)
        {
            return nullptr;
        }
        auto* State = static_cast<APlayerState*>(SpawnGameActor(ResolveClass(PlayerStateClass, APlayerState::StaticClass()),
                                                                FName(FString::Printf("EstadoJugador_{}", PlayerNumber))));
        if (State != nullptr)
        {
            State->PlayerName = PlayerName.ToString();
            State->PlayerId = PlayerNumber;
            Player->SetPlayerState(State);
            if (GameState != nullptr)
            {
                GameState->AddPlayerState(State);
            }
        }
        auto* NewHUD = static_cast<AHUD*>(SpawnGameActor(ResolveClass(HUDClass, AHUD::StaticClass()), FName(FString::Printf("HUD_{}", PlayerNumber))));
        if (NewHUD != nullptr)
        {
            NewHUD->SetOwningPlayerController(Player);
            Player->SetHUD(NewHUD);
        }
        Players.push_back(Player);
        return Player;
    }

    void AGameModeBase::PostLogin(APlayerController* NewPlayer)
    {
        RestartPlayer(NewPlayer);
    }

    APawn* AGameModeBase::RestartPlayer(AController* NewPlayer)
    {
        if (NewPlayer == nullptr || DefaultPawnClass == nullptr)
        {
            return nullptr;
        }
        if (APawn* OldPawn = NewPlayer->GetPawn())
        {
            NewPlayer->UnPossess();
            OldPawn->Destroy();
        }
        const AActor* Start = FindPlayerStart(NewPlayer);
        const FVector3 SpawnLocation = Start != nullptr ? Start->GetActorLocation() : FVector3::Zero;
        const FRotator SpawnRotation = Start != nullptr ? FRotator(0.0f, Start->GetActorRotation().Yaw, 0.0f) : FRotator::Zero;
        const APlayerState* State = NewPlayer->GetPlayerState();
        const int32 Number = State != nullptr ? State->PlayerId : 1;
        auto* NewPawn = static_cast<APawn*>(
            SpawnGameActor(ResolveClass(DefaultPawnClass, APawn::StaticClass()), FName(FString::Printf("PawnJugador_{}", Number)), SpawnLocation, SpawnRotation));
        if (NewPawn != nullptr)
        {
            NewPlayer->Possess(NewPawn);
        }
        return NewPawn;
    }

    AActor* AGameModeBase::FindPlayerStart(AController* Player) const
    {
        static_cast<void>(Player);
        const UWorld* World = GetWorld();
        if (World == nullptr)
        {
            return nullptr;
        }
        for (AActor* Actor : World->GetAllActors())
        {
            if (Actor->IsA(APlayerStart::StaticClass()) && !Actor->IsPendingKill())
            {
                return Actor;
            }
        }
        return nullptr;
    }

    void AGameModeBase::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(GameState);
        Collector.AddReferencedObjects(Players);
        std::erase(Players, nullptr);
    }

    // --- AGameStateBase / APlayerState -------------------------------------------------------

    AGameStateBase::AGameStateBase()
    {
        TickGroup = ETickGroup::PrePhysics;
    }

    void AGameStateBase::AddPlayerState(APlayerState* PlayerState)
    {
        if (PlayerState != nullptr && std::find(PlayerArray.begin(), PlayerArray.end(), PlayerState) == PlayerArray.end())
        {
            PlayerArray.push_back(PlayerState);
        }
    }

    void AGameStateBase::RemovePlayerState(APlayerState* PlayerState)
    {
        std::erase(PlayerArray, PlayerState);
    }

    void AGameStateBase::Tick(float DeltaSeconds)
    {
        Super::Tick(DeltaSeconds);
        ElapsedTime += DeltaSeconds;
    }

    void AGameStateBase::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObjects(PlayerArray);
        std::erase(PlayerArray, nullptr);
    }

    APlayerState::APlayerState()
    {
        bCanEverTick = false;
    }

    // --- AHUD --------------------------------------------------------------------------------

    namespace
    {
        // Frase traducida entera con marcadores {} (no fragmentos sueltos, que no se traducen bien).
        template <typename... TArgs>
        FString FormatHudText(const FText& Pattern, const TArgs&... Args)
        {
            const FString PatternText = Pattern.ToString();
            try
            {
                return FString(std::vformat(PatternText.View(), std::make_format_args(Args...)));
            }
            catch (const std::format_error&)
            {
                return PatternText;
            }
        }

        // Un decimal con el separador del idioma: «10,5 m» se lee «diez coma cinco metros» en
        // español; con punto, el lector dice «diez punto cinco».
        FString FormatDecimal(float Value)
        {
            std::string Text = std::format("{:.1f}", Value);
            const FString Separator = FARO_TEXT("HUD", "SeparadorDecimal", ",").ToString();
            if (const size_t Dot = Text.find('.'); Dot != std::string::npos && !Separator.IsEmpty())
            {
                Text.replace(Dot, 1, Separator.View());
            }
            return FString(Text);
        }
    }

    AHUD::AHUD()
    {
        bCanEverTick = false;
    }

    TArray<FString> AHUD::BuildLines() const
    {
        TArray<FString> Lines;
        if (!bShowHUD || OwningPlayer == nullptr)
        {
            return Lines;
        }
        const APawn* Pawn = OwningPlayer->GetPawn();
        if (Pawn == nullptr)
        {
            Lines.push_back(FARO_TEXT("HUD", "SinPawn", "Sin personaje.").ToString());
            return Lines;
        }
        // Posición en metros y con orientación en palabras: "1,5 m" se entiende mejor que "150".
        const FVector3 PawnLocation = Pawn->GetActorLocation();
        const float Speed = std::sqrt(Pawn->GetVelocity().X * Pawn->GetVelocity().X + Pawn->GetVelocity().Y * Pawn->GetVelocity().Y);
        FString State;
        if (const auto* Character = Cast<const ACharacter>(Pawn))
        {
            State = Character->IsFalling()    ? FARO_TEXT("HUD", "EnElAire", "en el aire").ToString()
                    : Character->IsCrouched() ? FARO_TEXT("HUD", "Agachado", "agachado").ToString()
                    : Speed > 1.0f && !MovingText.IsEmpty() ? MovingText
                    : Speed > 1.0f            ? FARO_TEXT("HUD", "Andando", "andando").ToString()
                                              : FARO_TEXT("HUD", "Quieto", "quieto").ToString();
        }
        // Nombre legible del tipo («personaje»), no el interno («PawnJugador_1», que se deletrea).
        const FString Who = Pawn->GetClass().HasAccessibilityMetadata() ? Pawn->GetClass().GetDisplayName().ToString() : Pawn->GetName().ToString();
        Lines.push_back(FormatHudText(FARO_TEXT("HUD", "LineaEstado", "{}: {}."), Who.View(), State.View()));
        Lines.push_back(FormatHudText(FARO_TEXT("HUD", "LineaPosicion", "Posición: X {} m, Y {} m, altura {} m. Velocidad: {} m/s."),
                                      FormatDecimal(PawnLocation.X / 100.0f).View(), FormatDecimal(PawnLocation.Y / 100.0f).View(),
                                      FormatDecimal(PawnLocation.Z / 100.0f).View(), FormatDecimal(Speed / 100.0f).View()));
        return Lines;
    }

    void AHUD::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(OwningPlayer);
    }
}
