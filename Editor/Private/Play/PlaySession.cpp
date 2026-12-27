// PlaySession.cpp — ver PlaySession.h.
#include "Play/PlaySession.h"

#include <algorithm>
#include <vector>

#include "Components/SonarComponent.h" // DescribeMeters
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/World.h"
#include "Json/Json.h"
#include "Object/GarbageCollector.h"
#include "Project/ProjectActors.h"
#include "String/Text.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr size_t MaxNamesSpoken = 5;
        constexpr float MovedDistance = 1.0f; // cm: menos es solo el asentarse de la física

        struct FEntry
        {
            FString Text;
            float Order = 0.0f;
        };

        FString JoinEntries(std::vector<FEntry>& Entries)
        {
            std::ranges::stable_sort(Entries, std::greater{}, &FEntry::Order);
            std::vector<FString> Parts;
            for (size_t Index = 0; Index < std::min(Entries.size(), MaxNamesSpoken); ++Index)
            {
                Parts.push_back(Entries[Index].Text);
            }
            FString Text = FString::Join(Parts, "; ");
            if (Entries.size() > MaxNamesSpoken)
            {
                Text = FormatText(FARO_TEXT("Juego", "YMas", "{}; y {} más"), Text, Entries.size() - MaxNamesSpoken);
            }
            return Text;
        }
    }

    bool FPlaySession::Start(EPlayMode InMode, const FJsonValue& Level, const FInputMapper& Mapper, FAnnounceFunction Announce, FString& OutError)
    {
        Stop();
        Mode = InMode;
        if (Mode == EPlayMode::Play)
        {
            if (!Game.Start(Level, Mapper, std::move(Announce), OutError))
            {
                return false;
            }
            bGroundPlane = Game.HasGroundPlane();
            SetControl(true);
            return true;
        }
        Simulated = UWorld::CreateWorld("MundoSimulado");
        if (Simulated == nullptr || !Simulated->LoadLevelFromJson(*Simulated->GetPersistentLevel(), Level, &OutError))
        {
            Stop();
            return false;
        }
        for (AActor* const Actor : Simulated->GetAllActors())
        {
            if (const auto* const Rules = Cast<ALevelRules>(Actor))
            {
                bGroundPlane = Rules->bGroundPlane;
            }
            Tracked.push_back({Actor, Actor->GetActorLocation()});
        }
        Simulated->BeginPlay();
        return true;
    }

    void FPlaySession::Stop()
    {
        Game.Shutdown();
        if (Simulated != nullptr)
        {
            Simulated->DestroyWorld();
            Simulated = nullptr;
            FGarbageCollector::Collect();
        }
        Tracked.clear();
        bPaused = false;
        bControl = false;
        bGroundPlane = true;
    }

    void FPlaySession::SetAccessibility(const FGameAccessibilitySettings& Settings)
    {
        Game.SetAccessibility(Settings);
        GameSpeed = Settings.GameSpeed;
    }

    void FPlaySession::Tick(float RealSeconds)
    {
        if (bPaused || !IsActive())
        {
            return;
        }
        if (Mode == EPlayMode::Play)
        {
            Game.Tick(RealSeconds);
        }
        else
        {
            FGarbageCollector::CollectPeriodically(RealSeconds);
            Simulated->Tick(RealSeconds * GameSpeed);
        }
    }

    void FPlaySession::SetPaused(bool bInPaused)
    {
        bPaused = bInPaused && IsActive();
        UpdateInput();
    }

    void FPlaySession::SetControl(bool bInControl)
    {
        bControl = bInControl && Mode == EPlayMode::Play && IsActive();
        UpdateInput();
    }

    void FPlaySession::UpdateInput() const
    {
        if (APlayerController* const Player = GetPlayer())
        {
            Player->SetInputEnabled(bControl && !bPaused);
        }
    }

    FString FPlaySession::DescribeState() const
    {
        std::vector<FString> Parts;
        Parts.push_back((Mode == EPlayMode::Simulate ? FARO_TEXT("Juego", "EstadoSimulando", "Simulando.") : FARO_TEXT("Juego", "EstadoJugando", "Jugando.")).ToString());
        if (bPaused)
        {
            Parts.push_back(FARO_TEXT("Juego", "EstadoPausa", "En pausa.").ToString());
        }
        if (Mode == EPlayMode::Play)
        {
            Parts.push_back((bControl ? FARO_TEXT("Juego", "ControlJuego", "El teclado es del juego.")
                                      : FARO_TEXT("Juego", "ControlEditor", "El teclado es del editor.")).ToString());
        }
        return FString::Join(Parts, " ");
    }

    FString FPlaySession::DescribeStatus() const
    {
        if (!IsActive())
        {
            return FARO_TEXT("Juego", "SinPartida", "No hay ninguna partida en marcha.").ToString();
        }
        if (Mode == EPlayMode::Play)
        {
            return FString::Printf("{} {}", DescribeState(), Game.BuildStatusText(true));
        }
        std::vector<FEntry> Moved;
        int32 Gone = 0;
        for (const FTracked& Item : Tracked)
        {
            const AActor* const Actor = Item.Actor.Get();
            if (Actor == nullptr)
            {
                ++Gone;
                continue;
            }
            const float Distance = FVector3::Distance(Actor->GetActorLocation(), Item.Start);
            if (Distance > MovedDistance)
            {
                Moved.push_back({FString::Printf("{}, {}", Actor->GetActorLabel(), DescribeMeters(Distance)), Distance});
            }
        }
        const size_t Count = Moved.size();
        FString Text = Count == 0 ? FARO_TEXT("Juego", "NadaMovido", "Ningún actor se ha movido.").ToString()
                                  : FormatText(FARO_TEXT("Juego", "Movidos", "Se han movido {} de {} actores: {}."), Count, Tracked.size(), JoinEntries(Moved));
        if (Gone > 0)
        {
            Text = FString::Printf("{} {}", Text, FormatText(FARO_TEXT("Juego", "Desaparecidos", "Han desaparecido {}."), Gone));
        }
        return FString::Printf("{} {}", DescribeState(), Text);
    }

    FString FPlaySession::DescribeNearest(const FVector3& Point) const
    {
        const AActor* Nearest = nullptr;
        float Best = 0.0f;
        for (const FTracked& Item : Tracked)
        {
            const AActor* const Actor = Item.Actor.Get();
            if (Actor == nullptr || Actor->FindComponentByClass<UStaticMeshComponent>() == nullptr)
            {
                continue;
            }
            const float Distance = FVector3::Distance(Actor->GetActorLocation(), Point);
            if (Nearest == nullptr || Distance < Best)
            {
                Nearest = Actor;
                Best = Distance;
            }
        }
        return Nearest == nullptr ? FARO_TEXT("Juego", "NadaVisible", "No hay ningún actor con malla.").ToString()
                                  : FormatText(FARO_TEXT("Juego", "MasCerca", "Lo más cercano al centro: {}, a {}."), Nearest->GetActorLabel(), DescribeMeters(Best));
    }

    FString FPlaySession::DescribeSurroundings() const
    {
        if (Mode == EPlayMode::Play)
        {
            return Game.DescribeSurroundings();
        }
        std::vector<FEntry> Places;
        for (const FTracked& Item : Tracked)
        {
            // Las reglas del nivel y demás actores sin cuerpo no están en ningún sitio que se vea.
            const AActor* const Actor = Item.Actor.Get();
            if (Actor == nullptr || Actor->FindComponentByClass<UStaticMeshComponent>() == nullptr)
            {
                continue;
            }
            const float Height = Actor->GetActorLocation().Z;
            const FText Format = Height < 0.0f ? FARO_TEXT("Juego", "AlturaDebajo", "{}, {} por debajo de cero") : FARO_TEXT("Juego", "Altura", "{}, a {} de altura");
            Places.push_back({FormatText(Format, Actor->GetActorLabel(), DescribeMeters(FMath::Abs(Height))), Height});
        }
        return Places.empty() ? FARO_TEXT("Juego", "NadaVisible", "No hay ningún actor con malla.").ToString()
                              : FormatText(FARO_TEXT("Juego", "Alturas", "De arriba abajo: {}."), JoinEntries(Places));
    }
}
