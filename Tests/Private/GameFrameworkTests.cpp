// GameFrameworkTests.cpp — etapa 05C: el GameMode crea jugador, estados, HUD y pawn; posesión;
// movimiento provisional (andar, frenar, saltar, caer, agacharse, borde); entrada del jugador a
// través del Input Mapping (teclado, ratón y mando simulados con FInputState); cámara en tercera
// persona; y que lo creado por la partida no se guarda en el nivel.
#include <cmath>

#include "Components/CameraComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/SpringArmComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/World.h"
#include "GameFramework/WorldRenderScene.h"
#include "Input/InputMapping.h"
#include "InputKeys.h"
#include "InputState.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;

namespace GameFrameworkTestTypes
{
    constexpr float Step = 1.0f / 60.0f;

    struct FGameFixture
    {
        int32 Baseline = 0;
        UWorld* World = nullptr;

        explicit FGameFixture(const FVector3& StartLocation = FVector3::Zero, float StartYaw = 0.0f)
        {
            Baseline = FUObjectArray::Get().GetNumLiveObjects();
            World = UWorld::CreateWorld("MundoJuego");
            World->SpawnActor<APlayerStart>(StartLocation, FRotator(0.0f, StartYaw, 0.0f), {"Inicio", nullptr});
            World->SetGameModeClass(&AGameModeBase::StaticClass());
            World->BeginPlay();
        }
        ~FGameFixture()
        {
            World->DestroyWorld();
            FGarbageCollector::Collect();
            FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
        }

        APlayerController* Player() const { return World->GetFirstPlayerController(); }
        ACharacter* Character() const { return Cast<ACharacter>(Player()->GetPawn()); }
        UCharacterMovementComponent* Movement() const { return Character()->GetCharacterMovement(); }

        void Tick(float Seconds)
        {
            for (float Time = 0.0f; Time < Seconds - 0.0001f; Time += Step)
            {
                World->Tick(Step);
            }
        }
        // Mantiene una dirección (ejes del mundo) durante Seconds.
        void Walk(const FVector3& Direction, float Seconds)
        {
            for (float Time = 0.0f; Time < Seconds - 0.0001f; Time += Step)
            {
                Character()->AddMovementInput(Direction);
                World->Tick(Step);
            }
        }
    };

    FInputModifiers Mods(bool bInvert = false, bool bToY = false, float Scale = 1.0f)
    {
        FInputModifiers Result;
        Result.bInvert = bInvert;
        Result.bToYAxis = bToY;
        Result.Scale = Scale;
        return Result;
    }
}

using namespace GameFrameworkTestTypes;

FARO_TEST(GameFramework, GameModeCreatesPlayerStateHudAndPawn)
{
    FGameFixture Game(FVector3(500.0f, 200.0f, 0.0f), 90.0f);
    UWorld* World = Game.World;

    AGameModeBase* Mode = World->GetAuthGameMode();
    FARO_EXPECT(Mode != nullptr && Mode->HasMatchStarted() && Mode->GetNumPlayers() == 1);
    AGameStateBase* State = World->GetGameState();
    FARO_EXPECT(State != nullptr);

    APlayerController* Player = Game.Player();
    FARO_EXPECT(Player != nullptr && Player->HasActorBegunPlay());
    FARO_EXPECT(Player->GetPlayerState() != nullptr && Player->GetPlayerState()->PlayerId == 1);
    FARO_EXPECT(State->GetPlayerArray().size() == 1 && State->GetPlayerArray()[0] == Player->GetPlayerState());
    FARO_EXPECT(Player->GetHUD() != nullptr && Player->GetHUD()->GetOwningPlayerController() == Player);

    // El pawn por defecto es un personaje, en el inicio y con su orientación; la vista mira igual.
    ACharacter* Character = Game.Character();
    FARO_EXPECT(Character != nullptr && Character->HasActorBegunPlay());
    FARO_EXPECT(Character->GetController() == Player && Character->IsPlayerControlled());
    FARO_EXPECT(Character->GetActorLocation().Equals(FVector3(500.0f, 200.0f, 0.0f), 0.01f));
    FARO_EXPECT_NEAR(Character->GetActorRotation().Yaw, 90.0f, 0.01f);
    FARO_EXPECT_NEAR(Player->GetControlRotation().Yaw, 90.0f, 0.01f);
    FARO_EXPECT_NEAR(Player->GetControlRotation().Pitch, Player->DefaultViewPitch, 0.01f);
    FARO_EXPECT(Character->GetPlayerState() == Player->GetPlayerState());

    // El HUD también es texto (para el lector de pantalla).
    const TArray<FString> Lines = Player->GetHUD()->BuildLines();
    FARO_EXPECT(Lines.size() == 2 && Lines[0].Contains("quieto"));

    // Todo lo creado por la partida es transitorio: el nivel guardado solo tiene el inicio.
    FARO_EXPECT(Mode->IsTransient() && Player->IsTransient() && Character->IsTransient() && State->IsTransient());
    const FJsonValue Json = UWorld::SaveLevelToJson(*World->GetPersistentLevel());
    const FJsonValue* Actors = Json.Find("Actors");
    FARO_EXPECT(Actors != nullptr && Actors->Num() == 1);
}

