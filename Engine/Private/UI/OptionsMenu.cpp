// OptionsMenu.cpp — ver OptionsMenu.h.
#include "UI/OptionsMenu.h"

#include <cmath>
#include <span>

#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"
#include "UI/Subtitles.h"

namespace Faro
{
    namespace
    {
        constexpr FColor FocusColors[] = {FColor(255, 214, 0), FColor(255, 255, 255), FColor(0, 229, 255), FColor(255, 128, 214)};
        constexpr float AimAssistLevels[] = {0.0f, 0.35f, 0.7f, 1.0f};
        constexpr float InterfaceScales[] = {1.0f, 1.25f, 1.5f, 1.75f, 2.0f};
        constexpr size_t PageCount = static_cast<size_t>(EOptionsPage::Count);

        [[nodiscard]] FString FormatPercent(float Value) { return FormatText(FARO_TEXT("Widgets", "Porcentaje", "{} %"), std::lround(Value)); }

        [[nodiscard]] FString FormatSeconds(float Value)
        {
            return FormatText(FARO_TEXT("Opciones", "Segundos", "{} segundos"), std::round(Value * 10.0f) / 10.0f);
        }

        // El nivel más cercano: el archivo de ajustes se puede editar a mano.
        [[nodiscard]] int32 FindLevel(std::span<const float> Levels, float Value)
        {
            int32 Best = 0;
            for (int32 Index = 1; Index < static_cast<int32>(Levels.size()); ++Index)
            {
                if (FMath::Abs(Levels[static_cast<size_t>(Index)] - Value) < FMath::Abs(Levels[static_cast<size_t>(Best)] - Value))
                {
                    Best = Index;
                }
            }
            return Best;
        }
    }

    FWidgetTheme ApplyPlayerTheme(FWidgetTheme Theme, const FGameAccessibilitySettings& Settings)
    {
        Theme.FocusThickness = Settings.FocusThickness;
        if (!Theme.bHighContrast)
        {
            Theme.Focus = FocusColors[FMath::Clamp(Settings.FocusColor, 0, static_cast<int32>(std::size(FocusColors)) - 1)];
        }
        return Theme;
    }

    void ApplyInterfaceBindings(const FInputConfig& Config, const FInputMapper& Mapper, TArray<FWidgetKeyBinding>& OutBindings)
    {
        constexpr std::pair<const char*, EWidgetAction> Actions[] = {
            {"UIArriba", EWidgetAction::Up},      {"UIAbajo", EWidgetAction::Down},    {"UIIzquierda", EWidgetAction::Left},
            {"UIDerecha", EWidgetAction::Right},  {"UIElegir", EWidgetAction::Accept}, {"UIVolver", EWidgetAction::Cancel},
        };
        TArray<FWidgetKeyBinding> Bindings;
        for (const FInputContextDesc& Desc : Config.Contexts)
        {
            const FInputMappingContext* const Context = Desc.bInterface ? Mapper.FindContext(Desc.Name) : nullptr;
            for (const auto& [Name, Action] : Actions)
            {
                for (int32 Slot = 0; const FKeyMapping* const Mapping = Context != nullptr ? Context->FindMapping(Name, Slot) : nullptr; ++Slot)
                {
                    Bindings.push_back({Mapping->Key, Action});
                }
            }
        }
        if (Bindings.empty())
        {
            return; // un juego sin contexto de interfaz se queda con las teclas de serie
        }
        // Detrás: si el jugador ha dado otro uso a una de estas, manda lo suyo. Intro, A y B están para que cada dispositivo
        // pueda siempre elegir y volver: con el ratón se podría dejar sin «Elegir» a quien juega con el mando.
        for (const FWidgetKeyBinding& Fixed : {FWidgetKeyBinding{EKeys::Tab, EWidgetAction::Next}, FWidgetKeyBinding{EKeys::Tab, EWidgetAction::Previous, true},
                                               FWidgetKeyBinding{EKeys::Escape, EWidgetAction::Cancel}, FWidgetKeyBinding{FKey(0x24), EWidgetAction::Home},
                                               FWidgetKeyBinding{FKey(0x23), EWidgetAction::End}, FWidgetKeyBinding{FKey(0x21), EWidgetAction::PageUp},
                                               FWidgetKeyBinding{FKey(0x22), EWidgetAction::PageDown}, FWidgetKeyBinding{EKeys::Enter, EWidgetAction::Accept},
                                               FWidgetKeyBinding{EKeys::GamepadA, EWidgetAction::Accept}, FWidgetKeyBinding{EKeys::GamepadB, EWidgetAction::Cancel}})
        {
            Bindings.push_back(Fixed);
        }
        OutBindings = std::move(Bindings);
    }

