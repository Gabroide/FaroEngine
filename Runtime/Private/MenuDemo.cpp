// MenuDemo.cpp — implementación del menú de pausa de prueba (ver MenuDemo.h).
#include "MenuDemo.h"

#include <windows.h>

#include <cmath>
#include <iterator>

#include "RuntimeGame.h"
#include "GameSpeech.h"
#include "InputDemo.h"
#include "Log.h"
#include "Paths.h"
#include "AudioEngine.h"
#include "SceneViewport.h"
#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"
#include "UI/Subtitles.h"
#include "Window.h"

FARO_DECLARE_LOG_CATEGORY(LogMenuDemo);
FARO_DEFINE_LOG_CATEGORY(LogMenuDemo, Log);

namespace Faro
{
    namespace
    {
        constexpr const char* SpeechGroup = "Faro.Menu";
        constexpr double SaveDelaySeconds = 1.0; // un deslizador cambia muchas veces seguidas

        FColor SystemColor(int Index)
        {
            const COLORREF Color = GetSysColor(Index);
            return FColor(GetRValue(Color), GetGValue(Color), GetBValue(Color));
        }

        // El ratón en píxeles de la ventana. La escena empieza en su esquina, así que valen también para ella.
        FWidgetPointer ReadPointer(HWND Hwnd, bool bMouseOver)
        {
            FWidgetPointer Pointer;
            POINT Point = {};
            if (!GetCursorPos(&Point))
            {
                return Pointer;
            }
            // Raw Input cuenta también los clics en la barra de título o en una ventana de encima.
            const bool bOurs = bMouseOver && GetForegroundWindow() == Hwnd;
            ScreenToClient(Hwnd, &Point);
            RECT Client = {};
            GetClientRect(Hwnd, &Client);
            Pointer.Position = FVector2(static_cast<float>(Point.x), static_cast<float>(Point.y));
            Pointer.bInside = bOurs && PtInRect(&Client, Point) != FALSE;
            return Pointer;
        }
    }

    void FMenuDemo::Initialize(FWindow& InWindow, FRuntimeGame& InGame, FInputDemo& InInput, FGameSpeech& InSpeech, FCallbacks InCallbacks)
    {
        Window = &InWindow;
        Game = &InGame;
        Input = &InInput;
        Speech = &InSpeech;
        Callbacks = std::move(InCallbacks);
        FString Error;
        LoadGameAccessibility(Settings, Error);
        Speech->GetNarrator().SetMode(static_cast<AccessibilityKit::ENarratorMode>(Settings.NarratorMode)); // en silencio: nadie lo ha cambiado ahora
        ApplySettings();
        Build();
        if (!Error.IsEmpty())
        {
            const FString Message = FormatText(FARO_TEXT("MenuDemo", "OpcionesDanadas", "Las opciones guardadas no se pueden leer; se usan las de serie. {}"), Error);
            FARO_LOG(LogMenuDemo, Warning, "{}", Message);
            Speech->Announce(Message, AccessibilityKit::EAnnouncePriority::Polite, SpeechGroup);
        }
        Input->OnBindingsChanged.Add([this] { Options.RefreshBindings(); });
        Input->SetCaptureFilter([this](FKey Key) { return FilterCapture(Key); });
        SetSubtitleHandler([this](const FSubtitle& Subtitle) { Subtitles.Add(Subtitle, Settings); });
        Window->OnMessage.Add([this](uint32 Message, uintptr_t, intptr_t) { TrackMouse(Message); });
        Navigator.OnCancel.Add(
            [this]
            {
                if (!Options.GoBack())
                {
                    Close();
                }
            });
        Navigator.OnFocusChanged.Add([this](UWidget*) { bFocusChanged = true; });
        Navigator.OnFocusedValueChanged.Add([this](const FString& Value) { PendingValue = Value; });
        Window->AddSystemMenuCommand(FARO_TEXT("MenuDemo", "OrdenMenu", "Abrir o cerrar el &menú del juego\tEsc").ToString(), [this] { Toggle(); });
    }

