// MenuDemo.cpp — implementación del menú de pausa de prueba (ver MenuDemo.h).
#include "MenuDemo.h"

#include <windows.h>

#include <cmath>
#include <iterator>

#include "GameDemo.h"
#include "GameSpeech.h"
#include "Log.h"
#include "Paths.h"
#include "SceneViewport.h"
#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"
#include "Window.h"

FARO_DECLARE_LOG_CATEGORY(LogMenuDemo);
FARO_DEFINE_LOG_CATEGORY(LogMenuDemo, Log);

namespace Faro
{
    namespace
    {
        constexpr float DefaultThickness = 4.0f;
        constexpr const char* SpeechGroup = "Faro.Menu";
        constexpr FColor FocusColors[] = {FColor(255, 214, 0), FColor(255, 255, 255), FColor(0, 229, 255), FColor(255, 128, 214)};
        constexpr float InterfaceScales[] = {1.0f, 1.25f, 1.5f, 2.0f};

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

    void FMenuDemo::Initialize(FWindow& InWindow, FGameDemo& InGame, FGameSpeech& InSpeech, FCallbacks InCallbacks)
    {
        Window = &InWindow;
        Game = &InGame;
        Speech = &InSpeech;
        Callbacks = std::move(InCallbacks);
        Build();
        Window->OnMessage.Add([this](uint32 Message, uintptr_t, intptr_t) { TrackMouse(Message); });
        Navigator.OnCancel.Add([this] { Close(); });
        Navigator.OnFocusChanged.Add([this](UWidget*) { bFocusChanged = true; });
        Navigator.OnFocusedValueChanged.Add([this](const FString& Value) { PendingValue = Value; });
        Window->AddSystemMenuCommand(FARO_TEXT("MenuDemo", "OrdenMenu", "Abrir o cerrar el &menú del juego\tEsc").ToString(), [this] { Toggle(); });
    }

    void FMenuDemo::Shutdown()
    {
        if (Root != nullptr)
        {
            Navigator.SetRoot(nullptr);
            Root->RemoveFromRoot();
            Root = nullptr;
        }
        bOpen = false;
    }