    // --- Piezas ---------------------------------------------------------------------------------

    UCheckBox* FOptionsMenu::AddCheck(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, std::function<void(bool)> Set)
    {
        auto* const Check = Out.Add<UCheckBox>(Name);
        Check->Slot.Padding = 12.0f; // deja sitio al marco de foco
        Check->Label = Label;
        Check->AccessibleDescription = Help;
        Check->OnCheckedChanged.Add(
            [this, Set = std::move(Set)](bool bChecked)
            {
                if (!bRefreshing)
                {
                    Set(bChecked);
                }
            });
        return Check;
    }

    UComboBox* FOptionsMenu::AddCombo(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, TArray<FText> Choices,
                                      std::function<void(int32)> Set)
    {
        auto* const Combo = Out.Add<UComboBox>(Name);
        Combo->Slot.Padding = 12.0f;
        Combo->Label = Label;
        Combo->AccessibleDescription = Help;
        Combo->Options = std::move(Choices);
        Combo->OnSelectionChanged.Add(
            [this, Set = std::move(Set)](int32 Index)
            {
                if (!bRefreshing && Index >= 0)
                {
                    Set(Index);
                }
            });
        return Combo;
    }

    USlider* FOptionsMenu::AddSlider(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, float Minimum, float Maximum, float Step,
                                     std::function<FString(float)> Format, std::function<void(float)> Set)
    {
        auto* const Slider = Out.Add<USlider>(Name);
        Slider->Slot.Padding = 12.0f;
        Slider->Label = Label;
        Slider->AccessibleDescription = Help;
        Slider->MinValue = Minimum;
        Slider->MaxValue = Maximum;
        Slider->StepSize = Step;
        Slider->FormatValue = std::move(Format);
        Slider->OnValueChanged.Add(
            [this, Set = std::move(Set)](float Value)
            {
                if (!bRefreshing)
                {
                    Set(Value);
                }
            });
        return Slider;
    }

    UTextBlock* FOptionsMenu::AddText(UPanelWidget& Out, const char* Name, const FText& Text)
    {
        auto* const Block = Out.Add<UTextBlock>(Name);
        Block->Slot.Padding = 12.0f;
        Block->Text = Text;
        return Block;
    }

    UButton* FOptionsMenu::AddButton(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, std::function<void()> Do)
    {
        auto* const Button = Out.Add<UButton>(Name);
        Button->Slot.Padding = 12.0f;
        Button->Label = Label;
        Button->AccessibleDescription = Help;
        Button->OnClicked.Add(std::move(Do));
        return Button;
    }

    // --- Páginas --------------------------------------------------------------------------------

    UPanelWidget* FOptionsMenu::AddPage(UPanelWidget& Parent, EOptionsPage Id, const char* Name, const FText& Title, const FText& Help)
    {
        const size_t Index = static_cast<size_t>(Id);
        auto* const Box = Parent.Add<UVerticalBox>(Name);
        Box->AccessibleName = Title; // el lector dice el grupo al entrar: es el título de la página
        Box->Visibility = EWidgetVisibility::Collapsed;
        UTextBlock* const Header = AddText(*Box, "TituloDePagina", Title);
        Header->TextSize = 24.0f;
        Header->bBold = true;
        Pages[Index] = Box;
        Titles[Index] = Title;
        if (Id != EOptionsPage::Index)
        {
            Entries[Index] = AddButton(*Pages[0], Name, Title, Help, [this, Id] { ShowPage(Id); });
        }
        return Box;
    }

