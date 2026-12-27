// EditorAudio.cpp — escuchar sonidos, editar cues y ajustar volúmenes desde la ventana principal (etapa 10).
#include "EditorMainWindow.h"

#include <windows.h>

#include <algorithm>
#include <functional>
#include <utility>

#include "Assets/AssetPayloads.h"
#include "Assets/SoundLibrary.h"
#include "Components/AnimationComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "AudioEngine.h"
#include "Content/ContentModel.h"
#include "Dialogs/AssetPickerDialog.h"
#include "Dialogs/SoundCueDialog.h"
#include "Dialogs/VolumeDialog.h"
#include "FileSystem/VirtualFileSystem.h"
#include "PlatformTime.h"
#include "Sound/SoundPump.h"

namespace Faro::Editor
{
    using namespace Faro::Audio;

    namespace
    {
        constexpr UINT PumpMs = 15;
        UINT_PTR PumpTimer = 0;
        double LastPump = 0.0;

        constexpr UINT_PTR LaterNoticeTimer = 0xFA10;
        std::function<void()> LaterNotice;

        // Lo que se está escuchando. Uno a la vez: el siguiente corta al anterior.
        FSoundHandle Preview;
        FString PreviewKey;
        FSoundCueState PreviewState;

        [[nodiscard]] FString GetSilenceNote(EAudioGroup Group)
        {
            const FAudioEngine& Engine = FAudioEngine::Get();
            if (!Engine.IsAvailable())
            {
                return FARO_TEXT("Editor", "SonidoSinSalida", "No se oye: Windows no tiene ninguna salida de sonido en marcha.").ToString();
            }
            if (Engine.GetMix().GetMasterGain() * Engine.GetMix().GetGroupGain(Group) <= 0.0f)
            {
                return FormatText(FARO_TEXT("Editor", "SonidoEnSilencio", "No se oye: el volumen general o el del grupo {} está en silencio. Se cambia en Editar, Volumen."),
                                  GetAudioGroupDisplayName(Group));
            }
            return FString();
        }
    }

    void PumpAudio()
    {
        FAudioEngine& Engine = FAudioEngine::Get();
        const double Now = FPlatformTime::Seconds();
        // Parado, el reloj no contaba: el primer sonido empieza desde el principio.
        const double Delta = PumpTimer != 0 ? std::min(Now - LastPump, 0.25) : 0.0;
        LastPump = Now;
        Engine.Update(static_cast<float>(Delta));
        if (Engine.HasSounds() && PumpTimer == 0)
        {
            PumpTimer = SetTimer(nullptr, 0, PumpMs, [](HWND, UINT, UINT_PTR, DWORD) { PumpAudio(); });
        }
        else if (!Engine.HasSounds() && PumpTimer != 0)
        {
            KillTimer(nullptr, PumpTimer);
            PumpTimer = 0;
        }
    }

    void FEditorMainWindow::StartAudio()
    {
        FSoundLibrary::Get().SetSource(
            [this](std::string_view Path)
            {
                const FAssetInfo* const Info = Assets.FindByReference(Path);
                return Info != nullptr ? Info->Header.Id : FGuid();
            },
            [this](const FGuid& Id, FAsset& Out, FString& OutError) { return Assets.Load(Id, Out, OutError); });
        Context.OnAssetsChanged.Add([] { FSoundLibrary::Get().Invalidate(); });
        // Las máquinas de estados (13B) salen del mismo registro.
        UAnimationComponent::SetLoader(
            [this](const FString& Path, FString& OutError)
            {
                const FAssetInfo* const Info = Assets.FindByReference(Path.View());
                return LoadAnimStateMachine(Info != nullptr ? Info->Header.Id : FGuid(),
                                            [this](const FGuid& Id, FAsset& Out, FString& Error) { return Assets.Load(Id, Out, Error); }, OutError);
            });
        // Y los efectos de partículas (13C).
        UParticleSystemComponent::SetLoader(
            [this](const FString& Path, FString& OutError)
            {
                const FAssetInfo* const Info = Assets.FindByReference(Path.View());
                return LoadParticleSystem(Info != nullptr ? Info->Header.Id : FGuid(),
                                          [this](const FGuid& Id, FAsset& Out, FString& Error) { return Assets.Load(Id, Out, Error); }, OutError);
            });
        // Y las cinemáticas (13D).
        USequenceComponent::SetLoader(
            [this](const FString& Path, FString& OutError)
            {
                const FAssetInfo* const Info = Assets.FindByReference(Path.View());
                return LoadLevelSequence(Info != nullptr ? Info->Header.Id : FGuid(),
                                         [this](const FGuid& Id, FAsset& Out, FString& Error) { return Assets.Load(Id, Out, Error); }, OutError);
            });
        FAudioMixSettings Mix;
        LoadMixSettings(FVirtualFileSystem::Get(), Mix); // sin archivo, los valores de serie
        FAudioEngine::Get().SetMix(Mix);

        Context.PreviewSound = [this](const FGuid& Id) { PreviewSound(Id); };
        Context.TogglePreview = [this](const FString& Key, const FString& What, FSoundPlayback Playback, const FPlayParams& Params)
        { return TogglePreview(Key, What, std::move(Playback), Params); };
        Context.DescribeSound = [this](const FGuid& Id) { return DescribeSoundAsset(Id); };
        Context.EditSoundCue = [this](const FGuid& Id) { EditSoundCue(Id); };
    }

