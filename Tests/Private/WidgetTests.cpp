// WidgetTests.cpp — pruebas de la interfaz de juego (12A): colocación, foco, teclado, mando, ratón, nombres
// accesibles y dibujo con Direct2D sobre WARP. Nada necesita ventana ni pantalla.
#include <algorithm>
#include <cmath>
#include <string>

#include "InputState.h"
#include "Object/GarbageCollector.h"
#include "RenderDevice.h"
#include "String/TextLocalization.h"
#include "TestFramework.h"
#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"
#include "UI/WidgetNavigation.h"
#include "UIRenderer.h"

using namespace Faro;

namespace
{
    // Cada letra mide media altura y las líneas se parten donde toque: medidas exactas y predecibles.
    class FFixedMeasurer final : public Renderer::IUITextMeasurer
    {
    public:
        FVector2 MeasureText(std::string_view Text, const Renderer::FUITextStyle& Style, float MaxWidth) override
        {
            if (Text.empty())
            {
                return FVector2();
            }
            const float Width = static_cast<float>(Text.size()) * Style.Size * 0.5f;
            const float Lines = std::ceil(Width / std::max(MaxWidth, 1.0f));
            return FVector2(std::min(Width, MaxWidth), Lines * Style.Size);
        }
    };

    FText Plain(const char* Text) { return FText::AsCultureInvariant(Text); }

    // Una pantalla con reloj propio: Step hace un fotograma.
    struct FScreen
    {
        UVerticalBox* Root = NewObject<UVerticalBox>();
        FWidgetNavigator Navigator;
        FWidgetTheme Theme;
        FFixedMeasurer Measurer;
        FInputState State;
        FInputAccessibilityOptions Options;
        FWidgetPointer Pointer{FVector2(-50.0f, -50.0f), false};
        FVector2 ViewSize{400.0f, 600.0f};
        double Now = 1.0;

        FScreen() { Root->AddToRoot(); }
        ~FScreen()
        {
            Navigator.SetRoot(nullptr);
            Root->RemoveFromRoot();
            CollectGarbage();
        }

        FWidgetContext Context(float Scale = 1.0f, float TextScale = 1.0f) { return {Theme, Measurer, ViewSize, Scale, TextScale}; }
        void Layout() { Navigator.Layout(Context()); }
        void Start()
        {
            Navigator.SetRoot(Root);
            Layout();
        }
        void Step(double Seconds = 0.016)
        {
            Now += Seconds;
            Navigator.Update(State, Pointer, Now, Options);
            State.EndFrame();
            Layout();
        }
        void Press(FKey Key)
        {
            State.SetButton(Key, true, Now);
            Step();
            State.SetButton(Key, false, Now);
            Step();
        }
        void MoveTo(FVector2 Position)
        {
            Pointer = {Position, true};
            Step();
        }
        void Click(FVector2 Position)
        {
            MoveTo(Position);
            Press(EKeys::MouseLeft);
        }
        UButton* AddButton(const char* Label)
        {
            UButton* const Button = Root->Add<UButton>(Label);
            Button->Label = Plain(Label);
            return Button;
        }
    };

    struct FSpanish
    {
        FString Previous = FTextLocalization::GetCurrentCulture();
        FSpanish() { FTextLocalization::SetCurrentCulture("es"); }
        ~FSpanish() { FTextLocalization::SetCurrentCulture(Previous); }
    };
}

// --- Colocación -------------------------------------------------------------------------------

FARO_TEST(Widgets, CajaVerticalReparteElSobrante)
{
    FScreen Screen;
    UButton* const Top = Screen.AddButton("A");
    UScrollBox* const Middle = Screen.Root->Add<UScrollBox>();
    Middle->Slot.Fill = 1.0f;
    UButton* const Bottom = Screen.AddButton("B");
    Screen.Start();
    FARO_EXPECT_NEAR(Top->GetGeometry().Height, 40.0f); // el mínimo que se pulsa bien
    FARO_EXPECT_NEAR(Middle->GetGeometry().Height, 520.0f);
    FARO_EXPECT_NEAR(Bottom->GetGeometry().Bottom(), 600.0f);
    FARO_EXPECT_NEAR(Top->GetGeometry().Width, 400.0f);
}