    void FOptionsMenu::Build(UPanelWidget& Parent, FGameAccessibilitySettings& InSettings, const FInputConfig& InConfig, FInputMapper& InMapper,
                             FWidgetNavigator& InNavigator, FCallbacks InCallbacks)
    {
        Settings = &InSettings;
        Config = &InConfig;
        Mapper = &InMapper;
        Navigator = &InNavigator;
        Callbacks = std::move(InCallbacks);
        Page = EOptionsPage::Count;
        BindingButtons.clear();

        UPanelWidget& Index = *AddPage(Parent, EOptionsPage::Index, "Opciones", FARO_TEXT("Opciones", "Titulo", "Opciones"), FText());
        BuildSubtitles(*AddPage(Parent, EOptionsPage::Subtitles, "Subtitulos", FARO_TEXT("Opciones", "Subtitulos", "Subtítulos"),
                                FARO_TEXT("Opciones", "SubtitulosAyuda", "Tamaño, fondo, quién habla y de dónde viene el sonido.")));
        BuildVision(*AddPage(Parent, EOptionsPage::Vision, "Vision", FARO_TEXT("Opciones", "Vision", "Visión"),
                             FARO_TEXT("Opciones", "VisionAyuda", "Tamaño de la interfaz, daltonismo y marco de foco.")));
        BuildGame(*AddPage(Parent, EOptionsPage::Game, "Juego", FARO_TEXT("Opciones", "Juego", "Juego"),
                           FARO_TEXT("Opciones", "JuegoAyuda", "Velocidad, ayuda de puntería y movimiento de la cámara.")));
        if (Callbacks.Mix != nullptr)
        {
            BuildSound(*AddPage(Parent, EOptionsPage::Sound, "Sonido", FARO_TEXT("Opciones", "Sonido", "Sonido"),
                                FARO_TEXT("Opciones", "SonidoAyuda", "Volumen general y de la música, los efectos, las voces, la interfaz y los avisos.")));
        }
        BuildControls(*AddPage(Parent, EOptionsPage::Controls, "Controles", FARO_TEXT("Opciones", "Controles", "Controles"),
                               FARO_TEXT("Opciones", "ControlesAyuda", "Cambiar las teclas y los botones, y cómo se pulsan.")));
        BuildNarrator(*AddPage(Parent, EOptionsPage::Narrator, "Narrador", FARO_TEXT("Opciones", "Narrador", "Narrador"),
                               FARO_TEXT("Opciones", "NarradorAyuda", "La voz que lee los menús y los avisos.")));

        ResetButton = AddButton(Index, "RestablecerTodo", FARO_TEXT("Opciones", "Restablecer", "Restablecer las opciones"),
                  FARO_TEXT("Opciones", "RestablecerAyuda", "Devuelve todas las opciones a su valor inicial, menos las teclas."), [this] { ResetAll(); });
        // Un solo toque cambia el tamaño, el narrador y la velocidad a la vez: tiene que haber vuelta atrás, y mejor que preguntar cada vez.
        UndoButton = AddButton(Index, "DeshacerRestablecer", FARO_TEXT("Opciones", "Deshacer", "Deshacer el restablecimiento"),
                               FARO_TEXT("Opciones", "DeshacerAyuda", "Las opciones vuelven a estar como antes de restablecerlas."), [this] { UndoReset(); });
        UndoButton->Visibility = EWidgetVisibility::Collapsed;
        for (UPanelWidget* const Box : Pages)
        {
            if (Box == nullptr)
            {
                continue; // el juego no tiene esa página
            }
            // El ratón también tiene que poder volver, y al final es donde se acaba de leer.
            AddButton(*Box, "Volver", FARO_TEXT("Opciones", "Volver", "Volver"), FText(), [this] { GoBack(); });
        }
        Refresh(false);
        RefreshBindings();
    }

    void FOptionsMenu::BuildSubtitles(UPanelWidget& Out)
    {
        Sample = Out.Add<USubtitleBox>("Muestra");
        Sample->Slot.Padding = 12.0f;
        Sample->AccessibleName = FARO_TEXT("Opciones", "Muestra", "Muestra:");
        Subtitles = AddCheck(Out, "VerSubtitulos", FARO_TEXT("Opciones", "VerSubtitulos", "Subtítulos de las voces"), FText(),
                             [this](bool bOn) { Settings->bSubtitles = bOn; NotifyChanged(); });
        SoundSubtitles = AddCheck(Out, "SubtitulosSonidos", FARO_TEXT("Opciones", "SubtitulosSonidos", "Subtítulos de los sonidos"),
                                  FARO_TEXT("Opciones", "SubtitulosSonidosAyuda", "Escribe también los ruidos importantes, como el pitido de una baliza."),
                                  [this](bool bOn) { Settings->bSoundSubtitles = bOn; NotifyChanged(); });
        SubtitleScale = AddSlider(Out, "SubtitulosTamano", FARO_TEXT("Opciones", "SubtitulosTamano", "Tamaño de los subtítulos"), FText(), 100.0f, 250.0f, 25.0f,
                                  FormatPercent, [this](float Value) { Settings->SubtitleScale = Value / 100.0f; NotifyChanged(); });
        SubtitleBackground = AddCombo(Out, "SubtitulosFondo", FARO_TEXT("Opciones", "SubtitulosFondo", "Fondo de los subtítulos"),
                                      FARO_TEXT("Opciones", "SubtitulosFondoAyuda", "Sin fondo, las letras llevan un borde negro."),
                                      {FARO_TEXT("Opciones", "FondoOpaco", "Opaco"), FARO_TEXT("Opciones", "FondoTranslucido", "Translúcido"),
                                       FARO_TEXT("Opciones", "FondoNinguno", "Sin fondo")},
                                      [this](int32 Index) { Settings->SubtitleBackground = static_cast<ESubtitleBackground>(Index); NotifyChanged(); });
        SubtitleSpeaker = AddCheck(Out, "SubtitulosQuien", FARO_TEXT("Opciones", "SubtitulosQuien", "Decir quién habla"), FText(),
                                   [this](bool bOn) { Settings->bSubtitleSpeaker = bOn; NotifyChanged(); });
        SubtitleDirection = AddCheck(Out, "SubtitulosDonde", FARO_TEXT("Opciones", "SubtitulosDonde", "Decir de dónde viene el sonido"),
                                     FARO_TEXT("Opciones", "SubtitulosDondeAyuda", "Con palabras y con una flecha: hacia arriba es delante de ti."),
                                     [this](bool bOn) { Settings->bSubtitleDirection = bOn; NotifyChanged(); });
    }

