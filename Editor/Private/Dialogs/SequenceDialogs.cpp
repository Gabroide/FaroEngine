// SequenceDialogs.cpp — ver SequenceDialogs.h.
#include "Dialogs/SequenceDialogs.h"

#include <cmath>

#include "Dialogs/FormDialog.h"

namespace Faro::Editor
{
    namespace
    {
        // Los diálogos hablan en segundos: es lo que se piensa. Se redondea al fotograma más cercano.
        constexpr float MaxSeconds = static_cast<float>(MaxSequenceFrames) / SequenceFramesPerSecond;
        [[nodiscard]] float ToSeconds(int32 Frame) { return static_cast<float>(Frame) / SequenceFramesPerSecond; }

        class FSequenceFormDialog : public FFormDialog
        {
        protected:
            // Un campo que nadie ha tocado conserva su valor exacto, y no el redondeado que se enseña.
            bool Read(HWND Field, float Low, float High, float& Value, float Unit = 1.0f)
            {
                if (GetText(Field) == FormatAnimNumber(Value * Unit))
                {
                    return true;
                }
                float New = 0.0f;
                if (!RequireNumber(Field, Low, High, New))
                {
                    return false;
                }
                Value = New / Unit;
                return true;
            }
            bool ReadTime(HWND Field, int32& Frame)
            {
                float Seconds = ToSeconds(Frame);
                if (!Read(Field, 0.0f, MaxSeconds, Seconds))
                {
                    return false;
                }
                Frame = static_cast<int32>(std::lround(Seconds * SequenceFramesPerSecond));
                return true;
            }
        };

        // --- Pista --------------------------------------------------------------------------------------
        class FTrackDialog final : public FSequenceFormDialog
        {
        public:
            FTrackDialog(const TArray<FSequenceActorChoice>& InActors, ESequenceTrackType InType, const FString& InActor, bool bInFixed,
                         const std::function<FString(ESequenceTrackType, const FString&)>& InApply)
                : Actors(InActors), Type(InType), Actor(InActor), bFixed(bInFixed), Apply(InApply)
            {
            }
            bool Open(HWND Owner, HFONT InFont, const FString& Title)
            {
                return Run(Owner, InFont, Title,
                           FARO_TEXT("Cinematica", "DlgPistaAyuda",
                                     "Una pista hace una cosa a lo largo de la cinemática. La de transformación mueve un actor, la de cámara elige desde dónde se ve, la de sonido "
                                     "reproduce sonidos y la de eventos ejecuta eventos del grafo de un actor. En la de sonido, el actor es desde dónde suena: sin ninguno, suena en todas "
                                     "partes. La de cámara no tiene actor, porque cada clave elige una cámara.")
                               .ToString());
            }

        private:
            void CreateControls() override
            {
                TArray<FString> Types;
                for (int32 Index = 0; Index < SequenceTrackTypeCount; ++Index)
                {
                    Types.push_back(GetSequenceTrackTypeName(static_cast<ESequenceTrackType>(Index)).ToString());
                }
                TypeList = AddCombo(101, FARO_TEXT("Cinematica", "DlgTipo", "&Tipo de pista:"), Types, Types[static_cast<size_t>(Type)]);
                TArray<FString> Items{FARO_TEXT("Editor", "DisNinguno", "(ninguno)").ToString()};
                FString Selected = Items.front();
                for (const FSequenceActorChoice& One : Actors)
                {
                    Items.push_back(One.Label);
                    Selected = One.Name == Actor ? One.Label : Selected;
                }
                if (!Actor.IsEmpty() && Selected == Items.front())
                {
                    Selected = Actor; // ya no está en el nivel: se enseña, para poder dejarlo como está
                }
                ActorList = AddCombo(102, FARO_TEXT("Cinematica", "DlgActor", "&Actor:"), Items, Selected);
                AddFooter();
                if (bFixed)
                {
                    SetRowEnabled(TypeList, false);
                }
                OnControl(101, CBN_SELCHANGE);
            }

            void OnControl(int Id, int Code) override
            {
                if (Id == 101 && Code == CBN_SELCHANGE)
                {
                    SetRowEnabled(ActorList, static_cast<ESequenceTrackType>(GetIndex(TypeList)) != ESequenceTrackType::Camera);
                }
            }