FARO_TEST(GameFramework, HudSaysHowTheCharacterMoves)
{
    FGameFixture Game;
    AHUD* const Hud = Game.World->GetFirstPlayerController()->GetHUD();
    const auto State = [Hud] { return Hud->BuildLines()[0]; };
    Hud->SetMovingText("corriendo");
    FARO_EXPECT(State().Contains("quieto")); // solo vale en movimiento
    Game.Walk(FVector3::Forward, 0.2f);
    FARO_EXPECT(State().Contains("corriendo") && !State().Contains("andando"));
    Hud->SetMovingText(FString());
    FARO_EXPECT(State().Contains("andando"));
}

FARO_TEST(GameFramework, WorldWithoutGameModeHasNoPlayer)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoSinModo");
    World->BeginPlay();
    FARO_EXPECT(World->GetAuthGameMode() == nullptr && World->GetFirstPlayerController() == nullptr);
    FARO_EXPECT(World->GetAllActors().empty());
    World->DestroyWorld();
    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
}

FARO_TEST(GameFramework, PossessAndUnPossess)
{
    FGameFixture Game;
    APlayerController* Player = Game.Player();
    ACharacter* First = Game.Character();
    ACharacter* Second = Game.World->SpawnActor<ACharacter>(FVector3(100.0f, 0.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f));

    int32 Changes = 0;
    Player->OnPossessedPawnChanged.Add([&Changes](APawn*) { ++Changes; });
    Player->Possess(Second);
    FARO_EXPECT(Player->GetPawn() == Second && Second->GetController() == Player);
    FARO_EXPECT(First->GetController() == nullptr);
    FARO_EXPECT_NEAR(Player->GetControlRotation().Yaw, -90.0f, 0.01f);
    FARO_EXPECT(Changes == 2); // soltar el primero + tomar el segundo

    // Destruir el pawn poseído lo suelta.
    Second->Destroy();
    FARO_EXPECT(Player->GetPawn() == nullptr);

    // RestartPlayer crea otro pawn en el inicio.
    APawn* Respawned = Game.World->GetAuthGameMode()->RestartPlayer(Player);
    FARO_EXPECT(Respawned != nullptr && Player->GetPawn() == Respawned);
    Player->UnPossess();
    FARO_EXPECT(Player->GetPawn() == nullptr && Respawned->GetController() == nullptr);
}