FARO_TEST(Widgets, CajaHorizontalReparteElAncho)
{
    FScreen Screen;
    UHorizontalBox* const Row = Screen.Root->Add<UHorizontalBox>();
    UImage* const Fixed = Row->Add<UImage>();
    Fixed->Size = FVector2(100.0f, 50.0f);
    UButton* const One = Row->Add<UButton>();
    UButton* const Two = Row->Add<UButton>();
    One->Slot.Fill = 1.0f;
    Two->Slot.Fill = 2.0f;
    Screen.Start();
    FARO_EXPECT_NEAR(One->GetGeometry().X, 100.0f);
    FARO_EXPECT_NEAR(One->GetGeometry().Width, 100.0f);
    FARO_EXPECT_NEAR(Two->GetGeometry().Width, 200.0f);
}

FARO_TEST(Widgets, CanvasNoDejaSalirANadie)
{
    FScreen Screen;
    UCanvasPanel* const Canvas = Screen.Root->Add<UCanvasPanel>();
    Canvas->Slot.Fill = 1.0f;
    UButton* const Centered = Canvas->Add<UButton>();
    Centered->Slot.Anchor = FVector2(0.5f, 0.5f);
    Centered->Slot.Alignment = FVector2(0.5f, 0.5f);
    Centered->Slot.Size = FVector2(200.0f, 100.0f);
    UButton* const Huge = Canvas->Add<UButton>();
    Huge->Slot.Size = FVector2(5000.0f, 5000.0f);
    Huge->Slot.Position = FVector2(300.0f, 300.0f);
    Screen.Start();
    FARO_EXPECT(Centered->GetGeometry().Center().X == 200.0f && Centered->GetGeometry().Center().Y == 300.0f);
    FARO_EXPECT(Huge->GetGeometry().X == 0.0f && Huge->GetGeometry().Right() == 400.0f && Huge->GetGeometry().Bottom() == 600.0f);
}

FARO_TEST(Widgets, EscalaYTamanoDeTexto)
{
    FScreen Screen;
    UTextBlock* const Text = Screen.Root->Add<UTextBlock>();
    Text->Text = Plain("Hola");
    Screen.Start();
    const float Normal = Text->GetDesiredSize().Y;
    Screen.Navigator.Layout(Screen.Context(1.5f, 2.0f));
    FARO_EXPECT_NEAR(Text->GetDesiredSize().Y, Normal * 3.0f);
}

FARO_TEST(Widgets, ColapsadoNoOcupaYOcultoSi)
{
    FScreen Screen;
    UButton* const First = Screen.AddButton("A");
    UButton* const Second = Screen.AddButton("B");
    First->Visibility = EWidgetVisibility::Hidden;
    Screen.Start();
    FARO_EXPECT_NEAR(Second->GetGeometry().Y, 40.0f);
    First->Visibility = EWidgetVisibility::Collapsed;
    Screen.Layout();
    FARO_EXPECT_NEAR(Second->GetGeometry().Y, 0.0f);
}

FARO_TEST(Widgets, ArbolSinCiclosYConRecolector)
{
    FScreen Screen;
    UVerticalBox* const Inner = Screen.Root->Add<UVerticalBox>();
    UButton* const Button = Inner->Add<UButton>();
    const TWeakObjectPtr<UButton> Weak = Button;
    CollectGarbage();
    FARO_EXPECT(Weak.Get() == Button);
    Screen.Root->AddChild(Button); // cambia de padre
    FARO_EXPECT(Inner->GetChildCount() == 0 && Button->GetParent() == Screen.Root);
    Screen.Root->RemoveChild(Button);
    CollectGarbage();
    FARO_EXPECT(Weak.Get() == nullptr);
}

// --- Foco con teclado y mando -----------------------------------------------------------------

FARO_TEST(Widgets, TabuladorRecorreTodoYDaLaVuelta)
{
    FScreen Screen;
    UButton* const A = Screen.AddButton("A");
    UButton* const B = Screen.AddButton("B");
    UButton* const Disabled = Screen.AddButton("C");
    Disabled->bEnabled = false;
    UButton* const D = Screen.AddButton("D");
    Screen.Start();
    FARO_EXPECT(Screen.Navigator.GetFocus() == A);
    Screen.Press(EKeys::Tab);
    FARO_EXPECT(Screen.Navigator.GetFocus() == B);
    Screen.Press(EKeys::Tab);
    FARO_EXPECT(Screen.Navigator.GetFocus() == D); // salta lo desactivado
    Screen.Press(EKeys::Tab);
    FARO_EXPECT(Screen.Navigator.GetFocus() == A);
    Screen.State.SetButton(EKeys::LeftShift, true, Screen.Now);
    Screen.Press(EKeys::Tab);
    FARO_EXPECT(Screen.Navigator.GetFocus() == D);
}

