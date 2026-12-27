// LevelSequence.cpp — ver LevelSequence.h.
#include "Cinematics/LevelSequence.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "GameFramework/World.h"
#include "Serialization/JsonSerializer.h"

namespace Faro
{
    FARO_IMPLEMENT_ENUM(ESequenceTrackType);
    FARO_IMPLEMENT_ENUM(ESequenceEasing);
    FARO_IMPLEMENT_STRUCT(FSequenceKey);
    FARO_IMPLEMENT_STRUCT(FSequenceTrack);

    namespace
    {
        constexpr int32 PayloadVersion = 1;
        // WCAG 2.3.1: nada debe parpadear más de tres veces por segundo. Un corte cambia toda la pantalla.
        constexpr int32 MaxCutsPerSecond = 3;

        void Limit(float& Value, float Min, float Max, float Fallback) { Value = std::isfinite(Value) ? FMath::Clamp(Value, Min, Max) : Fallback; }

        // La última clave con fotograma <= Frame. INDEX_NONE si todas son posteriores.
        int32 FindKeyBefore(const FSequenceTrack& Track, float Frame) noexcept
        {
            const auto After = std::ranges::upper_bound(Track.Keys, Frame, {}, [](const FSequenceKey& Key) { return static_cast<float>(Key.Frame); });
            return static_cast<int32>(After - Track.Keys.begin()) - 1;
        }

        float GetAlpha(const FSequenceKey& From, const FSequenceKey& To, float Frame, bool bStepped) noexcept
        {
            if (bStepped || From.Easing == ESequenceEasing::Hold || To.Frame <= From.Frame)
            {
                return 0.0f;
            }
            const float Alpha = FMath::Clamp((Frame - static_cast<float>(From.Frame)) / static_cast<float>(To.Frame - From.Frame), 0.0f, 1.0f);
            return From.Easing == ESequenceEasing::Smooth ? Alpha * Alpha * (3.0f - 2.0f * Alpha) : Alpha;
        }

        FString NameActor(const FString& Actor, const FSequenceActorNamer& Namer) { return Namer ? Namer(Actor) : Actor; }
        int32 Round(float Value) { return static_cast<int32>(std::lround(Value)); }
    }

    // --- Datos ------------------------------------------------------------------------------------

    const FSequenceTrack* FLevelSequence::FindTrack(int32 Id) const noexcept
    {
        const auto Found = std::ranges::find(Tracks, Id, &FSequenceTrack::Id);
        return Found != Tracks.end() ? &*Found : nullptr;
    }
    FSequenceTrack* FLevelSequence::FindTrack(int32 Id) noexcept { return const_cast<FSequenceTrack*>(std::as_const(*this).FindTrack(Id)); }

    void FLevelSequence::Sanitize()
    {
        Duration = FMath::Clamp(Duration, 1, MaxSequenceFrames);
        // Los identificadores repetidos o ausentes se cambian por otros: el editor distingue las claves por ellos.
        std::unordered_set<int32> Used;
        int32 Last = 0;
        const auto Claim = [&Used, &Last](int32& Id)
        {
            if (Id <= 0 || !Used.insert(Id).second)
            {
                while (!Used.insert(++Last).second)
                {
                }
                Id = Last;
            }
        };
        for (FSequenceTrack& Track : Tracks)
        {
            Claim(Track.Id);
            for (FSequenceKey& Key : Track.Keys)
            {
                Claim(Key.Id);
                Key.Frame = FMath::Clamp(Key.Frame, 0, Duration);
                Limit(Key.Volume, 0.0f, 1.0f, 1.0f);
                Limit(Key.FieldOfView, 0.0f, 170.0f, 0.0f);
                Key.FieldOfView = Key.FieldOfView > 0.0f ? FMath::Max(Key.FieldOfView, 5.0f) : 0.0f;
                for (float* const Value : {&Key.Location.X, &Key.Location.Y, &Key.Location.Z, &Key.Rotation.Pitch, &Key.Rotation.Yaw, &Key.Rotation.Roll})
                {
                    Limit(*Value, -1.0e7f, 1.0e7f, 0.0f);
                }
                for (float* const Value : {&Key.Scale.X, &Key.Scale.Y, &Key.Scale.Z})
                {
                    Limit(*Value, 0.01f, 1.0e5f, 1.0f);
                }
            }
            std::ranges::stable_sort(Track.Keys, {}, &FSequenceKey::Frame);
            const auto Repeated = std::ranges::unique(Track.Keys, {}, &FSequenceKey::Frame);
            Track.Keys.erase(Repeated.begin(), Repeated.end());
        }
    }

