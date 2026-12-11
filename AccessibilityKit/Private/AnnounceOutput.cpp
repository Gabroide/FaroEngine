// AnnounceOutput.cpp — salida de los anuncios: notificación UIA y señal sonora (ver Announcer.h).
#include "Announcer.h"

#include <windows.h>

#include <atomic>

namespace Faro::AccessibilityKit
{
    namespace
    {
        std::atomic<FAccessibleWindowRoot*> DefaultTarget = nullptr;
    }

    void SetAnnounceTarget(FAccessibleWindowRoot* Root)
    {
        DefaultTarget = Root;
    }

    FAccessibleWindowRoot* GetAnnounceTarget()
    {
        return DefaultTarget;
    }

    void PlayCue(EAnnounceCue Cue)
    {
        if (Cue == EAnnounceCue::None || !FAnnouncer::Get().AreSoundsEnabled())
        {
            return;
        }
        // MessageBeep usa los sonidos del esquema de Windows: el usuario ya los conoce, puede
        // cambiarlos o silenciarlos, y se oyen aunque no haya lector de pantalla. Es asíncrono.
        UINT Type = MB_OK;
        switch (Cue)
        {
        case EAnnounceCue::Info:
            Type = MB_ICONASTERISK;
            break;
        case EAnnounceCue::Success:
            Type = MB_OK;
            break;
        case EAnnounceCue::Warning:
            Type = MB_ICONEXCLAMATION;
            break;
        case EAnnounceCue::Error:
            Type = MB_ICONHAND;
            break;
        default:
            break;
        }
        MessageBeep(Type);
    }

    void Announce(const FAnnounceRequest& Request, FAccessibleWindowRoot* Root)
    {
        const FString Spoken = FAnnouncer::Get().Process(Request);
        PlayCue(Request.Cue);
        FAccessibleWindowRoot* Target = Root != nullptr ? Root : DefaultTarget.load();
        if (!Spoken.IsEmpty() && Target != nullptr)
        {
            Target->Announce(Spoken, Request.Priority, Request.ActivityId);
        }
    }

    void Announce(const FString& Text, EAnnouncePriority Priority, EAnnounceImportance Importance)
    {
        Announce(FAnnounceRequest{.Text = Text, .Importance = Importance, .Priority = Priority});
    }
}