FARO_TEST(Widgets, FlechasYCrucetaVanAlMasCercano)
{
    FScreen Screen;
    UButton* const Top = Screen.AddButton("Arriba");
    UHorizontalBox* const Row = Screen.Root->Add<UHorizontalBox>();
    UButton* const Left = Row->Add<UButton>();
    UButton* const Right = Row->Add<UButton>();
    Left->Slot.Fill = Right->Slot.Fill = 1.0f;
    Screen.Start();
    Screen.Press(EKeys::Down);
    Screen.Navigator.SetFocus(Left);
    Screen.Press(EKeys::Right);
    FARO_EXPECT(Screen.Navigator.GetFocus() == Right);
    Screen.Press(EKeys::Right); // no hay nada más a la derecha: se queda
    FARO_EXPECT(Screen.Navigator.GetFocus() == Right);
    Screen.Press(EKeys::GamepadDPadUp);
    FARO_EXPECT(Screen.Navigator.GetFocus() == Top);
    Screen.Press(EKeys::Up); // arriba del todo da la vuelta: sin trampas de foco
    FARO_EXPECT(Screen.Navigator.GetFocus() == Right);
}

FARO_TEST(Widgets, AceptarYCancelarConTecladoYMando)
{
    FScreen Screen;
    int32 Clicks = 0;
    int32 Cancels = 0;
    Screen.AddButton("A")->OnClicked.Add([&Clicks] { ++Clicks; });
    Screen.Navigator.OnCancel.Add([&Cancels] { ++Cancels; });
    Screen.Start();
    for (const FKey Key : {EKeys::Enter, EKeys::SpaceBar, EKeys::GamepadA})
    {
        Screen.Press(Key);
    }
    FARO_EXPECT(Clicks == 3);
    Screen.Press(EKeys::Escape);
    Screen.Press(EKeys::GamepadB);
    FARO_EXPECT(Cancels == 2);
    // Alt+Intro es de la ventana (pantalla completa).
    Screen.State.SetButton(FKey(0xA4), true, Screen.Now);
    Screen.Press(EKeys::Enter);
    FARO_EXPECT(Clicks == 3);
}

FARO_TEST(Widgets, RepeticionConLosAjustesDelJugador)
{
    FScreen Screen;
    for (const char* const Label : {"A", "B", "C", "D", "E"})
    {
        Screen.AddButton(Label);
    }
    int32 Moves = 0;
    Screen.Start();
    Screen.Navigator.OnFocusChanged.Add([&Moves](UWidget*) { ++Moves; });
    Screen.Options.RepeatDelay = 1.0f;
    Screen.Options.RepeatInterval = 0.5f;
    Screen.State.SetButton(EKeys::Down, true, Screen.Now);
    Screen.Step();
    FARO_EXPECT(Moves == 1);
    Screen.Step(0.9);
    FARO_EXPECT(Moves == 1);
    Screen.Step(0.2);
    FARO_EXPECT(Moves == 2);
    Screen.Step(0.3);
    FARO_EXPECT(Moves == 2);
    Screen.Step(0.3);
    FARO_EXPECT(Moves == 3);
    Screen.State.ReleaseAll(Screen.Now); // Alt+Tab con la tecla pulsada
    Screen.Step(5.0);
    FARO_EXPECT(Moves == 3);
}

FARO_TEST(Widgets, PalancaConHisteresis)
{
    FScreen Screen;
    UButton* const A = Screen.AddButton("A");
    UButton* const B = Screen.AddButton("B");
    Screen.AddButton("C");
    Screen.Start();
    Screen.Step(); // la palanca pasa por el centro: hasta entonces no cuenta
    Screen.State.SetAxis(EKeys::GamepadLeftY, -0.45f);
    Screen.Step();
    FARO_EXPECT(Screen.Navigator.GetFocus() == A);
    Screen.State.SetAxis(EKeys::GamepadLeftY, -0.6f);
    Screen.Step();
    FARO_EXPECT(Screen.Navigator.GetFocus() == B);
    Screen.State.SetAxis(EKeys::GamepadLeftY, -0.45f); // temblor: no es otra pulsación
    Screen.Step();
    Screen.State.SetAxis(EKeys::GamepadLeftY, -0.6f);
    Screen.Step();
    FARO_EXPECT(Screen.Navigator.GetFocus() == B);
}