    // --- Disco ------------------------------------------------------------------------------------

    std::vector<uint8> WriteSequencePayload(const FLevelSequence& Sequence)
    {
        FJsonValue Json = FJsonValue::MakeObject();
        Json.Add("Version", FJsonValue::MakeNumber(PayloadVersion));
        Json.Add("Duration", FJsonValue::MakeNumber(Sequence.Duration));
        FJsonValue Tracks = FJsonValue::MakeArray();
        for (const FSequenceTrack& Track : Sequence.Tracks)
        {
            FJsonValue TrackJson = FJsonSerializer::StructToJson(FSequenceTrack::StaticStruct(), &Track, false);
            FJsonValue Keys = FJsonValue::MakeArray();
            for (const FSequenceKey& Key : Track.Keys)
            {
                Keys.Add(FJsonSerializer::StructToJson(FSequenceKey::StaticStruct(), &Key, false));
            }
            FJsonValue Entry = FJsonValue::MakeObject();
            Entry.Add("Track", std::move(TrackJson));
            Entry.Add("Keys", std::move(Keys));
            Tracks.Add(std::move(Entry));
        }
        Json.Add("Tracks", std::move(Tracks));
        const FString Result = Json.ToString(false);
        return {Result.View().begin(), Result.View().end()};
    }

    bool ReadSequencePayload(std::span<const uint8> Bytes, FLevelSequence& Out, FString& OutError)
    {
        FJsonValue Json;
        if (!FJsonValue::Parse(std::string_view(reinterpret_cast<const char*>(Bytes.data()), Bytes.size()), Json, &OutError))
        {
            return false;
        }
        const FJsonValue* const Version = Json.Find("Version");
        if (Version != nullptr && Version->AsNumber() > PayloadVersion)
        {
            OutError = FARO_TEXT("Cinematica", "VersionNueva", "La cinemática se guardó con una versión más nueva del motor.").ToString();
            return false;
        }
        const auto Damaged = [&OutError]
        {
            OutError = FARO_TEXT("Cinematica", "ArchivoDanado", "Los datos de la cinemática están dañados.").ToString();
            return false;
        };
        const FJsonValue* const Duration = Json.Find("Duration");
        const FJsonValue* const Tracks = Json.Find("Tracks");
        if (Duration == nullptr || Tracks == nullptr || !Tracks->IsArray() || Tracks->Num() > MaxSequenceTracks)
        {
            return Damaged();
        }
        FLevelSequence Result;
        Result.Duration = static_cast<int32>(FMath::Clamp(Duration->AsNumber(), 1.0, static_cast<double>(MaxSequenceFrames)));
        for (int32 Index = 0; Index < Tracks->Num(); ++Index)
        {
            const FJsonValue* const TrackJson = Tracks->GetChild(Index).Find("Track");
            const FJsonValue* const Keys = Tracks->GetChild(Index).Find("Keys");
            if (TrackJson == nullptr || Keys == nullptr || !Keys->IsArray() || Keys->Num() > MaxSequenceKeys)
            {
                return Damaged();
            }
            FSequenceTrack Track;
            if (!FJsonSerializer::JsonToStruct(*TrackJson, FSequenceTrack::StaticStruct(), &Track, &OutError))
            {
                return false;
            }
            for (int32 KeyIndex = 0; KeyIndex < Keys->Num(); ++KeyIndex)
            {
                FSequenceKey Key;
                if (!FJsonSerializer::JsonToStruct(Keys->GetChild(KeyIndex), FSequenceKey::StaticStruct(), &Key, &OutError))
                {
                    return false;
                }
                Track.Keys.push_back(std::move(Key));
            }
            Result.Tracks.push_back(std::move(Track));
        }
        Result.Sanitize();
        Out = std::move(Result);
        return true;
    }

    std::shared_ptr<const FLevelSequence> LoadLevelSequence(const FGuid& Id, const FAssetLoader& Loader, FString& OutError)
    {
        if (!Id.IsValid())
        {
            OutError = FARO_TEXT("Cinematica", "NoEsta", "No existe ese recurso.").ToString();
            return nullptr;
        }
        FAsset Asset;
        if (!Loader(Id, Asset, OutError))
        {
            return nullptr;
        }
        if (Asset.Header.Type != EAssetType::LevelSequence)
        {
            OutError = FARO_TEXT("Cinematica", "OtroTipo", "El recurso no es una cinemática.").ToString();
            return nullptr;
        }
        auto Sequence = std::make_shared<FLevelSequence>();
        return ReadSequencePayload(Asset.Payload, *Sequence, OutError) ? Sequence : nullptr;
    }

