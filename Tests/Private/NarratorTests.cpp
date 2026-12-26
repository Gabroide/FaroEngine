// NarratorTests.cpp — el narrador integrado (12B) con una voz falsa: qué dice, en qué orden y cuándo calla. Y la API
// con la que un juego anuncia lo que pasa.
#include <vector>

#include "Accessibility/GameAnnouncer.h"
#include "GameFramework/Actor.h"
#include "Narrator.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::AccessibilityKit;

namespace
{
    struct FSpoken
    {
        std::vector<FString> Texts;
        bool bSpeaking = false;
        int32 Stops = 0;
        int32 Rate = -1;
        int32 Volume = -1;
        int32 Created = 0;
    };

    class FFakeVoice final : public ISpeechVoice
    {
    public:
        explicit FFakeVoice(FSpoken& InLog) : Log(InLog) {}
        void Speak(const FString& Text) override
        {
            Log.Texts.push_back(Text);
            Log.bSpeaking = true;
        }
        void Stop() override
        {
            Log.bSpeaking = false;
            ++Log.Stops;
        }
        bool IsSpeaking() override { return Log.bSpeaking; }
        void SetRate(int32 Percent) override { Log.Rate = Percent; }
        void SetVolume(int32 Percent) override { Log.Volume = Percent; }

    private:
        FSpoken& Log;
    };

    FNarrator::FVoiceFactory MakeFake(FSpoken& Log)
    {
        return [&Log]() -> std::unique_ptr<ISpeechVoice>
        {
            ++Log.Created;
            return std::make_unique<FFakeVoice>(Log);
        };
    }

    // Deja que acabe la frase actual y pasa a la siguiente.
    void Finish(FNarrator& Narrator, FSpoken& Log)
    {
        Log.bSpeaking = false;
        Narrator.Tick();
    }

    FNarration Make(const char* Text, ENarrationPriority Priority = ENarrationPriority::Queue, const char* Activity = "", bool bEssential = false)
    {
        return {.Text = Text, .Activity = Activity, .Priority = Priority, .bEssential = bEssential};
    }
}

FARO_TEST(Narrator, ElModoDecideJuntoAlLector)
{
    FARO_EXPECT(ShouldNarrate(ENarratorMode::Automatic, false));
    FARO_EXPECT(!ShouldNarrate(ENarratorMode::Automatic, true));
    FARO_EXPECT(ShouldNarrate(ENarratorMode::Always, true));
    FARO_EXPECT(!ShouldNarrate(ENarratorMode::Off, false));
}

FARO_TEST(Narrator, ConLectorNiHablaNiCreaLaVoz)
{
    FSpoken Log;
    FNarrator Narrator(MakeFake(Log));
    Narrator.SetScreenReaderRunning(true);
    Narrator.Say(Make("Hola."));
    Narrator.Tick();
    FARO_EXPECT(Log.Created == 0 && Log.Texts.empty());
    // Se cierra el lector: empieza a hablar, pero no lo que se dijo antes.
    Narrator.SetScreenReaderRunning(false);
    Narrator.Say(Make("Ahora sí."));
    Narrator.Tick();
    FARO_EXPECT(Log.Texts == std::vector<FString>({"Ahora sí."}));
    // Y si se abre otro, calla en el acto.
    Narrator.SetScreenReaderRunning(true);
    FARO_EXPECT(!Log.bSpeaking);
}

FARO_TEST(Narrator, EsperaTurnoYNoCortaSinMotivo)
{
    FSpoken Log;
    FNarrator Narrator(MakeFake(Log));
    Narrator.Say(Make("Uno."));
    Narrator.Tick();
    Narrator.Say(Make("Dos."));
    Narrator.Tick();
    FARO_EXPECT(Log.Texts.size() == 1);
    Finish(Narrator, Log);
    FARO_EXPECT(Log.Texts == std::vector<FString>({"Uno.", "Dos."}));
    FARO_EXPECT(Log.Stops == 0);
}

FARO_TEST(Narrator, LoMismoMasRecienteSustituye)
{
    FSpoken Log;
    FNarrator Narrator(MakeFake(Log));
    Narrator.Say(Make("Volumen 50.", ENarrationPriority::Replace, "Volumen"));
    Narrator.Tick();
    Narrator.Say(Make("Choque.", ENarrationPriority::Replace, "Choque"));
    Narrator.Say(Make("Volumen 60.", ENarrationPriority::Replace, "Volumen"));
    Narrator.Say(Make("Volumen 70.", ENarrationPriority::Replace, "Volumen"));
    Narrator.Tick();
    FARO_EXPECT(Log.Texts.back() == FString("Volumen 70."));
    Finish(Narrator, Log);
    FARO_EXPECT(Log.Texts == std::vector<FString>({"Volumen 50.", "Volumen 70.", "Choque."}));
}

FARO_TEST(Narrator, ElFocoInterrumpePeroLoEsencialNoSePierde)
{
    FSpoken Log;
    FNarrator Narrator(MakeFake(Log));
    Narrator.Say(Make("Una frase larga."));
    Narrator.Tick();
    Narrator.Say(Make("Relleno."));
    Narrator.Say(Make("Has ganado.", ENarrationPriority::Queue, "", true));
    Narrator.Say(Make("Continuar, botón.", ENarrationPriority::Interrupt));
    Narrator.Say(Make("Salir, botón.", ENarrationPriority::Interrupt)); // dos pasos en el mismo fotograma
    Narrator.Tick();
    Finish(Narrator, Log);
    Finish(Narrator, Log);
    FARO_EXPECT(Log.Texts == std::vector<FString>({"Una frase larga.", "Salir, botón.", "Has ganado."}));
}