FARO_TEST(Widgets, ElFocoSobreviveAlDesactivar)
{
    FScreen Screen;
    Screen.AddButton("A");
    UButton* const B = Screen.AddButton("B");
    UButton* const C = Screen.AddButton("C");
    Screen.Start();
    Screen.Navigator.SetFocus(B);
    B->Visibility = EWidgetVisibility::Collapsed;
    Screen.Step();
    FARO_EXPECT(Screen.Navigator.GetFocus() == C);
}

FARO_TEST(Widgets, CerrarDesdeUnBotonNoRompeNada)
{
    FScreen Screen;
    Screen.AddButton("Cerrar")->OnClicked.Add([&Screen] { Screen.Navigator.SetRoot(nullptr); });
    Screen.Start();
    Screen.State.SetButton(EKeys::Enter, true, Screen.Now);
    Screen.State.SetButton(EKeys::Tab, true, Screen.Now); // en el mismo fotograma: ya no es para nadie
    Screen.Step();
    FARO_EXPECT(Screen.Navigator.GetFocus() == nullptr);
}

// --- ScrollBox --------------------------------------------------------------------------------

FARO_TEST(Widgets, ElFocoSeEnsenaAlDesplazar)
{
    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 200.0f);
    UScrollBox* const Scroll = Screen.Root->Add<UScrollBox>();
    Scroll->Slot.Fill = 1.0f;
    TArray<UButton*> Buttons;
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Buttons.push_back(Scroll->Add<UButton>());
        Buttons.back()->Slot.Padding = 12.0f;
    }
    UButton* const Footer = Screen.AddButton("Pie");
    Screen.Start();
    // Hacia abajo pasa por TODAS las filas, también las ocultas, antes de salir al pie.
    for (int32 Index = 1; Index < 10; ++Index)
    {
        Screen.Press(EKeys::Down);
        const FWidgetRect Ring = Buttons[static_cast<size_t>(Index)]->GetGeometry().Inflate(Screen.Theme.GetFocusExtent());
        FARO_EXPECT(Screen.Navigator.GetFocus() == Buttons[static_cast<size_t>(Index)]);
        FARO_EXPECT(Ring.Y >= Scroll->GetGeometry().Y - 0.01f && Ring.Bottom() <= Scroll->GetGeometry().Bottom() + 0.01f);
    }
    Screen.Press(EKeys::Down);
    FARO_EXPECT(Screen.Navigator.GetFocus() == Footer);
    Screen.Press(EKeys::Up); // vuelve a la última que se ve
    FARO_EXPECT(Screen.Navigator.GetFocus() == Buttons[9]);
    Screen.Navigator.SetFocus(Buttons[0]);
    Screen.Layout();
    FARO_EXPECT(Scroll->GetOffset() <= 12.0f); // como mucho, el relleno del propio botón
}

FARO_TEST(Widgets, TextoLargoSePuedeLeerConTeclado)
{
    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 200.0f);
    UScrollBox* const Scroll = Screen.Root->Add<UScrollBox>();
    Scroll->Slot.Fill = 1.0f;
    UTextBlock* const Text = Scroll->Add<UTextBlock>();
    Text->Text = Plain(std::string(2000, 'x').c_str());
    UButton* const Footer = Screen.AddButton("Pie");
    Screen.Start();
    Screen.Navigator.SetFocus(Scroll); // sin enfocables dentro, el foco es suyo
    FARO_EXPECT(Screen.Navigator.GetFocus() == Scroll);
    Screen.Press(EKeys::Down);
    FARO_EXPECT(Scroll->GetOffset() > 0.0f);
    Screen.Press(FKey(0x23)); // Fin
    FARO_EXPECT_NEAR(Scroll->GetOffset(), Scroll->GetMaxOffset());
    Screen.Press(EKeys::Down); // en el tope, el foco sigue su camino
    FARO_EXPECT(Screen.Navigator.GetFocus() == Footer);
    const float Offset = Scroll->GetOffset();
    Screen.State.SetAxis(EKeys::GamepadRightY, 1.0f);
    Screen.Step(0.05);
    FARO_EXPECT(Scroll->GetOffset() < Offset);
}

