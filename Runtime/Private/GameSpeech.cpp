// GameSpeech.cpp — ver GameSpeech.h.
#include "GameSpeech.h"

#include "Accessibility/GameAnnouncer.h"
#include "Log.h"
#include "String/TextLocalization.h"

FARO_DECLARE_LOG_CATEGORY(LogGameSpeech);
FARO_DEFINE_LOG_CATEGORY(LogGameSpeech, Log);

namespace Faro
{
    using namespace AccessibilityKit;

    namespace
    {
        constexpr double ReaderCheckSeconds = 1.0;
        constexpr const char* NarratorActivity = "Faro.Narrador";

        [[nodiscard]] EAnnounceImportance ToImportance(EGameAnnounceImportance Importance)
        {
            switch (Importance)
            {
            case EGameAnnounceImportance::Essential: return EAnnounceImportance::Essential;
            case EGameAnnounceImportance::Detail: return EAnnounceImportance::Detail;
            case EGameAnnounceImportance::Normal: break;
            }
            return EAnnounceImportance::Normal;
        }
    }

    FGameSpeech::FGameSpeech(FAccessibleElements& InWindow)
        : Window(InWindow), Narrator(
              []
              {
                  std::unique_ptr<ISpeechVoice> Voice = MakeSapiVoice(FTextLocalization::GetCurrentCulture());
                  if (Voice == nullptr)
                  {
                      FARO_LOG(LogGameSpeech, Warning, "El narrador integrado no puede hablar: Windows no tiene voces o no hay salida de sonido.");
                  }
                  return Voice;
              })
    {
        Narrator.SetScreenReaderRunning(IsScreenReaderRunning());
        SetGameAnnounceHandler(
            [this](const FString& Text, const FGameAnnounceOptions& Options)
            {
                Show(Text); // siempre, también lo que la verbosidad calle
                Say({.Text = Text,
                     .Importance = ToImportance(Options.Importance),
                     .Priority = Options.bInterrupt ? EAnnouncePriority::Urgent : EAnnouncePriority::Polite,
                     .ActivityId = Options.bInterrupt ? "Faro.JuegoUrgente" : "Faro.Juego"});
            });
    }

    FGameSpeech::~FGameSpeech() { SetGameAnnounceHandler(nullptr); }

    void FGameSpeech::Show(const FString& Text) const
    {
        if (OnShowText)
        {
            OnShowText(Text);
        }
    }

    void FGameSpeech::Say(const FAnnounceRequest& Request)
    {
        const FString Spoken = FAnnouncer::Get().Process(Request);
        PlayCue(Request.Cue);
        if (Spoken.IsEmpty())
        {
            return;
        }
        Window.Announce(Spoken, Request.Priority, Request.ActivityId);
        Narrator.Say({.Text = Spoken,
                      .Activity = Request.ActivityId,
                      .Priority = Request.Priority == EAnnouncePriority::Urgent      ? ENarrationPriority::Interrupt
                                  : Request.Priority == EAnnouncePriority::MostRecent ? ENarrationPriority::Replace
                                                                                       : ENarrationPriority::Queue,
                      .bEssential = Request.Importance == EAnnounceImportance::Essential});
    }

    void FGameSpeech::Announce(const FString& Text, EAnnouncePriority Priority, const char* ActivityId)
    {
        Say({.Text = Text, .Priority = Priority, .ActivityId = ActivityId});
    }

    void FGameSpeech::AnnounceBoth(const FString& ForReader, const FString& ForNarrator, const char* ActivityId)
    {
        if (!FAnnouncer::Get().Process({.Text = ForReader, .ActivityId = ActivityId}).IsEmpty())
        {
            Window.Announce(ForReader, EAnnouncePriority::MostRecent, ActivityId);
        }
        Narrator.Say({.Text = ForNarrator, .Activity = ActivityId, .Priority = ENarrationPriority::Interrupt});
    }

    void FGameSpeech::Narrate(const FString& Text)
    {
        Narrator.Say({.Text = Text, .Activity = "Faro.Foco", .Priority = ENarrationPriority::Interrupt});
    }

