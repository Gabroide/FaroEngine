// GameSpeech.h — la única salida de voz del Runtime (12B). Todo lo que se dice pasa por aquí y llega a dos sitios:
//   - al lector de pantalla, como notificación UIA de la ventana;
//   - al narrador integrado, que calla si hay un lector (modo Automático).
// FAnnouncer decide antes, por verbosidad, si se dice, y lo guarda en el historial.
//
// El foco del menú es la excepción: el lector ya lo sabe por el árbol UIA, así que solo se manda al narrador.
#pragma once

#include <functional>

#include "AccessibleElements.h"
#include "Announcer.h"
#include "Narrator.h"
#include "String/Text.h"

namespace Faro
{
    class FGameSpeech
    {
    public:
        explicit FGameSpeech(AccessibilityKit::FAccessibleElements& InWindow);
        ~FGameSpeech();
        FGameSpeech(const FGameSpeech&) = delete;
        FGameSpeech& operator=(const FGameSpeech&) = delete;

        // Lo que tiene que verse además de oírse: anuncios del juego y estado del narrador. Quien no oye, o ha apagado
        // la voz, no puede quedarse sin ello.
        std::function<void(const FString& Text)> OnShowText;

        void Say(const AccessibilityKit::FAnnounceRequest& Request);
        void Announce(const FString& Text, AccessibilityKit::EAnnouncePriority Priority = AccessibilityKit::EAnnouncePriority::Polite,
                      const char* ActivityId = "Faro.Estado");
        // Lo mismo contado de dos maneras: el lector ya sabe parte por el árbol UIA.
        void AnnounceBoth(const FString& ForReader, const FString& ForNarrator, const char* ActivityId);
        // Solo el narrador, y ya: el foco se ha movido o su valor ha cambiado.
        void Narrate(const FString& Text);

        // --- Narrador ---------------------------------------------------------------------------
        [[nodiscard]] AccessibilityKit::FNarrator& GetNarrator() noexcept { return Narrator; }
        // F6: automático, siempre, desactivado. Dice el modo nuevo, también al desactivarlo.
        void CycleNarratorMode();
        // Lo mismo elegido en el menú: el lector y el narrador ya leen el valor; solo falta confirmar que se apaga.
        void SetNarratorModeFromMenu(AccessibilityKit::ENarratorMode Mode);
        [[nodiscard]] static FText GetModeName(AccessibilityKit::ENarratorMode Mode);
        [[nodiscard]] FString DescribeNarrator() const;

        // Una vez por fotograma. Now: segundos.
        void Tick(double DeltaSeconds);

    private:
        void Show(const FString& Text) const;

        AccessibilityKit::FAccessibleElements& Window;
        AccessibilityKit::FNarrator Narrator;
        double NextReaderCheck = 0.0; // segundos que faltan para volver a buscar un lector
    };
}