FARO_TEST(GameFramework, WalkAcceleratesAndBrakes)
{
    FGameFixture Game;
    UCharacterMovementComponent* Movement = Game.Movement();
    FARO_EXPECT(Movement->IsMovingOnGround());

    // 1 s hacia +Y: alcanza la velocidad máxima (2000 cm/s² → 0,225 s) y se orienta a +Y.
    Game.Walk(FVector3(0.0f, 1.0f, 0.0f), 1.0f);
    FARO_EXPECT_NEAR(Movement->GetHorizontalSpeed(), Movement->MaxWalkSpeed, 0.5f);
    const float Distance = Game.Character()->GetActorLocation().Y;
    FARO_EXPECT(Distance > 380.0f && Distance < 420.0f);
    FARO_EXPECT_NEAR(Game.Character()->GetActorRotation().Yaw, 90.0f, 0.5f);
    FARO_EXPECT_NEAR(Game.Character()->GetActorLocation().Z, 0.0f, 0.01f);

    // La diagonal no es más rápida.
    Game.Walk(FVector3(1.0f, 1.0f, 0.0f), 0.5f);
    FARO_EXPECT(Movement->GetHorizontalSpeed() <= Movement->MaxWalkSpeed + 0.5f);

    // Sin entrada frena hasta parar.
    Game.Tick(0.5f);
    FARO_EXPECT_NEAR(Movement->GetHorizontalSpeed(), 0.0f, 0.01f);
}

FARO_TEST(GameFramework, JumpFallAndLand)
{
    FGameFixture Game;
    ACharacter* Character = Game.Character();
    UCharacterMovementComponent* Movement = Game.Movement();
    int32 Jumps = 0;
    int32 Landings = 0;
    float Impact = 0.0f;
    Movement->OnJumped.Add([&Jumps] { ++Jumps; });
    Movement->OnLanded.Add([&](float Speed) {
        ++Landings;
        Impact = Speed;
    });

    FARO_EXPECT(Character->CanJump());
    Character->Jump();
    Game.Tick(Step);
    FARO_EXPECT(Character->IsFalling() && !Character->CanJump() && Jumps == 1);

    // Pedir otro salto en el aire no hace nada.
    Character->Jump();
    float MaxHeight = 0.0f;
    float AirTime = Step;
    while (Character->IsFalling() && AirTime < 3.0f)
    {
        Game.Tick(Step);
        AirTime += Step;
        MaxHeight = FMath::Max(MaxHeight, Character->GetActorLocation().Z);
    }
    // Altura v²/2g = 450² / 1960 ≈ 103 cm, menos v·dt/2 ≈ 3,75 cm que pierde Euler semiimplícito
    // con pasos de 1/60 s (≈ 99,6 cm); vuelo 2v/g ≈ 0,92 s.
    FARO_EXPECT_NEAR(MaxHeight, 99.6f, 1.0f);
    FARO_EXPECT_NEAR(AirTime, 0.92f, 0.05f);
    FARO_EXPECT(Jumps == 1 && Landings == 1);
    FARO_EXPECT_NEAR(Impact, 450.0f, 20.0f);
    FARO_EXPECT_NEAR(Character->GetActorLocation().Z, 0.0f, 0.01f);
    FARO_EXPECT(Movement->IsMovingOnGround());

    // Un personaje colocado en alto cae solo.
    Character->SetActorLocation(FVector3(0.0f, 0.0f, 200.0f));
    Game.Tick(Step);
    FARO_EXPECT(Character->IsFalling());
    Game.Tick(1.0f);
    FARO_EXPECT(Movement->IsMovingOnGround() && Landings == 2);
}

FARO_TEST(GameFramework, CrouchSlowsAndLowers)
{
    FGameFixture Game;
    ACharacter* Character = Game.Character();
    UCharacterMovementComponent* Movement = Game.Movement();
    TArray<bool> Changes;
    Movement->OnCrouchChanged.Add([&Changes](bool bCrouched) { Changes.push_back(bCrouched); });

    const float StandingBoom = Character->GetCameraBoom()->RelativeLocation.Z;
    Character->Crouch();
    Game.Walk(FVector3(1.0f, 0.0f, 0.0f), 1.0f);
    FARO_EXPECT(Character->IsCrouched() && Changes.size() == 1 && Changes[0]);
    FARO_EXPECT_NEAR(Movement->GetHorizontalSpeed(), Movement->MaxWalkSpeedCrouched, 0.5f);
    FARO_EXPECT_NEAR(Character->GetCurrentHeight(), Character->CrouchedHeight, 0.01f);
    FARO_EXPECT(Character->GetCameraBoom()->RelativeLocation.Z < StandingBoom);

    // Saltar agachado: primero se levanta, y no vuelve a agacharse al aterrizar.
    Character->Jump();
    Game.Tick(Step);
    FARO_EXPECT(!Character->IsCrouched() && Character->IsFalling());
    Game.Tick(1.2f);
    FARO_EXPECT(!Character->IsCrouched() && Movement->IsMovingOnGround());

    // Agacharse en el aire se aplica al tocar el suelo.
    Character->Jump();
    Game.Tick(Step);
    Character->Crouch();
    Game.Tick(Step * 3);
    FARO_EXPECT(!Character->IsCrouched());
    Game.Tick(1.2f);
    FARO_EXPECT(Character->IsCrouched());
    Character->UnCrouch();
    Game.Tick(Step);
    FARO_EXPECT(!Character->IsCrouched());
    FARO_EXPECT_NEAR(Character->GetCameraBoom()->RelativeLocation.Z, StandingBoom, 0.01f);
}