    FString FEditorMainWindow::GetSoundName(const FGuid& Id) const
    {
        const FAssetInfo* const Info = Assets.Find(Id);
        return Info != nullptr ? Info->GetName() : FString();
    }

    // Devuelve lo que hay que decir. Al empezar, solo lo imprescindible: la voz taparía el sonido.
    FString FEditorMainWindow::TogglePreview(const FString& Key, const FString& What, FSoundPlayback Playback, const FPlayParams& Params)
    {
        FAudioEngine& Engine = FAudioEngine::Get();
        const bool bSame = Engine.IsPlaying(Preview) && PreviewKey == Key;
        Engine.Stop(Preview);
        Preview = {};
        if (bSame)
        {
            PumpAudio();
            return FARO_TEXT("Editor", "SonidoParado", "Parado.").ToString();
        }
        Preview = Engine.Play(std::move(Playback.Segments), Params);
        PreviewKey = Key;
        PumpAudio();
        SetStatus(FormatText(FARO_TEXT("Editor", "SonidoSonando", "Suena {}."), What), false);
        return GetSilenceNote(Params.Group);
    }

    void FEditorMainWindow::PreviewSound(const FGuid& Id)
    {
        FSoundPlayback Playback;
        FString Error;
        const bool bReady = FSoundLibrary::Get().MakePlayback(Id, PreviewState, Playback, Error);
        const FString Text = bReady ? TogglePreview(Id.ToString(), GetSoundName(Id), std::move(Playback), {.Priority = 100})
                                    : FormatText(FARO_TEXT("Editor", "SonidoFallo", "No se puede escuchar {}: {}"), GetSoundName(Id), Error);
        if (!Text.IsEmpty())
        {
            Notify({.Text = Text,
                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                    .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                    .Cue = bReady ? AccessibilityKit::EAnnounceCue::None : AccessibilityKit::EAnnounceCue::Error,
                    .ActivityId = "Faro.Sonido"});
        }
    }

    FString FEditorMainWindow::DescribeSoundAsset(const FGuid& Id) const
    {
        FAsset Asset;
        FString Error;
        FString Text;
        bool bRead = Assets.Load(Id, Asset, Error);
        if (bRead && Asset.Header.Type == EAssetType::SoundCue)
        {
            FSoundCue Cue;
            bRead = ReadSoundCuePayload(Asset.Payload, Cue, Error);
            Text = DescribeCue(Cue, [this](const FGuid& Sound) { return GetSoundName(Sound); });
        }
        else if (bRead)
        {
            FSoundData Sound;
            bRead = ReadSoundPayload(Asset.Payload, Sound, Error);
            Text = DescribeSound(Sound);
        }
        return bRead ? FString::Printf("{}. {}", GetSoundName(Id), Text)
                     : FormatText(FARO_TEXT("Editor", "SonidoNoLeido", "No se puede leer {}: {}"), GetSoundName(Id), Error);
    }