    // --- Cálculo ----------------------------------------------------------------------------------

    bool EvaluateSequenceTransform(const FSequenceTrack& Track, float Frame, FTransform& Out, bool bStepped)
    {
        if (Track.Keys.empty())
        {
            return false;
        }
        int32 Index = FMath::Max(FindKeyBefore(Track, Frame), 0);
        if (bStepped)
        {
            // Quien ha pedido menos movimiento no debe recibir a cambio un parpadeo: como mucho, un salto por segundo.
            int32 Shown = 0;
            for (int32 Next = 1; Next <= Index; ++Next)
            {
                if (Track.Keys[static_cast<size_t>(Next)].Frame - Track.Keys[static_cast<size_t>(Shown)].Frame >= SequenceFramesPerSecond)
                {
                    Shown = Next;
                }
            }
            Index = Shown;
        }
        const FSequenceKey& From = Track.Keys[static_cast<size_t>(Index)];
        const FSequenceKey& To = Track.Keys[std::min(static_cast<size_t>(Index) + 1, Track.Keys.size() - 1)];
        const float Alpha = GetAlpha(From, To, Frame, bStepped);
        // Por el camino corto: para una vuelta entera hacen falta claves intermedias.
        Out = FTransform(FQuat::Slerp(From.Rotation.Quaternion(), To.Rotation.Quaternion(), Alpha), FMath::Lerp(From.Location, To.Location, Alpha),
                         FMath::Lerp(From.Scale, To.Scale, Alpha));
        return true;
    }

    const FSequenceKey* FindSequenceShot(const FSequenceTrack& Track, float Frame) noexcept
    {
        const int32 Index = FindKeyBefore(Track, Frame);
        return Index >= 0 ? &Track.Keys[static_cast<size_t>(Index)] : nullptr;
    }

    float EvaluateSequenceFieldOfView(const FSequenceTrack& Track, float Frame, bool bStepped) noexcept
    {
        const int32 Index = FindKeyBefore(Track, Frame);
        if (Index < 0)
        {
            return 0.0f;
        }
        const FSequenceKey& From = Track.Keys[static_cast<size_t>(Index)];
        const size_t Next = static_cast<size_t>(Index) + 1;
        if (Next >= Track.Keys.size() || Track.Keys[Next].Camera != From.Camera || From.FieldOfView <= 0.0f || Track.Keys[Next].FieldOfView <= 0.0f)
        {
            return From.FieldOfView;
        }
        return FMath::Lerp(From.FieldOfView, Track.Keys[Next].FieldOfView, GetAlpha(From, Track.Keys[Next], Frame, bStepped));
    }

    std::span<const FSequenceKey> FindSequenceKeysBetween(const FSequenceTrack& Track, float From, float To) noexcept
    {
        const int32 First = FindKeyBefore(Track, From) + 1;
        const int32 Last = FindKeyBefore(Track, To);
        return Last >= First ? std::span(Track.Keys).subspan(static_cast<size_t>(First), static_cast<size_t>(Last - First + 1)) : std::span<const FSequenceKey>();
    }

    const FSequenceTrack* FindSequenceCameraTrack(const FLevelSequence& Sequence) noexcept
    {
        const auto Found = std::ranges::find_if(Sequence.Tracks, [](const FSequenceTrack& Track) { return Track.Type == ESequenceTrackType::Camera && Track.bEnabled; });
        return Found != Sequence.Tracks.end() ? &*Found : nullptr;
    }

    bool IsSequenceCamera(const FLevelSequence& Sequence, const FString& Actor) noexcept
    {
        const FSequenceTrack* const Track = FindSequenceCameraTrack(Sequence);
        return Track != nullptr && std::ranges::any_of(Track->Keys, [&Actor](const FSequenceKey& Key) { return !Key.Camera.IsEmpty() && Key.Camera == Actor; });
    }

