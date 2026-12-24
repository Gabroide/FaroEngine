// GameDemo.cpp — nivel de prueba con personaje en tercera persona (ver GameDemo.h).
#include "GameDemo.h"

#include <cmath>
#include <format>

#include "Components/CameraComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/World.h"
#include "GameFramework/WorldRenderScene.h"
#include "InputDemo.h"
#include "Log.h"
#include "MeshScene.h"
#include "Object/GarbageCollector.h"
#include "String/Text.h"
#include "SystemSettings.h"
#include "Window.h"

FARO_DEFINE_LOG_CATEGORY(LogGameDemo, Log);

namespace Faro
{
    namespace
    {
        constexpr float BeaconDistance = 1000.0f;   // cm del centro a cada baliza
        constexpr float WalkableHalfExtent = 1500.0f; // área de 30 × 30 m
        constexpr float NearBeaconRadius = 250.0f;  // "junto a la baliza"
        constexpr float LeaveBeaconRadius = 350.0f; // histéresis: no repetir el aviso al rozar el límite
        constexpr float ShadowFocusRadius = 1200.0f;
        constexpr double ProximityWarningInterval = 2.0; // s entre avisos de borde o baliza

        // Baliza: un actor con una malla (el faro de muestra a tamaño real).
        AActor* SpawnBeacon(UWorld& World, FName Name, const FVector3& Location)
        {
            FActorSpawnParameters Parameters;
            Parameters.Name = Name;
            AActor* Beacon = World.SpawnActorDeferred(AActor::StaticClass(), Location, FRotator::Zero, Parameters);
            if (Beacon == nullptr)
            {
                return nullptr;
            }
            auto* Mesh = Beacon->CreateDefaultSubobject<UStaticMeshComponent>("Malla");
            Mesh->SetMeshPath("Meshes/Muestra.gltf");
            Beacon->SetRootComponent(Mesh);
            World.FinishSpawning(Beacon);
            return Beacon;
        }

        // Dirección de Target vista desde Origin, relativa al giro Yaw (grados) de quien mira.
        FString DescribeRelativeDirection(const FVector3& Origin, float Yaw, const FVector3& Target)
        {
            const float Bearing = FMath::RadiansToDegrees(std::atan2(Target.Y - Origin.Y, Target.X - Origin.X));
            const float Relative = FMath::UnwindDegrees(Bearing - Yaw); // + = a la derecha (Y a la derecha)
            const float Abs = FMath::Abs(Relative);
            if (Abs <= 22.5f)
            {
                return FARO_TEXT("GameDemo", "Delante", "delante").ToString();
            }
            if (Abs >= 157.5f)
            {
                return FARO_TEXT("GameDemo", "Detras", "detrás").ToString();
            }
            const bool bRight = Relative > 0.0f;
            if (Abs <= 67.5f)
            {
                return bRight ? FARO_TEXT("GameDemo", "DelanteDerecha", "delante a la derecha").ToString()
                              : FARO_TEXT("GameDemo", "DelanteIzquierda", "delante a la izquierda").ToString();
            }
            if (Abs <= 112.5f)
            {
                return bRight ? FARO_TEXT("GameDemo", "Derecha", "a la derecha").ToString()
                              : FARO_TEXT("GameDemo", "Izquierda", "a la izquierda").ToString();
            }
            return bRight ? FARO_TEXT("GameDemo", "DetrasDerecha", "detrás a la derecha").ToString()
                          : FARO_TEXT("GameDemo", "DetrasIzquierda", "detrás a la izquierda").ToString();
        }
    }

    FGameDemo::~FGameDemo()
    {
        Shutdown();
    }