    void FMenuDemo::Build()
    {
        auto* const Canvas = NewObject<UCanvasPanel>(nullptr, "MenuDePausa");
        Canvas->AddToRoot();
        Root = Canvas;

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

        auto* const Header = Scroll->Add<UHorizontalBox>("Cabecera");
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

        const auto AddOption = [Scroll]<typename T>(std::type_identity<T>, const char* Name)
        {
            T* const Widget = Scroll->Add<T>(Name);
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

        MouseLook = AddOption(std::type_identity<UCheckBox>(), "MirarRaton");
        MouseLook->Label = FARO_TEXT("MenuDemo", "MirarRaton", "Mirar con el ratón");
        MouseLook->AccessibleDescription = FARO_TEXT("MenuDemo", "MirarRatonAyuda", "Si se desactiva, la vista solo gira con las flechas o la palanca derecha.");
        MouseLook->OnCheckedChanged.Add([this](bool bChecked) { Game->SetMouseLookEnabled(bChecked); });

        // El orden es el de ENarratorMode.
        NarratorMode = AddOption(std::type_identity<UComboBox>(), "Narrador");
        NarratorMode->Label = FARO_TEXT("MenuDemo", "Narrador", "Narrador integrado");
        NarratorMode->AccessibleDescription = FARO_TEXT("MenuDemo", "NarradorAyuda", "Lee el juego en voz alta. En automático, solo si no hay un lector de pantalla.");
        for (const AccessibilityKit::ENarratorMode Mode :
             {AccessibilityKit::ENarratorMode::Automatic, AccessibilityKit::ENarratorMode::Always, AccessibilityKit::ENarratorMode::Off})
        {
            NarratorMode->Options.push_back(FGameSpeech::GetModeName(Mode));
        }
        NarratorMode->OnSelectionChanged.Add([this](int32 Index) { Speech->SetNarratorModeFromMenu(static_cast<AccessibilityKit::ENarratorMode>(Index)); });
        const auto AddPercent = [&AddOption](const char* Name, const FText& Label)
        {
            USlider* const Slider = AddOption(std::type_identity<USlider>(), Name);
            Slider->Label = Label;
            Slider->MaxValue = 100.0f;
            Slider->StepSize = 10.0f;
            Slider->FormatValue = [](float Value) { return FormatText(FARO_TEXT("Widgets", "Porcentaje", "{} %"), std::lround(Value)); };
            return Slider;
        };
        NarratorRate = AddPercent("NarradorVelocidad", FARO_TEXT("MenuDemo", "NarradorVelocidad", "Velocidad del narrador"));
        NarratorRate->OnValueChanged.Add([this](float Value) { Speech->GetNarrator().SetRate(static_cast<int32>(std::lround(Value))); });
        NarratorVolume = AddPercent("NarradorVolumen", FARO_TEXT("MenuDemo", "NarradorVolumen", "Volumen del narrador"));
        NarratorVolume->MinValue = 10.0f; // a cero no se oiría cómo volver a subirlo; para callarlo está el modo
        NarratorVolume->OnValueChanged.Add([this](float Value) { Speech->GetNarrator().SetVolume(static_cast<int32>(std::lround(Value))); });

        InterfaceSize = AddOption(std::type_identity<UComboBox>(), "Tamano");
        InterfaceSize->Label = FARO_TEXT("MenuDemo", "Tamano", "Tamaño del menú");
        for (const float Scale : InterfaceScales)
        {
            InterfaceSize->Options.push_back(FText::AsCultureInvariant(FString::Printf("{} %", std::lround(Scale * 100.0f))));
        }
        InterfaceSize->SetSelectedIndex(0);

        FocusThickness = AddOption(std::type_identity<USlider>(), "GrosorFoco");
        FocusThickness->Label = FARO_TEXT("MenuDemo", "GrosorFoco", "Grosor del marco de foco");
        FocusThickness->MinValue = FWidgetTheme::MinFocusThickness;
        FocusThickness->MaxValue = 8.0f;
        FocusThickness->StepSize = 1.0f;
        FocusThickness->FormatValue = [](float Value)
        { return FormatText(FARO_TEXT("MenuDemo", "GrosorPixeles", "{} píxeles"), std::lround(Value)); };
        FocusThickness->SetValue(DefaultThickness);

        FocusColor = AddOption(std::type_identity<UComboBox>(), "ColorFoco");
        FocusColor->Label = FARO_TEXT("MenuDemo", "ColorFoco", "Color del marco de foco");
        FocusColor->Options = {FARO_TEXT("MenuDemo", "Amarillo", "Amarillo"), FARO_TEXT("MenuDemo", "Blanco", "Blanco"),
                               FARO_TEXT("MenuDemo", "Cian", "Cian"), FARO_TEXT("MenuDemo", "Rosa", "Rosa")};
        FocusColor->SetSelectedIndex(0);
        FocusColorNote = AddOption(std::type_identity<UTextBlock>(), "ColorFocoNota");
        FocusColorNote->Text = FARO_TEXT("MenuDemo", "ColorFocoContraste", "Con el alto contraste de Windows, el color lo decide Windows.");
        FocusColorNote->Visibility = EWidgetVisibility::Collapsed;

        auto* const Help = AddOption(std::type_identity<UTextBlock>(), "Ayuda");
        Help->Text = FARO_TEXT("MenuDemo", "Ayuda",
                               "Teclado: tabulador o flechas para moverse, Intro o Espacio para elegir, Escape para volver. "
                               "Mando: cruceta o palanca izquierda, A para elegir, B para volver y palanca derecha para desplazar. "
                               "Ratón: clic, arrastrar y rueda. F7 o LB leen el menú. F6 cambia cuándo habla el narrador; Ctrl o LT lo callan. Los cambios duran hasta cerrar el juego.");

        MessageText = Box->Add<UTextBlock>("Aviso");
        MessageText->Slot.Padding = 8.0f;
        MessageText->Visibility = EWidgetVisibility::Collapsed;

        // Uno debajo de otro: con letra grande, dos en una fila partirían las palabras.
        auto* const Reset = AddOption(std::type_identity<UButton>(), "Restablecer");
        Reset->Label = FARO_TEXT("MenuDemo", "Restablecer", "Restablecer");
        Reset->AccessibleDescription = FARO_TEXT("MenuDemo", "RestablecerAyuda", "Devuelve las opciones de este menú a su valor inicial.");
        Reset->OnClicked.Add([this] { ResetSettings(); });
        auto* const Quit = AddOption(std::type_identity<UButton>(), "Salir");
        Quit->Label = FARO_TEXT("MenuDemo", "Salir", "Salir del juego");
        Quit->OnClicked.Add([this] { Callbacks.Quit(); });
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
        const int32 Total = Game->GetBeaconCount();
        const int32 Visited = Game->GetVisitedBeaconCount();
        Beacons->Percent = Total > 0 ? static_cast<float>(Visited) / static_cast<float>(Total) : 0.0f;
        Beacons->ValueText = FText::AsCultureInvariant(FormatText(FARO_TEXT("MenuDemo", "BalizasValor", "{} de {}"), Visited, Total));
        MouseLook->SetChecked(Game->IsMouseLookEnabled()); // también se cambia en el menú de la ventana
        const AccessibilityKit::FNarrator& Narrator = Speech->GetNarrator(); // y el modo, con F6
        NarratorMode->SetSelectedIndex(static_cast<int32>(Narrator.GetMode()));
        NarratorRate->SetValue(static_cast<float>(Narrator.GetRate()));
        NarratorVolume->SetValue(static_cast<float>(Narrator.GetVolume()));
    }

    void FMenuDemo::ResetSettings()
    {
        MouseLook->SetChecked(true);
        InterfaceSize->SetSelectedIndex(0);
        FocusThickness->SetValue(DefaultThickness);
        FocusColor->SetSelectedIndex(0);
        NarratorMode->SetSelectedIndex(static_cast<int32>(AccessibilityKit::ENarratorMode::Automatic));
        NarratorRate->SetValue(static_cast<float>(AccessibilityKit::FNarrator::DefaultRate));
        NarratorVolume->SetValue(static_cast<float>(AccessibilityKit::FNarrator::DefaultVolume));
        const FString Message = FARO_TEXT("MenuDemo", "Restablecido", "Opciones del menú restablecidas.").ToString();
        ShowMessage(Message);
        Speech->Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, SpeechGroup);
    }