    void FMenuDemo::Shutdown()
    {
        if (Root != nullptr)
        {
            SetSubtitleHandler(nullptr);
            Input->SetCaptureFilter(nullptr);
            if (SaveIn > 0.0)
            {
                Save();
            }
            Navigator.SetRoot(nullptr);
            Root->RemoveFromRoot();
            Root = nullptr;
            CancelButton = nullptr;
            Instructions = nullptr;
            CaptureFocus = nullptr;
            Elements.SetOverlay(nullptr);
            SubtitleBox->RemoveFromRoot();
            SubtitleBox = nullptr;
        }
        bOpen = false;
    }

    void FMenuDemo::Build()
    {
        auto* const Canvas = NewObject<UCanvasPanel>(nullptr, "MenuDePausa");
        Canvas->AddToRoot();
        Root = Canvas;
        SubtitleBox = NewObject<USubtitleBox>(nullptr, "SubtitulosDelJuego"); // aparte: se ven con el menú cerrado
        SubtitleBox->AddToRoot();
        Elements.SetOverlay(SubtitleBox); // también para el lector y su línea braille; no se anuncian: ya se oyen

        auto* const Box = Canvas->Add<UVerticalBox>("Caja");
        Box->AccessibleName = FARO_TEXT("MenuDemo", "Titulo", "Menú de pausa");
        Box->bDrawBackground = true;
        Box->ContentPadding = 8.0f;
        Box->Slot.Anchor = FVector2(0.5f, 0.5f);
        Box->Slot.Alignment = FVector2(0.5f, 0.5f);
        Box->Slot.Size = FVector2(560.0f, 0.0f);

        // Todo va dentro, también el título y los botones del final: con el menú al 200 % en una ventana baja,
        // lo que quedara fijo no dejaría sitio a las opciones.
        auto* const Scroll = Box->Add<UScrollBox>("Opciones");
        Scroll->AccessibleName = FARO_TEXT("MenuDemo", "Opciones", "Opciones");
        Scroll->Slot.Fill = 1.0f; // cede sitio al aviso de abajo
        Scroll->ContentPadding = 4.0f;

        MainPage = Scroll->Add<UVerticalBox>("Principal");
        auto* const Header = MainPage->Add<UHorizontalBox>("Cabecera");
        Header->Slot.Padding = 8.0f;
        auto* const Picture = Header->Add<UImage>("Imagen");
        Picture->AccessibleName = FARO_TEXT("MenuDemo", "Imagen", "Franjas rojas y blancas del faro");
        Picture->Size = FVector2(32.0f, 64.0f);
        Picture->Slot.VerticalAlign = EWidgetAlign::Center;
        auto Texture = std::make_shared<Renderer::FTextureData>();
        FString Error;
        if (Renderer::LoadTextureFromFile(FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra_Torre.png", *Texture, Error))
        {
            Picture->Texture = std::move(Texture);
        }
        else
        {
            FARO_LOG(LogMenuDemo, Warning, "El menú no tiene imagen: {}", Error);
            Picture->Visibility = EWidgetVisibility::Collapsed; // sin imagen, su nombre describiría algo que no está
        }
        auto* const Title = Header->Add<UTextBlock>("Titulo");
        Title->Text = FARO_TEXT("MenuDemo", "Titulo", "Menú de pausa");
        Title->TextSize = 28.0f;
        Title->bBold = true;
        Title->Slot.Fill = 1.0f;
        Title->Slot.Padding = 12.0f;
        Title->Slot.VerticalAlign = EWidgetAlign::Center;

        const auto AddOption = [this]<typename T>(std::type_identity<T>, const char* Name)
        {
            T* const Widget = MainPage->Add<T>(Name);
            Widget->Slot.Padding = 12.0f; // deja sitio al marco de foco
            return Widget;
        };

        auto* const Continue = AddOption(std::type_identity<UButton>(), "Continuar");
        Continue->Label = FARO_TEXT("MenuDemo", "Continuar", "Continuar");
        Continue->OnClicked.Add(
            [this]
            {
                Callbacks.ResumeOnClose();
                Close();
            });

        Beacons = AddOption(std::type_identity<UProgressBar>(), "Balizas");
        Beacons->Label = FARO_TEXT("MenuDemo", "Balizas", "Balizas visitadas");

        if (!Game->GetInstructions().IsEmpty())
        {
            // Escritas para releerlas, y con un botón que las dice: un texto no recibe el foco.
            auto* const Read = AddOption(std::type_identity<UButton>(), "LeerInstrucciones");
            Read->Label = FARO_TEXT("MenuDemo", "LeerInstrucciones", "Leer las instrucciones");
            Read->OnClicked.Add([this] { Speech->Announce(Game->GetInstructions(), AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Instrucciones"); });
            Instructions = AddOption(std::type_identity<UTextBlock>(), "Instrucciones");
        }

        if (Game->CanSaveGame())
        {
            auto* const Save = AddOption(std::type_identity<UButton>(), "GuardarPartida");
            Save->Label = FARO_TEXT("Partida", "BotonGuardar", "Guardar la partida");
            // También escrito en el menú: tapa la franja donde sale el último aviso.
            Save->OnClicked.Add(
                [this]
                {
                    Game->SaveGame();
                    ShowMessage(Game->GetLastMessage());
                });
            auto* const Load = AddOption(std::type_identity<UButton>(), "CargarPartida");
            Load->Label = FARO_TEXT("Partida", "BotonCargar", "Cargar la partida");
            Load->AccessibleDescription = FARO_TEXT("Partida", "BotonCargarAyuda", "Vuelve a donde se guardó y se pierde lo hecho después.");
            Load->OnClicked.Add(
                [this]
                {
                    Game->LoadGameFromMenu();
                    ShowMessage(Game->GetLastMessage());
                });
        }

        OptionsButton = AddOption(std::type_identity<UButton>(), "AbrirOpciones");
        OptionsButton->Label = FARO_TEXT("MenuDemo", "Opciones", "Opciones");
        OptionsButton->AccessibleDescription = FARO_TEXT("MenuDemo", "OpcionesAyuda", "Subtítulos, visión, juego, sonido, controles y narrador.");
        OptionsButton->OnClicked.Add(
            [this]
            {
                MainPage->Visibility = EWidgetVisibility::Collapsed;
                Options.Open();
            });

        auto* const Help = AddOption(std::type_identity<UTextBlock>(), "Ayuda");
        Help->Text = FARO_TEXT("MenuDemo", "Ayuda",
                               "Teclado: tabulador o flechas para moverse, Intro o Espacio para elegir, Escape para volver. "
                               "Mando: cruceta o palanca izquierda, A para elegir, B para volver y palanca derecha para desplazar. "
                               "Ratón: clic, arrastrar y rueda. F7 o LB leen el menú. F6 cambia cuándo habla el narrador; Ctrl o LT lo callan. Las opciones se guardan solas.");

        // Con letra grande, un aviso largo no puede dejar sin sitio a las opciones: pasa a desplazarse (UpdateView).
        MessageArea = Box->Add<UScrollBox>("ZonaAviso");
        MessageArea->AccessibleName = FARO_TEXT("MenuDemo", "Aviso", "Aviso");
        MessageText = MessageArea->Add<UTextBlock>("Aviso");
        MessageText->Slot.Padding = 8.0f;
        MessageArea->Visibility = EWidgetVisibility::Collapsed;

        // Fuera de la zona que se desplaza: quien solo usa el ratón tiene que verlo siempre.
        CancelButton = Box->Add<UButton>("CancelarTecla");
        CancelButton->Slot.Padding = 12.0f;
        CancelButton->Label = FARO_TEXT("Controles", "CancelarCambio", "Cancelar el cambio");
        CancelButton->Visibility = EWidgetVisibility::Collapsed;
        CancelButton->OnClicked.Add([this] { Input->CancelCapture(); }); // desde un lector; con el ratón pasa por FilterCapture

        auto* const Quit = AddOption(std::type_identity<UButton>(), "Salir");
        Quit->Label = FARO_TEXT("MenuDemo", "Salir", "Salir del juego");
        Quit->OnClicked.Add([this] { Callbacks.Quit(); });

        Options.Build(*Scroll, Settings, Input->GetConfig(), Input->GetMapper(), Navigator,
                      {.OnChanged =
                           [this]
                       {
                           ApplySettings();
                           SaveIn = SaveDelaySeconds;
                       },
                       .OnInputChanged = [this] { Input->Save(); },
                       .Mix = Callbacks.Mix,
                       .OnMixChanged = Callbacks.OnMixChanged,
                       .OnRemap = [this](const FRemapTarget& Target) { Input->StartCapture(Target); },
                       .OnResetControls = [this] { Input->ResetBindings(); },
                       .OnReset =
                           [this](bool bUndone)
                       {
                           const FString Message = (bUndone ? FARO_TEXT("MenuDemo", "RestablecidoDeshecho", "Las opciones vuelven a estar como antes.")
                                                            : FARO_TEXT("MenuDemo", "Restablecido", "Opciones restablecidas. El botón siguiente lo deshace."))
                                                       .ToString();
                           ShowMessage(Message);
                           Speech->Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, SpeechGroup);
                       },
                       .OnPageShown =
                           [this](const FText& Title)
                       {
                           PendingTitle = Title.ToString();
                           bFocusChanged = true;
                           MessageArea->Visibility = EWidgetVisibility::Collapsed; // hablaba de la página anterior
                       },
                       .OnClosed =
                           [this]
                       {
                           ShowMainPage();
                           PendingTitle = FARO_TEXT("MenuDemo", "Titulo", "Menú de pausa").ToString();
                           Navigator.SetFocus(OptionsButton);
                       }});
    }

    // Se fía de a quién manda Windows el ratón, y no de WindowFromPoint: las capas que dejan pasar los clics (lupas,
    // punteros ampliados y otras ayudas) salen ahí como si taparan la ventana, y el menú no respondería al ratón.
    void FMenuDemo::TrackMouse(uint32 Message)
    {
        if (Message == WM_MOUSELEAVE)
        {
            bMouseOver = false;
        }
        else if (Message == WM_MOUSEMOVE || Message == WM_LBUTTONDOWN || Message == WM_MOUSEWHEEL)
        {
            if (!bMouseOver)
            {
                TRACKMOUSEEVENT Track = {sizeof(Track), TME_LEAVE, static_cast<HWND>(Window->GetNativeHandle()), 0};
                TrackMouseEvent(&Track);
            }
            bMouseOver = true;
        }
    }

    void FMenuDemo::RefreshValues()
    {
        if (Instructions != nullptr)
        {
            Instructions->Text = FText::AsCultureInvariant(Game->GetInstructions()); // las teclas pueden haber cambiado
        }
        const int32 Total = Game->GetBeaconCount();
        const int32 Visited = Game->GetVisitedBeaconCount();
        Beacons->Percent = Total > 0 ? static_cast<float>(Visited) / static_cast<float>(Total) : 0.0f;
        Beacons->ValueText = FText::AsCultureInvariant(FormatText(FARO_TEXT("MenuDemo", "BalizasValor", "{} de {}"), Visited, Total));
    }

    void FMenuDemo::ShowMainPage()
    {
        Options.Close();
        MainPage->Visibility = EWidgetVisibility::Visible;
    }

    void FMenuDemo::ApplySettings()
    {
        Game->SetAccessibility(Settings);
        Game->SetMouseLookEnabled(Settings.bMouseLook);
        Speech->SetNarratorModeFromMenu(static_cast<AccessibilityKit::ENarratorMode>(Settings.NarratorMode)); // no hace nada si es el mismo
        Speech->GetNarrator().SetRate(Settings.NarratorRate);
        Speech->GetNarrator().SetVolume(Settings.NarratorVolume);
    }

    void FMenuDemo::Save()
    {
        SaveIn = 0.0;
        if (!SaveGameAccessibility(Settings))
        {
            const FString Message = FARO_TEXT("MenuDemo", "OpcionesNoGuardadas", "Las opciones no se han podido guardar en el disco.").ToString();
            FARO_LOG(LogMenuDemo, Warning, "{}", Message);
            ShowMessage(Message);
            Speech->Announce(Message, AccessibilityKit::EAnnouncePriority::Polite, SpeechGroup);
        }
    }

    void FMenuDemo::Tick(double DeltaSeconds)
    {
        if (Root == nullptr)
        {
            return;
        }
        UpdateCapture();
        // El modo del narrador se cambia también con F6, y mirar con el ratón, en el menú de la ventana.
        const auto Mode = static_cast<EMenuNarrator>(Speech->GetNarrator().GetMode());
        if (Mode != Settings.NarratorMode || Game->IsMouseLookEnabled() != Settings.bMouseLook)
        {
            Settings.NarratorMode = Mode;
            Settings.bMouseLook = Game->IsMouseLookEnabled();
            SaveIn = SaveDelaySeconds;
        }
        if (SaveIn > 0.0 && (SaveIn -= DeltaSeconds) <= 0.0)
        {
            Save();
        }
        if (!Callbacks.IsPaused())
        {
            Subtitles.Tick(static_cast<float>(DeltaSeconds) * Settings.GameSpeed);
        }
    }

    void FMenuDemo::UpdateCapture()
    {
        if (Input->IsCapturing())
        {
            // Un gatillo recién elegido sigue apretado al terminar: no debe callar ni leer nada hasta que se suelte.
            bSilenceHeld = true;
            bReadHeld = true;
        }
        const bool bShow = bOpen && Input->IsCapturing();
        if (bShow == (CancelButton->Visibility == EWidgetVisibility::Visible))
        {
            return;
        }
        if (bShow)
        {
            CaptureFocus = Navigator.GetFocus();
        }
        else if (bOpen && Navigator.GetFocus() == CancelButton)
        {
            Navigator.SetFocus(CaptureFocus); // el lector lo había llevado al botón, que desaparece
        }
        CancelButton->Visibility = bShow ? EWidgetVisibility::Visible : EWidgetVisibility::Collapsed;
    }

    ERemapPress FMenuDemo::FilterCapture(FKey Key) const
    {
        if (Key.GetDevice() != EKeyDevice::Mouse)
        {
            return ERemapPress::Use;
        }
        const FWidgetPointer Pointer = ReadPointer(static_cast<HWND>(Window->GetNativeHandle()), bMouseOver);
        if (!Pointer.bInside)
        {
            return ERemapPress::Ignore; // la barra de título, u otra ventana
        }
        const bool bOnCancel = bOpen && CancelButton->Visibility == EWidgetVisibility::Visible && CancelButton->GetGeometry().Contains(Pointer.Position);
        return bOnCancel ? ERemapPress::Cancel : ERemapPress::Use;
    }

    void FMenuDemo::Open()
    {
        if (bOpen || Root == nullptr)
        {
            return;
        }
        bOpen = true;
        MessageArea->Visibility = EWidgetVisibility::Collapsed;
        ShowMainPage();
        RefreshValues();
        Navigator.SetRoot(Root);
        Callbacks.OnOpenChanged(true);
        // El lector dirá por su cuenta el nombre del menú y dónde está el foco; al narrador hay que contárselo todo.
        const FString Status = Beacons->GetAccessibleInfo().ToSentence();
        Speech->AnnounceBoth(FormatText(FARO_TEXT("MenuDemo", "AbiertoLector", "Juego en pausa. {}"), Status),
                             FormatText(FARO_TEXT("MenuDemo", "Abierto", "Menú de pausa. Juego en pausa. {} {}"), Status, DescribeFocus()), SpeechGroup);
        bFocusChanged = false;
        PendingValue.Empty();
        PendingTitle.Empty();
    }

    void FMenuDemo::Close()
    {
        if (!bOpen)
        {
            return;
        }
        Input->CancelCapture(); // si no, el primer clic en el juego sería la tecla nueva
        bOpen = false;
        Navigator.SetRoot(nullptr);
        bFocusChanged = false;
        PendingValue.Empty();
        PendingTitle.Empty();
        Callbacks.OnOpenChanged(false);
        const FString Message = (Callbacks.IsPaused() ? FARO_TEXT("MenuDemo", "CerradoEnPausa", "Menú cerrado. El juego sigue en pausa; F5 lo reanuda.")
                                                 : FARO_TEXT("MenuDemo", "Cerrado", "Menú cerrado. Juego reanudado."))
                                    .ToString();
        Speech->AnnounceBoth(Message, Message, SpeechGroup); // corta la lectura de un control que ya no existe
    }

    FString FMenuDemo::DescribeFocus() const
    {
        const UWidget* const Focus = Navigator.GetFocus();
        return Focus != nullptr ? Focus->GetAccessibleInfo().ToSentence() : FString();
    }

    void FMenuDemo::FlushAnnouncements()
    {
        if (bOpen && bFocusChanged)
        {
            // Ya incluye el valor nuevo. El lector sabe la página por el grupo en el que entra; al narrador hay que decírsela.
            Speech->Narrate(PendingTitle.IsEmpty() ? DescribeFocus() : FString::Printf("{}. {}", PendingTitle, DescribeFocus()));
        }
        else if (bOpen && !PendingValue.IsEmpty())
        {
            Speech->Narrate(PendingValue);
        }
        bFocusChanged = false;
        PendingValue.Empty();
        PendingTitle.Empty();
    }

    void FMenuDemo::NarratePlace()
    {
        if (bOpen)
        {
            Speech->Narrate(FString::Printf("{}. {}", FARO_TEXT("MenuDemo", "Titulo", "Menú de pausa").ToString(), DescribeFocus()));
        }
    }

    void FMenuDemo::ShowMessage(const FString& Message)
    {
        if (bOpen)
        {
            MessageText->Text = FText::AsCultureInvariant(Message);
            MessageArea->Visibility = EWidgetVisibility::Visible;
        }
    }

    void FMenuDemo::AnnounceContents()
    {
        if (!bOpen)
        {
            return;
        }
        FString Message = DescribeFocus();
        const UWidget* const Focus = Navigator.GetFocus();
        // Cada elemento, una frase: sin el punto, el lector los diría de corrido.
        const auto Say = [&Message](const FString& Sentence)
        {
            if (Sentence.IsEmpty())
            {
                return;
            }
            Message += Message.IsEmpty() ? Sentence : FString(" ") + Sentence;
            if (const char Last = Sentence.View().back(); Last != '.' && Last != '?' && Last != '!')
            {
                Message += ".";
            }
        };
        const auto Append = [&Say, Focus](const auto& Self, const UWidget& Widget) -> void
        {
            if (Widget.Visibility != EWidgetVisibility::Visible)
            {
                return;
            }
            // Un adorno no se dice, pero lo que contiene sí: es lo que hace el árbol del lector.
            const EWidgetRole Role = Widget.bDecorative ? EWidgetRole::None : Widget.GetRole();
            if (Role == EWidgetRole::Text)
            {
                Say(Widget.GetAccessibleName()); // sin decir "texto": se oye que lo es
            }
            else if (Role != EWidgetRole::None && Role != EWidgetRole::Panel && Role != EWidgetRole::ScrollArea && &Widget != Focus)
            {
                Say(Widget.GetAccessibleInfo().ToSentence());
            }
            for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
            {
                if (const UWidget* const Child = Widget.GetChildAt(Index))
                {
                    Self(Self, *Child);
                }
            }
        };
        Append(Append, *Root);
        Speech->Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, SpeechGroup);
    }

    bool FMenuDemo::HandleInput(const FInputState& State, double Now, const FInputAccessibilityOptions& InputOptions)
    {
        if (!bOpen)
        {
            return false;
        }
        if (State.WasPressed(EKeys::GamepadStart))
        {
            Close(); // Start abre el menú y también lo cierra, aunque haya una lista desplegada
            return true;
        }
        ApplyInterfaceBindings(Input->GetConfig(), Input->GetMapper(), Navigator.Bindings);
        Navigator.Update(State, ReadPointer(static_cast<HWND>(Window->GetNativeHandle()), bMouseOver), Now, InputOptions);
        FlushAnnouncements();
        // Las mismas teclas que en el juego, también si se han cambiado. Si una sirve además para moverse por el menú, es del menú.
        const auto IsHeld = [this, &State](FName Action)
        {
            return Input->IsActionKeyDown(Action) &&
                   std::ranges::none_of(Navigator.Bindings, [&State](const FWidgetKeyBinding& Binding) { return State.IsDown(Binding.Key); });
        };
        const bool bRead = IsHeld("LeerEstado");
        if (bOpen && bRead && !bReadHeld)
        {
            AnnounceContents();
        }
        bReadHeld = bRead;
        const bool bSilence = IsHeld("CallarNarrador");
        if (bSilence && !bSilenceHeld)
        {
            Speech->GetNarrator().Silence();
        }
        bSilenceHeld = bSilence;
        return true;
    }

    void FMenuDemo::UpdateView(Renderer::FSceneViewport& View, const FSystemAccessibilitySettings& System)
    {
        Renderer::FUIDrawList List;
        const FVector2 Size(static_cast<float>(View.GetWidth()), static_cast<float>(View.GetHeight()));
        if (Root != nullptr && Size.X > 0.0f && Size.Y > 0.0f && (bOpen || !Subtitles.GetActive().empty()))
        {
            Theme = ApplyPlayerTheme(System.bHighContrast ? FWidgetTheme::MakeHighContrast(SystemColor(COLOR_WINDOW), SystemColor(COLOR_WINDOWTEXT),
                                                                                          SystemColor(COLOR_HIGHLIGHT), SystemColor(COLOR_HIGHLIGHTTEXT),
                                                                                          SystemColor(COLOR_GRAYTEXT))
                                                         : FWidgetTheme(),
                                     Settings);
            const FWidgetContext Context{Theme, View.GetUIRenderer(), Size, Window->GetDpiScale() * Settings.InterfaceScale, System.TextScale};
            POINT Corner = {}; // la vista empieza en la esquina de la ventana
            ClientToScreen(static_cast<HWND>(Window->GetNativeHandle()), &Corner);
            Elements.SetViewOrigin(FVector2(static_cast<float>(Corner.x), static_cast<float>(Corner.y)));
            PaintSubtitles(Context, List); // debajo del menú, que es lo que se está usando
            if (bOpen)
            {
                RefreshValues();
                Options.Refresh(System.bHighContrast);
                // Un tercio de la vista, como mucho. Lo que mide se sabe del fotograma anterior.
                MessageArea->Slot.Fill = MessageArea->GetDesiredSize().Y > Size.Y / 3.0f ? 0.5f : 0.0f;
                Navigator.Layout(Context);
                Navigator.Paint(Context, List);
            }
        }
        else if (SubtitleBox != nullptr)
        {
            SubtitleBox->Lines.clear(); // si no, el lector seguiría encontrando el último
        }
        View.SetUI(std::move(List));
    }

    void FMenuDemo::PaintSubtitles(const FWidgetContext& Context, Renderer::FUIDrawList& Out)
    {
        SubtitleBox->Lines.clear();
        // En cada fotograma: al girar, lo que estaba a la derecha deja de estarlo.
        const Audio::FAudioListener& Listener = Audio::FAudioEngine::Get().GetListener();
        const float Yaw = FMath::RadiansToDegrees(std::atan2(Listener.Forward.Y, Listener.Forward.X));
        for (const FSubtitle& Subtitle : Subtitles.GetActive())
        {
            SubtitleBox->Lines.push_back(MakeSubtitleLine(Subtitle, Settings, Listener.Location, Yaw));
        }
        if (SubtitleBox->Lines.empty())
        {
            return;
        }
        SubtitleBox->FontScale = Settings.SubtitleScale;
        SubtitleBox->Background = Settings.SubtitleBackground;
        const float Margin = Context.Px(24.0f);
        const float Width = Context.ViewSize.X * 0.8f;
        const float Height = FMath::Min(SubtitleBox->Measure(Context, Width).Y, Context.ViewSize.Y - 2.0f * Margin);
        SubtitleBox->Arrange(Context, {(Context.ViewSize.X - Width) * 0.5f, Context.ViewSize.Y - Margin - Height, Width, Height});
        SubtitleBox->Paint({Context, Out});
    }
}