FARO_TEST(Widgets, RuedaYBarraDeDesplazamiento)
{
    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 200.0f);
    UScrollBox* const Scroll = Screen.Root->Add<UScrollBox>();
    Scroll->Slot.Fill = 1.0f;
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Scroll->Add<UButton>();
    }
    Screen.Start();
    Screen.MoveTo(FVector2(50.0f, 50.0f));
    Screen.State.AddRelative(EKeys::MouseWheelAxis, -1.0f);
    Screen.Step();
    FARO_EXPECT(Scroll->GetOffset() > 0.0f);
    const FWidgetRect Bar = Scroll->GetBarRect();
    Screen.MoveTo(Bar.Center());
    Screen.State.SetButton(EKeys::MouseLeft, true, Screen.Now);
    Screen.Step();
    Screen.MoveTo(FVector2(Bar.Center().X, Bar.Bottom() + 500.0f)); // fuera de la barra, sigue agarrada
    FARO_EXPECT_NEAR(Scroll->GetOffset(), Scroll->GetMaxOffset());
}

// --- Ratón y controles ------------------------------------------------------------------------

FARO_TEST(Widgets, ClicSoloSiSeSueltaEncima)
{
    FScreen Screen;
    int32 Clicks = 0;
    Screen.AddButton("A");
    UButton* const B = Screen.AddButton("B");
    B->OnClicked.Add([&Clicks] { ++Clicks; });
    Screen.Start();
    Screen.MoveTo(B->GetGeometry().Center());
    FARO_EXPECT(Screen.Navigator.GetFocus() != B); // pasar por encima no mueve el foco
    Screen.Press(EKeys::MouseLeft);
    FARO_EXPECT(Clicks == 1 && Screen.Navigator.GetFocus() == B);
    Screen.State.SetButton(EKeys::MouseLeft, true, Screen.Now);
    Screen.Step();
    Screen.MoveTo(FVector2(200.0f, 500.0f));
    Screen.State.SetButton(EKeys::MouseLeft, false, Screen.Now);
    Screen.Step();
    FARO_EXPECT(Clicks == 1);
    // Con el puntero fuera de la ventana, pulsar no cuenta aunque la posición coincida.
    Screen.Pointer = {B->GetGeometry().Center(), false};
    Screen.Press(EKeys::MouseLeft);
    FARO_EXPECT(Clicks == 1);
}

FARO_TEST(Widgets, DeslizadorConLosTresModos)
{
    FScreen Screen;
    USlider* const Slider = Screen.Root->Add<USlider>();
    Slider->Label = Plain("Volumen");
    Slider->StepSize = 0.1f;
    Slider->SetValue(0.5f);
    Screen.AddButton("B");
    Screen.Start();
    FString Said;
    Screen.Navigator.OnFocusedValueChanged.Add([&Said](const FString& Text) { Said = Text; });
    Screen.Press(EKeys::Right);
    FARO_EXPECT_NEAR(Slider->GetValue(), 0.6f);
    FARO_EXPECT(Said == FString("60 %") || Said == FString("60%"));
    Screen.Press(EKeys::GamepadDPadLeft);
    FARO_EXPECT_NEAR(Slider->GetValue(), 0.5f);
    const FWidgetRect Track = Slider->GetTrackRect();
    Screen.Click(FVector2(Track.X + Track.Width * 0.82f, Track.Center().Y));
    FARO_EXPECT_NEAR(Slider->GetValue(), 0.8f);
    for (int32 Index = 0; Index < 5; ++Index)
    {
        Screen.Press(EKeys::Right);
    }
    FARO_EXPECT_NEAR(Slider->GetValue(), 1.0f);
    FARO_EXPECT(Screen.Navigator.GetFocus() == Slider); // en el tope no se va a otro sitio
}

FARO_TEST(Widgets, CasillaConLosTresModos)
{
    FScreen Screen;
    UCheckBox* const Box = Screen.Root->Add<UCheckBox>();
    Box->Label = Plain("Subtítulos");
    Screen.Start();
    Screen.Press(EKeys::SpaceBar);
    FARO_EXPECT(Box->IsChecked());
    Screen.Press(EKeys::GamepadA);
    FARO_EXPECT(!Box->IsChecked());
    Screen.Click(Box->GetGeometry().Center());
    FARO_EXPECT(Box->IsChecked());
}