    void FEditorMainWindow::EditSoundCue(const FGuid& Id)
    {
        const HWND Previous = GetFocus();
        FAsset Asset;
        FSoundCue Cue;
        FString Error;
        const FString Name = GetSoundName(Id);
        const auto Fail = [&](const FText& Format)
        {
            NotifyWhenReady({.Text = FormatText(Format, Name, Error),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .Cue = AccessibilityKit::EAnnounceCue::Error,
                             .ActivityId = "Faro.Sonido"});
        };
        if (!Assets.Load(Id, Asset, Error) || !ReadSoundCuePayload(Asset.Payload, Cue, Error))
        {
            Fail(FARO_TEXT("Editor", "CueNoLeido", "No se puede abrir {}: {}"));
            return;
        }
        FSoundCueDialogDesc Desc;
        Desc.Name = Name;
        Desc.GetSoundName = [this](const FGuid& Sound) { return GetSoundName(Sound); };
        Desc.PickSound = [this](HWND Owner) -> std::optional<FGuid>
        {
            FString Path;
            if (!RunAssetPickerDialog(Owner, FARO_TEXT("Editor", "CueElegirSonido", "Sonido para el cue").ToString(), "fasset", Path, Font, Context.DpiScale,
                                      false, MakeAssetTypeFilter(&Assets, "Sound")))
            {
                return std::nullopt;
            }
            const FAssetInfo* const Info = Assets.FindByReference(Path.View());
            return Info != nullptr ? std::optional(Info->Header.Id) : std::nullopt;
        };
        Desc.Listen = [this, &Name](const FSoundCue& Edited)
        {
            FSoundPlayback Playback;
            FString Problem;
            return FSoundLibrary::Get().MakePlayback(Edited, PreviewState, Playback, Problem)
                       ? TogglePreview("cue", Name, std::move(Playback), {.Priority = 100})
                       : Problem;
        };
        const bool bChanged = RunSoundCueDialog(Hwnd, Desc, Cue, Font);
        if (PreviewKey == "cue")
        {
            FAudioEngine::Get().Stop(Preview);
        }
        if (Previous != nullptr && IsWindow(Previous))
        {
            SetFocus(Previous);
        }
        const FAssetInfo* const Info = Assets.Find(Id);
        if (!bChanged || Info == nullptr)
        {
            return;
        }
        Asset.Payload = WriteSoundCuePayload(Cue);
        Asset.Header.Dependencies.clear();
        for (const FGuid& Sound : Cue.GetSounds())
        {
            const FAssetInfo* const Used = Assets.Find(Sound);
            Asset.Header.Dependencies.push_back({Sound, Used != nullptr ? Used->Path : FString()});
        }
        if (!Assets.Save(FString(Info->Path), Asset, Error))
        {
            Fail(FARO_TEXT("Editor", "CueNoGuardado", "No se ha podido guardar {}: {}"));
            return;
        }
        Context.OnAssetsChanged.Broadcast();
        NotifyWhenReady({.Text = FormatText(FARO_TEXT("Editor", "CueGuardado", "Guardado {}."), Name),
                         .Cue = AccessibilityKit::EAnnounceCue::Success,
                         .ActivityId = "Faro.Sonido"});
    }

    void FEditorMainWindow::OpenVolume(HWND Owner)
    {
        const HWND Previous = GetFocus();
        FAudioEngine& Engine = FAudioEngine::Get();
        FAudioMixSettings Mix = Engine.GetMix();
        const bool bAccepted = RunVolumeDialog(
            Owner, Mix, [&Engine](const FAudioMixSettings& Chosen) { Engine.SetMix(Chosen); },
            [&Engine](EAudioGroup Group)
            {
                Engine.PlayTone({.FrequencyHz = 523.25f, .DurationSeconds = 0.18f, .Gain = 0.5f}, Group);
                PumpAudio();
            },
            Font);
        if (Previous != nullptr && IsWindow(Previous))
        {
            SetFocus(Previous);
        }
        if (!bAccepted)
        {
            return;
        }
        Engine.SetMix(Mix);
        const bool bSaved = SaveMixSettings(FVirtualFileSystem::Get(), Mix);
        const AccessibilityKit::FAnnounceRequest Request{.Text = (bSaved ? FARO_TEXT("Editor", "VolumenGuardado", "Volúmenes guardados.")
                                         : FARO_TEXT("Editor", "VolumenNoGuardado", "Los volúmenes se usan ahora, pero no se han podido guardar en el disco."))
                                     .ToString(),
                         .Importance = bSaved ? AccessibilityKit::EAnnounceImportance::Normal : AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = bSaved ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Error,
                         .ActivityId = "Faro.Sonido"};
        if (Owner == Hwnd)
        {
            NotifyWhenReady(Request);
            return;
        }
        // Abierto desde Preferencias: la cola de la ventana principal esperaría a que se cerrara.
        LaterNotice = [this, Request] { Notify(Request); };
        SetTimer(Hwnd, LaterNoticeTimer, 350,
                 [](HWND Handle, UINT, UINT_PTR Id, DWORD)
                 {
                     KillTimer(Handle, Id);
                     if (const auto Notice = std::exchange(LaterNotice, nullptr))
                     {
                         Notice();
                     }
                 });
    }
}
