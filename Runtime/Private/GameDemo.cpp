// GameDemo.cpp — nivel de prueba con personaje en tercera persona (ver GameDemo.h).
#include "GameDemo.h"

#include <cmath>
#include <format>

#include "Accessibility/GameAnnouncer.h"
#include "UI/Subtitles.h"
#include "Assets/SkeletalMeshLibrary.h"
#include "Assets/SoundLibrary.h"
#include "Components/AudioComponent.h"
#include "Components/CameraComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/ShapeComponents.h"
#include "Components/AnimationComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SonarComponent.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CameraActor.h"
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
        constexpr float BeaconRadius = 45.0f;
        constexpr float BeaconHalfHeight = 137.0f;
        constexpr float NearBeaconRadius = 250.0f;  // "junto a la baliza"
        constexpr float LeaveBeaconRadius = 350.0f; // histéresis: no repetir el aviso al rozar el límite
        constexpr float ShadowFocusRadius = 1200.0f;
        constexpr double ProximityWarningInterval = 2.0; // s entre avisos de borde o baliza

        // Clave en la escena de un cubo de un metro: cada obstáculo es ese cubo estirado.
        constexpr const char* CubeMeshKey = "Demo/Cubo";

        // El personaje y sus clips (tools/generar_personaje_gltf.py). Las velocidades, en cm/s, son aquellas a
        // las que los pies de cada clip no patinan.
        constexpr const char* CharacterMeshPath = "Meshes/Personaje.gltf";

        Renderer::FMeshData MakeCubeMesh()
        {
            Renderer::FMeshData Data;
            Data.Name = "Cubo";
            const FVector3 Axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            for (int32 Face = 0; Face < 6; ++Face)
            {
                const float Sign = Face % 2 == 0 ? 1.0f : -1.0f;
                const FVector3 Normal = Axes[Face / 2] * Sign;
                const FVector3 U = Axes[(Face / 2 + 1) % 3];
                const FVector3 V = Axes[(Face / 2 + 2) % 3] * Sign; // U x V = Normal: triángulos en sentido horario vistos desde fuera.
                const uint32 First = static_cast<uint32>(Data.Vertices.size());
                for (int32 Corner = 0; Corner < 4; ++Corner)
                {
                    const float S = (Corner == 1 || Corner == 2) ? 1.0f : 0.0f;
                    const float T = Corner >= 2 ? 1.0f : 0.0f;
                    const FVector3 P = (Normal + U * (2.0f * S - 1.0f) + V * (2.0f * T - 1.0f)) * 50.0f;
                    Data.Vertices.push_back({{P.X, P.Y, P.Z}, {Normal.X, Normal.Y, Normal.Z}, {U.X, U.Y, U.Z, 1.0f}, {S, T}});
                }
                for (const uint32 Index : {0u, 1u, 2u, 0u, 2u, 3u})
                {
                    Data.Indices.push_back(First + Index);
                }
            }
            Renderer::FMeshMaterialDesc Material;
            Material.Name = "Piedra";
            Material.BaseColor = FLinearColor(0.55f, 0.52f, 0.47f);
            Material.Metallic = 0.0f;
            Material.Roughness = 0.9f;
            Data.Materials.push_back(std::move(Material));
            Data.Sections.push_back({0, static_cast<uint32>(Data.Indices.size()), 0});
            Data.ComputeBounds();
            return Data;
        }

        constexpr const char* EffectName = "Efecto";
        constexpr const char* BrazierName = "Brasero";

        // Obstáculo: una caja de colisión con el cubo estirado hasta su tamaño. Label es lo que se dice al chocar.
        UBoxComponent* SpawnBox(UWorld& World, FName Name, const FString& Label, const FVector3& Center, const FVector3& Extent,
                                const FRotator& Rotation = FRotator::Zero)
        {
            FActorSpawnParameters Parameters;
            Parameters.Name = Name;
            AActor* Actor = World.SpawnActorDeferred(AActor::StaticClass(), Center, Rotation, Parameters);
            if (Actor == nullptr)
            {
                return nullptr;
            }
            Actor->ActorLabel = Label;
            auto* Box = Actor->CreateDefaultSubobject<UBoxComponent>("Colision");
            Actor->SetRootComponent(Box);
            Box->BoxExtent = Extent;
            auto* Mesh = Actor->CreateDefaultSubobject<UStaticMeshComponent>("Malla");
            Mesh->AttachToComponent(Box);
            Mesh->SetRelativeScale3D(Extent * 0.02f); // El cubo mide 100 y la caja, dos veces Extent.
            Mesh->SetMeshPath(CubeMeshKey);
            World.FinishSpawning(Actor);
            return Box;
        }

        // Un efecto en la cara de arriba de un obstáculo.
        void AddEffect(UBoxComponent* Box, FParticleSystem Effect)
        {
            AActor* const Owner = Box != nullptr ? Box->GetOwner() : nullptr;
            auto* const Component = Owner != nullptr ? Cast<UParticleSystemComponent>(Owner->AddComponent(UParticleSystemComponent::StaticClass(), EffectName)) : nullptr;
            if (Component == nullptr)
            {
                return;
            }
            Component->AttachToComponent(Box);
            Component->SetRelativeLocation(FVector3(0.0f, 0.0f, Box->BoxExtent.Z));
            Component->SetParticleSystem(std::make_shared<FParticleSystem>(std::move(Effect)));
        }

        constexpr const char* CinematicCameras[] = {"CameraActor_1", "CameraActor_2"}; // como las llama el editor

        // Ocho segundos y dos planos: del brasero a la plataforma. Cada plano dice lo que enseña.
        std::shared_ptr<const FLevelSequence> MakeSampleSequence()
        {
            auto Sequence = std::make_shared<FLevelSequence>();
            Sequence->Duration = 8 * SequenceFramesPerSecond;
            int32 LastId = 0;
            const auto AddTrack = [&](ESequenceTrackType Type, const char* Actor) -> FSequenceTrack&
            {
                FSequenceTrack Track;
                Track.Id = ++LastId;
                Track.Type = Type;
                Track.Actor = FString(Actor);
                return Sequence->Tracks.emplace_back(std::move(Track));
            };
            const auto AddKey = [&](FSequenceTrack& Track, int32 Second) -> FSequenceKey&
            {
                FSequenceKey Key;
                Key.Id = ++LastId;
                Key.Frame = Second * SequenceFramesPerSecond;
                return Track.Keys.emplace_back(std::move(Key));
            };
            const auto AddMove = [&](const char* Camera, int32 From, const FVector3& Start, const FRotator& StartLook, const FVector3& End, const FRotator& EndLook)
            {
                FSequenceTrack& Track = AddTrack(ESequenceTrackType::Transform, Camera);
                FSequenceKey& First = AddKey(Track, From);
                First.Location = Start;
                First.Rotation = StartLook;
                FSequenceKey& Last = AddKey(Track, From + 4);
                Last.Location = End;
                Last.Rotation = EndLook;
            };
            AddMove(CinematicCameras[0], 0, FVector3(-100.0f, -900.0f, 300.0f), FRotator(-18.4f, 33.7f, 0.0f), FVector3(150.0f, -750.0f, 200.0f), FRotator(-18.0f, 35.5f, 0.0f));
            AddMove(CinematicCameras[1], 4, FVector3(200.0f, 100.0f, 260.0f), FRotator(-15.8f, 45.0f, 0.0f), FVector3(350.0f, 50.0f, 180.0f), FRotator(-8.9f, 61.0f, 0.0f));

            FSequenceTrack& Cuts = AddTrack(ESequenceTrackType::Camera, "");
            FSequenceKey& Fire = AddKey(Cuts, 0);
            Fire.Camera = FString(CinematicCameras[0]);
            Fire.Description = FARO_TEXT("GameDemo", "CinematicaFuego", "La cámara se acerca despacio a un brasero encendido.").ToString();
            FSequenceKey& Platform = AddKey(Cuts, 4);
            Platform.Camera = FString(CinematicCameras[1]);
            Platform.Description = FARO_TEXT("GameDemo", "CinematicaPlataforma", "Al otro lado, unos peldaños suben a una plataforma vacía.").ToString();

            FSequenceKey& Step = AddKey(AddTrack(ESequenceTrackType::Audio, ""), 7);
            Step.Sound = FString("generado:paso");
            Step.Subtitle = FARO_TEXT("GameDemo", "CinematicaPaso", "una pisada").ToString();
            return Sequence;
        }

        constexpr const char* MusicPath = "generado:musica";
        constexpr const char* StepPath = "generado:paso";

        // Un golpe sordo y corto: el talón (grave) y el roce de la suela (ruido).
        Audio::FSoundData MakeStep()
        {
            constexpr uint32 SampleRate = 22050;
            Audio::FSoundData Data;
            Data.SampleRate = SampleRate;
            Data.ChannelCount = 1;
            uint32 Noise = 12345;
            double Filtered = 0.0;
            for (uint32 Frame = 0; Frame < SampleRate / 8; ++Frame)
            {
                const double Time = static_cast<double>(Frame) / SampleRate;
                Noise = Noise * 1664525u + 1013904223u;
                Filtered += (static_cast<double>(Noise >> 16) / 32768.0 - 1.0 - Filtered) * 0.25;
                const double Attack = std::min(Time / 0.003, 1.0);
                const double Value = std::sin(6.28318530717959 * 95.0 * Time) * std::exp(-Time * 45.0) * 0.7 + Filtered * std::exp(-Time * 60.0) * 0.5;
                Data.Samples.push_back(static_cast<int16>(std::clamp(Value * Attack, -1.0, 1.0) * 24000.0));
            }
            return Data;
        }

        // Ocho segundos de acordes suaves que enlazan consigo mismos. Hecha por código: el repositorio no
        // guarda música de nadie, y así el nivel suena sin importar nada.
        Audio::FSoundData MakeMusic()
        {
            constexpr uint32 SampleRate = 22050;
            constexpr double ChordSeconds = 2.0;
            constexpr double Chords[4][3] = {{220.0, 261.63, 329.63}, {174.61, 220.0, 261.63}, {130.81, 196.0, 329.63}, {196.0, 246.94, 293.66}};
            Audio::FSoundData Data;
            Data.SampleRate = SampleRate;
            Data.ChannelCount = 1;
            const size_t ChordFrames = static_cast<size_t>(ChordSeconds * SampleRate);
            Data.Samples.reserve(ChordFrames * 4);
            for (const auto& Chord : Chords)
            {
                for (size_t Frame = 0; Frame < ChordFrames; ++Frame)
                {
                    const double Time = static_cast<double>(Frame) / SampleRate;
                    // Cada acorde nace y muere en silencio: ni el cambio ni la vuelta al principio chasquean.
                    const double Envelope = std::sin(3.14159265358979 * Time / ChordSeconds);
                    double Value = 0.0;
                    for (const double Frequency : Chord)
                    {
                        Value += std::sin(6.28318530717959 * Frequency * Time) / 3.0;
                    }
                    Data.Samples.push_back(static_cast<int16>(Value * Envelope * Envelope * 12000.0));
                }
            }
            return Data;
        }

        // Baliza: un actor con una malla (el faro de muestra a tamaño real) y un sonido que la sitúa de oído.
        AActor* SpawnBeacon(UWorld& World, FName Name, const FString& Label, const FVector3& Location, const FString& SoundName, float ToneFrequency)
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
            Beacon->ActorLabel = Label;
            auto* Body = Beacon->CreateDefaultSubobject<UCapsuleComponent>("Colision");
            Body->AttachToComponent(Mesh);
            Body->SetCapsuleSize(BeaconRadius, BeaconHalfHeight);
            Body->SetRelativeLocation(FVector3(0.0f, 0.0f, BeaconHalfHeight));
            auto* Sound = Beacon->CreateDefaultSubobject<UAudioBeaconComponent>("Sonido");
            Sound->AttachToComponent(Mesh);
            Sound->SetRelativeLocation(FVector3(0.0f, 0.0f, BeaconHalfHeight));
            Sound->BeaconName = SoundName;
            Sound->ToneFrequency = ToneFrequency;
            Sound->SubtitleSpeaker = FText::AsCultureInvariant(Label);
            Sound->SubtitleText = FARO_TEXT("GameDemo", "SubtituloBaliza", "pitido");
            Sound->Interval = 3.0f; // son cuatro: más seguido, se taparían entre sí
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
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuSonar", "S&onar: qué hay alrededor\tF8").ToString(), [this] { AnnounceSonar(); });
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
            {FARO_TEXT("GameDemo", "BalizaNorte", "Norte").ToString(), FVector3(BeaconDistance, 0.0f, 0.0f), 880.0f},
            {FARO_TEXT("GameDemo", "BalizaEste", "Este").ToString(), FVector3(0.0f, BeaconDistance, 0.0f), 659.26f},
            {FARO_TEXT("GameDemo", "BalizaSur", "Sur").ToString(), FVector3(-BeaconDistance, 0.0f, 0.0f), 440.0f},
            {FARO_TEXT("GameDemo", "BalizaOeste", "Oeste").ToString(), FVector3(0.0f, -BeaconDistance, 0.0f), 554.37f},
        };
        int32 Index = 0;
        for (const FBeacon& Beacon : Beacons)
        {
            SpawnBeacon(*World, FName(FString::Printf("Baliza_{}", ++Index)),
                        FormatText(FARO_TEXT("GameDemo", "NombreBaliza", "baliza {}"), Beacon.Name), Beacon.Location, Beacon.Name, Beacon.ToneFrequency);
        }
        BuildObstacles();
        BuildMusic();
        BuildCinematic();
    }

    void FGameDemo::BuildMusic()
    {
        FSoundLibrary::Get().AddGenerated(MusicPath, MakeMusic());
        AActor* const Actor = World->SpawnActorDeferred<AActor>(FVector3::Zero);
        auto* const Music = Actor->CreateDefaultSubobject<UAudioComponent>("Musica");
        Actor->ActorLabel = FARO_TEXT("GameDemo", "NombreMusica", "música").ToString();
        Music->SoundPath = MusicPath;
        Music->Group = Audio::EAudioGroup::Music;
        Music->bSpatial = false;
        Music->bLoop = true;
        Music->Volume = 0.4f; // de fondo: no debe tapar ni las balizas ni al lector de pantalla
        World->FinishSpawning(Actor);
    }

    bool FGameDemo::SetMusic(const FString& Path)
    {
        for (AActor* const Actor : World != nullptr ? World->GetAllActors() : TArray<AActor*>{})
        {
            if (auto* const Music = Cast<UAudioComponent>(Actor->FindComponentByName("Musica")))
            {
                Music->Stop();
                Music->SoundPath = Path;
                return Music->Play();
            }
        }
        return false;
    }

    bool FGameDemo::SetEffect(std::shared_ptr<const FParticleSystem> Effect)
    {
        for (AActor* const Actor : World != nullptr ? World->GetAllActors() : TArray<AActor*>{})
        {
            if (auto* const Component = Actor->GetName() == FName(BrazierName) ? Actor->FindComponentByClass<UParticleSystemComponent>() : nullptr)
            {
                Component->SetParticleSystem(std::move(Effect));
                return true;
            }
        }
        return false;
    }

    void FGameDemo::BuildCinematic()
    {
        for (const char* const Name : CinematicCameras)
        {
            World->SpawnActor<ACameraActor>(FVector3(0.0f, 0.0f, 200.0f), FRotator::Zero, {.Name = Name});
        }
        AActor* const Owner = World->FindActor(FName(CinematicCameras[0]));
        auto* const Cinematic = Owner != nullptr ? Cast<USequenceComponent>(Owner->AddComponent(USequenceComponent::StaticClass())) : nullptr;
        if (Cinematic != nullptr)
        {
            Cinematic->bRestoreActors = true;
        }
    }

    USequenceComponent* FGameDemo::GetCinematic() const
    {
        const AActor* const Owner = World != nullptr ? World->FindActor(FName(CinematicCameras[0])) : nullptr;
        return Owner != nullptr ? Owner->FindComponentByClass<USequenceComponent>() : nullptr;
    }

    bool FGameDemo::PlayCinematic(std::shared_ptr<const FLevelSequence> Sequence)
    {
        USequenceComponent* const Cinematic = GetCinematic();
        if (Cinematic == nullptr)
        {
            return false;
        }
        Cinematic->SetSequence(Sequence != nullptr ? std::move(Sequence) : MakeSampleSequence());
        bCinematicPending = true;
        return true;
    }

    void FGameDemo::BuildObstacles()
    {
        // Noreste: una escalera sube a una plataforma de un metro y una rampa baja por el otro lado.
        const FString Stairs = FARO_TEXT("GameDemo", "NombreEscalera", "escalera").ToString();
        constexpr int32 StepCount = 4;
        constexpr float StepRise = 20.0f;
        for (int32 Index = 0; Index < StepCount; ++Index)
        {
            const float HalfHeight = StepRise * 0.5f * static_cast<float>(Index + 1);
            SpawnBox(*World, FName(FString::Printf("Peldano_{}", Index + 1)), Stairs,
                     FVector3(345.0f + 30.0f * static_cast<float>(Index), 500.0f, HalfHeight), FVector3(15.0f, 100.0f, HalfHeight));
        }
        SpawnBox(*World, "Plataforma", FARO_TEXT("GameDemo", "NombrePlataforma", "plataforma").ToString(), FVector3(600.0f, 500.0f, 50.0f),
                 FVector3(150.0f, 100.0f, 50.0f));
        // Veinte grados: el borde de arriba toca la plataforma y el de abajo, el suelo.
        SpawnBox(*World, "Rampa", FARO_TEXT("GameDemo", "NombreRampa", "rampa").ToString(), FVector3(885.7f, 500.0f, 45.3f),
                 FVector3(146.2f, 100.0f, 5.0f), FRotator(-20.0f, 0.0f, 0.0f));
        // Noroeste: fuego y chispas, con sitio para pasar entre los dos.
        AddEffect(SpawnBox(*World, BrazierName, FARO_TEXT("GameDemo", "NombreBrasero", "brasero encendido").ToString(), FVector3(500.0f, -500.0f, 30.0f),
                           FVector3(30.0f, 30.0f, 30.0f)),
                  FParticleSystem::MakeFire());
        AddEffect(SpawnBox(*World, "Yunque", FARO_TEXT("GameDemo", "NombreYunque", "yunque que echa chispas").ToString(), FVector3(500.0f, -760.0f, 40.0f),
                           FVector3(20.0f, 35.0f, 40.0f)),
                  FParticleSystem::MakeSparks());
        // Suroeste: una pared.
        SpawnBox(*World, "Pared", FARO_TEXT("GameDemo", "NombrePared", "pared").ToString(), FVector3(-500.0f, -500.0f, 125.0f),
                 FVector3(20.0f, 200.0f, 125.0f));
        // Sureste: una zona que se nota al entrar y al salir. La losa que la señala no estorba.
        const FString Zone = FARO_TEXT("GameDemo", "NombreZona", "zona de descanso").ToString();
        SpawnBox(*World, "Losa", Zone, FVector3(-500.0f, 500.0f, 0.0f), FVector3(150.0f, 150.0f, 2.0f))
            ->SetCollisionProfile(Physics::ECollisionProfile::NoCollision);
        AActor* Area = World->SpawnActorDeferred<AActor>(FVector3(-500.0f, 500.0f, 100.0f));
        auto* Trigger = Area->CreateDefaultSubobject<UBoxComponent>("Colision");
        Area->SetActorLocation(FVector3(-500.0f, 500.0f, 100.0f));
        Trigger->BoxExtent = FVector3(150.0f, 150.0f, 100.0f);
        Trigger->CollisionProfile = Physics::ECollisionProfile::Trigger;
        World->FinishSpawning(Area);
        const auto IsPlayer = [this](const UPrimitiveComponent* Other) { return GetCharacter() != nullptr && Other->GetOwner() == GetCharacter(); };
        Trigger->OnBeginOverlap.Add([this, IsPlayer](UPrimitiveComponent*, UPrimitiveComponent* Other) {
            if (IsPlayer(Other))
            {
                bInRestArea = true;
                Announce(FARO_TEXT("GameDemo", "ZonaEntrar", "Entras en la zona de descanso.").ToString(), ECue::Success, "Faro.Zona");
                OnStatusChanged.Broadcast();
            }
        });
        Trigger->OnEndOverlap.Add([this, IsPlayer](UPrimitiveComponent*, UPrimitiveComponent* Other) {
            if (IsPlayer(Other))
            {
                bInRestArea = false;
                Announce(FARO_TEXT("GameDemo", "ZonaSalir", "Sales de la zona de descanso.").ToString(), ECue::Info, "Faro.Zona");
                OnStatusChanged.Broadcast();
            }
        });
    }

    void FGameDemo::LoadMeshes(Renderer::FMeshScene& Scene)
    {
        FString Error;
        if (Scene.AddMesh(CubeMeshKey, MakeCubeMesh(), Error) == nullptr)
        {
            FARO_LOG(LogGameDemo, Error, "Los obstáculos se verán con la malla de muestra. {}", Error);
        }
        if (!BuildCharacterMesh(Scene, Error))
        {
            FARO_LOG(LogGameDemo, Error, "El personaje se verá como un faro, sin animar. {}", Error);
        }
    }

    bool FGameDemo::BuildCharacterMesh(Renderer::FMeshScene& Scene, FString& OutError)
    {
        // Primero se comprueba todo, y solo al final se quita el faro: si algo falla, se sigue viendo un personaje.
        ACharacter* const Character = GetCharacter();
        const auto Data = Character != nullptr ? FSkeletalMeshLibrary::Get().Load(CharacterMeshPath, OutError) : nullptr;
        if (Data == nullptr || Data->Mesh.BoundsMax.Z <= 0.0f)
        {
            return false;
        }
        TArray<FString> ClipNames;
        for (const Renderer::FAnimationClip& Clip : Data->Clips)
        {
            ClipNames.push_back(Clip.Name);
        }
        const auto Machine = std::make_shared<const FAnimStateMachine>(FAnimStateMachine::MakeCharacterSample(StepPath));
        for (const FAnimProblem& Problem : CheckAnimStateMachine(*Machine, ClipNames))
        {
            if (Problem.bError)
            {
                OutError = Problem.Message;
                return false;
            }
        }
        // Una copia: la escena se queda con la geometría y la biblioteca, con el esqueleto y los clips.
        const Renderer::FStaticMesh* const Drawn = Scene.AddMesh(CharacterMeshPath, Renderer::FMeshData(Data->Mesh), OutError);
        if (!Scene.CanDrawSkinned(Drawn))
        {
            Scene.RemoveMesh(CharacterMeshPath);
            return false;
        }
        auto* const Body = Cast<USkeletalMeshComponent>(Character->AddComponent(USkeletalMeshComponent::StaticClass(), "Cuerpo"));
        if (Body == nullptr)
        {
            return false;
        }
        // Cuelga de la malla estática, ya sin nada que dibujar, para heredar la escala que ACharacter calcula
        // según la altura y el agachado.
        Body->AttachToComponent(Character->GetMesh());
        Character->GetMesh()->SetMeshPath(FString());
        Character->MeshNativeHeight = Data->Mesh.BoundsMax.Z;
        Character->UpdateBodyHeight();
        Body->MeshPath = CharacterMeshPath;
        Body->SetMesh(Data);
        FSoundLibrary::Get().AddGenerated(StepPath, MakeStep());
        // De qué animación toca se ocupa la máquina de estados, a partir del movimiento del personaje.
        auto* const Animation = Cast<UAnimationComponent>(Character->AddComponent(UAnimationComponent::StaticClass(), "Animacion"));
        if (Animation == nullptr)
        {
            return false;
        }
        Animation->SetStateMachine(Machine);
        return true;
    }

    USkeletalMeshComponent* FGameDemo::GetBody() const
    {
        const ACharacter* const Character = GetCharacter();
        return Character != nullptr ? Character->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
    }

    void FGameDemo::UpdateStatusFromAnimation()
    {
        const USkeletalMeshComponent* const Body = GetBody();
        AHUD* const Hud = Body != nullptr ? GetPlayer()->GetHUD() : nullptr;
        if (Hud != nullptr)
        {
            // Lo que se ve y lo que dice F7 tienen que coincidir, y en el idioma del jugador.
            Hud->SetMovingText(Body->GetClipName().View() == "Correr" ? FARO_TEXT("GameDemo", "Corriendo", "corriendo").ToString() : FString());
        }
    }

    bool FGameDemo::SetStateMachine(std::shared_ptr<const FAnimStateMachine> Machine, FString& OutError)
    {
        const ACharacter* const Character = GetCharacter();
        auto* const Animation = Character != nullptr ? Character->FindComponentByClass<UAnimationComponent>() : nullptr;
        const USkeletalMeshComponent* const Body = GetBody();
        if (Animation == nullptr || Body == nullptr)
        {
            OutError = FARO_TEXT("GameDemo", "SinCuerpo", "El personaje no está animado.").ToString();
            return false;
        }
        for (const FAnimProblem& Problem : CheckAnimStateMachine(*Machine, Body->GetClipNames()))
        {
            if (Problem.bError)
            {
                OutError = Problem.Message;
                return false;
            }
        }
        Animation->SetStateMachine(std::move(Machine));
        return true;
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
        Character->AddComponent(USonarComponent::StaticClass(), "Sonar");
        Movement->OnHitWall.Add([this](UPrimitiveComponent* Other) {
            if (Other != nullptr && GameTime - LastWallWarning >= ProximityWarningInterval)
            {
                LastWallWarning = GameTime;
                Announce(FormatText(FARO_TEXT("GameDemo", "Choque", "Choque: {}."), Other->GetOwner()->GetActorLabel()), ECue::Warning,
                         "Faro.Choque");
            }
        });
        Movement->OnCrouchChanged.Add([this](bool bCrouched) {
            Announce(bCrouched ? FARO_TEXT("GameDemo", "Agachado", "Agachado.").ToString()
                               : FARO_TEXT("GameDemo", "DePie", "De pie.").ToString());
            OnStatusChanged.Broadcast();
        });
        Movement->OnHitBoundary.Add([this] {
            if (GameTime - LastProximityWarning >= ProximityWarningInterval)
            {
                LastProximityWarning = GameTime;
                Announce(FARO_TEXT("GameDemo", "Borde", "Borde del nivel.").ToString(), ECue::Warning, "Faro.Choque");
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
        UParticleSystemComponent::SetReduceMotion(FSystemSettings::Get().ShouldReduceMotion());
        USkeletalMeshComponent::SetReduceMotion(FSystemSettings::Get().ShouldReduceMotion());
        USpringArmComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(FSystemSettings::Get().ShouldReduceMotion()));
        USequenceComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(FSystemSettings::Get().ShouldReduceMotion()));
        if (APlayerController* Player = GetPlayer())
        {
            Player->SetInputEnabled(!bPaused && !Input->IsCapturing());
        }
        if (bPaused)
        {
            return;
        }
        if (std::exchange(bCinematicPending, false))
        {
            GetCinematic()->PlaySequence();
        }
        // GameTime sigue en tiempo real: espacia avisos hablados, y la voz no va más despacio.
        const float WorldDelta = static_cast<float>(DeltaSeconds) * Accessibility.GameSpeed;
        ApplyAimAssist(WorldDelta);
        World->Tick(WorldDelta);
        UpdateStatusFromAnimation();
        GameTime += DeltaSeconds;
        CheckBeaconProximity();
    }

    // Este nivel no tiene enemigos: los objetivos son las balizas. Solo actúa al avanzar sin girar: quien gira está
    // eligiendo a dónde mirar, y quien está quieto puede estar mirando otra cosa.
    void FGameDemo::ApplyAimAssist(float DeltaSeconds)
    {
        APlayerController* const Player = GetPlayer();
        const ACharacter* const Character = GetCharacter();
        const auto IsActive = [this](FName Name)
        {
            const FInputAction* const Action = Input->GetMapper().FindAction(Name);
            return Action != nullptr && Action->IsActive();
        };
        if (Accessibility.AimAssist <= 0.0f || Player == nullptr || Character == nullptr || !Player->IsInputEnabled() || !IsActive("Mover") ||
            IsActive("Girar") || (Player->bMouseLookEnabled && IsActive("Mirar")))
        {
            return;
        }
        const FVector3 Location = Character->GetActorLocation();
        const float Yaw = Player->GetControlRotation().Yaw;
        float Turn = 0.0f;
        float Nearest = 0.0f;
        for (const FBeacon& Beacon : Beacons)
        {
            const FVector3 Offset = Beacon.Location - Location;
            const float Distance = std::sqrt(Offset.X * Offset.X + Offset.Y * Offset.Y);
            const float Target = FMath::RadiansToDegrees(std::atan2(Offset.Y, Offset.X));
            // Ya junto a ella no se tira: la dirección cambiaría de golpe a cada paso.
            if (Distance > LeaveBeaconRadius && FMath::Abs(FMath::UnwindDegrees(Target - Yaw)) <= AimAssistCone && (Nearest == 0.0f || Distance < Nearest))
            {
                Nearest = Distance;
                Turn = ComputeAimAssist(Yaw, Target, Accessibility.AimAssist, DeltaSeconds);
            }
        }
        if (Turn != 0.0f)
        {
            Player->AddYawInput(Turn);
        }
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
                const bool bLast = !Beacons[Index].bVisited && GetVisitedBeaconCount() + 1 == GetBeaconCount();
                Beacons[Index].bVisited = true;
                // La descripción se actualiza siempre; la frase y la señal, espaciadas.
                if (GameTime - LastProximityWarning >= ProximityWarningInterval)
                {
                    LastProximityWarning = GameTime;
                    Announce(FormatText(FARO_TEXT("GameDemo", "JuntoABaliza", "Junto a la baliza {}."), Beacons[Index].Name.View()), ECue::Success);
                }
                if (bLast)
                {
                    // Como lo haría un juego: sin saber si lo leerá un lector o el narrador. Espera su turno.
                    const FString Text = FARO_TEXT("GameDemo", "TodasLasBalizas", "Has visitado todas las balizas.").ToString();
                    AnnounceToPlayer(Text, {.Importance = EGameAnnounceImportance::Essential});
                    ShowSubtitle({.Speaker = FARO_TEXT("GameDemo", "SubtituloNarrador", "Narrador").ToString(), .Text = Text});
                }
                OnStatusChanged.Broadcast();
                return;
            }
        }
    }

    TArray<Renderer::FParticleSprite> FGameDemo::UpdateScene(Renderer::FMeshScene& Scene) const
    {
        if (World == nullptr)
        {
            return {};
        }
        const APlayerController* Player = GetPlayer();
        FWorldRenderScene RenderScene = GatherWorldRenderScene(*World, Player != nullptr ? Player->GetViewCamera() : nullptr);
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
        TArray<Renderer::FSkinnedInstance> Skinned;
        for (const FSkeletalMeshRenderItem& Item : RenderScene.SkeletalMeshes)
        {
            Skinned.push_back({Scene.FindMesh(Item.MeshPath.ToStdString()), Item.WorldMatrix, Item.SkinMatrices, Item.bCastShadow});
        }
        Scene.SetSkinnedInstances(std::move(Skinned));
        if (RenderScene.bHasCamera)
        {
            const ACharacter* Character = GetCharacter();
            const bool bCinematic = Player != nullptr && Player->GetCinematicCamera() != nullptr;
            // En una cinemática, la sombra acompaña a lo que enseña la cámara y no al personaje.
            const FVector3 Focus = bCinematic ? RenderScene.Camera.Position + RenderScene.Camera.GetForward() * 400.0f
                                   : Character != nullptr ? Character->GetActorLocation() : FVector3::Zero;
            Scene.SetExternalView(RenderScene.Camera, Focus, ShadowFocusRadius);
        }
        // El suelo de la escena mide doce radios de la malla: se agranda hasta cubrir el área caminable.
        const float GroundHalf = FMath::Max(Scene.GetMesh().GetData().GetBoundsRadius(), 1.0f) * 6.0f;
        Scene.SetGroundScale((WalkableHalfExtent + 500.0f) / GroundHalf);
        return std::move(RenderScene.Particles);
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
        const FString Area = bInRestArea ? FARO_TEXT("GameDemo", "EstadoZona", " En la zona de descanso.").ToString() : FString();
        if (!bLive)
        {
            FString Text = Character->IsCrouched() ? FARO_TEXT("GameDemo", "EstadoAgachado", "Personaje agachado.").ToString()
                                                   : FARO_TEXT("GameDemo", "EstadoDePie", "Personaje de pie.").ToString();
            if (NearBeacon >= 0)
            {
                Text.Append(" ");
                Text += FormatText(FARO_TEXT("GameDemo", "JuntoABaliza", "Junto a la baliza {}."), Beacons[static_cast<size_t>(NearBeacon)].Name.View());
            }
            Text += Area;
            Text.Append(" ");
            Text += FARO_TEXT("GameDemo", "AyudaF7", "F7 o LB leen la posición y la baliza más cercana. F8 o cruceta arriba dicen qué hay alrededor.").ToString();
            return Text;
        }
        FString Text;
        for (const FString& Line : Player->GetHUD()->BuildLines())
        {
            Text += Line;
            Text.Append(" ");
        }
        Text += DescribeNearestBeacon();
        Text += Area;
        return Text;
    }

    void FGameDemo::AnnounceStatus()
    {
        Announce(BuildStatusText(true), ECue::None, "Faro.Consulta");
    }

    void FGameDemo::AnnounceSonar()
    {
        const ACharacter* Character = GetCharacter();
        const APlayerController* Player = GetPlayer();
        const auto* Sonar = Character != nullptr ? Character->FindComponentByClass<USonarComponent>() : nullptr;
        if (Sonar == nullptr || Player == nullptr)
        {
            Announce(FARO_TEXT("GameDemo", "SinJuego", "Juego: no disponible.").ToString());
            return;
        }
        // "Delante" es hacia donde mira la cámara: hacia allí se anda al avanzar.
        Announce(USonarComponent::DescribeScan(Sonar->Scan(Player->GetControlRotation().Yaw)), ECue::None, "Faro.Consulta");
    }

    void FGameDemo::CenterView()
    {
        // El controlador lo anuncia (OnViewCentered).
        if (APlayerController* Player = GetPlayer())
        {
            Player->CenterView();
        }
    }

    void FGameDemo::SetMouseLookEnabled(bool bEnabled)
    {
        if (APlayerController* const Player = GetPlayer())
        {
            Player->bMouseLookEnabled = bEnabled;
        }
    }

    bool FGameDemo::IsMouseLookEnabled() const
    {
        const APlayerController* const Player = GetPlayer();
        return Player != nullptr && Player->bMouseLookEnabled;
    }

    int32 FGameDemo::GetVisitedBeaconCount() const
    {
        return static_cast<int32>(std::ranges::count(Beacons, true, &FBeacon::bVisited));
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

    void FGameDemo::Announce(const FString& Message, ECue Cue, const char* Group)
    {
        LastMessage = Message;
        FARO_LOG(LogGameDemo, Log, "{}", Message);
        if (AnnounceFunction)
        {
            AnnounceFunction(Message, Cue, Group);
        }
    }
}