FARO_TEST(Widgets, ListaDesplegableConLosTresModos)
{
    FScreen Screen;
    UComboBox* const Combo = Screen.Root->Add<UComboBox>();
    Combo->Label = Plain("Dificultad");
    Combo->Options = {Plain("Baja"), Plain("Media"), Plain("Alta")};
    Combo->SetSelectedIndex(0);
    int32 UnderClicks = 0;
    UButton* const Under = Screen.AddButton("Debajo");
    Under->OnClicked.Add([&UnderClicks] { ++UnderClicks; });
    Screen.Start();

    Screen.Press(EKeys::Enter);
    FARO_EXPECT(Combo->IsOpen());
    Screen.Press(EKeys::Down);
    FARO_EXPECT(Combo->GetSelectedIndex() == 0); // recorrer no elige
    Screen.Press(EKeys::Escape);
    FARO_EXPECT(!Combo->IsOpen() && Combo->GetSelectedIndex() == 0);
    Screen.Press(EKeys::GamepadA);
    Screen.Press(EKeys::GamepadDPadDown);
    Screen.Press(EKeys::GamepadA);
    FARO_EXPECT(!Combo->IsOpen() && Combo->GetSelectedIndex() == 1);

    const FWidgetRect Box = Combo->GetGeometry();
    Screen.Click(FVector2(Box.Center().X, Box.Bottom() - 5.0f));
    FARO_EXPECT(Combo->IsOpen());
    const FWidgetRect Popup = Combo->GetPopupRect();
    Screen.Click(FVector2(Popup.Center().X, Popup.Bottom() - 5.0f)); // la última, que tapa al botón
    FARO_EXPECT(!Combo->IsOpen() && Combo->GetSelectedIndex() == 2 && UnderClicks == 0);

    Screen.Press(EKeys::Enter);
    Screen.Click(FVector2(200.0f, 590.0f)); // fuera: solo cierra
    FARO_EXPECT(!Combo->IsOpen() && Combo->GetSelectedIndex() == 2);
    Screen.Press(EKeys::Enter);
    Screen.Press(EKeys::Tab); // salir también la cierra
    FARO_EXPECT(!Combo->IsOpen() && Screen.Navigator.GetFocus() == Under);
}

FARO_TEST(Widgets, ListaLargaNoSaleDeLaVista)
{
    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 260.0f);
    UComboBox* const Combo = Screen.Root->Add<UComboBox>();
    for (int32 Index = 0; Index < 20; ++Index)
    {
        Combo->Options.push_back(Plain("Opción"));
    }
    Screen.Start();
    Screen.Press(EKeys::Enter);
    Screen.Press(FKey(0x23)); // Fin
    FARO_EXPECT(Combo->GetPopupRect().Bottom() <= 260.0f && Combo->GetPopupRect().Y >= 0.0f);
    Screen.Press(EKeys::Enter);
    FARO_EXPECT(Combo->GetSelectedIndex() == 19);
}

// Fallos encontrados al revisar la accesibilidad de la etapa.

FARO_TEST(Widgets, LaPalancaInclinadaNoCuentaAlAbrir)
{
    FScreen Screen;
    UButton* const First = Screen.AddButton("Uno");
    UButton* const Second = Screen.AddButton("Dos");
    Screen.State.SetAxis(EKeys::GamepadLeftY, -1.0f);
    Screen.Start();
    for (int32 Frame = 0; Frame < 100; ++Frame)
    {
        Screen.Step();
    }
    FARO_EXPECT(Screen.Navigator.GetFocus() == First);
    Screen.State.SetAxis(EKeys::GamepadLeftY, 0.0f);
    Screen.Step();
    Screen.State.SetAxis(EKeys::GamepadLeftY, -1.0f);
    Screen.Step();
    FARO_EXPECT(Screen.Navigator.GetFocus() == Second);
}

FARO_TEST(Widgets, ConElFocoFueraDeLaVistaAceptarSoloLoEnsena)
{
    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 200.0f);
    UScrollBox* const Scroll = Screen.Root->Add<UScrollBox>("Zona");
    Scroll->Slot.Fill = 1.0f;
    int32 Clicks = 0;
    for (const char* const Name : {"Uno", "Dos", "Tres", "Cuatro", "Cinco", "Seis", "Siete", "Ocho"})
    {
        UButton* const Button = Scroll->Add<UButton>(Name);
        Button->Label = Plain(Name);
        Button->OnClicked.Add([&Clicks] { ++Clicks; });
    }
    Screen.Start();
    Scroll->ScrollBy(10000.0f);
    Screen.Layout();
    Screen.Press(EKeys::Enter);
    FARO_EXPECT(Clicks == 0);
    FARO_EXPECT(Scroll->GetOffset() < 20.0f);
    Screen.Press(EKeys::Enter);
    FARO_EXPECT(Clicks == 1);
}