            bool Accept() override
            {
                const int Index = GetIndex(ActorList) - 1;
                const FString Chosen = Index < 0 ? FString() : static_cast<size_t>(Index) < Actors.size() ? Actors[static_cast<size_t>(Index)].Name : Actor;
                const FString Problem = Apply(static_cast<ESequenceTrackType>(GetIndex(TypeList)), Chosen);
                if (!Problem.IsEmpty())
                {
                    Complain(IsWindowEnabled(ActorList) ? ActorList : TypeList, Problem);
                }
                return Problem.IsEmpty();
            }

            const TArray<FSequenceActorChoice>& Actors;
            ESequenceTrackType Type;
            FString Actor;
            bool bFixed;
            const std::function<FString(ESequenceTrackType, const FString&)>& Apply;
            HWND TypeList = nullptr;
            HWND ActorList = nullptr;
        };

        // --- Clave --------------------------------------------------------------------------------------
        class FKeyDialog final : public FSequenceFormDialog
        {
        public:
            FKeyDialog(ESequenceTrackType InType, const FSequenceKey& InKey, const FSequenceKeyChoices& InChoices, const std::function<FString(const FSequenceKey&)>& InApply)
                : Type(InType), Key(InKey), Choices(InChoices), Apply(InApply)
            {
            }
            bool Open(HWND Owner, HFONT InFont, const FString& Title) { return Run(Owner, InFont, Title, GetHelp().ToString()); }

        private:
            [[nodiscard]] FText GetHelp() const
            {
                switch (Type)
                {
                case ESequenceTrackType::Transform:
                    return FARO_TEXT("Cinematica", "DlgTransformacionAyuda",
                                     "Dónde está el actor en ese momento, en centímetros, con su giro en grados y su escala. Entre dos claves se calcula el movimiento. Usar la posición "
                                     "actual copia cómo está ahora el actor en el nivel: colócalo antes en el Viewport.");
                case ESequenceTrackType::Camera:
                    return FARO_TEXT("Cinematica", "DlgCamaraAyuda",
                                     "Un corte: desde ese momento se ve desde esa cámara. Para que se mueva, añade una pista de transformación de la cámara. El campo de visión 0 deja el "
                                     "suyo; dos claves seguidas de la misma cámara con campos distintos hacen un zum. La descripción cuenta lo que se ve y se dice a quien juega con "
                                     "lector de pantalla o narrador.");
                case ESequenceTrackType::Audio:
                    return FARO_TEXT("Cinematica", "DlgSonidoAyuda",
                                     "Qué suena en ese momento. En una misma pista, un sonido corta al anterior. El subtítulo dice con palabras lo que se oye, para quien no lo oye; si es "
                                     "una voz, lo que dice.");
                case ESequenceTrackType::Event: break;
                }
                return FARO_TEXT("Cinematica", "DlgEventoAyuda",
                                 "Ejecuta en ese momento el evento personalizado del grafo del actor, o la función de su clase, que se llame así y no pida datos. La lista tiene las "
                                 "funciones de la clase; el nombre de un evento del grafo se escribe.");
            }

