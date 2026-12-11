// Announcer.h — anuncios al lector de pantalla con verbosidad, historial y señales sonoras.
//
// Problema: muchos cambios del editor no mueven el foco (un panel se oculta, llegan errores al
// registro, un atajo choca con otro). Si no se dicen, quien usa un lector de pantalla no se
// entera; si se dicen todos, la voz no calla nunca y tapa la navegación. Por eso:
//  - Cada anuncio declara su IMPORTANCIA (esencial, normal, detalle) y el usuario elige la
//    VERBOSIDAD (mínima, normal, detallada): solo se habla lo que su verbosidad admite.
//  - Todo anuncio queda en un HISTORIAL consultable (Ctrl+Mayús+H en el editor), también los que
//    no se dijeron: nada se pierde por haber elegido verbosidad mínima o por perderse una frase.
//  - Un anuncio puede llevar una SEÑAL sonora (información, éxito, aviso, error) para quien no
//    usa lector: el principio "nunca solo color" se extiende a "nunca solo voz".
//
// Este archivo separa la DECISIÓN (FAnnouncer::Process: lógica pura, probada en Tests) de la
// SALIDA (Faro::AccessibilityKit::Announce: UiaRaiseNotificationEvent + MessageBeep).
//
// Uso:
//     AccessibilityKit::SetAnnounceTarget(&RaizUiaDeLaVentana);
//     AccessibilityKit::Announce("Panel oculto.");                                     // normal
//     AccessibilityKit::Announce({.Text = "3 errores.", .Importance = EAnnounceImportance::Essential,
//                                 .Cue = EAnnounceCue::Error});
#pragma once

#include <deque>
#include <mutex>

#include "AccessibleWindowRoot.h"
#include "Containers/Array.h"
#include "Reflection/Reflection.h"

namespace Faro::AccessibilityKit
{
    // Cuánto habla el motor. Reflejado: se guarda por nombre en las preferencias.
    FARO_ENUM(EVerbosity, uint8, Minimal, Normal, Detailed);

    // Qué importancia tiene un anuncio. Esencial: errores y resultados que el usuario pidió
    // (siempre se dicen). Normal: confirmaciones de lo que acaba de hacer. Detalle: ayudas y
    // contexto extra (solo con verbosidad detallada).
    enum class EAnnounceImportance : uint8
    {
        Essential,
        Normal,
        Detail,
    };

    // Señal sonora opcional (sonidos del sistema de Windows, que el usuario puede cambiar o
    // silenciar en el Panel de control > Sonido).
    enum class EAnnounceCue : uint8
    {
        None,
        Info,
        Success,
        Warning,
        Error,
    };

    struct FAnnounceRequest
    {
        FString Text;
        // Ampliación que solo se dice con verbosidad detallada (se añade tras Text).
        FString Detail;
        EAnnounceImportance Importance = EAnnounceImportance::Normal;
        EAnnouncePriority Priority = EAnnouncePriority::Polite;
        EAnnounceCue Cue = EAnnounceCue::None;
        // Agrupa anuncios del mismo tipo (con MostRecent, uno nuevo sustituye al anterior).
        const char* ActivityId = "Faro.Estado";
        // false para anuncios efímeros que no aportan nada al releerlos (recuentos de búsqueda).
        bool bRecord = true;
    };

    struct FAnnouncementRecord
    {
        uint64 Sequence = 0; // 1, 2, 3… en orden de llegada
        FString Text;        // texto completo, con el detalle incluido
        EAnnounceImportance Importance = EAnnounceImportance::Normal;
        EAnnounceCue Cue = EAnnounceCue::None;
        bool bSpoken = false; // false si la verbosidad lo calló
        // Hora local de llegada.
        int32 Hour = 0;
        int32 Minute = 0;
        int32 Second = 0;
    };

    class FAnnouncer
    {
    public:
        static constexpr size_t DefaultHistoryCapacity = 200;

        // Instancia del proceso: las preferencias de verbosidad y el historial son únicos.
        static FAnnouncer& Get();

        void SetVerbosity(EVerbosity InVerbosity);
        [[nodiscard]] EVerbosity GetVerbosity() const;
        void SetSoundsEnabled(bool bEnabled);
        [[nodiscard]] bool AreSoundsEnabled() const;
        // Al reducirla se descartan los anuncios más antiguos.
        void SetHistoryCapacity(size_t Capacity);

        // ¿Se dice un anuncio de esta importancia con esta verbosidad?
        [[nodiscard]] static bool ShouldSpeak(EVerbosity Verbosity, EAnnounceImportance Importance) noexcept;

        // Decide qué se dice y lo guarda en el historial. Devuelve el texto a hablar (vacío si
        // la verbosidad lo calla). No habla: eso lo hace Announce().
        FString Process(const FAnnounceRequest& Request);

        // Copia del historial, del más antiguo al más reciente.
        [[nodiscard]] TArray<FAnnouncementRecord> GetHistory() const;
        void ClearHistory();
        // Cambia con cada anuncio guardado o al borrar: sirve para saber si hay que refrescar.
        [[nodiscard]] uint64 GetRevision() const;

    private:
        mutable std::mutex Mutex; // el registro (Output Log) puede anunciar desde otro hilo en el futuro
        EVerbosity Verbosity = EVerbosity::Normal;
        bool bSoundsEnabled = true;
        size_t HistoryCapacity = DefaultHistoryCapacity;
        std::deque<FAnnouncementRecord> History;
        uint64 NextSequence = 1;
        uint64 Revision = 0;
    };

    // Raíz UIA por la que salen los anuncios que no indican otra (la ventana principal).
    // nullptr = solo historial. La raíz debe vivir mientras sea el destino.
    void SetAnnounceTarget(FAccessibleWindowRoot* Root);
    [[nodiscard]] FAccessibleWindowRoot* GetAnnounceTarget();

    // Anuncia por UIA (UiaRaiseNotificationEvent) según la verbosidad, guarda en el historial y
    // reproduce la señal sonora si los sonidos están activados. Root = nullptr usa el destino
    // por defecto; una ventana modal (la paleta) pasa la suya, porque los lectores atienden las
    // notificaciones de la ventana que tiene el foco.
    void Announce(const FAnnounceRequest& Request, FAccessibleWindowRoot* Root = nullptr);
    void Announce(const FString& Text, EAnnouncePriority Priority = EAnnouncePriority::Polite,
                  EAnnounceImportance Importance = EAnnounceImportance::Normal);

    // Reproduce solo la señal sonora (si están activados los sonidos).
    void PlayCue(EAnnounceCue Cue);
}