FARO_TEST(Narrator, LoEsencialCortadoSeRepite)
{
    FSpoken Log;
    FNarrator Narrator(MakeFake(Log));
    Narrator.Say(Make("Has ganado.", ENarrationPriority::Queue, "", true));
    Narrator.Tick();
    Narrator.Say(Make("Continuar, botón.", ENarrationPriority::Interrupt));
    Narrator.Tick();
    Finish(Narrator, Log);
    Finish(Narrator, Log);
    FARO_EXPECT(Log.Texts == std::vector<FString>({"Has ganado.", "Continuar, botón.", "Has ganado."}));
}

FARO_TEST(Narrator, EnOtraVentanaCallaYAlVolverDiceLoEsencial)
{
    FSpoken Log;
    FNarrator Narrator(MakeFake(Log));
    Narrator.Say(Make("Peligro.", ENarrationPriority::Queue, "", true));
    Narrator.Tick();
    FARO_EXPECT(Narrator.SetPaused(true) && !Narrator.SetPaused(true));
    FARO_EXPECT(!Log.bSpeaking);
    Narrator.Say(Make("Algo sin importancia."));
    Narrator.Tick();
    FARO_EXPECT(Log.Texts.size() == 1);
    FARO_EXPECT(Narrator.SetPaused(false));
    Narrator.Say(Make("Menú.", ENarrationPriority::Interrupt));
    Narrator.Tick();
    Finish(Narrator, Log);
    Finish(Narrator, Log);
    FARO_EXPECT(Log.Texts == std::vector<FString>({"Peligro.", "Menú.", "Peligro."}));
}

FARO_TEST(Narrator, LaColaTieneLimite)
{
    FNarrationQueue Queue;
    Queue.Add(Make("Esencial.", ENarrationPriority::Queue, "", true));
    for (int32 Index = 0; Index < 20; ++Index)
    {
        Queue.Add({.Text = FString::Printf("{}", Index)});
    }
    FARO_EXPECT(Queue.GetPendingCount() == FNarrationQueue::MaxPending);
    FARO_EXPECT(Queue.Next()->Text == FString("Esencial."));
    FARO_EXPECT(Queue.Next()->Text == FString("13")); // se fueron las más antiguas
    FARO_EXPECT(!Queue.Add(Make("")));
}

FARO_TEST(Narrator, ApagarloSeConfirmaYCallarloVaciaLaCola)
{
    FSpoken Log;
    FNarrator Narrator(MakeFake(Log));
    Narrator.SetRate(500);
    Narrator.SetVolume(30);
    Narrator.Say(Make("Uno."));
    FARO_EXPECT(Log.Rate == 100 && Log.Volume == 30); // también lo elegido antes de crear la voz
    Narrator.Tick();
    Narrator.Say(Make("Dos."));
    Narrator.Silence();
    Narrator.Tick();
    FARO_EXPECT(Log.Texts.size() == 1);

    Narrator.SetMode(ENarratorMode::Off);
    Narrator.Say(Make("No se dice."));
    Narrator.Say(Make("Narrador desactivado."), true);
    Narrator.Tick();
    FARO_EXPECT(Log.Texts == std::vector<FString>({"Uno.", "Narrador desactivado."}));
}

FARO_TEST(Narrator, SinVocesNoFallaNiReintenta)
{
    int32 Attempts = 0;
    FNarrator Narrator(
        [&Attempts]() -> std::unique_ptr<ISpeechVoice>
        {
            ++Attempts;
            return nullptr;
        });
    Narrator.Say(Make("Uno."));
    Narrator.Say(Make("Dos."));
    Narrator.Tick();
    FARO_EXPECT(Attempts == 1 && !Narrator.IsVoiceAvailable());
    Narrator.SetMode(ENarratorMode::Always); // al cambiar el modo sí: puede haber altavoz nuevo
    FARO_EXPECT(!Narrator.PrepareVoice() && Attempts == 2);
}

FARO_TEST(GameAnnouncer, LlegaAQuienEjecutaElJuego)
{
    std::vector<FString> Texts;
    FGameAnnounceOptions Last;
    SetGameAnnounceHandler(
        [&](const FString& Text, const FGameAnnounceOptions& Options)
        {
            Texts.push_back(Text);
            Last = Options;
        });
    AnnounceToPlayer("Se abre la puerta.", {.Importance = EGameAnnounceImportance::Essential});
    FARO_EXPECT(Last.Importance == EGameAnnounceImportance::Essential && !Last.bInterrupt);
    AnnounceToPlayer("");
    AActor* const Actor = NewObject<AActor>();
    Actor->AnnounceToPlayer("Cuidado.", true);
    FARO_EXPECT(Last.bInterrupt);
    FARO_EXPECT(Texts == std::vector<FString>({"Se abre la puerta.", "Cuidado."}));
    FARO_EXPECT(AActor::StaticClass().FindFunction("AnnounceToPlayer") != nullptr); // la ven los grafos
    SetGameAnnounceHandler(nullptr);
    AnnounceToPlayer("Al registro."); // sin nadie que atienda, no falla
    FARO_EXPECT(Texts.size() == 2);
    CollectGarbage();
}