    // --- Narrador -------------------------------------------------------------------------------

    FText FGameSpeech::GetModeName(ENarratorMode Mode)
    {
        switch (Mode)
        {
        case ENarratorMode::Always: return FARO_TEXT("Runtime", "NarradorSiempre", "Siempre");
        case ENarratorMode::Off: return FARO_TEXT("Runtime", "NarradorDesactivado", "Desactivado");
        case ENarratorMode::Automatic: break;
        }
        return FARO_TEXT("Runtime", "NarradorAutomatico", "Automático");
    }

    FString FGameSpeech::DescribeNarrator() const
    {
        FText Detail;
        if (!Narrator.IsVoiceAvailable())
        {
            Detail = FARO_TEXT("Runtime", "NarradorSinVoz", "Windows no tiene ninguna voz disponible.");
        }
        else if (Narrator.GetMode() == ENarratorMode::Off)
        {
            Detail = FARO_TEXT("Runtime", "NarradorCallado", "No hablará hasta que lo actives con F6 o en el menú de pausa.");
        }
        else if (Narrator.GetMode() == ENarratorMode::Always)
        {
            Detail = FARO_TEXT("Runtime", "NarradorHablaSiempre", "Habla aunque haya un lector de pantalla.");
        }
        else if (Narrator.IsScreenReaderDetected())
        {
            Detail = FARO_TEXT("Runtime", "NarradorCede", "Calla porque hay un lector de pantalla.");
        }
        else
        {
            Detail = FARO_TEXT("Runtime", "NarradorHabla", "Habla porque no hay ningún lector de pantalla.");
        }
        return FormatText(FARO_TEXT("Runtime", "NarradorEstado", "Narrador integrado: {}. {}"), GetModeName(Narrator.GetMode()), Detail);
    }

    void FGameSpeech::CycleNarratorMode()
    {
        const ENarratorMode Mode = Narrator.GetMode();
        Narrator.SetMode(Mode == ENarratorMode::Automatic ? ENarratorMode::Always
                         : Mode == ENarratorMode::Always  ? ENarratorMode::Off
                                                          : ENarratorMode::Automatic);
        Narrator.PrepareVoice();
        const FString Text = DescribeNarrator();
        Show(Text);
        FAnnouncer::Get().Process({.Text = Text, .Importance = EAnnounceImportance::Essential, .ActivityId = NarratorActivity});
        Window.Announce(Text, EAnnouncePriority::MostRecent, NarratorActivity);
        // En automático con un lector abierto no: hablarían los dos a la vez.
        const bool bConfirm = Narrator.GetMode() == ENarratorMode::Off && !Narrator.IsScreenReaderDetected();
        Narrator.Say({.Text = Text, .Activity = NarratorActivity, .Priority = ENarrationPriority::Interrupt}, bConfirm);
    }

    void FGameSpeech::SetNarratorModeFromMenu(ENarratorMode Mode)
    {
        if (Mode == Narrator.GetMode())
        {
            return;
        }
        Narrator.SetMode(Mode);
        const bool bVoice = Narrator.PrepareVoice();
        const FString Text = DescribeNarrator();
        Show(Text);
        if (!bVoice)
        {
            Window.Announce(Text, EAnnouncePriority::Polite, NarratorActivity); // sin esto, el silencio no se entiende
        }
        if (Mode == ENarratorMode::Off && !Narrator.IsScreenReaderDetected())
        {
            Narrator.Say({.Text = Text, .Activity = NarratorActivity, .Priority = ENarrationPriority::Interrupt}, true);
        }
    }

    void FGameSpeech::Tick(double DeltaSeconds)
    {
        // Se puede abrir o cerrar un lector con el juego en marcha.
        if ((NextReaderCheck -= DeltaSeconds) <= 0.0)
        {
            NextReaderCheck = ReaderCheckSeconds;
            if (const bool bRunning = IsScreenReaderRunning(); bRunning != Narrator.IsScreenReaderDetected())
            {
                Narrator.SetScreenReaderRunning(bRunning);
            }
        }
        Narrator.Tick();
    }
}