    void FOptionsMenu::BuildVision(UPanelWidget& Out)
    {
        TArray<FText> Scales;
        for (const float Scale : InterfaceScales)
        {
            Scales.push_back(FText::AsCultureInvariant(FormatPercent(Scale * 100.0f)));
        }
        InterfaceScale = AddCombo(Out, "Tamano", FARO_TEXT("Opciones", "Tamano", "Tamaño de la interfaz"),
                                   FARO_TEXT("Opciones", "TamanoAyuda", "Se suma al tamaño de texto y a la escala de Windows."), std::move(Scales),
                                  [this](int32 Index)
                                  {
                                      Settings->InterfaceScale = InterfaceScales[FMath::Clamp(Index, 0, static_cast<int32>(std::size(InterfaceScales)) - 1)];
                                      NotifyChanged();
                                  });
        ColorBlind = AddCombo(Out, "Daltonismo", FARO_TEXT("Opciones", "Daltonismo", "Corrección para daltonismo"),
                              FARO_TEXT("Opciones", "DaltonismoAyuda", "Cambia los colores que se confunden por otros que se distinguen."),
                              {FARO_TEXT("Opciones", "DaltonismoNo", "Ninguna"), FARO_TEXT("Opciones", "Protanopia", "Protanopía: rojo y verde, rojos oscuros"),
                               FARO_TEXT("Opciones", "Deuteranopia", "Deuteranopía: rojo y verde, la más común"),
                               FARO_TEXT("Opciones", "Tritanopia", "Tritanopía: azul y amarillo")},
                              [this](int32 Index) { Settings->ColorBlindMode = static_cast<EColorBlindMode>(Index); NotifyChanged(); });
        FocusThickness = AddSlider(
            Out, "GrosorFoco", FARO_TEXT("Opciones", "GrosorFoco", "Grosor del marco de foco"), FText(), FWidgetTheme::MinFocusThickness, 8.0f, 1.0f,
            [](float Value) { return FormatText(FARO_TEXT("Opciones", "GrosorPixeles", "{} píxeles"), std::lround(Value)); },
            [this](float Value) { Settings->FocusThickness = Value; NotifyChanged(); });
        FocusColor = AddCombo(Out, "ColorFoco", FARO_TEXT("Opciones", "ColorFoco", "Color del marco de foco"), FText(),
                              {FARO_TEXT("Opciones", "Amarillo", "Amarillo"), FARO_TEXT("Opciones", "Blanco", "Blanco"), FARO_TEXT("Opciones", "Cian", "Cian"),
                               FARO_TEXT("Opciones", "Rosa", "Rosa")},
                              [this](int32 Index) { Settings->FocusColor = Index; NotifyChanged(); });
        HighContrastNote = AddText(Out, "NotaContraste",
                                   FARO_TEXT("Opciones", "NotaContraste", "Con el alto contraste de Windows, los colores los decide Windows."));
    }

