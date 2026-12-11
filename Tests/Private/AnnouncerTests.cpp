// AnnouncerTests.cpp — verbosidad e historial de los anuncios (etapa 03C).
//
// Solo la decisión (FAnnouncer::Process); la salida por UI Automation se prueba a mano con
// NVDA y Narrador.
#include "Announcer.h"
#include "Serialization/Serialization.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::AccessibilityKit;

FARO_TEST(Announcer, TablaDeVerbosidad)
{
    FARO_EXPECT(FAnnouncer::ShouldSpeak(EVerbosity::Minimal, EAnnounceImportance::Essential));
    FARO_EXPECT(!FAnnouncer::ShouldSpeak(EVerbosity::Minimal, EAnnounceImportance::Normal));
    FARO_EXPECT(!FAnnouncer::ShouldSpeak(EVerbosity::Minimal, EAnnounceImportance::Detail));
    FARO_EXPECT(FAnnouncer::ShouldSpeak(EVerbosity::Normal, EAnnounceImportance::Essential));
    FARO_EXPECT(FAnnouncer::ShouldSpeak(EVerbosity::Normal, EAnnounceImportance::Normal));
    FARO_EXPECT(!FAnnouncer::ShouldSpeak(EVerbosity::Normal, EAnnounceImportance::Detail));
    FARO_EXPECT(FAnnouncer::ShouldSpeak(EVerbosity::Detailed, EAnnounceImportance::Detail));
}

FARO_TEST(Announcer, CalladosQuedanEnHistorial)
{
    FAnnouncer Announcer;
    Announcer.SetVerbosity(EVerbosity::Minimal);
    FARO_EXPECT(Announcer.Process({.Text = "Panel oculto."}).IsEmpty());
    FARO_EXPECT(Announcer.Process({.Text = "Error.", .Importance = EAnnounceImportance::Essential}) == FString("Error."));

    const TArray<FAnnouncementRecord> History = Announcer.GetHistory();
    FARO_EXPECT(History.size() == 2);
    FARO_EXPECT(History[0].Text == FString("Panel oculto."));
    FARO_EXPECT(!History[0].bSpoken);
    FARO_EXPECT(History[1].bSpoken);
    FARO_EXPECT(History[1].Sequence == History[0].Sequence + 1);
}

FARO_TEST(Announcer, DetalleSoloConVerbosidadDetallada)
{
    FAnnouncer Announcer;
    const FAnnounceRequest Request{.Text = "3 errores.", .Detail = "Ctrl+5 lleva al registro."};
    FARO_EXPECT(Announcer.Process(Request) == FString("3 errores."));
    Announcer.SetVerbosity(EVerbosity::Detailed);
    FARO_EXPECT(Announcer.Process(Request) == FString("3 errores. Ctrl+5 lleva al registro."));
    // El historial guarda siempre el texto completo.
    FARO_EXPECT(Announcer.GetHistory().front().Text == FString("3 errores. Ctrl+5 lleva al registro."));
}

FARO_TEST(Announcer, EfimerosYVaciosNoSeGuardan)
{
    FAnnouncer Announcer;
    const uint64 Revision = Announcer.GetRevision();
    FARO_EXPECT(Announcer.Process({.Text = "12 resultados.", .bRecord = false}) == FString("12 resultados."));
    FARO_EXPECT(Announcer.Process({.Text = ""}).IsEmpty());
    FARO_EXPECT(Announcer.GetHistory().empty());
    FARO_EXPECT(Announcer.GetRevision() == Revision);
}

FARO_TEST(Announcer, CapacidadDescartaLosMasAntiguos)
{
    FAnnouncer Announcer;
    Announcer.SetHistoryCapacity(3);
    for (int Index = 0; Index < 5; ++Index)
    {
        (void)Announcer.Process({.Text = FString::Printf("Anuncio {}", Index)});
    }
    TArray<FAnnouncementRecord> History = Announcer.GetHistory();
    FARO_EXPECT(History.size() == 3);
    FARO_EXPECT(History.front().Text == FString("Anuncio 2"));
    FARO_EXPECT(History.back().Text == FString("Anuncio 4"));
    Announcer.SetHistoryCapacity(1);
    FARO_EXPECT(Announcer.GetHistory().size() == 1);
    Announcer.ClearHistory();
    FARO_EXPECT(Announcer.GetHistory().empty());
}