    void ApplySequenceTransforms(const FLevelSequence& Sequence, const UWorld& World, float Frame, bool bReduceMotion)
    {
        for (const FSequenceTrack& Track : Sequence.Tracks)
        {
            FTransform Transform;
            if (Track.Type != ESequenceTrackType::Transform || !Track.bEnabled ||
                !EvaluateSequenceTransform(Track, Frame, Transform, bReduceMotion && IsSequenceCamera(Sequence, Track.Actor)))
            {
                continue;
            }
            if (AActor* const Actor = World.FindActor(FName(Track.Actor)))
            {
                Actor->SetActorTransform(Transform);
            }
        }
    }

    // --- Textos -----------------------------------------------------------------------------------

    FText GetSequenceTrackTypeName(ESequenceTrackType Type)
    {
        switch (Type)
        {
        case ESequenceTrackType::Transform: return FARO_TEXT("Cinematica", "TipoTransformacion", "Transformación");
        case ESequenceTrackType::Camera: return FARO_TEXT("Cinematica", "TipoCamara", "Cámara");
        case ESequenceTrackType::Audio: return FARO_TEXT("Cinematica", "TipoSonido", "Sonido");
        case ESequenceTrackType::Event: return FARO_TEXT("Cinematica", "TipoEvento", "Evento");
        }
        return FText::AsCultureInvariant("?");
    }

    FText GetSequenceEasingName(ESequenceEasing Easing)
    {
        switch (Easing)
        {
        case ESequenceEasing::Smooth: return FARO_TEXT("Cinematica", "PasoSuave", "suave");
        case ESequenceEasing::Linear: return FARO_TEXT("Cinematica", "PasoLineal", "a velocidad constante");
        case ESequenceEasing::Hold: return FARO_TEXT("Cinematica", "PasoGolpe", "de golpe");
        }
        return FText::AsCultureInvariant("?");
    }

    FString DescribeSequenceTime(int32 Frame)
    {
        const int32 Minutes = Frame / (SequenceFramesPerSecond * 60);
        const int32 Seconds = Frame / SequenceFramesPerSecond % 60;
        const int32 Rest = Frame % SequenceFramesPerSecond;
        const FString SecondsText = Seconds == 1 ? FARO_TEXT("Cinematica", "UnSegundo", "1 segundo").ToString()
                                                 : FormatText(FARO_TEXT("Cinematica", "Segundos", "{} segundos"), Seconds);
        const FString Time = Minutes == 0   ? SecondsText
                             : Minutes == 1 ? FormatText(FARO_TEXT("Cinematica", "UnMinutoY", "1 minuto, {}"), SecondsText)
                                            : FormatText(FARO_TEXT("Cinematica", "MinutosY", "{} minutos, {}"), Minutes, SecondsText);
        if (Rest == 0)
        {
            return Time;
        }
        return Rest == 1 ? FormatText(FARO_TEXT("Cinematica", "MasUnFotograma", "{} y 1 fotograma"), Time)
                         : FormatText(FARO_TEXT("Cinematica", "MasFotogramas", "{} y {} fotogramas"), Time, Rest);
    }

    FString FormatSequenceTime(int32 Frame)
    {
        return FString::Printf("{:02}:{:02}:{:02}", Frame / (SequenceFramesPerSecond * 60), Frame / SequenceFramesPerSecond % 60, Frame % SequenceFramesPerSecond);
    }

    FString DescribeSequenceTrack(const FSequenceTrack& Track, const FSequenceActorNamer& Namer)
    {
        const FText Type = GetSequenceTrackTypeName(Track.Type);
        FString Text = Track.Type == ESequenceTrackType::Camera ? Type.ToString()
                       : !Track.Actor.IsEmpty()                 ? FormatText(FARO_TEXT("Cinematica", "PistaDe", "{} de {}"), Type, NameActor(Track.Actor, Namer))
                       : Track.Type == ESequenceTrackType::Audio ? FormatText(FARO_TEXT("Cinematica", "PistaGeneral", "{} en todas partes"), Type)
                                                                 : FormatText(FARO_TEXT("Cinematica", "PistaSinActor", "{} sin actor"), Type);
        return Track.bEnabled ? Text : FormatText(FARO_TEXT("Cinematica", "PistaApagada", "{}, desactivada"), Text);
    }