    bool FGameDemo::Initialize(FWindow& Window, const FInputDemo& InInput, FAnnounceFunction InAnnounce)
    {
        Input = &InInput;
        AnnounceFunction = std::move(InAnnounce);

        World = UWorld::CreateWorld("MundoDePrueba");
        if (World == nullptr)
        {
            return false;
        }
        BuildLevel();
        World->SetGameModeClass(&AGameModeBase::StaticClass());
        World->BeginPlay();

        APlayerController* Player = GetPlayer();
        if (Player == nullptr || GetCharacter() == nullptr)
        {
            FARO_LOG(LogGameDemo, Error, "El modo de juego no creó el jugador o su personaje.");
            return false;
        }
        Player->SetInputMapper(&Input->GetMapper());
        Player->OnViewCentered.Add([this] { Announce(FARO_TEXT("GameDemo", "CamaraCentrada", "Cámara detrás del personaje.").ToString()); });
        BindCharacterEvents();

        // Las mismas órdenes en el menú de la ventana: así se hacen también solo con el ratón.
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuLeerEstado", "&Leer estado del personaje\tF7").ToString(),
                                    [this] { AnnounceStatus(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuCentrarCamara", "C&entrar la cámara\tR").ToString(), [this] { CenterView(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuMirarRaton", "Mirar con el ratón (act&ivar o desactivar)").ToString(),
                                    [this] { ToggleMouseLook(); });
        FARO_LOG(LogGameDemo, Log, "Nivel de prueba listo: {} actores, personaje {}.", static_cast<int32>(World->GetAllActors().size()),
                 GetCharacter()->GetName());
        return true;
    }

    void FGameDemo::BuildLevel()
    {
        World->SpawnActor<APlayerStart>(FVector3::Zero, FRotator::Zero, {"InicioJugador", nullptr});
        Beacons = {
            {FARO_TEXT("GameDemo", "BalizaNorte", "Norte").ToString(), FVector3(BeaconDistance, 0.0f, 0.0f)},
            {FARO_TEXT("GameDemo", "BalizaEste", "Este").ToString(), FVector3(0.0f, BeaconDistance, 0.0f)},
            {FARO_TEXT("GameDemo", "BalizaSur", "Sur").ToString(), FVector3(-BeaconDistance, 0.0f, 0.0f)},
            {FARO_TEXT("GameDemo", "BalizaOeste", "Oeste").ToString(), FVector3(0.0f, -BeaconDistance, 0.0f)},
        };
        int32 Index = 0;
        for (const FBeacon& Beacon : Beacons)
        {
            SpawnBeacon(*World, FName(FString::Printf("Baliza_{}", ++Index)), Beacon.Location);
        }
    }

    void FGameDemo::SetBeaconMesh(const FString& Key, float Bottom)
    {
        for (size_t Index = 0; World != nullptr && Index < Beacons.size(); ++Index)
        {
            AActor* const Beacon = World->FindActor(FName(FString::Printf("Baliza_{}", Index + 1)));
            auto* const Mesh = Beacon != nullptr ? Beacon->FindComponentByClass<UStaticMeshComponent>() : nullptr;
            if (Mesh != nullptr)
            {
                Mesh->SetMeshPath(Key);
                Beacon->SetActorLocation(Beacons[Index].Location - FVector3(0.0f, 0.0f, Bottom));
            }
        }
    }

    void FGameDemo::BindCharacterEvents()
    {
        ACharacter* Character = GetCharacter();
        UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
        Movement->WalkableHalfExtent = WalkableHalfExtent;
        Movement->OnCrouchChanged.Add([this](bool bCrouched) {
            Announce(bCrouched ? FARO_TEXT("GameDemo", "Agachado", "Agachado.").ToString()
                               : FARO_TEXT("GameDemo", "DePie", "De pie.").ToString());
            OnStatusChanged.Broadcast();
        });
        Movement->OnHitBoundary.Add([this] {
            if (GameTime - LastProximityWarning >= ProximityWarningInterval)
            {
                LastProximityWarning = GameTime;
                Announce(FARO_TEXT("GameDemo", "Borde", "Borde del nivel.").ToString(), ECue::Warning);
            }
        });
    }

