// GameAccessibilitySettings.h — lo que cada jugador elige para poder jugar a su manera (12D).
//
// Un solo struct reflejado: se guarda en JSON legible, lo edita el menú de opciones (UI/OptionsMenu.h) y lo
// aplica quien ejecuta el juego. Añadir una opción es añadir una propiedad: los archivos antiguos siguen valiendo
// y la opción nueva toma su valor de serie.
//
// Los valores de serie sirven a quien no abra nunca el menú: subtítulos encendidos, narrador automático y el
// movimiento de cámara que diga Windows.
#pragma once

#include <string_view>

#include "Reflection/Reflection.h"
#include "String/FaroString.h"

namespace Faro
{
    // En el orden de Renderer::EColorVisionDeficiency.
    FARO_ENUM(EColorBlindMode, uint8, None, Protanopia, Deuteranopia, Tritanopia);
    FARO_ENUM(ESubtitleBackground, uint8, Solid, Translucent, None);
    FARO_ENUM(ECameraMotion, uint8, FollowSystem, Reduced, Full);
    // En el orden de AccessibilityKit::ENarratorMode, que Engine no conoce.
    FARO_ENUM(EMenuNarrator, uint8, Automatic, Always, Off);

    struct FGameAccessibilitySettings
    {
        FARO_STRUCT(FGameAccessibilitySettings)

        FARO_PROPERTY("General", int32, Version) = 1;

        // Diálogos y sonidos por separado: quien oye pero no entiende bien el idioma no quiere leer cada pitido.
        FARO_PROPERTY("Subtítulos", bool, bSubtitles) = true;
        FARO_PROPERTY("Subtítulos", bool, bSoundSubtitles) = false;
        FARO_PROPERTY("Subtítulos", float, SubtitleScale, .Range(1.0, 2.5)) = 1.0f;
        FARO_PROPERTY("Subtítulos", ESubtitleBackground, SubtitleBackground) = ESubtitleBackground::Solid;
        FARO_PROPERTY("Subtítulos", bool, bSubtitleSpeaker) = true;
        FARO_PROPERTY("Subtítulos", bool, bSubtitleDirection) = true;

        FARO_PROPERTY("Visión", float, InterfaceScale, .Range(1.0, 2.0)) = 1.0f;
        FARO_PROPERTY("Visión", EColorBlindMode, ColorBlindMode) = EColorBlindMode::None;
        FARO_PROPERTY("Visión", float, FocusThickness, .Range(3.0, 8.0)) = 4.0f;
        FARO_PROPERTY("Visión", int32, FocusColor, .Range(0, 3)) = 0;

        FARO_PROPERTY("Juego", float, GameSpeed, .Range(0.3, 1.0)) = 1.0f;
        FARO_PROPERTY("Juego", float, AimAssist, .Range(0.0, 1.0)) = 0.0f; // 0 = sin ayuda
        FARO_PROPERTY("Juego", ECameraMotion, CameraMotion) = ECameraMotion::FollowSystem;
        FARO_PROPERTY("Juego", bool, bMouseLook) = true;

        FARO_PROPERTY("Narrador", EMenuNarrator, NarratorMode) = EMenuNarrator::Automatic;
        FARO_PROPERTY("Narrador", int32, NarratorRate, .Range(0, 100)) = 50;
        FARO_PROPERTY("Narrador", int32, NarratorVolume, .Range(10, 100)) = 100;

        // Devuelve al margen permitido lo que venga de un archivo editado a mano.
        void Sanitize();
        [[nodiscard]] bool ShouldReduceCameraMotion(bool bSystemReduceMotion) const noexcept;
    };

    inline constexpr std::string_view GameAccessibilityPath = "/Saved/Config/GameAccessibility.json";

    bool SaveGameAccessibility(const FGameAccessibilitySettings& Settings, std::string_view VirtualPath = GameAccessibilityPath);
    // Falso si no hay archivo o está dañado; Out queda entonces con los valores de serie. OutError, solo si está dañado.
    bool LoadGameAccessibility(FGameAccessibilitySettings& Out, FString& OutError, std::string_view VirtualPath = GameAccessibilityPath);

    // --- Ayuda de puntería ----------------------------------------------------------------------
    // Cuánto girar la vista este fotograma, en grados, para acercarla al objetivo. Solo tira de lo que ya está
    // cerca de donde se mira (AimAssistCone a cada lado): ayuda a acertar, no elige por el jugador. Nunca se pasa.
    inline constexpr float AimAssistCone = 35.0f;
    [[nodiscard]] float ComputeAimAssist(float ViewYaw, float TargetYaw, float Strength, float DeltaSeconds) noexcept;
}