            void CreateControls() override
            {
                Time = AddNumber(101, FARO_TEXT("Cinematica", "DlgMomento", "&Momento, en segundos:"), ToSeconds(Key.Frame), 0.5f);
                switch (Type)
                {
                case ESequenceTrackType::Transform:
                {
                    const FText Labels[] = {FARO_TEXT("Cinematica", "DlgPosX", "Posición &X, en cm:"),   FARO_TEXT("Cinematica", "DlgPosY", "Posición &Y, en cm:"),
                                            FARO_TEXT("Cinematica", "DlgPosZ", "Posición &Z, en cm:"),   FARO_TEXT("Cinematica", "DlgGiro", "&Giro, en grados:"),
                                            FARO_TEXT("Cinematica", "DlgInclinacion", "&Inclinación, en grados:"), FARO_TEXT("Cinematica", "DlgLadeo", "&Ladeo, en grados:"),
                                            FARO_TEXT("Cinematica", "DlgEscalaX", "&Escala X:"),         FARO_TEXT("Cinematica", "DlgEscalaY", "E&scala Y:"),
                                            FARO_TEXT("Cinematica", "DlgEscalaZ", "Es&cala Z:")};
                    const float Steps[] = {10.0f, 10.0f, 10.0f, 15.0f, 15.0f, 15.0f, 0.1f, 0.1f, 0.1f};
                    for (size_t Index = 0; Index < std::size(Values); ++Index)
                    {
                        Values[Index] = AddNumber(110 + static_cast<int>(Index), Labels[Index], *GetValue(Index), Steps[Index]);
                    }
                    Easing = AddEasing(FARO_TEXT("Cinematica", "DlgPaso", "&Hasta la clave siguiente:"));
                    if (Choices.Capture)
                    {
                        AddButtons({{120, FARO_TEXT("Cinematica", "DlgCapturar", "&Usar la posición actual")}});
                    }
                    break;
                }
                case ESequenceTrackType::Camera:
                {
                    TArray<FString> Items{FARO_TEXT("Cinematica", "DlgCamaraJuego", "(la cámara del juego)").ToString()};
                    Cameras.push_back(FString());
                    FString Selected = Key.Camera.IsEmpty() ? Items.front() : Key.Camera; // la que ya no está se enseña por su nombre
                    for (const FSequenceActorChoice& One : Choices.Actors)
                    {
                        if (One.bCamera)
                        {
                            Items.push_back(One.Label);
                            Cameras.push_back(One.Name);
                            Selected = One.Name == Key.Camera ? One.Label : Selected;
                        }
                    }
                    Main = AddCombo(102, FARO_TEXT("Cinematica", "DlgCamara", "&Cámara:"), Items, Selected);
                    Text = AddEdit(103, FARO_TEXT("Cinematica", "DlgDescripcion", "&Descripción de lo que se ve:"), Key.Description);
                    Number = AddNumber(104, FARO_TEXT("Cinematica", "DlgVision", "Campo de &visión, en grados:"), Key.FieldOfView, 5.0f);
                    Easing = AddEasing(FARO_TEXT("Cinematica", "DlgPasoZum", "&Zum hasta la clave siguiente:"));
                    break;
                }
                case ESequenceTrackType::Audio:
                {
                    TArray<FString> Items = Choices.Sounds;
                    const FString None = FARO_TEXT("Editor", "DisNinguno", "(ninguno)").ToString();
                    Items.insert(Items.begin(), None);
                    Main = AddCombo(102, FARO_TEXT("Cinematica", "DlgSonido", "&Sonido:"), Items, Key.Sound.IsEmpty() ? None : Key.Sound);
                    Number = AddNumber(104, FARO_TEXT("Cinematica", "DlgVolumen", "&Volumen, en %:"), Key.Volume * 100.0f, 10.0f);
                    Text = AddEdit(103, FARO_TEXT("Cinematica", "DlgSubtitulo", "S&ubtítulo:"), Key.Subtitle);
                    Voice = AddCheck(105, FARO_TEXT("Cinematica", "DlgVoz", "&Es una voz: el subtítulo es lo que dice"), Key.bVoice);
                    break;
                }
                case ESequenceTrackType::Event:
                    Main = AddCombo(102, FARO_TEXT("Cinematica", "DlgEvento", "&Evento:"), Choices.Events, Key.Event, true);
                    break;
                }
                AddFooter();
            }

            HWND AddEasing(const FText& Label)
            {
                TArray<FString> Items;
                for (int32 Index = 0; Index < SequenceEasingCount; ++Index)
                {
                    Items.push_back(GetSequenceEasingName(static_cast<ESequenceEasing>(Index)).ToString());
                }
                return AddCombo(106, Label, Items, Items[static_cast<size_t>(Key.Easing)]);
            }

            [[nodiscard]] float* GetValue(size_t Index)
            {
                float* const All[] = {&Key.Location.X, &Key.Location.Y, &Key.Location.Z, &Key.Rotation.Yaw, &Key.Rotation.Pitch, &Key.Rotation.Roll, &Key.Scale.X, &Key.Scale.Y, &Key.Scale.Z};
                return All[Index];
            }

            void OnControl(int Id, int /*Code*/) override
            {
                if (Id != 120)
                {
                    return;
                }
                Choices.Capture(Key);
                for (size_t Index = 0; Index < std::size(Values); ++Index)
                {
                    SetWindowTextW(Values[Index], FormatAnimNumber(*GetValue(Index)).ToWide().c_str());
                }
                Say(FormatText(FARO_TEXT("Cinematica", "DlgCapturado", "Copiado con su giro y su escala: X {}, Y {}, Z {}."), FormatAnimNumber(Key.Location.X), FormatAnimNumber(Key.Location.Y),
                               FormatAnimNumber(Key.Location.Z)));
            }