    FString DescribeSequenceKey(const FSequenceTrack& Track, const FSequenceKey& Key, const FSequenceActorNamer& Namer)
    {
        switch (Track.Type)
        {
        case ESequenceTrackType::Transform:
        {
            FString Text = FormatText(FARO_TEXT("Cinematica", "ClavePosicion", "posición X {}, Y {}, Z {}"), Round(Key.Location.X), Round(Key.Location.Y), Round(Key.Location.Z));
            if (Round(Key.Rotation.Yaw) != 0)
            {
                Text = FormatText(FARO_TEXT("Cinematica", "ClaveGiro", "{}; giro {} grados"), Text, Round(Key.Rotation.Yaw));
            }
            if (Round(Key.Rotation.Pitch) != 0)
            {
                Text = FormatText(FARO_TEXT("Cinematica", "ClaveInclinacion", "{}; inclinación {} grados"), Text, Round(Key.Rotation.Pitch));
            }
            if (Round(Key.Rotation.Roll) != 0)
            {
                Text = FormatText(FARO_TEXT("Cinematica", "ClaveAlabeo", "{}; ladeo {} grados"), Text, Round(Key.Rotation.Roll));
            }
            if (Key.Scale != FVector3::One)
            {
                Text = FormatText(FARO_TEXT("Cinematica", "ClaveEscala", "{}; escala {:.2f}, {:.2f}, {:.2f}"), Text, Key.Scale.X, Key.Scale.Y, Key.Scale.Z);
            }
            return Track.Keys.empty() || Track.Keys.back().Id == Key.Id
                       ? Text
                       : FormatText(FARO_TEXT("Cinematica", "ClavePaso", "{}; hasta la siguiente, {}"), Text, GetSequenceEasingName(Key.Easing));
        }
        case ESequenceTrackType::Camera:
        {
            FString Text = Key.Camera.IsEmpty() ? FARO_TEXT("Cinematica", "ClaveCamaraJuego", "vuelve a la cámara del juego").ToString()
                                                : FormatText(FARO_TEXT("Cinematica", "ClaveCamara", "corte a {}"), NameActor(Key.Camera, Namer));
            if (Key.FieldOfView > 0.0f)
            {
                Text = FormatText(FARO_TEXT("Cinematica", "ClaveVision", "{}; campo de visión {} grados"), Text, Round(Key.FieldOfView));
            }
            return Key.Description.IsEmpty() ? Text : FormatText(FARO_TEXT("Cinematica", "ClaveDescripcion", "{}; se describe: {}"), Text, Key.Description);
        }
        case ESequenceTrackType::Audio:
        {
            if (Key.Sound.IsEmpty())
            {
                return FARO_TEXT("Cinematica", "ClaveSinSonido", "sin sonido elegido").ToString();
            }
            const FString Text = FormatText(FARO_TEXT("Cinematica", "ClaveSonido", "{}, volumen {} por ciento"), Key.Sound, Round(Key.Volume * 100.0f));
            return Key.Subtitle.IsEmpty() ? Text : FormatText(FARO_TEXT("Cinematica", "ClaveSubtitulo", "{}; subtítulo: {}"), Text, Key.Subtitle);
        }
        case ESequenceTrackType::Event:
            return Key.Event.IsEmpty() ? FARO_TEXT("Cinematica", "ClaveSinEvento", "sin evento elegido").ToString()
                                       : FormatText(FARO_TEXT("Cinematica", "ClaveEvento", "ejecuta {}"), Key.Event);
        }
        return FString();
    }