FARO_TEST(GameFramework, BoundaryStopsAndWarnsOnce)
{
    FGameFixture Game;
    UCharacterMovementComponent* Movement = Game.Movement();
    Movement->WalkableHalfExtent = 100.0f;
    int32 Hits = 0;
    Movement->OnHitBoundary.Add([&Hits] { ++Hits; });
    Game.Walk(FVector3(1.0f, 0.0f, 0.0f), 1.5f);
    FARO_EXPECT_NEAR(Game.Character()->GetActorLocation().X, 100.0f, 0.01f);
    FARO_EXPECT(Hits == 1);
    // Alejarse y volver a chocar avisa otra vez.
    Game.Walk(FVector3(-1.0f, 0.0f, 0.0f), 0.3f);
    Game.Walk(FVector3(1.0f, 0.0f, 0.0f), 1.0f);
    FARO_EXPECT(Hits == 2);
}

FARO_TEST(GameFramework, PlayerInputFromKeyboardMouseAndGamepad)
{
    FGameFixture Game;
    APlayerController* Player = Game.Player();
    ACharacter* Character = Game.Character();

    FInputMapper Mapper;
    Mapper.AddAction("Mover", "Mover", EInputValueType::Axis2D);
    Mapper.AddAction("Mirar", "Mirar", EInputValueType::Axis2D);
    Mapper.AddAction("Girar", "Girar", EInputValueType::Axis2D);
    Mapper.AddAction("Saltar", "Saltar", EInputValueType::Digital);
    Mapper.AddAction("Agacharse", "Agacharse", EInputValueType::Digital).bAllowToggle = true;
    Mapper.AddAction("CentrarCamara", "Centrar", EInputValueType::Digital);
    FInputMappingContext Context("Juego");
    Context.Map("Mover", EKeys::Letter('W'), Mods(false, true));
    Context.Map("Mover", EKeys::MouseLeft, Mods(false, true));
    Context.Map("Mover", EKeys::GamepadLeftX);
    Context.Map("Mirar", EKeys::MouseX, Mods(false, false, 0.1f));
    Context.Map("Girar", EKeys::Left, Mods(true));
    Context.Map("Girar", EKeys::GamepadRightX);
    Context.Map("Saltar", EKeys::SpaceBar);
    Context.Map("Saltar", EKeys::GamepadA);
    Context.Map("Agacharse", EKeys::Letter('C'));
    Context.Map("CentrarCamara", EKeys::Letter('R'));
    Mapper.AddContext(Context);
    Player->SetInputMapper(&Mapper);

    FInputState State;
    double Now = 0.0;
    const auto Frames = [&](float Seconds, const auto& EachFrame) {
        for (float Time = 0.0f; Time < Seconds - 0.0001f; Time += Step)
        {
            EachFrame();
            Mapper.Update(State, Now);
            Game.World->Tick(Step);
            State.EndFrame();
            Now += Step;
        }
    };
    const auto Hold = [&](float Seconds) { Frames(Seconds, [] {}); };

    // Teclado: W avanza hacia donde mira la vista (giro 0 = +X).
    State.SetButton(EKeys::Letter('W'), true, Now);
    Hold(0.5f);
    State.SetButton(EKeys::Letter('W'), false, Now);
    FARO_EXPECT(Character->GetActorLocation().X > 100.0f);
    FARO_EXPECT_NEAR(Character->GetActorLocation().Y, 0.0f, 0.01f);
    Hold(0.5f);

    // Flecha izquierda (Girar): 120 °/s durante 0,5 s → −60°. Ahora W va hacia −60°.
    State.SetButton(EKeys::Left, true, Now);
    Hold(0.5f);
    State.SetButton(EKeys::Left, false, Now);
    FARO_EXPECT_NEAR(Player->GetControlRotation().Yaw, -60.0f, 1.0f);
    const FVector3 Before = Character->GetActorLocation();
    State.SetButton(EKeys::Letter('W'), true, Now);
    Hold(0.5f);
    State.SetButton(EKeys::Letter('W'), false, Now);
    const FVector3 Moved = Character->GetActorLocation() - Before;
    FARO_EXPECT_NEAR(FMath::RadiansToDegrees(std::atan2(Moved.Y, Moved.X)), -60.0f, 1.0f);
    Hold(0.5f);

    // Ratón: 10 píxeles · 0,1 · sensibilidad 1,5 = 1,5° por fotograma, sin depender del tiempo.
    const float YawBefore = Player->GetControlRotation().Yaw;
    State.AddRelative(EKeys::MouseX, 10.0f);
    Hold(Step);
    FARO_EXPECT_NEAR(Player->GetControlRotation().Yaw - YawBefore, 1.5f, 0.01f);

    // Solo ratón: mantener el botón izquierdo avanza.
    const FVector3 BeforeMouse = Character->GetActorLocation();
    State.SetButton(EKeys::MouseLeft, true, Now);
    Hold(0.5f);
    State.SetButton(EKeys::MouseLeft, false, Now);
    FARO_EXPECT((Character->GetActorLocation() - BeforeMouse).Length() > 100.0f);
    Hold(0.5f);

    // Mando: palanca izquierda a la derecha (eje X) mueve a la derecha de la vista.
    const FVector3 BeforePad = Character->GetActorLocation();
    State.SetAxis(EKeys::GamepadLeftX, 1.0f);
    Hold(0.5f);
    State.SetAxis(EKeys::GamepadLeftX, 0.0f);
    const FVector3 PadMoved = Character->GetActorLocation() - BeforePad;
    const float PadYaw = FMath::RadiansToDegrees(std::atan2(PadMoved.Y, PadMoved.X));
    FARO_EXPECT_NEAR(FMath::UnwindDegrees(PadYaw - Player->GetControlRotation().Yaw), 90.0f, 1.5f);
    Hold(0.5f);

    // Saltar con el botón A (en el flanco: mantenerlo no encadena saltos).
    int32 Jumps = 0;
    Character->GetCharacterMovement()->OnJumped.Add([&Jumps] { ++Jumps; });
    State.SetButton(EKeys::GamepadA, true, Now);
    Hold(1.5f);
    State.SetButton(EKeys::GamepadA, false, Now);
    FARO_EXPECT(Jumps == 1 && !Character->IsFalling());
    // Un fotograma sin la acción: soltar A y pulsar Espacio a la vez no es un flanco nuevo.
    Hold(Step);
    State.SetButton(EKeys::SpaceBar, true, Now);
    Hold(Step * 2);
    State.SetButton(EKeys::SpaceBar, false, Now);
    FARO_EXPECT(Jumps == 2 && Character->IsFalling());
    Hold(1.2f);

    // Agacharse con C mientras se mantiene; con "mantener → conmutar" basta una pulsación.
    State.SetButton(EKeys::Letter('C'), true, Now);
    Hold(Step * 3);
    FARO_EXPECT(Character->IsCrouched());
    State.SetButton(EKeys::Letter('C'), false, Now);
    Hold(Step * 3);
    FARO_EXPECT(!Character->IsCrouched());
    Mapper.GetOptions().bHoldToToggle = true;
    State.SetButton(EKeys::Letter('C'), true, Now);
    Hold(Step * 2);
    State.SetButton(EKeys::Letter('C'), false, Now);
    Hold(Step * 3);
    FARO_EXPECT(Character->IsCrouched());
    // Sin entrada (remapeo, pausa): el agachado conmutado se conserva y no se anuncia nada.
    Player->SetInputEnabled(false);
    Hold(Step * 2);
    FARO_EXPECT(Character->IsCrouched());
    Player->SetInputEnabled(true);
    Hold(Step * 2);
    FARO_EXPECT(Character->IsCrouched());
    // Otra pulsación lo desactiva.
    State.SetButton(EKeys::Letter('C'), true, Now);
    Hold(Step * 2);
    State.SetButton(EKeys::Letter('C'), false, Now);
    Hold(Step * 3);
    FARO_EXPECT(!Character->IsCrouched());
    Mapper.GetOptions().bHoldToToggle = false;

    // Mirar con el ratón desactivado: el ratón no gira; un temblor bajo la zona muerta tampoco.
    const float YawNoMouse = Player->GetControlRotation().Yaw;
    Player->bMouseLookEnabled = false;
    State.AddRelative(EKeys::MouseX, 30.0f);
    Hold(Step);
    FARO_EXPECT_NEAR(Player->GetControlRotation().Yaw, YawNoMouse, 0.001f);
    Player->bMouseLookEnabled = true;
    State.AddRelative(EKeys::MouseX, 1.0f); // 0,1 < zona muerta 0,15
    Hold(Step);
    FARO_EXPECT_NEAR(Player->GetControlRotation().Yaw, YawNoMouse, 0.001f);

    // R centra la vista detrás del cuerpo.
    int32 Centered = 0;
    Player->OnViewCentered.Add([&Centered] { ++Centered; });
    State.SetButton(EKeys::Letter('R'), true, Now);
    Hold(Step * 2);
    State.SetButton(EKeys::Letter('R'), false, Now);
    Hold(Step);
    FARO_EXPECT(Centered == 1);
    FARO_EXPECT_NEAR(FMath::UnwindDegrees(Player->GetControlRotation().Yaw - Character->GetActorRotation().Yaw), 0.0f, 0.5f);

    Player->SetInputMapper(nullptr);
}

