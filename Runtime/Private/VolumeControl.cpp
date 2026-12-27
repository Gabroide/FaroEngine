// VolumeControl.cpp — ver VolumeControl.h.
#include "VolumeControl.h"

#include <windows.h>

#include <algorithm>

#include "AudioEngine.h"
#include "Log.h"
#include "Window.h"

FARO_DEFINE_LOG_CATEGORY(LogVolume, Log);

namespace Faro
{
    using namespace Audio;

    namespace
    {
        constexpr double SaveDelaySeconds = 1.0;
    }

    void FVolumeControl::Initialize(FWindow& Window, std::function<void(const FString& Message)> InAnnounce)
    {
        Announce = std::move(InAnnounce);
        LoadMixSettings(FVirtualFileSystem::Get(), Mix); // sin archivo, los valores de serie
        FAudioEngine::Get().SetMix(Mix);
        Window.AddSystemMenuCommand(FARO_TEXT("Runtime", "MenuVolumenGrupo", "Elegir el &grupo de volumen\tF9").ToString(), [this] { Select(1); });
        Window.AddSystemMenuCommand(FARO_TEXT("Runtime", "MenuVolumenSubir", "Su&bir el volumen\t+").ToString(), [this] { Change(VolumeStepPercent); });
        Window.AddSystemMenuCommand(FARO_TEXT("Runtime", "MenuVolumenBajar", "Ba&jar el volumen\t-").ToString(), [this] { Change(-VolumeStepPercent); });
        Window.AddSystemMenuCommand(FARO_TEXT("Runtime", "MenuVolumenSilencio", "&Quitar o poner el silencio\tCtrl+F9").ToString(),
                                    [this] { ToggleMute(); });
    }

    bool FVolumeControl::HandleKey(uintptr_t Key)
    {
        switch (Key)
        {
        case VK_F9:
            if (GetKeyState(VK_CONTROL) < 0)
            {
                ToggleMute();
            }
            else
            {
                Select(GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
            }
            return true;
        case VK_ADD:
        case VK_OEM_PLUS: Change(VolumeStepPercent); return true;
        case VK_SUBTRACT:
        case VK_OEM_MINUS: Change(-VolumeStepPercent); return true;
        default: return false;
        }
    }

    void FVolumeControl::Tick(double DeltaSeconds)
    {
        if (SaveIn > 0.0 && (SaveIn -= DeltaSeconds) <= 0.0)
        {
            Save();
        }
    }

    void FVolumeControl::Shutdown()
    {
        if (SaveIn > 0.0)
        {
            Save();
        }
    }

    void FVolumeControl::Select(int32 Delta)
    {
        constexpr int32 Count = AudioGroupCount + 1;
        Selected = (Selected + Delta + Count) % Count;
        Announce(Describe());
    }

    void FVolumeControl::Change(int32 Delta)
    {
        int32& Volume = Selected == 0 ? Mix.MasterVolume : Mix.Volume(AudioGroups[Selected - 1]);
        Volume = std::clamp(Volume + Delta, 0, 100);
        Apply();
    }

    void FVolumeControl::ToggleMute()
    {
        bool& bMuted = Selected == 0 ? Mix.bMasterMuted : Mix.Muted(AudioGroups[Selected - 1]);
        bMuted = !bMuted;
        Apply();
    }

    void FVolumeControl::Apply()
    {
        FAudioEngine& Engine = FAudioEngine::Get();
        Engine.SetMix(Mix);
        Engine.PlayTone({.FrequencyHz = 523.25f, .DurationSeconds = 0.12f, .Gain = 0.4f}, Selected == 0 ? EAudioGroup::Interface : AudioGroups[Selected - 1]);
        SaveIn = SaveDelaySeconds;
        Announce(Describe());
    }

    // El valor no se anuncia: ya lo dice el control del menú. Sí por qué no se oiría nada.
    void FVolumeControl::OnChangedFromMenu(int32 Group)
    {
        FAudioEngine& Engine = FAudioEngine::Get();
        Engine.SetMix(Mix);
        if (Group >= 0)
        {
            Engine.PlayTone({.FrequencyHz = 523.25f, .DurationSeconds = 0.12f, .Gain = 0.4f}, Group == 0 ? EAudioGroup::Interface : AudioGroups[Group - 1]);
            Selected = Group;
            if (Group > 0 && Mix.GetMasterGain() <= 0.0f)
            {
                Announce(FARO_TEXT("Runtime", "VolumenGeneralCallado", "El volumen general está en silencio.").ToString());
            }
        }
        SaveIn = SaveDelaySeconds;
    }

    void FVolumeControl::Save()
    {
        SaveIn = 0.0;
        if (!SaveMixSettings(FVirtualFileSystem::Get(), Mix))
        {
            FARO_LOG(LogVolume, Warning, "No se pudieron guardar los volúmenes en {}.", MixSettingsPath);
            Announce(FARO_TEXT("Runtime", "VolumenNoGuardado", "Los volúmenes no se han podido guardar en el disco.").ToString());
        }
    }

    FString FVolumeControl::Describe() const
    {
        if (Selected == 0)
        {
            return DescribeVolume(FARO_TEXT("Runtime", "VolumenGeneral", "Volumen general"), Mix.MasterVolume, Mix.bMasterMuted);
        }
        const EAudioGroup Group = AudioGroups[Selected - 1];
        const FString Text = DescribeVolume(GetAudioGroupDisplayName(Group), Mix.Volume(Group), Mix.Muted(Group));
        // Sin esto, «Música: 70 por ciento» no explicaría por qué no se oye.
        return Mix.GetMasterGain() > 0.0f
                   ? Text
                   : FString::Printf("{} {}", Text, FARO_TEXT("Runtime", "VolumenGeneralCallado", "El volumen general está en silencio.").ToString());
    }
}