FARO_TEST(Widgets, UnAvisoNuevoNoTapaElFoco)
{
    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 200.0f);
    UScrollBox* const Scroll = Screen.Root->Add<UScrollBox>("Zona");
    Scroll->Slot.Fill = 1.0f;
    UButton* Last = nullptr;
    for (const char* const Name : {"Uno", "Dos", "Tres", "Cuatro", "Cinco", "Seis"})
    {
        Last = Scroll->Add<UButton>(Name);
        Last->Label = Plain(Name);
    }
    UTextBlock* const Message = Screen.Root->Add<UTextBlock>("Aviso");
    Message->Text = Plain("Un aviso");
    Message->Slot.Padding = 20.0f;
    Message->Visibility = EWidgetVisibility::Collapsed;
    Screen.Start();
    Screen.Navigator.SetFocus(Last);
    Screen.Layout();
    Message->Visibility = EWidgetVisibility::Visible;
    Screen.Layout();
    FARO_EXPECT(Last->GetGeometry().Bottom() <= Scroll->GetGeometry().Bottom() + 0.5f);
}

FARO_TEST(Widgets, UnCambioDeFueraNoConfundeAlAnuncio)
{
    FSpanish Spanish;
    FScreen Screen;
    UCheckBox* const Box = Screen.Root->Add<UCheckBox>("Casilla");
    Box->Label = Plain("Casilla");
    FString Heard;
    Screen.Navigator.OnFocusedValueChanged.Add([&Heard](const FString& Value) { Heard = Value; });
    Screen.Start();
    Box->SetChecked(true); // como si se cambiara desde el menú de la ventana
    Screen.Step();
    FARO_EXPECT(Heard.IsEmpty());
    Screen.Press(EKeys::SpaceBar);
    FARO_EXPECT(!Box->IsChecked());
    FARO_EXPECT(!Heard.IsEmpty());
}