    TArray<FString> CheckSequence(const FLevelSequence& Sequence, const FSequenceActorTest& HasActor, const FSequenceActorNamer& Namer)
    {
        TArray<FString> Problems;
        if (Sequence.Tracks.empty())
        {
            Problems.push_back(FARO_TEXT("Cinematica", "ProbVacia", "La cinemática no tiene pistas: no hará nada.").ToString());
            return Problems;
        }
        const FSequenceTrack* const CameraTrack = FindSequenceCameraTrack(Sequence);
        for (const FSequenceTrack& Track : Sequence.Tracks)
        {
            if (!Track.bEnabled)
            {
                continue;
            }
            const FString Name = DescribeSequenceTrack(Track, Namer);
            const auto Add = [&Problems, &Name](const FText& Format) { Problems.push_back(FormatText(Format, Name)); };
            const auto AddAt = [&Problems, &Name](const FText& Format, const FSequenceKey& Key)
            { Problems.push_back(FormatText(Format, Name, DescribeSequenceTime(Key.Frame))); };
            if (Track.Keys.empty())
            {
                Add(FARO_TEXT("Cinematica", "ProbSinClaves", "{}: no tiene claves."));
            }
            if (Track.Type == ESequenceTrackType::Camera && &Track != CameraTrack)
            {
                Add(FARO_TEXT("Cinematica", "ProbDosCamaras", "{}: hay otra pista de cámara antes, y solo se usa la primera."));
            }
            if (Track.Actor.IsEmpty() && (Track.Type == ESequenceTrackType::Transform || Track.Type == ESequenceTrackType::Event))
            {
                Add(FARO_TEXT("Cinematica", "ProbSinActor", "{}: falta elegir el actor."));
            }
            else if (!Track.Actor.IsEmpty() && Track.Type != ESequenceTrackType::Camera && HasActor && !HasActor(Track.Actor, false))
            {
                Add(FARO_TEXT("Cinematica", "ProbActorNoEsta", "{}: el nivel abierto no tiene ese actor."));
            }
            if (Track.Type == ESequenceTrackType::Transform &&
                std::ranges::any_of(Sequence.Tracks, [&Track](const FSequenceTrack& Other)
                                    { return &Other < &Track && Other.bEnabled && Other.Type == Track.Type && !Track.Actor.IsEmpty() && Other.Actor == Track.Actor; }))
            {
                Add(FARO_TEXT("Cinematica", "ProbDosMueven", "{}: otra pista mueve al mismo actor, y manda la última."));
            }
            for (size_t Index = 0; Index < Track.Keys.size(); ++Index)
            {
                const FSequenceKey& Key = Track.Keys[Index];
                switch (Track.Type)
                {
                case ESequenceTrackType::Transform:
                {
                    // Una cámara que cambia de sitio de golpe parpadea igual que un corte.
                    bool bJumps = Index >= MaxCutsPerSecond && Key.Frame - Track.Keys[Index - MaxCutsPerSecond].Frame <= SequenceFramesPerSecond && IsSequenceCamera(Sequence, Track.Actor);
                    for (size_t Jump = 0; bJumps && Jump < MaxCutsPerSecond; ++Jump)
                    {
                        bJumps = Track.Keys[Index - Jump - 1].Easing == ESequenceEasing::Hold;
                    }
                    if (bJumps)
                    {
                        AddAt(FARO_TEXT("Cinematica", "ProbParpadeo",
                                        "{}, en {}: hay más de tres cortes en un segundo. Parpadea, y puede provocar una crisis a quien tenga epilepsia fotosensible."),
                              Key);
                    }
                    break;
                }
                case ESequenceTrackType::Camera:
                    if (!Key.Camera.IsEmpty() && HasActor && !HasActor(Key.Camera, true))
                    {
                        AddAt(FARO_TEXT("Cinematica", "ProbCamaraNoEsta", "{}, en {}: el nivel abierto no tiene ese actor o no lleva cámara."), Key);
                    }
                    if (!Key.Camera.IsEmpty() && Key.Description.IsEmpty() && (Index == 0 || Track.Keys[Index - 1].Camera != Key.Camera))
                    {
                        AddAt(FARO_TEXT("Cinematica", "ProbSinDescripcion", "{}, en {}: el corte no tiene descripción. Quien no ve la pantalla no sabrá qué enseña."), Key);
                    }
                    if (Index >= MaxCutsPerSecond && Key.Frame - Track.Keys[Index - MaxCutsPerSecond].Frame <= SequenceFramesPerSecond)
                    {
                        AddAt(FARO_TEXT("Cinematica", "ProbParpadeo",
                                        "{}, en {}: hay más de tres cortes en un segundo. Parpadea, y puede provocar una crisis a quien tenga epilepsia fotosensible."),
                              Key);
                    }
                    break;
                case ESequenceTrackType::Audio:
                    if (Key.Sound.IsEmpty())
                    {
                        AddAt(FARO_TEXT("Cinematica", "ProbSinSonido", "{}, en {}: falta elegir el sonido."), Key);
                    }
                    else if (Key.Subtitle.IsEmpty())
                    {
                        AddAt(FARO_TEXT("Cinematica", "ProbSinSubtitulo", "{}, en {}: el sonido no tiene subtítulo. Quien no oye no sabrá que suena."), Key);
                    }
                    break;
                case ESequenceTrackType::Event:
                    if (Key.Event.IsEmpty())
                    {
                        AddAt(FARO_TEXT("Cinematica", "ProbSinEvento", "{}, en {}: falta escribir el nombre del evento."), Key);
                    }
                    break;
                }
            }
        }
        return Problems;
    }
}
