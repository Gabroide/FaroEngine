// Announcer.cpp — lógica pura de los anuncios: verbosidad e historial (ver Announcer.h).
//
// No toca UI Automation ni Win32: Tests compila este archivo directamente. La salida real está
// en AnnounceOutput.cpp.
#include "Announcer.h"

#include <ctime>
#include <string>

namespace Faro::AccessibilityKit
{
    FAnnouncer& FAnnouncer::Get()
    {
        static FAnnouncer Instance;
        return Instance;
    }

    void FAnnouncer::SetVerbosity(EVerbosity InVerbosity)
    {
        std::scoped_lock Lock(Mutex);
        Verbosity = InVerbosity;
    }

    EVerbosity FAnnouncer::GetVerbosity() const
    {
        std::scoped_lock Lock(Mutex);
        return Verbosity;
    }

    void FAnnouncer::SetSoundsEnabled(bool bEnabled)
    {
        std::scoped_lock Lock(Mutex);
        bSoundsEnabled = bEnabled;
    }

    bool FAnnouncer::AreSoundsEnabled() const
    {
        std::scoped_lock Lock(Mutex);
        return bSoundsEnabled;
    }

    void FAnnouncer::SetHistoryCapacity(size_t Capacity)
    {
        std::scoped_lock Lock(Mutex);
        HistoryCapacity = Capacity > 0 ? Capacity : 1;
        while (History.size() > HistoryCapacity)
        {
            History.pop_front();
        }
        ++Revision;
    }

    bool FAnnouncer::ShouldSpeak(EVerbosity Verbosity, EAnnounceImportance Importance) noexcept
    {
        // Tabla: mínima = solo esenciales; normal = esenciales y normales; detallada = todo.
        switch (Verbosity)
        {
        case EVerbosity::Minimal:
            return Importance == EAnnounceImportance::Essential;
        case EVerbosity::Normal:
            return Importance != EAnnounceImportance::Detail;
        case EVerbosity::Detailed:
        default:
            return true;
        }
    }

    FString FAnnouncer::Process(const FAnnounceRequest& Request)
    {
        if (Request.Text.IsEmpty())
        {
            return FString();
        }
        std::scoped_lock Lock(Mutex);

        // El historial guarda siempre el texto completo: al releer no hay prisa.
        std::string Full(Request.Text.View());
        if (!Request.Detail.IsEmpty())
        {
            Full += ' ';
            Full += Request.Detail.View();
        }
        const bool bSpeak = ShouldSpeak(Verbosity, Request.Importance);

        if (Request.bRecord)
        {
            FAnnouncementRecord Record;
            Record.Sequence = NextSequence++;
            Record.Text = FString(Full);
            Record.Importance = Request.Importance;
            Record.Cue = Request.Cue;
            Record.bSpoken = bSpeak;
            const std::time_t Now = std::time(nullptr);
            std::tm Local = {};
            if (localtime_s(&Local, &Now) == 0)
            {
                Record.Hour = Local.tm_hour;
                Record.Minute = Local.tm_min;
                Record.Second = Local.tm_sec;
            }
            History.push_back(std::move(Record));
            while (History.size() > HistoryCapacity)
            {
                History.pop_front();
            }
            ++Revision;
        }

        if (!bSpeak)
        {
            return FString();
        }
        // El detalle solo se dice con verbosidad detallada; con normal basta la frase principal.
        return Verbosity == EVerbosity::Detailed ? FString(std::move(Full)) : Request.Text;
    }

    TArray<FAnnouncementRecord> FAnnouncer::GetHistory() const
    {
        std::scoped_lock Lock(Mutex);
        return TArray<FAnnouncementRecord>(History.begin(), History.end());
    }

    void FAnnouncer::ClearHistory()
    {
        std::scoped_lock Lock(Mutex);
        History.clear();
        ++Revision;
    }

    uint64 FAnnouncer::GetRevision() const
    {
        std::scoped_lock Lock(Mutex);
        return Revision;
    }
}