FARO_TEST(Widgets, ListaLargaConRatonSinRueda)
{
    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 200.0f);
    UComboBox* const Combo = Screen.Root->Add<UComboBox>("Lista");
    Combo->Label = Plain("Lista");
    for (const char* const Name : {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j"})
    {
        Combo->Options.push_back(Plain(Name));
    }
    Combo->SetSelectedIndex(0);
    Screen.Start();
    Screen.Press(EKeys::Enter);
    const FWidgetRect Popup = Combo->GetPopupRect();
    // La flecha de bajar está en la mitad inferior del borde derecho.
    for (int32 Click = 0; Click < 9; ++Click)
    {
        Screen.Click(FVector2(Popup.Right() - 5.0f, Popup.Bottom() - 5.0f));
    }
    FARO_EXPECT(Combo->IsOpen());
    Screen.Click(FVector2(Popup.X + 10.0f, Popup.Bottom() - 5.0f));
    FARO_EXPECT(!Combo->IsOpen());
    FARO_EXPECT(Combo->GetSelectedIndex() == 9);
}

// --- Accesibilidad ----------------------------------------------------------------------------

FARO_TEST(Widgets, NombreRolEstadoYValor)
{
    const FSpanish Spanish;
    FScreen Screen;
    UCheckBox* const Box = Screen.Root->Add<UCheckBox>();
    Box->Label = Plain("Subtítulos");
    Box->AccessibleDescription = Plain("Escribe los diálogos.");
    Box->SetChecked(true);
    FARO_EXPECT(Box->GetAccessibleInfo().ToSentence() == FString("Subtítulos, casilla, activada. Escribe los diálogos."));
    Screen.Root->bEnabled = false; // cuenta también el padre
    FARO_EXPECT(Box->GetAccessibleInfo().State == FString("activada, no disponible"));
    UComboBox* const Combo = Screen.Root->Add<UComboBox>();
    Combo->Label = Plain("Color");
    Combo->Options = {Plain("Rojo")};
    Combo->AccessibleName = Plain("Color del marco");
    FARO_EXPECT(Combo->GetAccessibleInfo().Name == FString("Color del marco"));
    FARO_EXPECT(Combo->GetValueText() == FString("sin elegir"));
    UProgressBar* const Progress = Screen.Root->Add<UProgressBar>();
    Progress->Percent = 0.25f;
    FARO_EXPECT(Progress->GetValueText() == FString("25 %"));
}

FARO_TEST(Widgets, SenalaLoQueNoTieneNombre)
{
    FScreen Screen;
    Screen.AddButton("Bien");
    Screen.Root->Add<UButton>();
    UImage* const Ornament = Screen.Root->Add<UImage>();
    Ornament->bDecorative = true;
    Screen.Root->Add<UImage>();
    TArray<FString> Problems;
    FindWidgetAccessibilityProblems(*Screen.Root, Problems);
    FARO_EXPECT(Problems.size() == 2);
}

FARO_TEST(Widgets, MarcoDeFocoSiempreVisible)
{
    FWidgetTheme Theme;
    Theme.FocusThickness = 0.5f;
    FARO_EXPECT_NEAR(Theme.GetFocusThickness(), 3.0f);
    // El filete contrasta con el marco sea cual sea su color: sobre cualquier fondo, uno de los dos se ve.
    for (const FColor Color : {FColor(255, 214, 0), FColor(128, 128, 128), FColor(0, 0, 160), FColor(255, 255, 255), FColor(0, 0, 0)})
    {
        Theme.Focus = Color;
        FARO_EXPECT(FLinearColor::ContrastRatio(Color.ToLinear(), Theme.GetFocusOutlineColor().ToLinear()) >= 4.5f);
    }
    const FWidgetTheme Default;
    FARO_EXPECT(FLinearColor::ContrastRatio(Default.Text.ToLinear(), Default.Fill.ToLinear()) >= 4.5f);
    FARO_EXPECT(FLinearColor::ContrastRatio(Default.TextDisabled.ToLinear(), Default.Fill.ToLinear()) >= 4.5f);
    FARO_EXPECT(FLinearColor::ContrastRatio(Default.AccentText.ToLinear(), Default.Accent.ToLinear()) >= 4.5f);
    FARO_EXPECT(FLinearColor::ContrastRatio(Default.Border.ToLinear(), Default.Fill.ToLinear()) >= 3.0f);
}

// --- Dibujo real ------------------------------------------------------------------------------

FARO_TEST(Widgets, DibujoConWarp)
{
    Renderer::FRenderDeviceDesc Desc;
    Desc.bUseWarp = true;
    Renderer::FRenderDevice Device;
    Renderer::FRenderTarget Target;
    FARO_EXPECT(Device.Initialize(Desc) && Target.Create(Device.GetDevice(), 400, 200, false));

    FScreen Screen;
    Screen.ViewSize = FVector2(400.0f, 200.0f);
    UButton* const Button = Screen.AddButton("Hola");
    Button->Slot.Padding = 40.0f;
    Screen.Navigator.SetRoot(Screen.Root);
    Renderer::FUIRenderer UI;
    const FWidgetContext Context{Screen.Theme, UI, Screen.ViewSize, 1.0f, 1.0f};
    Screen.Navigator.Layout(Context);
    Renderer::FUIDrawList List;
    Screen.Navigator.Paint(Context, List);

    const auto Read = [&](TArray<FColor>& Pixels)
    {
        Target.Clear(Device.GetContext(), FLinearColor::Black);
        return UI.Render(Target, List) && Target.ReadPixels(Device.GetDevice(), Device.GetContext(), Pixels);
    };
    TArray<FColor> Pixels;
    FARO_EXPECT(Read(Pixels));
    if (Pixels.size() != 400u * 200u)
    {
        return;
    }
    const auto Has = [&Pixels](FColor Color) { return std::ranges::count(Pixels, Color); };
    FARO_EXPECT(Has(Screen.Theme.Focus) > 1000); // el marco
    FARO_EXPECT(Has(Screen.Theme.Fill) > 1000);  // el fondo del botón
    FARO_EXPECT(Has(Screen.Theme.Text) > 10);    // las letras
    FARO_EXPECT(Pixels[0] == FColor::Black);     // fuera no se toca nada

    // Al perder el dispositivo se suelta todo y el siguiente dibujo lo rehace.
    UI.ReleaseTarget();
    FARO_EXPECT(Read(Pixels) && Has(Screen.Theme.Focus) > 1000);
    // El texto medido con DirectWrite crece con el tamaño de letra y se parte si no cabe.
    Renderer::FUITextStyle Style;
    const FVector2 OneLine = UI.MeasureText("Menú de pausa", Style, 1000.0f);
    FARO_EXPECT(UI.MeasureText("Menú de pausa", Style, OneLine.X * 0.7f).Y > OneLine.Y);
    Style.Size *= 2.0f;
    FARO_EXPECT(UI.MeasureText("Menú de pausa", Style, 1000.0f).X > OneLine.X * 1.8f);
    UI.ReleaseTarget();
}