    void FMenuDemo::Open()
    {
        if (bOpen || Root == nullptr)
        {
            return;
        }
        bOpen = true;
        MessageText->Visibility = EWidgetVisibility::Collapsed;
        RefreshValues();
        Navigator.SetRoot(Root);
        Callbacks.OnOpenChanged(true);
        // El lector dirá por su cuenta el nombre del menú y dónde está el foco; al narrador hay que contárselo todo.
        const FString Status = Beacons->GetAccessibleInfo().ToSentence();
        Speech->AnnounceBoth(FormatText(FARO_TEXT("MenuDemo", "AbiertoLector", "Juego en pausa. {}"), Status),
                             FormatText(FARO_TEXT("MenuDemo", "Abierto", "Menú de pausa. Juego en pausa. {} {}"), Status, DescribeFocus()), SpeechGroup);
        bFocusChanged = false;
        PendingValue.Empty();
    }

    void FMenuDemo::Close()
    {
        if (!bOpen)
        {
            return;
        }
        bOpen = false;
        Navigator.SetRoot(nullptr);
        bFocusChanged = false;
        PendingValue.Empty();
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
            Speech->Narrate(DescribeFocus()); // ya incluye el valor nuevo
        }
        else if (bOpen && !PendingValue.IsEmpty())
        {
            Speech->Narrate(PendingValue);
        }
        bFocusChanged = false;
        PendingValue.Empty();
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
            MessageText->Visibility = EWidgetVisibility::Visible;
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
            if (Widget.Visibility != EWidgetVisibility::Visible || Widget.bDecorative)
            {
                return;
            }
            const EWidgetRole Role = Widget.GetRole();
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

    bool FMenuDemo::HandleInput(const FInputState& State, double Now, const FInputAccessibilityOptions& Options)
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
        Navigator.Update(State, ReadPointer(static_cast<HWND>(Window->GetNativeHandle()), bMouseOver), Now, Options);
        FlushAnnouncements();
        if (bOpen && State.WasPressed(EKeys::GamepadLeftShoulder))
        {
            AnnounceContents();
        }
        const bool bSilence = State.GetValue(EKeys::GamepadLeftTrigger) > 0.5f;
        if (bSilence && !bSilenceHeld)
        {
            Speech->GetNarrator().Silence();
        }
        bSilenceHeld = bSilence;
        return true;
    }

    void FMenuDemo::UpdateView(Renderer::FSceneViewport& View, const FSystemAccessibilitySettings& Settings)
    {
        Renderer::FUIDrawList List;
        if (bOpen && View.GetWidth() > 0 && View.GetHeight() > 0)
        {
            RefreshValues();
            POINT Corner = {}; // la vista empieza en la esquina de la ventana
            ClientToScreen(static_cast<HWND>(Window->GetNativeHandle()), &Corner);
            Elements.SetViewOrigin(FVector2(static_cast<float>(Corner.x), static_cast<float>(Corner.y)));
            Theme = Settings.bHighContrast
                        ? FWidgetTheme::MakeHighContrast(SystemColor(COLOR_WINDOW), SystemColor(COLOR_WINDOWTEXT), SystemColor(COLOR_HIGHLIGHT),
                                                         SystemColor(COLOR_HIGHLIGHTTEXT), SystemColor(COLOR_GRAYTEXT))
                        : FWidgetTheme();
            Theme.FocusThickness = FocusThickness->GetValue();
            const int32 ColorIndex = FMath::Clamp(FocusColor->GetSelectedIndex(), 0, static_cast<int32>(std::size(FocusColors)) - 1);
            if (!Settings.bHighContrast)
            {
                Theme.Focus = FocusColors[ColorIndex];
            }
            // En alto contraste los colores son los de Windows: elegir otro aquí no haría nada.
            FocusColor->bEnabled = !Settings.bHighContrast;
            FocusColorNote->Visibility = Settings.bHighContrast ? EWidgetVisibility::Visible : EWidgetVisibility::Collapsed;

            const int32 ScaleIndex = FMath::Clamp(InterfaceSize->GetSelectedIndex(), 0, static_cast<int32>(std::size(InterfaceScales)) - 1);
            const FWidgetContext Context{Theme, View.GetUIRenderer(),
                                         FVector2(static_cast<float>(View.GetWidth()), static_cast<float>(View.GetHeight())),
                                         Window->GetDpiScale() * InterfaceScales[ScaleIndex], Settings.TextScale};
            Navigator.Layout(Context);
            Navigator.Paint(Context, List);
        }
        View.SetUI(std::move(List));
    }
}