    void FOptionsMenu::BuildGame(UPanelWidget& Out)
    {
        GameSpeed = AddSlider(Out, "Velocidad", FARO_TEXT("Opciones", "Velocidad", "Velocidad del juego"),
                              FARO_TEXT("Opciones", "VelocidadAyuda", "Más despacio da más tiempo para reaccionar. Los menús y las voces no cambian."), 30.0f, 100.0f,
                              10.0f, FormatPercent, [this](float Value) { Settings->GameSpeed = Value / 100.0f; NotifyChanged(); });
        AimAssist = AddCombo(Out, "Punteria", FARO_TEXT("Opciones", "Punteria", "Ayuda de puntería"),
                             FARO_TEXT("Opciones", "PunteriaAyuda", "Al avanzar, gira la vista poco a poco hacia el objetivo que ya tienes casi delante."),
                             {FARO_TEXT("Opciones", "PunteriaNo", "Sin ayuda"), FARO_TEXT("Opciones", "PunteriaSuave", "Suave"),
                              FARO_TEXT("Opciones", "PunteriaMedia", "Media"), FARO_TEXT("Opciones", "PunteriaFuerte", "Fuerte")},
                             [this](int32 Index)
                             {
                                 Settings->AimAssist = AimAssistLevels[FMath::Clamp(Index, 0, static_cast<int32>(std::size(AimAssistLevels)) - 1)];
                                 NotifyChanged();
                             });
        CameraMotion = AddCombo(Out, "MovimientoCamara", FARO_TEXT("Opciones", "MovimientoCamara", "Movimiento de la cámara"),
                                FARO_TEXT("Opciones", "MovimientoCamaraAyuda", "Reducido, la cámara sigue al personaje sin balanceo ni retraso: marea menos."),
                                {FARO_TEXT("Opciones", "CamaraSistema", "Como diga Windows"), FARO_TEXT("Opciones", "CamaraReducido", "Reducido"),
                                 FARO_TEXT("Opciones", "CamaraCompleto", "Completo")},
                                [this](int32 Index) { Settings->CameraMotion = static_cast<ECameraMotion>(Index); NotifyChanged(); });
        MouseLook = AddCheck(Out, "MirarRaton", FARO_TEXT("Opciones", "MirarRaton", "Mirar con el ratón"),
                             FARO_TEXT("Opciones", "MirarRatonAyuda", "Si se desactiva, la vista solo gira con el teclado o la palanca derecha."),
                             [this](bool bOn) { Settings->bMouseLook = bOn; NotifyChanged(); });
    }

    // Con el mando no hay + y −: sin esta página, quien solo usa el mando no podría bajar la música que tapa las voces.
    void FOptionsMenu::BuildSound(UPanelWidget& Out)
    {
        const auto Notify = [this](int32 Group)
        {
            if (Callbacks.OnMixChanged)
            {
                Callbacks.OnMixChanged(Group);
            }
        };
        for (int32 Group = 0; Group <= Audio::AudioGroupCount; ++Group)
        {
            const FString Name = (Group == 0 ? FARO_TEXT("Opciones", "VolumenGeneral", "Volumen general")
                                             : Audio::GetAudioGroupDisplayName(Audio::AudioGroups[Group - 1])).ToString();
            Volumes[Group] = AddSlider(Out, FString::Printf("Volumen_{}", Group).ToStdString().c_str(), FText::AsCultureInvariant(Name), FText(), 0.0f, 100.0f, 5.0f,
                                       FormatPercent,
                                       [this, Notify, Group](float Value)
                                       {
                                           Audio::FAudioMixSettings& Mix = *Callbacks.Mix;
                                           (Group == 0 ? Mix.MasterVolume : Mix.Volume(Audio::AudioGroups[Group - 1])) = static_cast<int32>(std::lround(Value));
                                           Notify(Group);
                                       });
            Mutes[Group] = AddCheck(Out, FString::Printf("Silencio_{}", Group).ToStdString().c_str(),
                                    FText::AsCultureInvariant(FormatText(FARO_TEXT("Opciones", "Silenciar", "Silenciar: {}"), Name)), FText(),
                                    [this, Notify, Group](bool bOn)
                                    {
                                        Audio::FAudioMixSettings& Mix = *Callbacks.Mix;
                                        (Group == 0 ? Mix.bMasterMuted : Mix.Muted(Audio::AudioGroups[Group - 1])) = bOn;
                                        Notify(Group);
                                    });
        }
    }

