// AudioMixer.cpp — ver AudioMixer.h.
#include "AudioMixer.h"

#include <algorithm>

#include "Serialization/Serialization.h"

namespace Faro::Audio
{
    FARO_IMPLEMENT_STRUCT(FAudioMixSettings);

    FText GetAudioGroupDisplayName(EAudioGroup Group)
    {
        switch (Group)
        {
        case EAudioGroup::Music: return FARO_TEXT("Audio", "Grupo.Music", "Música");
        case EAudioGroup::Voice: return FARO_TEXT("Audio", "Grupo.Voice", "Voz");
        case EAudioGroup::Interface: return FARO_TEXT("Audio", "Grupo.Interface", "Interfaz");
        case EAudioGroup::Accessibility: return FARO_TEXT("Audio", "Grupo.Accessibility", "Accesibilidad");
        case EAudioGroup::Effects:
        default: return FARO_TEXT("Audio", "Grupo.Effects", "Efectos");
        }
    }

    int32& FAudioMixSettings::Volume(EAudioGroup Group) noexcept
    {
        switch (Group)
        {
        case EAudioGroup::Music: return MusicVolume;
        case EAudioGroup::Voice: return VoiceVolume;
        case EAudioGroup::Interface: return InterfaceVolume;
        case EAudioGroup::Accessibility: return AccessibilityVolume;
        case EAudioGroup::Effects:
        default: return EffectsVolume;
        }
    }

    bool& FAudioMixSettings::Muted(EAudioGroup Group) noexcept
    {
        switch (Group)
        {
        case EAudioGroup::Music: return bMusicMuted;
        case EAudioGroup::Voice: return bVoiceMuted;
        case EAudioGroup::Interface: return bInterfaceMuted;
        case EAudioGroup::Accessibility: return bAccessibilityMuted;
        case EAudioGroup::Effects:
        default: return bEffectsMuted;
        }
    }

    bool FAudioMixSettings::Sanitize() noexcept
    {
        bool bChanged = false;
        const auto Fix = [&bChanged](int32& Value)
        {
            const int32 Fixed = std::clamp(Value, 0, 100);
            bChanged |= Fixed != Value;
            Value = Fixed;
        };
        Fix(MasterVolume);
        for (const EAudioGroup Group : AudioGroups)
        {
            Fix(Volume(Group));
        }
        return bChanged;
    }

    float VolumeToGain(int32 Percent) noexcept
    {
        const float Value = static_cast<float>(std::clamp(Percent, 0, 100)) / 100.0f;
        return Value * Value;
    }

    float FAudioMixSettings::GetMasterGain() const noexcept
    {
        return bMasterMuted ? 0.0f : VolumeToGain(MasterVolume);
    }

    float FAudioMixSettings::GetGroupGain(EAudioGroup Group) const noexcept
    {
        return Muted(Group) ? 0.0f : VolumeToGain(Volume(Group));
    }

    FString DescribeVolume(const FText& Name, int32 Percent, bool bMuted)
    {
        return bMuted ? FormatText(FARO_TEXT("Audio", "VolumenSilenciado", "{}: silenciado, {} por ciento."), Name.ToString(), Percent)
                      : FormatText(FARO_TEXT("Audio", "Volumen", "{}: {} por ciento."), Name.ToString(), Percent);
    }

    bool LoadMixSettings(const FVirtualFileSystem& FileSystem, FAudioMixSettings& Out, std::string_view Path)
    {
        Out = FAudioMixSettings();
        FString Text;
        FAudioMixSettings Loaded;
        if (!FileSystem.Exists(Path) || !FileSystem.ReadTextFile(Path, Text) || !FJsonSerializer::FromString(Text.View(), Loaded))
        {
            return false;
        }
        Loaded.Sanitize();
        Out = Loaded;
        return true;
    }

    bool SaveMixSettings(const FVirtualFileSystem& FileSystem, const FAudioMixSettings& Settings, std::string_view Path)
    {
        return FileSystem.WriteTextFile(Path, FJsonSerializer::ToString(Settings).View());
    }
}