            bool Accept() override
            {
                FSequenceKey New = Key;
                if (!ReadTime(Time, New.Frame))
                {
                    return false;
                }
                Key.Frame = New.Frame;
                if (Type == ESequenceTrackType::Transform)
                {
                    for (size_t Index = 0; Index < std::size(Values); ++Index)
                    {
                        const bool bScale = Index >= 6;
                        if (!Read(Values[Index], bScale ? 0.001f : -1000000.0f, bScale ? 1000.0f : 1000000.0f, *GetValue(Index)))
                        {
                            return false;
                        }
                    }
                }
                else if (Type == ESequenceTrackType::Camera)
                {
                    if (!Read(Number, 0.0f, 170.0f, Key.FieldOfView))
                    {
                        return false;
                    }
                    const auto Index = static_cast<size_t>(std::max(0, GetIndex(Main)));
                    Key.Camera = Index < Cameras.size() ? Cameras[Index] : Key.Camera;
                    Key.Description = GetText(Text);
                }
                else if (Type == ESequenceTrackType::Audio)
                {
                    if (!Read(Number, 0.0f, 100.0f, Key.Volume, 100.0f))
                    {
                        return false;
                    }
                    Key.Sound = GetIndex(Main) > 0 ? GetComboText(Main) : FString();
                    Key.Subtitle = GetText(Text);
                    Key.bVoice = IsChecked(Voice);
                }
                else
                {
                    Key.Event = GetComboText(Main).TrimStartAndEnd();
                    if (Key.Event.IsEmpty())
                    {
                        Complain(Main, FARO_TEXT("Cinematica", "DlgFaltaEvento", "Elige o escribe el evento.").ToString());
                        return false;
                    }
                }
                if (Easing != nullptr)
                {
                    Key.Easing = static_cast<ESequenceEasing>(std::max(0, GetIndex(Easing)));
                }
                const FString Problem = Apply(Key);
                if (!Problem.IsEmpty())
                {
                    Complain(Time, Problem);
                }
                return Problem.IsEmpty();
            }

            ESequenceTrackType Type;
            FSequenceKey Key;
            const FSequenceKeyChoices& Choices;
            const std::function<FString(const FSequenceKey&)>& Apply;
            HWND Time = nullptr;
            HWND Values[9] = {};
            HWND Main = nullptr;
            HWND Text = nullptr;
            HWND Number = nullptr;
            HWND Voice = nullptr;
            HWND Easing = nullptr;
            TArray<FString> Cameras; // el nombre de cada fila de la lista
        };

        // --- Un momento ---------------------------------------------------------------------------------
        class FTimeDialog final : public FSequenceFormDialog
        {
        public:
            FTimeDialog(const FText& InLabel, int32 InFrame, const std::function<FString(int32)>& InApply) : Label(InLabel), Frame(InFrame), Apply(InApply) {}
            bool Open(HWND Owner, HFONT InFont, const FString& Title, const FString& Help) { return Run(Owner, InFont, Title, Help); }

        private:
            void CreateControls() override
            {
                Time = AddNumber(101, Label, ToSeconds(Frame), 0.5f);
                AddFooter();
            }
            bool Accept() override
            {
                if (!ReadTime(Time, Frame))
                {
                    return false;
                }
                const FString Problem = Apply(Frame);
                if (!Problem.IsEmpty())
                {
                    Complain(Time, Problem);
                }
                return Problem.IsEmpty();
            }

            FText Label;
            int32 Frame;
            const std::function<FString(int32)>& Apply;
            HWND Time = nullptr;
        };
    }

    bool RunSequenceTrackDialog(HWND Owner, HFONT Font, const FString& Title, const TArray<FSequenceActorChoice>& Actors, ESequenceTrackType Type, const FString& Actor, bool bFixedType,
                                const std::function<FString(ESequenceTrackType Type, const FString& Actor)>& Apply)
    {
        return FTrackDialog(Actors, Type, Actor, bFixedType, Apply).Open(Owner, Font, Title);
    }
    bool RunSequenceKeyDialog(HWND Owner, HFONT Font, const FString& Title, ESequenceTrackType Type, const FSequenceKey& Key, const FSequenceKeyChoices& Choices,
                              const std::function<FString(const FSequenceKey& Key)>& Apply)
    {
        return FKeyDialog(Type, Key, Choices, Apply).Open(Owner, Font, Title);
    }
    bool RunSequenceTimeDialog(HWND Owner, HFONT Font, const FString& Title, const FText& Label, const FString& Help, int32 Frame, const std::function<FString(int32 Frame)>& Apply)
    {
        return FTimeDialog(Label, Frame, Apply).Open(Owner, Font, Title, Help);
    }
}