    void FOptionsMenu::BuildControls(UPanelWidget& Out)
    {
        const auto Notify = [this]
        {
            if (Callbacks.OnInputChanged)
            {
                Callbacks.OnInputChanged();
            }
        };
        HoldToToggle = AddCheck(Out, "Conmutar", FARO_TEXT("Opciones", "Conmutar", "Pulsar una vez en lugar de mantener"),
                                FARO_TEXT("Opciones", "ConmutarAyuda", "Una pulsación activa la acción y otra la quita."),
                                [this, Notify](bool bOn) { Mapper->GetOptions().bHoldToToggle = bOn; Notify(); });
        RepeatDelay = AddSlider(Out, "Repeticion", FARO_TEXT("Opciones", "Repeticion", "Espera antes de repetir una tecla en los menús"), FText(), 0.2f, 2.0f, 0.1f,
                                FormatSeconds, [this, Notify](float Value) { Mapper->GetOptions().RepeatDelay = Value; Notify(); });
        DoubleClickTime = AddSlider(Out, "DobleToque", FARO_TEXT("Opciones", "DobleToque", "Tiempo para los dos toques"),
                                    FARO_TEXT("Opciones", "DobleToqueAyuda", "Cuánto puede pasar entre el primero y el segundo."), 0.2f, 2.0f, 0.1f, FormatSeconds,
                                    [this, Notify](float Value) { Mapper->GetOptions().DoubleClickTime = Value; Notify(); });
        AddText(Out, "AyudaTeclas",
                FARO_TEXT("Opciones", "AyudaTeclas",
                          "Elige una tecla de la lista y pulsa la nueva. Si ya la usa otra acción, se intercambian. "
                          "Escape y Start abren siempre el menú. Las palancas y el movimiento del ratón no se cambian. "
                          "Control, Insertar y Bloqueo de mayúsculas se dejan para el lector de pantalla."));
        for (const FInputContextDesc& Context : Config->Contexts)
        {
            AddText(Out, FString::Printf("Teclas_{}", Context.Name).ToStdString().c_str(), Context.DisplayName)->bBold = true;
            for (size_t Index = 0; Index < Context.Bindings.size(); ++Index)
            {
                const FInputBindingDesc& Binding = Context.Bindings[Index];
                if (!IsBindingRemappable(Binding))
                {
                    continue;
                }
                FRemapTarget Target{Context.Name, Binding.Action, 0};
                for (size_t Before = 0; Before < Index; ++Before)
                {
                    Target.Slot += Context.Bindings[Before].Action == Binding.Action ? 1 : 0;
                }
                UButton* const Button = AddButton(Out, FString::Printf("Tecla_{}_{}", Target.Action, Target.Slot).ToStdString().c_str(), FText(), FText(),
                                                  [this, Target]
                                                  {
                                                      if (Callbacks.OnRemap)
                                                      {
                                                          Callbacks.OnRemap(Target);
                                                      }
                                                  });
                BindingButtons.push_back({Target, Button});
            }
        }
        AddButton(Out, "RestablecerTeclas", FARO_TEXT("Opciones", "RestablecerTeclas", "Restablecer todas las teclas"), FText(),
                  [this]
                  {
                      if (Callbacks.OnResetControls)
                      {
                          Callbacks.OnResetControls();
                      }
                  });
    }

    void FOptionsMenu::BuildNarrator(UPanelWidget& Out)
    {
        NarratorMode = AddCombo(Out, "NarradorModo", FARO_TEXT("Opciones", "NarradorModo", "Narrador integrado"),
                                FARO_TEXT("Opciones", "NarradorModoAyuda", "Lee el juego en voz alta. En automático, solo si no hay un lector de pantalla."),
                                {FARO_TEXT("Opciones", "NarradorAutomatico", "Automático"), FARO_TEXT("Opciones", "NarradorSiempre", "Siempre"),
                                 FARO_TEXT("Opciones", "NarradorDesactivado", "Desactivado")},
                                [this](int32 Index) { Settings->NarratorMode = static_cast<EMenuNarrator>(Index); NotifyChanged(); });
        NarratorRate = AddSlider(Out, "NarradorVelocidad", FARO_TEXT("Opciones", "NarradorVelocidad", "Velocidad del narrador"), FText(), 0.0f, 100.0f, 10.0f,
                                 FormatPercent, [this](float Value) { Settings->NarratorRate = static_cast<int32>(std::lround(Value)); NotifyChanged(); });
        // A cero no se oiría cómo volver a subirlo; para callarlo está el modo.
        NarratorVolume = AddSlider(Out, "NarradorVolumen", FARO_TEXT("Opciones", "NarradorVolumen", "Volumen del narrador"), FText(), 10.0f, 100.0f, 10.0f,
                                   FormatPercent, [this](float Value) { Settings->NarratorVolume = static_cast<int32>(std::lround(Value)); NotifyChanged(); });
    }

    // --- Uso ------------------------------------------------------------------------------------