    void FGameDemo::Shutdown()
    {
        if (World != nullptr)
        {
            World->DestroyWorld();
            World = nullptr;
            FGarbageCollector::Collect();
        }
        Beacons.clear();
    }

    ACharacter* FGameDemo::GetCharacter() const
    {
        const APlayerController* Player = GetPlayer();
        return Player != nullptr ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
    }

    APlayerController* FGameDemo::GetPlayer() const
    {
        return World != nullptr ? World->GetFirstPlayerController() : nullptr;
    }

    void FGameDemo::Tick(double DeltaSeconds, bool bPaused)
    {
        if (World == nullptr)
        {
            return;
        }
        // Se lee cada fotograma: el usuario puede cambiar la preferencia del sistema en vivo.
        USpringArmComponent::SetReduceMotion(FSystemSettings::Get().ShouldReduceMotion());
        if (APlayerController* Player = GetPlayer())
        {
            Player->SetInputEnabled(!bPaused && !Input->IsCapturing());
        }
        if (bPaused)
        {
            return;
        }
        World->Tick(static_cast<float>(DeltaSeconds));
        GameTime += DeltaSeconds;
        CheckBeaconProximity();
    }

    void FGameDemo::CheckBeaconProximity()
    {
        const ACharacter* Character = GetCharacter();
        if (Character == nullptr)
        {
            return;
        }
        const FVector3 Location = Character->GetActorLocation();
        if (NearBeacon >= 0)
        {
            const FVector3& Beacon = Beacons[static_cast<size_t>(NearBeacon)].Location;
            if (FVector3::Distance(FVector3(Location.X, Location.Y, 0.0f), Beacon) > LeaveBeaconRadius)
            {
                NearBeacon = -1;
                OnStatusChanged.Broadcast();
            }
            return;
        }
        for (size_t Index = 0; Index < Beacons.size(); ++Index)
        {
            if (FVector3::Distance(FVector3(Location.X, Location.Y, 0.0f), Beacons[Index].Location) <= NearBeaconRadius)
            {
                NearBeacon = static_cast<int32>(Index);
                // La descripción se actualiza siempre; la frase y la señal, espaciadas.
                if (GameTime - LastProximityWarning >= ProximityWarningInterval)
                {
                    LastProximityWarning = GameTime;
                    Announce(FormatText(FARO_TEXT("GameDemo", "JuntoABaliza", "Junto a la baliza {}."), Beacons[Index].Name.View()), ECue::Success);
                }
                OnStatusChanged.Broadcast();
                return;
            }
        }
    }

    void FGameDemo::UpdateScene(Renderer::FMeshScene& Scene) const
    {
        if (World == nullptr)
        {
            return;
        }
        const APlayerController* Player = GetPlayer();
        const FWorldRenderScene RenderScene = GatherWorldRenderScene(*World, Player != nullptr ? Player->GetViewCamera() : nullptr);
        // La malla que no esté en la escena se dibuja con la de muestra.
        TArray<FMatrix44> Instances;
        TArray<const Renderer::FStaticMesh*> Meshes;
        Instances.reserve(RenderScene.Meshes.size());
        Meshes.reserve(RenderScene.Meshes.size());
        for (const FStaticMeshRenderItem& Item : RenderScene.Meshes)
        {
            Instances.push_back(Item.WorldMatrix);
            Meshes.push_back(Scene.FindMesh(Item.MeshPath.ToStdString()));
        }
        Scene.SetInstances(std::move(Instances), std::move(Meshes));
        if (RenderScene.bHasCamera)
        {
            const ACharacter* Character = GetCharacter();
            const FVector3 Focus = Character != nullptr ? Character->GetActorLocation() : FVector3::Zero;
            Scene.SetExternalView(RenderScene.Camera, Focus, ShadowFocusRadius);
        }
        // El suelo de la escena mide doce radios de la malla: se agranda hasta cubrir el área caminable.
        const float GroundHalf = FMath::Max(Scene.GetMesh().GetData().GetBoundsRadius(), 1.0f) * 6.0f;
        Scene.SetGroundScale((WalkableHalfExtent + 500.0f) / GroundHalf);
    }

