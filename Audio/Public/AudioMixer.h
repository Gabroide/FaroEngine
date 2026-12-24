// AudioMixer.h — grupos de sonido y sus volúmenes.
//
// Cada sonido pertenece a un grupo, y cada grupo tiene su volumen y su botón de silencio. No es un
// lujo: quien usa lector de pantalla baja la música para oír la voz, y quien juega de oído necesita
// las balizas por encima de todo lo demás. Por eso Accesibilidad es un grupo propio.
//
// El editor y el juego comparten estos ajustes (Saved/Config/Audio.json).
#pragma once

#include <string_view>

#include "CoreTypes.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Reflection/Reflection.h"
#include "String/Text.h"

namespace Faro::Audio
{
    FARO_ENUM(EAudioGroup, uint8, Music, Effects, Voice, Interface, Accessibility);
    inline constexpr int32 AudioGroupCount = 5;
    inline constexpr EAudioGroup AudioGroups[] = {EAudioGroup::Music, EAudioGroup::Effects, EAudioGroup::Voice, EAudioGroup::Interface,
                                                  EAudioGroup::Accessibility};

    [[nodiscard]] FText GetAudioGroupDisplayName(EAudioGroup Group);

    inline constexpr int32 VolumeStepPercent = 5;

    struct FAudioMixSettings
    {
        FARO_STRUCT(FAudioMixSettings)
        FARO_PROPERTY("Volumen", int32, Version) = 1;
        // En tanto por ciento, de 0 a 100.
        FARO_PROPERTY("Volumen", int32, MasterVolume) = 100;
        FARO_PROPERTY("Volumen", bool, bMasterMuted) = false;
        FARO_PROPERTY("Volumen", int32, MusicVolume) = 70;
        FARO_PROPERTY("Volumen", bool, bMusicMuted) = false;
        FARO_PROPERTY("Volumen", int32, EffectsVolume) = 100;
        FARO_PROPERTY("Volumen", bool, bEffectsMuted) = false;
        FARO_PROPERTY("Volumen", int32, VoiceVolume) = 100;
        FARO_PROPERTY("Volumen", bool, bVoiceMuted) = false;
        FARO_PROPERTY("Volumen", int32, InterfaceVolume) = 100;
        FARO_PROPERTY("Volumen", bool, bInterfaceMuted) = false;
        FARO_PROPERTY("Volumen", int32, AccessibilityVolume) = 100;
        FARO_PROPERTY("Volumen", bool, bAccessibilityMuted) = false;

        [[nodiscard]] int32& Volume(EAudioGroup Group) noexcept;
        [[nodiscard]] bool& Muted(EAudioGroup Group) noexcept;
        [[nodiscard]] int32 Volume(EAudioGroup Group) const noexcept { return const_cast<FAudioMixSettings*>(this)->Volume(Group); }
        [[nodiscard]] bool Muted(EAudioGroup Group) const noexcept { return const_cast<FAudioMixSettings*>(this)->Muted(Group); }

        // Deja los volúmenes entre 0 y 100. true si ha tenido que corregir algo.
        bool Sanitize() noexcept;
        // Ganancia de 0 a 1, sin incluir la general en la de los grupos.
        [[nodiscard]] float GetMasterGain() const noexcept;
        [[nodiscard]] float GetGroupGain(EAudioGroup Group) const noexcept;
    };

    // El oído es logarítmico: con una ganancia igual al porcentaje, casi todo el recorrido del mando
    // sonaría igual y el cambio se notaría solo al final. Se eleva al cuadrado, que es lo habitual.
    [[nodiscard]] float VolumeToGain(int32 Percent) noexcept;

    // "Música: 70 por ciento." o "Música: silenciado, 70 por ciento."
    [[nodiscard]] FString DescribeVolume(const FText& Name, int32 Percent, bool bMuted);

    inline constexpr std::string_view MixSettingsPath = "/Saved/Config/Audio.json";
    // Si no existe o está dañado, deja los valores de serie y devuelve false.
    bool LoadMixSettings(const FVirtualFileSystem& FileSystem, FAudioMixSettings& Out, std::string_view Path = MixSettingsPath);
    bool SaveMixSettings(const FVirtualFileSystem& FileSystem, const FAudioMixSettings& Settings, std::string_view Path = MixSettingsPath);
}