    void FOptionsMenu::ShowPage(EOptionsPage NewPage)
    {
        if (NewPage == EOptionsPage::Count || Pages[static_cast<size_t>(NewPage)] == nullptr)
        {
            return;
        }
        const EOptionsPage OldPage = Page;
        Page = NewPage;
        for (size_t Index = 0; Index < PageCount; ++Index)
        {
            if (Pages[Index] == nullptr)
            {
                continue;
            }
            Pages[Index]->Visibility = Index == static_cast<size_t>(NewPage) ? EWidgetVisibility::Visible : EWidgetVisibility::Collapsed;
        }
        if (Callbacks.OnPageShown)
        {
            Callbacks.OnPageShown(Titles[static_cast<size_t>(NewPage)]);
        }
        // Al volver, donde se estaba: quien no ve la pantalla no tiene que buscar otra vez el sitio.
        if (NewPage == EOptionsPage::Index && OldPage != EOptionsPage::Count && OldPage != EOptionsPage::Index)
        {
            Navigator->SetFocus(Entries[static_cast<size_t>(OldPage)]);
            return;
        }
        UPanelWidget& Box = *Pages[static_cast<size_t>(NewPage)];
        for (int32 Index = 0; Index < Box.GetChildCount(); ++Index)
        {
            if (Navigator->SetFocus(Box.GetChildAt(Index)))
            {
                return;
            }
        }
    }

    bool FOptionsMenu::GoBack()
    {
        if (!IsOpen())
        {
            return false;
        }
        if (Page != EOptionsPage::Index)
        {
            ShowPage(EOptionsPage::Index);
            return true;
        }
        Close();
        if (Callbacks.OnClosed)
        {
            Callbacks.OnClosed();
        }
        return true;
    }

    void FOptionsMenu::Close()
    {
        Page = EOptionsPage::Count;
        if (UndoButton != nullptr)
        {
            UndoButton->Visibility = EWidgetVisibility::Collapsed;
        }
        for (UPanelWidget* const Box : Pages)
        {
            if (Box != nullptr)
            {
                Box->Visibility = EWidgetVisibility::Collapsed;
            }
        }
    }

    void FOptionsMenu::NotifyChanged()
    {
        if (Callbacks.OnChanged)
        {
            Callbacks.OnChanged();
        }
    }

    void FOptionsMenu::ResetAll()
    {
        if (UndoButton->Visibility != EWidgetVisibility::Visible) // pulsarlo dos veces no debe perder lo que había
        {
            SettingsBeforeReset = *Settings;
            InputBeforeReset = Mapper->GetOptions();
            MixBeforeReset = Callbacks.Mix != nullptr ? *Callbacks.Mix : Audio::FAudioMixSettings();
        }
        ReplaceAll(FGameAccessibilitySettings(), FInputAccessibilityOptions(), Audio::FAudioMixSettings());
        UndoButton->Visibility = EWidgetVisibility::Visible;
        if (Callbacks.OnReset)
        {
            Callbacks.OnReset(false);
        }
    }

    void FOptionsMenu::UndoReset()
    {
        ReplaceAll(SettingsBeforeReset, InputBeforeReset, MixBeforeReset);
        Navigator->SetFocus(ResetButton); // este botón desaparece
        UndoButton->Visibility = EWidgetVisibility::Collapsed;
        if (Callbacks.OnReset)
        {
            Callbacks.OnReset(true);
        }
    }

    void FOptionsMenu::ReplaceAll(const FGameAccessibilitySettings& NewSettings, const FInputAccessibilityOptions& NewInput, const Audio::FAudioMixSettings& NewMix)
    {
        *Settings = NewSettings;
        Mapper->GetOptions() = NewInput;
        NotifyChanged();
        if (Callbacks.OnInputChanged)
        {
            Callbacks.OnInputChanged();
        }
        if (Callbacks.Mix != nullptr)
        {
            *Callbacks.Mix = NewMix;
            if (Callbacks.OnMixChanged)
            {
                Callbacks.OnMixChanged(-1);
            }
        }
    }