    FString FGameDemo::DescribeNearestBeacon() const
    {
        const ACharacter* Character = GetCharacter();
        const APlayerController* Player = GetPlayer();
        if (Character == nullptr || Player == nullptr || Beacons.empty())
        {
            return FString();
        }
        const FVector3 Location = Character->GetActorLocation();
        size_t Nearest = 0;
        float NearestDistance = 0.0f;
        for (size_t Index = 0; Index < Beacons.size(); ++Index)
        {
            const float Distance = FVector3::Distance(FVector3(Location.X, Location.Y, 0.0f), Beacons[Index].Location);
            if (Index == 0 || Distance < NearestDistance)
            {
                Nearest = Index;
                NearestDistance = Distance;
            }
        }
        // Relativa a la cámara (lo que "delante" significa al pulsar W o avanzar con el ratón).
        const int32 Meters = static_cast<int32>(NearestDistance / 100.0f + 0.5f);
        const FString Direction = DescribeRelativeDirection(Location, Player->GetControlRotation().Yaw, Beacons[Nearest].Location);
        return FormatText(FARO_TEXT("GameDemo", "BalizaCercanaFrase", "Baliza más cercana: {}, a {} m, {}."), Beacons[Nearest].Name.View(), Meters,
                          Direction.View());
    }

    FString FGameDemo::BuildStatusText(bool bLive) const
    {
        const APlayerController* Player = GetPlayer();
        const ACharacter* Character = GetCharacter();
        if (Player == nullptr || Player->GetHUD() == nullptr || Character == nullptr)
        {
            return FARO_TEXT("GameDemo", "SinJuego", "Juego: no disponible.").ToString();
        }
        if (!bLive)
        {
            FString Text = Character->IsCrouched() ? FARO_TEXT("GameDemo", "EstadoAgachado", "Personaje agachado.").ToString()
                                                   : FARO_TEXT("GameDemo", "EstadoDePie", "Personaje de pie.").ToString();
            if (NearBeacon >= 0)
            {
                Text.Append(" ");
                Text += FormatText(FARO_TEXT("GameDemo", "JuntoABaliza", "Junto a la baliza {}."), Beacons[static_cast<size_t>(NearBeacon)].Name.View());
            }
            Text.Append(" ");
            Text += FARO_TEXT("GameDemo", "AyudaF7", "F7 o LB leen la posición y la baliza más cercana.").ToString();
            return Text;
        }
        FString Text;
        for (const FString& Line : Player->GetHUD()->BuildLines())
        {
            Text += Line;
            Text.Append(" ");
        }
        Text += DescribeNearestBeacon();
        return Text;
    }

    void FGameDemo::AnnounceStatus()
    {
        Announce(BuildStatusText(true));
    }

    void FGameDemo::CenterView()
    {
        // El controlador lo anuncia (OnViewCentered).
        if (APlayerController* Player = GetPlayer())
        {
            Player->CenterView();
        }
    }

    void FGameDemo::ToggleMouseLook()
    {
        APlayerController* Player = GetPlayer();
        if (Player == nullptr)
        {
            return;
        }
        Player->bMouseLookEnabled = !Player->bMouseLookEnabled;
        Announce(Player->bMouseLookEnabled
                     ? FARO_TEXT("GameDemo", "MirarRatonSi", "Mirar con el ratón activado.").ToString()
                     : FARO_TEXT("GameDemo", "MirarRatonNo", "Mirar con el ratón desactivado: gira con las flechas o la palanca derecha.").ToString());
    }

    void FGameDemo::Announce(const FString& Message, ECue Cue)
    {
        FARO_LOG(LogGameDemo, Log, "{}", Message);
        if (AnnounceFunction)
        {
            AnnounceFunction(Message, Cue);
        }
    }
}