FARO_TEST(GameFramework, ThirdPersonCameraFollowsControlRotation)
{
    FGameFixture Game;
    APlayerController* Player = Game.Player();
    ACharacter* Character = Game.Character();
    USpringArmComponent::SetReduceMotion(true); // sin retardo: posición exacta

    Player->SetControlRotation(FRotator(-20.0f, 90.0f, 0.0f));
    Game.Tick(Step);
    FARO_EXPECT_NEAR(Character->GetCameraBoom()->GetComponentRotation().Yaw, 90.0f, 0.1f);
    // El cuerpo no gira con la vista (se orienta al andar).
    FARO_EXPECT_NEAR(Character->GetActorRotation().Yaw, 0.0f, 0.1f);

    // La inclinación se limita.
    Player->SetControlRotation(FRotator(-120.0f, 0.0f, 0.0f));
    FARO_EXPECT_NEAR(Player->GetControlRotation().Pitch, Player->MinPitch, 0.01f);

    // La escena del mundo ve desde la cámara del jugador, detrás del personaje.
    Player->SetControlRotation(FRotator(0.0f, 0.0f, 0.0f));
    Game.Tick(Step);
    UCameraComponent* Camera = Player->GetViewCamera();
    FARO_EXPECT(Camera == Character->GetFollowCamera());
    const FWorldRenderScene Scene = GatherWorldRenderScene(*Game.World, Camera);
    FARO_EXPECT(Scene.bHasCamera && Scene.CameraOwnerName == Character->GetName());
    FARO_EXPECT_NEAR(Scene.Camera.Position.X, -Character->GetCameraBoom()->TargetArmLength, 0.5f);
    FARO_EXPECT_NEAR(Scene.Camera.Position.Z, Character->StandingHeight * 0.85f, 0.5f);
    FARO_EXPECT(Scene.Camera.GetForward().X > 0.99f);
    // El personaje y su malla se dibujan.
    FARO_EXPECT(Scene.Meshes.size() == 1);
    USpringArmComponent::SetReduceMotion(false);
}