    void FOptionsMenu::Refresh(bool bHighContrast)
    {
        if (Pages[0] == nullptr)
        {
            return;
        }
        bRefreshing = true;
        Subtitles->SetChecked(Settings->bSubtitles);
        SoundSubtitles->SetChecked(Settings->bSoundSubtitles);
        SubtitleScale->SetValue(Settings->SubtitleScale * 100.0f);
        SubtitleBackground->SetSelectedIndex(static_cast<int32>(Settings->SubtitleBackground));
        SubtitleSpeaker->SetChecked(Settings->bSubtitleSpeaker);
        SubtitleDirection->SetChecked(Settings->bSubtitleDirection);
        InterfaceScale->SetSelectedIndex(FindLevel(InterfaceScales, Settings->InterfaceScale));
        ColorBlind->SetSelectedIndex(static_cast<int32>(Settings->ColorBlindMode));
        FocusThickness->SetValue(Settings->FocusThickness);
        FocusColor->SetSelectedIndex(Settings->FocusColor);
        GameSpeed->SetValue(Settings->GameSpeed * 100.0f);
        AimAssist->SetSelectedIndex(FindLevel(AimAssistLevels, Settings->AimAssist));
        CameraMotion->SetSelectedIndex(static_cast<int32>(Settings->CameraMotion));
        MouseLook->SetChecked(Settings->bMouseLook);
        for (int32 Group = 0; Callbacks.Mix != nullptr && Group <= Audio::AudioGroupCount; ++Group)
        {
            const Audio::FAudioMixSettings& Mix = *Callbacks.Mix; // también cambia con F9, + y −
            Volumes[Group]->SetValue(static_cast<float>(Group == 0 ? Mix.MasterVolume : Mix.Volume(Audio::AudioGroups[Group - 1])));
            Mutes[Group]->SetChecked(Group == 0 ? Mix.bMasterMuted : Mix.Muted(Audio::AudioGroups[Group - 1]));
        }
        const FInputAccessibilityOptions& Input = Mapper->GetSettings().Accessibility;
        HoldToToggle->SetChecked(Input.bHoldToToggle);
        RepeatDelay->SetValue(Input.RepeatDelay);
        DoubleClickTime->SetValue(Input.DoubleClickTime);
        NarratorMode->SetSelectedIndex(static_cast<int32>(Settings->NarratorMode));
        NarratorRate->SetValue(static_cast<float>(Settings->NarratorRate));
        NarratorVolume->SetValue(static_cast<float>(Settings->NarratorVolume));

        // Con los colores de Windows, elegir otros no haría nada: se desactiva y se explica.
        FocusColor->bEnabled = !bHighContrast;
        ColorBlind->bEnabled = !bHighContrast;
        SubtitleBackground->bEnabled = !bHighContrast;
        HighContrastNote->Visibility = bHighContrast ? EWidgetVisibility::Visible : EWidgetVisibility::Collapsed;

        const FVector3 Listener;
        Sample->Lines.clear();
        if (Settings->bSubtitles)
        {
            Sample->Lines.push_back(MakeSubtitleLine({.Speaker = FARO_TEXT("Opciones", "MuestraQuien", "Farera").ToString(),
                                                      .Text = FARO_TEXT("Opciones", "MuestraTexto", "Sube, la puerta está abierta.").ToString(),
                                                      .Location = FVector3(0.0f, 1000.0f, 0.0f)},
                                                     *Settings, Listener, 0.0f));
        }
        if (Settings->bSoundSubtitles)
        {
            Sample->Lines.push_back(MakeSubtitleLine({.Speaker = FARO_TEXT("Opciones", "MuestraOrigen", "Puerta").ToString(),
                                                      .Text = FARO_TEXT("Opciones", "MuestraSonido", "crujido").ToString(),
                                                      .Location = FVector3(-1000.0f, 0.0f, 0.0f),
                                                      .bSound = true},
                                                     *Settings, Listener, 0.0f));
        }
        Sample->FontScale = Settings->SubtitleScale;
        Sample->Background = Settings->SubtitleBackground;
        Sample->Visibility = Sample->Lines.empty() ? EWidgetVisibility::Collapsed : EWidgetVisibility::Visible;
        bRefreshing = false;
    }

    void FOptionsMenu::RefreshBindings()
    {
        for (const FBindingButton& Item : BindingButtons)
        {
            const FInputMappingContext* const Context = Mapper->FindContext(Item.Target.Context);
            const FKeyMapping* const Mapping = Context != nullptr ? Context->FindMapping(Item.Target.Action, Item.Target.Slot) : nullptr;
            if (Mapping == nullptr)
            {
                Item.Button->Visibility = EWidgetVisibility::Collapsed;
                continue;
            }
            FString Label = FString::Printf("{}: {}", Config->DescribeBinding(Item.Target.Context, Item.Target.Action, Item.Target.Slot), Mapping->Key.GetDisplayName());
            if (Mapping->Trigger == EInputTrigger::DoubleTap)
            {
                Label += FARO_TEXT("Controles", "DosToques", " (dos toques)").ToString();
            }
            Item.Button->Label = FText::AsCultureInvariant(Label);
        }
    }
}
