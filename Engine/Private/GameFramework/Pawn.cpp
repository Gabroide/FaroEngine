// Pawn.cpp — APawn y ACharacter (ver GameFramework/Pawn.h y Character.h).
#include "Components/CameraComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/ShapeComponents.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Object/GarbageCollector.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(APawn);
    FARO_IMPLEMENT_CLASS(ACharacter);

    // --- APawn -------------------------------------------------------------------------------

    APlayerController* APawn::GetPlayerController() const
    {
        return Cast<APlayerController>(Controller);
    }

    APlayerState* APawn::GetPlayerState() const
    {
        return Controller != nullptr ? Controller->GetPlayerState() : nullptr;
    }

    FRotator APawn::GetControlRotation() const
    {
        return Controller != nullptr ? Controller->GetControlRotation() : GetActorRotation();
    }

    void APawn::AddMovementInput(const FVector3& WorldDirection, float ScaleValue)
    {
        if (ScaleValue != 0.0f)
        {
            PendingMovementInput = PendingMovementInput + WorldDirection * ScaleValue;
        }
    }

    FVector3 APawn::ConsumeMovementInputVector()
    {
        const FVector3 Result = PendingMovementInput;
        PendingMovementInput = FVector3::Zero;
        return Result;
    }

    void APawn::AddControllerYawInput(float Degrees)
    {
        if (Controller != nullptr)
        {
            Controller->AddYawInput(Degrees);
        }
    }

    void APawn::AddControllerPitchInput(float Degrees)
    {
        if (Controller != nullptr)
        {
            Controller->AddPitchInput(Degrees);
        }
    }

    void APawn::PossessedBy(AController* NewController)
    {
        static_cast<void>(NewController);
    }

    void APawn::UnPossessed()
    {
        // Lo pedido por el controlador anterior no se aplica al cuerpo que ya no controla.
        PendingMovementInput = FVector3::Zero;
    }

    void APawn::Tick(float DeltaSeconds)
    {
        Super::Tick(DeltaSeconds);
        if (bUseControllerRotationYaw && Controller != nullptr)
        {
            const FRotator Current = GetActorRotation();
            SetActorRotation(FRotator(Current.Pitch, Controller->GetControlRotation().Yaw, Current.Roll));
        }
    }

    void APawn::EndPlay(EEndPlayReason Reason)
    {
        if (Controller != nullptr)
        {
            Controller->UnPossess();
        }
        Super::EndPlay(Reason);
    }

    void APawn::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(Controller);
    }

    // --- ACharacter --------------------------------------------------------------------------

    ACharacter::ACharacter()
    {
        // Después del movimiento (DuringPhysics) y antes del retardo del brazo (PostPhysics, que
        // va justo detrás del actor en el mismo grupo).
        TickGroup = ETickGroup::PostPhysics;

        Root = CreateDefaultSubobject<USceneComponent>("Raiz");
        SetRootComponent(Root);

        // Cinemática: la mueve el movimiento de personaje, que decide por dónde se puede pasar. La física
        // solo la usa para empujar cuerpos y para avisar de los solapes.
        Capsule = CreateDefaultSubobject<UCapsuleComponent>("Capsula");
        Capsule->AttachToComponent(Root);
        Capsule->BodyType = Physics::EBodyType::Kinematic;
        Capsule->CollisionProfile = Physics::ECollisionProfile::Pawn;

        Mesh = CreateDefaultSubobject<UStaticMeshComponent>("Malla");
        Mesh->AttachToComponent(Root);
        Mesh->SetMeshPath("Meshes/Muestra.gltf");

        CameraBoom = CreateDefaultSubobject<USpringArmComponent>("BrazoCamara");
        CameraBoom->AttachToComponent(Root);
        CameraBoom->TargetArmLength = 420.0f;
        // Retardo suave por defecto; el propio brazo lo anula si se piden menos animaciones.
        CameraBoom->bEnableCameraLag = true;
        CameraBoom->CameraLagSpeed = 12.0f;

        FollowCamera = CreateDefaultSubobject<UCameraComponent>("Camara");
        FollowCamera->AttachToComponent(CameraBoom);

        CharacterMovement = CreateDefaultSubobject<UCharacterMovementComponent>("Movimiento");
        CharacterMovement->OnCrouchChanged.Add([this](bool) { UpdateBodyHeight(); });

        UpdateBodyHeight();
    }

    void ACharacter::Jump()
    {
        CharacterMovement->RequestJump();
    }

    void ACharacter::Crouch()
    {
        CharacterMovement->SetWantsToCrouch(true);
    }

    void ACharacter::UnCrouch()
    {
        CharacterMovement->SetWantsToCrouch(false);
    }

    bool ACharacter::CanJump() const
    {
        return CharacterMovement != nullptr && CharacterMovement->CanJump();
    }

    bool ACharacter::IsCrouched() const
    {
        return CharacterMovement != nullptr && CharacterMovement->IsCrouching();
    }

    bool ACharacter::IsFalling() const
    {
        return CharacterMovement != nullptr && CharacterMovement->IsFalling();
    }

    float ACharacter::GetCurrentHeight() const noexcept
    {
        return IsCrouched() ? CrouchedHeight : StandingHeight;
    }

    FVector3 ACharacter::GetVelocity() const
    {
        return CharacterMovement != nullptr ? CharacterMovement->GetVelocity() : FVector3::Zero;
    }

    void ACharacter::UpdateBodyHeight()
    {
        if (Capsule == nullptr || Mesh == nullptr || CameraBoom == nullptr)
        {
            return;
        }
        // Escala uniforme para la altura de pie; agachado solo se aplasta en Z (provisional: sin
        // animaciones, es la forma más clara de VER que está agachado; también se dice en el HUD).
        const float Uniform = StandingHeight / MeshNativeHeight;
        const float CrouchRatio = IsCrouched() ? CrouchedHeight / StandingHeight : 1.0f;
        Mesh->SetRelativeScale3D(FVector3(Uniform, Uniform, Uniform * CrouchRatio));
        const float HalfHeight = GetCurrentHeight() * 0.5f;
        const float Radius = FMath::Min(BodyRadius, HalfHeight);
        if (Capsule->CapsuleRadius != Radius || Capsule->CapsuleHalfHeight != HalfHeight)
        {
            Capsule->SetCapsuleSize(Radius, HalfHeight);
        }
        Capsule->SetRelativeLocation(FVector3(0.0f, 0.0f, HalfHeight));
        // El brazo sale de los hombros (85 % de la altura actual).
        CameraBoom->SetRelativeLocation(FVector3(0.0f, 0.0f, GetCurrentHeight() * 0.85f));
        BaseEyeHeight = GetCurrentHeight() * 0.9f;
    }

    void ACharacter::BeginPlay()
    {
        Super::BeginPlay();
        // Las alturas pudieron cambiar entre el constructor y FinishSpawning (nivel, código).
        UpdateBodyHeight();
        CameraBoom->SetWorldRotation(GetControlRotation());
        CameraBoom->ResetLag();
    }

    void ACharacter::Tick(float DeltaSeconds)
    {
        Super::Tick(DeltaSeconds);
        // La cámara mira hacia donde mira el jugador, no hacia donde mira el cuerpo.
        CameraBoom->SetWorldRotation(GetControlRotation());
    }

    void ACharacter::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(Root);
        Collector.AddReferencedObject(Capsule);
        Collector.AddReferencedObject(Mesh);
        Collector.AddReferencedObject(CameraBoom);
        Collector.AddReferencedObject(FollowCamera);
        Collector.AddReferencedObject(CharacterMovement);
    }
}
