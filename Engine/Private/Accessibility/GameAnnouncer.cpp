// GameAnnouncer.cpp — ver GameAnnouncer.h.
#include "Accessibility/GameAnnouncer.h"

#include "Log.h"

FARO_DECLARE_LOG_CATEGORY(LogGameAnnouncer);
FARO_DEFINE_LOG_CATEGORY(LogGameAnnouncer, Log);

namespace Faro
{
    namespace
    {
        FGameAnnounceHandler& GetHandler()
        {
            static FGameAnnounceHandler Handler;
            return Handler;
        }
    }

    void SetGameAnnounceHandler(FGameAnnounceHandler Handler) { GetHandler() = std::move(Handler); }

    void AnnounceToPlayer(const FString& Text, const FGameAnnounceOptions& Options)
    {
        if (Text.IsEmpty())
        {
            return;
        }
        if (const FGameAnnounceHandler Handler = GetHandler()) // copia: podría quitarse a sí mismo mientras se ejecuta
        {
            Handler(Text, Options);
        }
        else
        {
            FARO_LOG(LogGameAnnouncer, Log, "Anuncio al jugador: {}", Text);
        }
    }
}
