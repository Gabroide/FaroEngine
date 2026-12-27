// ProjectGame.cpp — ver ProjectGame.h.
#include "Project/ProjectGame.h"

#include <algorithm>
#include <cmath>

#include "Accessibility/GameAnnouncer.h"
#include "Components/AudioComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SonarComponent.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "GameFramework/World.h"
#include "Input/InputMapping.h"
#include "Json/Json.h"
#include "Object/GarbageCollector.h"
#include "Project/ProjectSaveGame.h"
#include "UI/Subtitles.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UProjectSaveGame);

    namespace
    {
        constexpr double WallWarningInterval = 2.0; // s
        constexpr float SideCameraDistance = 900.0f;
        // Distancia al borde desde el centro del personaje: se para con los pies aún en la plataforma, y se avisa antes.
        constexpr float EdgeStopDistance = 80.0f;
        constexpr float EdgeWarnDistance = 200.0f;
        // Un aviso corta a los de su grupo: girar o agacharse justo al llegar no debe tapar cuál es la baliza siguiente.
        constexpr const char* GoalGroup = "Faro.Meta";
        constexpr const char* OrientationGroup = "Faro.Orientacion";
        constexpr const char* SaveGroup = "Faro.Partida";

        float YawTo(const FVector3& From, const FVector3& To) { return FMath::RadiansToDegrees(std::atan2(To.Y - From.Y, To.X - From.X)); }
        float FlatDistance(const FVector3& From, const FVector3& To) { return std::hypot(To.X - From.X, To.Y - From.Y); }
    }

    bool FProjectGame::Start(std::string_view LevelPath, const FInputMapper& InMapper, FAnnounceFunction InAnnounce, FString& OutError)
    {
        return StartWith([&](UWorld& Target) { return Target.LoadPersistentLevel(LevelPath, &OutError); }, InMapper, std::move(InAnnounce), OutError);
    }

    bool FProjectGame::Start(const FJsonValue& Level, const FInputMapper& InMapper, FAnnounceFunction InAnnounce, FString& OutError)
    {
        return StartWith([&](UWorld& Target) { return Target.LoadLevelFromJson(*Target.GetPersistentLevel(), Level, &OutError); }, InMapper, std::move(InAnnounce),
                         OutError);
    }

    bool FProjectGame::StartWith(const std::function<bool(UWorld&)>& Load, const FInputMapper& InMapper, FAnnounceFunction InAnnounce, FString& OutError)
    {
        Shutdown();
        Mapper = &InMapper;
        Announce = std::move(InAnnounce);
        World = UWorld::CreateWorld("MundoDelProyecto");
        if (World == nullptr || !Load(*World))
        {
            Shutdown();
            return false;
        }
        const ALevelRules* Rules = nullptr;
        TArray<AGoalPoint*> Points;
        for (AActor* const Actor : World->GetAllActors())
        {
            const auto* const Found = Cast<ALevelRules>(Actor);
            Rules = Rules == nullptr ? Found : Rules;
            if (auto* const Point = Cast<AGoalPoint>(Actor))
            {
                Points.push_back(Point);
            }
        }
        // Con el mismo número, el orden del nivel.
        std::ranges::stable_sort(Points, {}, [](const AGoalPoint* Point) { return Point->Order; });
        for (AGoalPoint* const Point : Points)
        {
            Goals.push_back({Point, Point->GetActorLabel(), Point->GetActorLocation(), Point->ReachRadius});
            Point->GetBeacon()->BeaconName = Point->GetActorLabel();
            Point->GetBeacon()->SubtitleSpeaker = FText::AsCultureInvariant(Point->GetActorLabel());
            Point->GetBeacon()->bAutoPlay = false;
        }
        View = Rules != nullptr ? Rules->View : EGameView::ThirdPerson;
        World->SetGameModeClass(View == EGameView::SideScroller ? &ASideScrollerGameMode::StaticClass() : &AGameModeBase::StaticClass());
        World->BeginPlay();
        if (GetCharacter() == nullptr)
        {
            OutError = FARO_TEXT("Proyecto", "SinJugador", "El nivel no ha podido crear al jugador.").ToString();
            Shutdown();
            return false;
        }
        GetPlayer()->SetInputMapper(Mapper);
        ApplyRules(Rules);
        BindEvents();
        if (!Goals.empty() && Goals.front().Actor.Get() != nullptr)
        {
            Goals.front().Actor.Get()->GetBeacon()->Play();
        }
        return true;
    }

    void FProjectGame::Shutdown()
    {
        if (World != nullptr)
        {
            World->DestroyWorld();
            World = nullptr;
            FGarbageCollector::Collect();
        }
        Goals.clear();
        NextGoal = 0;
        WarnedEdge = 0;
        bPushingEdge = false;
        Time = 0.0;
        LastWallWarning = -100.0;
        bIntroPending = true;
        LastMessage = FString();
    }

    APlayerController* FProjectGame::GetPlayer() const { return World != nullptr ? World->GetFirstPlayerController() : nullptr; }

    ACharacter* FProjectGame::GetCharacter() const
    {
        const APlayerController* const Player = GetPlayer();
        return Player != nullptr ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
    }

    void FProjectGame::ApplyRules(const ALevelRules* Rules)
    {
        bGroundPlane = Rules == nullptr || Rules->bGroundPlane;
        bStopAtEdges = Rules == nullptr || Rules->bStopAtEdges;
        WalkableHalfExtent = Rules != nullptr ? Rules->WalkableHalfExtent : 0.0f;
        FallHeight = Rules != nullptr ? Rules->FallHeight : 0.0f;
        IntroText = Rules != nullptr ? Rules->IntroText : FString();
        WinText = Rules != nullptr ? Rules->WinText : FString();

        ACharacter* const Character = GetCharacter();
        UCharacterMovementComponent* const Movement = Character->GetCharacterMovement();
        Movement->bUseGroundPlane = bGroundPlane;
        Movement->WalkableHalfExtent = WalkableHalfExtent;
        Checkpoint = Character->GetActorLocation();
        SideLine = Checkpoint.X;
        Character->AddComponent(USonarComponent::StaticClass(), "Sonar");
        if (View == EGameView::FirstPerson)
        {
            Character->GetCameraBoom()->TargetArmLength = 0.0f;
            Character->GetCameraBoom()->bEnableCameraLag = false; // los ojos van con la cabeza
            Character->bUseControllerRotationYaw = true;
            Movement->bOrientRotationToMovement = false;
            GetPlayer()->DefaultViewPitch = 0.0f;
            GetPlayer()->SetControlRotation(FRotator(0.0f, Character->GetActorRotation().Yaw, 0.0f));
        }
        else if (View == EGameView::SideScroller)
        {
            Character->GetCameraBoom()->TargetArmLength = SideCameraDistance;
            // El salto se corrige en el aire: parado en el borde de un foso también se llega al otro lado.
            Movement->AirControl = 1.0f;
        }
        Character->GetCameraBoom()->SetWorldRotation(GetPlayer()->GetControlRotation());
        Character->GetCameraBoom()->ResetLag();
    }

    void FProjectGame::BindEvents()
    {
        UCharacterMovementComponent* const Movement = GetCharacter()->GetCharacterMovement();
        Movement->OnHitWall.Add([this](UPrimitiveComponent* Other) {
            if (Other != nullptr && Time - LastWallWarning >= WallWarningInterval)
            {
                LastWallWarning = Time;
                Say(FormatText(FARO_TEXT("GameDemo", "Choque", "Choque: {}."), Other->GetOwner()->GetActorLabel()), EGameCue::Warning, "Faro.Choque");
            }
        });
        Movement->OnHitBoundary.Add([this] {
            if (Time - LastWallWarning >= WallWarningInterval)
            {
                LastWallWarning = Time;
                Say(FARO_TEXT("GameDemo", "Borde", "Borde del nivel.").ToString(), EGameCue::Warning, "Faro.Choque");
            }
        });
        Movement->OnCrouchChanged.Add([this](bool bCrouched) {
            Say(bCrouched ? FARO_TEXT("GameDemo", "Agachado", "Agachado.").ToString() : FARO_TEXT("GameDemo", "DePie", "De pie.").ToString(), EGameCue::None, OrientationGroup);
            OnStatusChanged.Broadcast();
        });
        GetPlayer()->OnViewCentered.Add([this] {
            Say(View == EGameView::SideScroller  ? FARO_TEXT("Proyecto", "CamaraDeLado", "La cámara siempre mira de lado.").ToString()
                : View == EGameView::FirstPerson ? FARO_TEXT("Proyecto", "VistaCentrada", "Vista al frente.").ToString()
                                                 : FARO_TEXT("GameDemo", "CamaraCentrada", "Cámara detrás del personaje.").ToString(),
                EGameCue::None, OrientationGroup);
        });
        if (auto* const Side = Cast<ASideScrollerController>(GetPlayer()))
        {
            Side->OnFacingChanged.Add([this](int32 Facing) {
                Say(Facing > 0 ? FARO_TEXT("Proyecto", "MirasDerecha", "Hacia la derecha.").ToString()
                               : FARO_TEXT("Proyecto", "MirasIzquierda", "Hacia la izquierda.").ToString(),
                    EGameCue::None, OrientationGroup);
            });
        }
    }

    void FProjectGame::Tick(float RealSeconds)
    {
        if (GetCharacter() == nullptr)
        {
            return;
        }
        // Aquí y no en Start: para entonces ya hay quien lo diga.
        if (std::exchange(bIntroPending, false))
        {
            if (!IntroText.IsEmpty())
            {
                Say(IntroText, EGameCue::None, "Faro.Intro");
            }
            OnStatusChanged.Broadcast();
        }
        FGarbageCollector::CollectPeriodically(RealSeconds);
        const float DeltaSeconds = RealSeconds * Accessibility.GameSpeed;
        ApplyAimAssist(DeltaSeconds);
        CheckEdges();
        World->Tick(DeltaSeconds);
        CheckEdgeStop();
        Time += RealSeconds; // los avisos hablados no van más despacio
        if (ACharacter* const Character = GetCharacter(); Character != nullptr && View == EGameView::SideScroller)
        {
            // Rozar una esquina lo sacaría de la línea, y ya no habría forma de volver.
            FVector3 Location = Character->GetActorLocation();
            if (std::exchange(Location.X, SideLine) != SideLine)
            {
                Character->SetActorLocation(Location);
            }
        }
        CheckFall();
        CheckGoals();
    }

    // La misma ayuda que en el nivel de prueba (12D): solo al avanzar sin girar, y sin tirar cuando ya se está al lado.
    void FProjectGame::ApplyAimAssist(float DeltaSeconds)
    {
        APlayerController* const Player = GetPlayer();
        const auto IsActive = [this](FName Name)
        {
            const FInputAction* const Action = Mapper->FindAction(Name);
            return Action != nullptr && Action->IsActive();
        };
        if (Accessibility.AimAssist <= 0.0f || View == EGameView::SideScroller || NextGoal >= GetGoalCount() || !Player->IsInputEnabled() ||
            !IsActive("Mover") || IsActive("Girar") || (Player->bMouseLookEnabled && IsActive("Mirar")))
        {
            return;
        }
        const FGoal& Goal = Goals[static_cast<size_t>(NextGoal)];
        const FVector3 Location = GetCharacter()->GetActorLocation();
        const float Yaw = Player->GetControlRotation().Yaw;
        const float Target = YawTo(Location, Goal.Location);
        if (FlatDistance(Location, Goal.Location) > Goal.Radius + 100.0f && FMath::Abs(FMath::UnwindDegrees(Target - Yaw)) <= AimAssistCone)
        {
            Player->AddYawInput(ComputeAimAssist(Yaw, Target, Accessibility.AimAssist, DeltaSeconds));
        }
    }

    // El foso más cercano hacia donde se anda. Se avisa una vez, y otra si uno se aleja y vuelve.
    void FProjectGame::CheckEdges()
    {
        const ACharacter* const Character = GetCharacter();
        const auto* const Sonar = Character->FindComponentByClass<USonarComponent>();
        auto* const Side = Cast<ASideScrollerController>(GetPlayer());
        if (bGroundPlane || Sonar == nullptr || Side == nullptr)
        {
            return;
        }
        Side->SetBlockedSide(0);
        if (Character->IsFalling())
        {
            return;
        }
        const int32 Facing = Side->GetFacing();
        const FSonarHit Hit = Sonar->Ping(90.0f * static_cast<float>(Facing), 0.0f);
        const bool bDrop = Hit.Type == ESonarObstacle::Drop;
        if (bDrop && Hit.Distance < EdgeWarnDistance && WarnedEdge != Facing)
        {
            WarnedEdge = Facing;
            Say(Facing > 0 ? FARO_TEXT("Proyecto", "FosoDerecha", "Foso a la derecha.").ToString()
                           : FARO_TEXT("Proyecto", "FosoIzquierda", "Foso a la izquierda.").ToString(),
                EGameCue::Warning, "Faro.Foso");
        }
        else if (WarnedEdge == Facing && (!bDrop || Hit.Distance > EdgeWarnDistance * 1.5f))
        {
            WarnedEdge = 0;
        }
        if (bStopAtEdges && bDrop && Hit.Distance < EdgeStopDistance)
        {
            Side->SetBlockedSide(Facing);
        }
    }

    // Una vez por intento, al volver a pulsar: sin esto no se sabe si se está parado, atascado o si el juego no responde.
    void FProjectGame::CheckEdgeStop()
    {
        const auto* const Side = Cast<ASideScrollerController>(GetPlayer());
        const bool bPushing = Side != nullptr && Side->IsPushingBlockedSide();
        if (bPushing && !bPushingEdge)
        {
            Say(Side->GetFacing() > 0 ? FARO_TEXT("Proyecto", "ParadoDerecha", "Parado: foso a la derecha. Salta sin dejar de avanzar.").ToString()
                                      : FARO_TEXT("Proyecto", "ParadoIzquierda", "Parado: foso a la izquierda. Salta sin dejar de avanzar.").ToString(),
                EGameCue::Warning, "Faro.Foso");
        }
        bPushingEdge = bPushing;
    }

    void FProjectGame::CheckFall()
    {
        ACharacter* const Character = GetCharacter();
        if (Character == nullptr || bGroundPlane || Character->GetActorLocation().Z >= FallHeight)
        {
            return;
        }
        Character->GetCharacterMovement()->StopMovementImmediately();
        Character->SetActorLocation(Checkpoint);
        Character->GetCameraBoom()->ResetLag(); // un barrido de vuelta por todo el nivel marea
        WarnedEdge = 0;
        Say(NextGoal == 0 ? FARO_TEXT("Proyecto", "CaidaInicio", "Te has caído. Vuelves al principio.").ToString()
                          : FormatText(FARO_TEXT("Proyecto", "Caida", "Te has caído. Vuelves a: {}."), Goals[static_cast<size_t>(NextGoal - 1)].Label),
            EGameCue::Warning, GoalGroup);
    }

    void FProjectGame::CheckGoals()
    {
        const ACharacter* const Character = GetCharacter();
        if (Character == nullptr || NextGoal >= GetGoalCount())
        {
            return;
        }
        const FGoal& Goal = Goals[static_cast<size_t>(NextGoal)];
        const FVector3 Location = Character->GetActorLocation();
        // En altura, lo que mide un salto: pasar por debajo de la plataforma no es llegar. Y con los pies en el suelo, para
        // que el sitio al que se vuelve tras una caída sea siempre firme.
        if (Character->IsFalling() || FlatDistance(Location, Goal.Location) > Goal.Radius || FMath::Abs(Location.Z - Goal.Location.Z) > 80.0f)
        {
            return;
        }
        if (AGoalPoint* const Point = Goal.Actor.Get())
        {
            Point->GetBeacon()->Stop();
        }
        Checkpoint = Location;
        ++NextGoal;
        FString Text = FormatText(FARO_TEXT("Proyecto", "Llegas", "Llegas a: {}. {} de {}."), Goal.Label, NextGoal, GetGoalCount());
        if (IsComplete())
        {
            const FString Win = WinText.IsEmpty() ? FARO_TEXT("Proyecto", "FinDeSerie", "Has completado el nivel.").ToString() : WinText;
            Say(Text, EGameCue::Success, GoalGroup);
            LastMessage = Win;
            AnnounceToPlayer(Win, {.Importance = EGameAnnounceImportance::Essential});
            ShowSubtitle({.Speaker = FARO_TEXT("GameDemo", "SubtituloNarrador", "Narrador").ToString(), .Text = Win});
        }
        else
        {
            if (AGoalPoint* const Point = Goals[static_cast<size_t>(NextGoal)].Actor.Get())
            {
                Point->GetBeacon()->Play();
            }
            Say(FString::Printf("{} {}", Text, FormatText(FARO_TEXT("Proyecto", "Siguiente", "Siguiente: {}."), DescribeNextGoal())), EGameCue::Success, GoalGroup);
        }
        OnStatusChanged.Broadcast();
    }

    FString FProjectGame::DescribeNextGoal() const
    {
        const FGoal& Goal = Goals[static_cast<size_t>(NextGoal)];
        const FVector3 Location = GetCharacter()->GetActorLocation();
        const float Angle = YawTo(Location, Goal.Location) - GetPlayer()->GetControlRotation().Yaw;
        return FormatText(FARO_TEXT("Proyecto", "DondeBaliza", "{}, {}, a {}"), Goal.Label, DescribeRelativeAngle(Angle), DescribeMeters(FlatDistance(Location, Goal.Location)));
    }

    FString FProjectGame::BuildStatusText(bool bLive) const
    {
        const ACharacter* const Character = GetCharacter();
        if (Character == nullptr)
        {
            return FARO_TEXT("GameDemo", "SinJuego", "Juego: no disponible.").ToString();
        }
        std::vector<FString> Parts;
        if (bLive && !Goals.empty() && !IsComplete())
        {
            // Lo primero que se quiere saber es adónde ir.
            Parts.push_back(FormatText(FARO_TEXT("Proyecto", "Siguiente", "Siguiente: {}."), DescribeNextGoal()));
        }
        if (!Goals.empty())
        {
            Parts.push_back(IsComplete() ? FARO_TEXT("Proyecto", "Completado", "Nivel completado.").ToString()
                                         : FormatText(FARO_TEXT("Proyecto", "Progreso", "Balizas: {} de {}."), NextGoal, GetGoalCount()));
        }
        if (bLive)
        {
            if (const AHUD* const Hud = GetPlayer()->GetHUD())
            {
                for (const FString& Line : Hud->BuildLines())
                {
                    Parts.push_back(Line);
                }
            }
        }
        else
        {
            Parts.push_back(Character->IsCrouched() ? FARO_TEXT("GameDemo", "EstadoAgachado", "Personaje agachado.").ToString()
                                                    : FARO_TEXT("GameDemo", "EstadoDePie", "Personaje de pie.").ToString());
            Parts.push_back(FARO_TEXT("Proyecto", "Ayuda", "F7 o LB dicen dónde está la siguiente baliza. F8 o cruceta arriba, qué hay alrededor. El menú, con Escape o Start, repite las instrucciones.").ToString());
        }
        return FString::Join(Parts, " ");
    }

    FString FProjectGame::DescribeSurroundings() const
    {
        const ACharacter* const Character = GetCharacter();
        const auto* const Sonar = Character != nullptr ? Character->FindComponentByClass<USonarComponent>() : nullptr;
        if (Sonar == nullptr)
        {
            return FARO_TEXT("GameDemo", "SinJuego", "Juego: no disponible.").ToString();
        }
        // De lado solo hay dos direcciones que cuenten; las demás hablarían del vacío que hay ante la cámara.
        return USonarComponent::DescribeScan(View == EGameView::SideScroller ? TArray<FSonarHit>{Sonar->Ping(90.0f, 0.0f), Sonar->Ping(-90.0f, 0.0f)}
                                                                            : Sonar->Scan(GetPlayer()->GetControlRotation().Yaw));
    }

    bool FProjectGame::SaveToSlot(std::string_view Slot)
    {
        const ACharacter* const Character = GetCharacter();
        if (Character == nullptr)
        {
            return false;
        }
        FString Problem;
        if (Character->IsFalling())
        {
            // Al cargarla se empezaría cayendo, quizá en un foso.
            Problem = FARO_TEXT("Partida", "EnElAire", "Espera a tener los pies en el suelo.").ToString();
        }
        else if (Character->IsCrouched())
        {
            // Al cargar se aparece de pie: en un túnel bajo quedaría encajado.
            Problem = FARO_TEXT("Partida", "Agachado", "Ponte de pie primero.").ToString();
        }
        else
        {
            auto* const Save = NewObject<UProjectSaveGame>();
            for (const FGoal& Goal : Goals)
            {
                Save->GoalLabels.push_back(Goal.Label);
            }
            Save->ReachedGoals = NextGoal;
            Save->Location = Character->GetActorLocation();
            Save->Checkpoint = Checkpoint;
            Save->Yaw = GetPlayer()->GetControlRotation().Yaw;
            Save->Pitch = GetPlayer()->GetControlRotation().Pitch;
            Save->PlayedSeconds = static_cast<float>(Time);
            if (const auto* const Side = Cast<ASideScrollerController>(GetPlayer()))
            {
                Save->Facing = Side->GetFacing();
            }
            if (SaveGameToSlot(*Save, Slot, Problem))
            {
                Say(Goals.empty() ? FARO_TEXT("Partida", "Guardada", "Partida guardada.").ToString()
                                  : FormatText(FARO_TEXT("Partida", "GuardadaBalizas", "Partida guardada, con {} de {} balizas."), NextGoal, GetGoalCount()),
                    EGameCue::Success, SaveGroup);
                return true;
            }
        }
        Say(FormatText(FARO_TEXT("Partida", "NoGuardada", "No se ha guardado la partida. {}"), Problem), EGameCue::Warning, SaveGroup);
        return false;
    }

    bool FProjectGame::LoadFromSlot(std::string_view Slot)
    {
        if (GetCharacter() == nullptr)
        {
            return false;
        }
        FString Problem;
        const UProjectSaveGame* const Save = LoadGameFromSlot<UProjectSaveGame>(Slot, Problem);
        if (Save != nullptr)
        {
            Problem = RestoreFrom(*Save);
        }
        if (Save == nullptr || !Problem.IsEmpty())
        {
            Say(FormatText(FARO_TEXT("Partida", "NoCargada", "No se ha cargado la partida; sigues donde estabas. {}"), Problem), EGameCue::Warning, SaveGroup);
            return false;
        }
        // Se ha cambiado de sitio de golpe: hay que decir dónde se está y qué toca.
        const FString Loaded = FARO_TEXT("Partida", "Cargada", "Partida cargada.").ToString();
        Say(FString::Printf("{} {}", Loaded, Goals.empty() ? DescribeSurroundings()
                                             : IsComplete() ? FARO_TEXT("Proyecto", "Completado", "Nivel completado.").ToString()
                                                            : FString::Printf("{} {}", FormatText(FARO_TEXT("Proyecto", "Progreso", "Balizas: {} de {}."), NextGoal, GetGoalCount()),
                                                                              FormatText(FARO_TEXT("Proyecto", "Siguiente", "Siguiente: {}."), DescribeNextGoal()))),
            EGameCue::Success, SaveGroup);
        OnStatusChanged.Broadcast();
        return true;
    }

    // Se comprueba todo antes de tocar nada: una partida que no vale deja el juego como estaba.
    FString FProjectGame::RestoreFrom(const UProjectSaveGame& Save)
    {
        if (!std::ranges::equal(Save.GoalLabels, Goals, {}, {}, &FGoal::Label))
        {
            return FARO_TEXT("Partida", "NivelCambiado", "El nivel ha cambiado desde que se guardó.").ToString();
        }
        const auto IsPlace = [](const FVector3& Place)
        {
            constexpr float Limit = 1.0e6f; // 10 km: más allá, el archivo está mal
            return std::abs(Place.X) < Limit && std::abs(Place.Y) < Limit && std::abs(Place.Z) < Limit; // falso también con NaN
        };
        if (Save.ReachedGoals < 0 || Save.ReachedGoals > GetGoalCount() || !IsPlace(Save.Location) || !IsPlace(Save.Checkpoint) || !std::isfinite(Save.Yaw) ||
            !std::isfinite(Save.Pitch) || !(Save.PlayedSeconds >= 0.0f))
        {
            return FARO_TEXT("Partida", "Danada", "La partida guardada está dañada y no se puede leer.").ToString();
        }
        const auto GetBeacon = [this]() -> UAudioBeaconComponent*
        {
            AGoalPoint* const Point = NextGoal < GetGoalCount() ? Goals[static_cast<size_t>(NextGoal)].Actor.Get() : nullptr;
            return Point != nullptr ? Point->GetBeacon() : nullptr;
        };
        if (UAudioBeaconComponent* const Beacon = GetBeacon())
        {
            Beacon->Stop();
        }
        NextGoal = Save.ReachedGoals;
        if (UAudioBeaconComponent* const Beacon = GetBeacon())
        {
            Beacon->Play();
        }
        Checkpoint = Save.Checkpoint;
        Time = Save.PlayedSeconds;
        LastWallWarning = Time - 100.0;
        WarnedEdge = 0;
        bPushingEdge = false;

        ACharacter* const Character = GetCharacter();
        Character->GetCharacterMovement()->StopMovementImmediately();
        Character->SetActorLocation(Save.Location);
        FRotator Rotation = GetPlayer()->GetControlRotation();
        Rotation.Yaw = Save.Yaw;
        Rotation.Pitch = Save.Pitch;
        GetPlayer()->SetControlRotation(Rotation);
        if (auto* const Side = Cast<ASideScrollerController>(GetPlayer()))
        {
            Side->SetFacing(Save.Facing);
        }
        Character->GetCameraBoom()->ResetLag();
        return {};
    }

    void FProjectGame::Say(const FString& Message, EGameCue Cue, const char* Group)
    {
        LastMessage = Message;
        if (Announce)
        {
            Announce(Message, Cue, Group);
        }
    }
}
