// RuntimeGame.cpp — ver RuntimeGame.h.
#include "RuntimeGame.h"

#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpringArmComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/World.h"
#include "InputDemo.h"
#include "Log.h"
#include "PlatformTime.h"
#include "String/Text.h"
#include "SystemSettings.h"
#include "Window.h"

FARO_DEFINE_LOG_CATEGORY(LogRuntimeGame, Log);

namespace Faro
{
    void FRuntimeGame::AddMenuCommands(FWindow& Window)
    {
        // Las mismas órdenes en el menú de la ventana: así se hacen también solo con el ratón.
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuLeerEstado", "&Leer estado del personaje\tF7").ToString(),
                                    [this] { AnnounceStatus(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuSonar", "S&onar: qué hay alrededor\tF8").ToString(), [this] { AnnounceSonar(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuCentrarCamara", "C&entrar la cámara\tR").ToString(), [this] { CenterView(); });
        Window.AddSystemMenuCommand(FARO_TEXT("GameDemo", "MenuMirarRaton", "Mirar con el ratón (act&ivar o desactivar)").ToString(),
                                    [this] { ToggleMouseLook(); });
        if (CanSaveGame())
        {
            Window.AddSystemMenuCommand(FARO_TEXT("Partida", "MenuGuardar", "Guar&dar la partida\tG").ToString(), [this] { SaveGame(); });
            Window.AddSystemMenuCommand(FARO_TEXT("Partida", "MenuCargar", "Ca&rgar la partida\tL, dos toques").ToString(), [this] { LoadGameFromMenu(); });
        }
    }

    void FRuntimeGame::LoadGameFromMenu()
    {
        constexpr double AnswerSeconds = 60.0; // de sobra para oírlo y pensarlo; si pasan, solo se vuelve a preguntar
        const double Now = FPlatformTime::Seconds();
        if (Now - std::exchange(LoadAskedAt, Now) <= AnswerSeconds)
        {
            LoadAskedAt = -1.0e9;
            LoadGame();
            return;
        }
        Announce(FARO_TEXT("Partida", "ConfirmarCarga", "Se volverá a la partida guardada y se perderá lo hecho después. Elige otra vez Cargar la partida para hacerlo.").ToString(),
                 ECue::Warning, "Faro.Partida");
    }

    bool FRuntimeGame::SaveGame()
    {
        Announce(FARO_TEXT("Partida", "NivelDePrueba", "El nivel de prueba no se guarda. Los proyectos sí.").ToString(), ECue::Warning, "Faro.Partida");
        return false;
    }

    bool FRuntimeGame::BeginTick(bool bPaused)
    {
        // Se lee cada fotograma: el usuario puede cambiar la preferencia del sistema en vivo.
        UParticleSystemComponent::SetReduceMotion(FSystemSettings::Get().ShouldReduceMotion());
        USkeletalMeshComponent::SetReduceMotion(FSystemSettings::Get().ShouldReduceMotion());
        USpringArmComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(FSystemSettings::Get().ShouldReduceMotion()));
        USequenceComponent::SetReduceMotion(Accessibility.ShouldReduceCameraMotion(FSystemSettings::Get().ShouldReduceMotion()));
        if (APlayerController* Player = GetPlayer())
        {
            Player->SetInputEnabled(!bPaused && !Input->IsCapturing());
        }
        return !bPaused;
    }

    void FRuntimeGame::AnnounceStatus()
    {
        Announce(BuildStatusText(true), ECue::None, "Faro.Consulta");
    }

    void FRuntimeGame::CenterView()
    {
        // El controlador lo anuncia (OnViewCentered).
        if (APlayerController* Player = GetPlayer())
        {
            Player->CenterView();
        }
    }

    void FRuntimeGame::SetMouseLookEnabled(bool bEnabled)
    {
        if (APlayerController* const Player = GetPlayer())
        {
            Player->bMouseLookEnabled = bEnabled;
        }
    }

    bool FRuntimeGame::IsMouseLookEnabled() const
    {
        const APlayerController* const Player = GetPlayer();
        return Player != nullptr && Player->bMouseLookEnabled;
    }

    void FRuntimeGame::ToggleMouseLook()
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

    void FRuntimeGame::Announce(const FString& Message, ECue Cue, const char* Group)
    {
        LastMessage = Message;
        FARO_LOG(LogRuntimeGame, Log, "{}", Message);
        if (AnnounceFunction)
        {
            AnnounceFunction(Message, Cue, Group);
        }
    }
}
