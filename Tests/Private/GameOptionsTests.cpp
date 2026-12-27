// GameOptionsTests.cpp — opciones del jugador, subtítulos, remapeo y menú de opciones (12D).
#include <algorithm>
#include <filesystem>

#include "Accessibility/GameAccessibilitySettings.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Input/InputRemapping.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "UI/ControlWidgets.h"
#include "UI/OptionsMenu.h"
#include "UI/PanelWidgets.h"
#include "UI/Subtitles.h"

using namespace Faro;

namespace
{
    // Los controles de verdad, los de Content/Config/Controles.json.
    struct FControls
    {
        FInputConfig Config;
        std::vector<std::unique_ptr<FInputMappingContext>> Contexts;
        FInputMapper Mapper;
        FInputRemapSession Session{Mapper, Config};
        FInputState State;
        double Now = 100.0;

        FControls()
        {
            FString Error;
            FARO_EXPECT(LoadInputConfig(GetInputConfigFile(), Config, Error));
            Config.Apply(Mapper, Contexts);
        }
        [[nodiscard]] FKey GetKey(const char* Context, const char* Action, int32 Slot) const
        {
            const FInputMappingContext* const Found = Mapper.FindContext(Context);
            const FKeyMapping* const Mapping = Found != nullptr ? Found->FindMapping(Action, Slot) : nullptr;
            return Mapping != nullptr ? Mapping->Key : FKey();
        }
        // Un fotograma sin nada, y otro con la tecla.
        FRemapEvent Press(FKey Key)
        {
            static_cast<void>(Session.Update(State, Now += 0.02));
            State.SetButton(Key, true, Now);
            const FRemapEvent Event = Session.Update(State, Now += 0.02);
            State.SetButton(Key, false, Now);
            State.EndFrame();
            return Event;
        }
    };

    struct FMenu
    {
        FControls Controls;
        FGameAccessibilitySettings Settings;
        UScrollBox* Root = NewObject<UScrollBox>(nullptr, "Raiz");
        FWidgetNavigator Navigator;
        FOptionsMenu Options;
        int32 Changes = 0;
        int32 Closed = 0;
        TArray<FRemapTarget> Remaps;

        FMenu()
        {
            Root->AddToRoot();
            Options.Build(*Root, Settings, Controls.Config, Controls.Mapper, Navigator,
                          {.OnChanged = [this] { ++Changes; },
                           .OnRemap = [this](const FRemapTarget& Target) { Remaps.push_back(Target); },
                           .OnClosed = [this] { ++Closed; }});
            Navigator.SetRoot(Root);
            Options.Open();
        }
        ~FMenu()
        {
            Navigator.SetRoot(nullptr);
            Root->RemoveFromRoot();
            CollectGarbage();
        }
        // Baja con el tabulador hasta el control con ese nombre. Falso si no se llega.
        bool GoTo(const char* Name)
        {
            for (int32 Step = 0; Step < 200; ++Step)
            {
                if (Navigator.GetFocus() != nullptr && Navigator.GetFocus()->GetName() == FName(Name))
                {
                    return true;
                }
                Navigator.DoAction(EWidgetAction::Next);
            }
            return false;
        }
    };
}

FARO_TEST(GameOptions, SettingsRoundTrip)
{
    const std::filesystem::path Directory = std::filesystem::temp_directory_path() / "FaroGameOptionsTest";
    std::filesystem::remove_all(Directory);
    std::filesystem::create_directories(Directory);
    FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
    FARO_EXPECT(FileSystem.Mount("/OpcionesPrueba", Directory));
    constexpr std::string_view Path = "/OpcionesPrueba/Opciones.json";

    FString Error;
    FGameAccessibilitySettings Loaded;
    FARO_EXPECT(!LoadGameAccessibility(Loaded, Error, Path)); // la primera vez no hay archivo, y no es un fallo
    FARO_EXPECT(Error.IsEmpty());

    FGameAccessibilitySettings Saved;
    Saved.SubtitleScale = 2.0f;
    Saved.ColorBlindMode = EColorBlindMode::Tritanopia;
    Saved.GameSpeed = 0.5f;
    Saved.NarratorMode = EMenuNarrator::Off;
    FARO_EXPECT(SaveGameAccessibility(Saved, Path));
    FARO_EXPECT(LoadGameAccessibility(Loaded, Error, Path));
    FARO_EXPECT_NEAR(Loaded.SubtitleScale, 2.0f);
    FARO_EXPECT(Loaded.ColorBlindMode == EColorBlindMode::Tritanopia);
    FARO_EXPECT_NEAR(Loaded.GameSpeed, 0.5f);
    FARO_EXPECT(Loaded.NarratorMode == EMenuNarrator::Off);

    // Editado a mano con valores imposibles: el juego no debe quedarse parado.
    Saved.GameSpeed = 0.0f;
    Saved.InterfaceScale = 50.0f;
    FARO_EXPECT(SaveGameAccessibility(Saved, Path));
    FARO_EXPECT(LoadGameAccessibility(Loaded, Error, Path));
    FARO_EXPECT_NEAR(Loaded.GameSpeed, 0.3f);
    FARO_EXPECT_NEAR(Loaded.InterfaceScale, 2.0f);

    FARO_EXPECT(FileSystem.WriteTextFile(Path, "esto no es JSON"));
    FARO_EXPECT(!LoadGameAccessibility(Loaded, Error, Path));
    FARO_EXPECT(!Error.IsEmpty());
    FARO_EXPECT_NEAR(Loaded.GameSpeed, 1.0f);
    FileSystem.Unmount("/OpcionesPrueba");
    std::filesystem::remove_all(Directory);
}

FARO_TEST(GameOptions, CameraAndAim)
{
    FGameAccessibilitySettings Settings;
    FARO_EXPECT(Settings.ShouldReduceCameraMotion(true) && !Settings.ShouldReduceCameraMotion(false));
    Settings.CameraMotion = ECameraMotion::Reduced;
    FARO_EXPECT(Settings.ShouldReduceCameraMotion(false));
    Settings.CameraMotion = ECameraMotion::Full;
    FARO_EXPECT(!Settings.ShouldReduceCameraMotion(true));

    FARO_EXPECT(ComputeAimAssist(0.0f, 20.0f, 0.0f, 0.1f) == 0.0f);  // apagada
    FARO_EXPECT(ComputeAimAssist(0.0f, 90.0f, 1.0f, 0.1f) == 0.0f);  // demasiado lejos de donde se mira
    FARO_EXPECT_NEAR(ComputeAimAssist(0.0f, 20.0f, 1.0f, 0.1f), 9.0f, 0.01f);
    FARO_EXPECT_NEAR(ComputeAimAssist(0.0f, 2.0f, 1.0f, 0.1f), 2.0f, 0.01f); // no se pasa
    FARO_EXPECT(ComputeAimAssist(175.0f, -175.0f, 1.0f, 0.01f) > 0.0f);      // por el camino corto
}

FARO_TEST(GameOptions, SubtitleQueue)
{
    FGameAccessibilitySettings Settings;
    FSubtitleQueue Queue;
    Queue.Add({.Text = "crujido", .bSound = true}, Settings);
    FARO_EXPECT(Queue.GetActive().empty()); // los sonidos vienen apagados
    Queue.Add({.Speaker = "Farera", .Text = "Hola."}, Settings);
    FARO_EXPECT(Queue.GetActive().size() == 1);
    Queue.Tick(2.0f);
    FARO_EXPECT(Queue.GetActive().size() == 1);
    Queue.Tick(1.0f);
    FARO_EXPECT(Queue.GetActive().empty());

    // El mismo sonido no llena la pantalla, y un ruido deja sitio a una voz.
    Settings.bSoundSubtitles = true;
    Queue.Add({.Text = "pitido", .bSound = true, .Key = "Baliza"}, Settings);
    Queue.Add({.Text = "pitido", .bSound = true, .Key = "Baliza"}, Settings);
    FARO_EXPECT(Queue.GetActive().size() == 1);
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Queue.Add({.Text = FString::Printf("Frase {}", Index)}, Settings);
    }
    FARO_EXPECT(Queue.GetActive().size() == FSubtitleQueue::MaxVisible);
    FARO_EXPECT(std::ranges::none_of(Queue.GetActive(), &FSubtitle::bSound));
    FARO_EXPECT(FSubtitleQueue::ComputeDuration("Una frase bastante más larga, que cuesta más tiempo leer entera.") > FSubtitleQueue::ComputeDuration("No."));
}

FARO_TEST(GameOptions, SubtitleLine)
{
    FGameAccessibilitySettings Settings;
    const FSubtitle Subtitle{.Speaker = "Farera", .Text = "Sube.", .Location = FVector3(0.0f, 500.0f, 0.0f)};
    FSubtitleLine Line = MakeSubtitleLine(Subtitle, Settings, FVector3(), 0.0f);
    FARO_EXPECT(Line.Text.View().starts_with("Farera, ") && Line.Text.View().ends_with(": Sube."));
    FARO_EXPECT(Line.Angle.has_value());
    FARO_EXPECT_NEAR(Line.Angle.value_or(0.0f), 90.0f, 0.1f); // a la derecha
    FARO_EXPECT_NEAR(MakeSubtitleLine(Subtitle, Settings, FVector3(), 90.0f).Angle.value_or(9.0f), 0.0f, 0.1f); // tras girarse, delante
    Settings.bSubtitleDirection = false;
    Line = MakeSubtitleLine(Subtitle, Settings, FVector3(), 0.0f);
    FARO_EXPECT(Line.Text == FString("Farera: Sube.") && !Line.Angle);
    Settings.bSubtitleSpeaker = false;
    FARO_EXPECT(MakeSubtitleLine(Subtitle, Settings, FVector3(), 0.0f).Text == FString("Sube."));
    FARO_EXPECT(MakeSubtitleLine({.Text = "crujido", .bSound = true}, Settings, FVector3(), 0.0f).Text == FString("[crujido]"));
}

FARO_TEST(GameOptions, ConfigKeepsSlots)
{
    // Los remapeos guardados se refieren a la ranura: el archivo tiene que conservar el orden que tenía el código.
    const FControls Controls;
    FARO_EXPECT(Controls.GetKey("Juego", "Saltar", 0) == EKeys::SpaceBar);
    FARO_EXPECT(Controls.GetKey("Juego", "Saltar", 1) == EKeys::MouseRight);
    FARO_EXPECT(Controls.GetKey("Juego", "Saltar", 2) == EKeys::GamepadA);
    FARO_EXPECT(Controls.GetKey("Juego", "Mover", 6) == EKeys::MouseLeft);
    const FKeyMapping* const Back = Controls.Mapper.FindContext("Juego")->FindMapping("Mover", 1);
    FARO_EXPECT(Back != nullptr && Back->Modifiers.bInvert && Back->Modifiers.bToYAxis);
    FARO_EXPECT(Controls.Mapper.FindAction("Agacharse") != nullptr && Controls.Mapper.FindAction("Agacharse")->bAllowToggle);
    FARO_EXPECT(Controls.Mapper.FindAction("UIElegir") == nullptr); // las de los menús no son del juego
}

FARO_TEST(GameOptions, RemapsAnyAction)
{
    FControls Controls;
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Agacharse", 0}, Controls.Now).IsEmpty());
    // La tecla que abrió el cambio sigue pulsada: no cuenta.
    Controls.State.SetButton(EKeys::Enter, true, Controls.Now);
    FARO_EXPECT(Controls.Session.Update(Controls.State, Controls.Now).Result == ERemapResult::None);
    Controls.State.SetButton(EKeys::Enter, false, Controls.Now);
    Controls.State.EndFrame();
    // Las reservadas y los ejes no, y se puede seguir probando.
    FARO_EXPECT(Controls.Press(EKeys::Tab).Result == ERemapResult::Rejected);
    FARO_EXPECT(Controls.Session.IsActive());
    FARO_EXPECT(Controls.Press(EKeys::Letter('V')).Result == ERemapResult::Assigned);
    FARO_EXPECT(!Controls.Session.IsActive());
    FARO_EXPECT(Controls.GetKey("Juego", "Agacharse", 0) == EKeys::Letter('V'));
}

FARO_TEST(GameOptions, RemapIgnoresScreenReaderKeys)
{
    // Control calla al lector mientras lee la instrucción: ni se asigna ni se protesta.
    FControls Controls;
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Saltar", 0}, Controls.Now).IsEmpty());
    for (const int32 Code : {0x11, 0xA2, 0xA3, 0x2D, 0x14})
    {
        FARO_EXPECT(Controls.Press(FKey(static_cast<uint16>(Code))).Result == ERemapResult::None);
    }
    FARO_EXPECT(Controls.Session.IsActive());
}

FARO_TEST(GameOptions, RemapTakesTriggers)
{
    FControls Controls;
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Disparar", 1}, Controls.Now).IsEmpty());
    FARO_EXPECT(Controls.Press(EKeys::GamepadBack).Result == ERemapResult::Assigned);
    FARO_EXPECT(Controls.GetKey("Juego", "Disparar", 1) == EKeys::GamepadBack);
    // Y de vuelta: el gatillo no da eventos, solo un valor. Apretado a medias no cuenta.
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Disparar", 1}, Controls.Now).IsEmpty());
    FARO_EXPECT(Controls.Session.Update(Controls.State, Controls.Now).Result == ERemapResult::None);
    Controls.State.SetAxis(EKeys::GamepadRightTrigger, 0.2f);
    FARO_EXPECT(Controls.Session.Update(Controls.State, Controls.Now).Result == ERemapResult::None);
    Controls.State.SetAxis(EKeys::GamepadRightTrigger, 0.9f);
    FARO_EXPECT(Controls.Session.Update(Controls.State, Controls.Now).Result == ERemapResult::Assigned);
    FARO_EXPECT(Controls.GetKey("Juego", "Disparar", 1) == EKeys::GamepadRightTrigger);
    FARO_EXPECT(IsAnyButtonDown(Controls.State)); // sigue apretado: el juego debe esperar a que se suelte
}

FARO_TEST(GameOptions, RemapCancelsWithMouse)
{
    FControls Controls;
    ERemapPress Answer = ERemapPress::Ignore;
    Controls.Session.Filter = [&Answer](FKey Key) { return Key.GetDevice() == EKeyDevice::Mouse ? Answer : ERemapPress::Use; };
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Agacharse", 0}, Controls.Now).IsEmpty());
    FARO_EXPECT(Controls.Press(EKeys::MouseLeft).Result == ERemapResult::None); // en la barra de título
    FARO_EXPECT(Controls.Session.IsActive());
    Answer = ERemapPress::Cancel; // en el botón Cancelar
    FARO_EXPECT(Controls.Press(EKeys::MouseLeft).Result == ERemapResult::Cancelled);
    FARO_EXPECT(!Controls.Session.IsActive());
    FARO_EXPECT(Controls.GetKey("Juego", "Agacharse", 0) == EKeys::Letter('C'));
}

FARO_TEST(GameOptions, RemapSwapsConflicts)
{
    FControls Controls;
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Saltar", 0}, Controls.Now).IsEmpty());
    const FRemapEvent Event = Controls.Press(EKeys::Letter('E')); // la de Interactuar
    FARO_EXPECT(Event.Result == ERemapResult::Assigned);
    FARO_EXPECT(Event.Message.View().find("Interactuar") != std::string_view::npos);
    FARO_EXPECT(Controls.GetKey("Juego", "Saltar", 0) == EKeys::Letter('E'));
    FARO_EXPECT(Controls.GetKey("Juego", "Interactuar", 0) == EKeys::SpaceBar);

    // Los menús no compiten con el juego: Intro puede hacer las dos cosas.
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Disparar", 0}, Controls.Now).IsEmpty());
    FARO_EXPECT(Controls.Press(EKeys::Enter).Result == ERemapResult::Assigned);
    FARO_EXPECT(Controls.GetKey("Interfaz", "UIElegir", 0) == EKeys::Enter);

    // Sin ranura, la del dispositivo de la tecla nueva.
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Saltar", FRemapTarget::SameDevice}, Controls.Now).IsEmpty());
    FARO_EXPECT(Controls.Press(EKeys::GamepadY).Result == ERemapResult::Assigned);
    FARO_EXPECT(Controls.GetKey("Juego", "Saltar", 2) == EKeys::GamepadY);

    Controls.Mapper.ResetRemaps();
    FARO_EXPECT(Controls.GetKey("Juego", "Saltar", 0) == EKeys::SpaceBar);
}

FARO_TEST(GameOptions, RemapCancels)
{
    FControls Controls;
    FARO_EXPECT(Controls.Session.Start({"Sistema", "AbrirMenu", 0}, Controls.Now).IsEmpty()); // la salida de emergencia no se cambia
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Saltar", 0}, Controls.Now).IsEmpty());
    FARO_EXPECT(Controls.Press(EKeys::Escape).Result == ERemapResult::Cancelled);
    FARO_EXPECT(!Controls.Session.Start({"Juego", "Saltar", 0}, Controls.Now).IsEmpty());
    FARO_EXPECT(Controls.Session.Update(Controls.State, Controls.Now + FInputRemapSession::Timeout + 0.1).Result == ERemapResult::Cancelled);
    FARO_EXPECT(Controls.GetKey("Juego", "Saltar", 0) == EKeys::SpaceBar);
}

FARO_TEST(GameOptions, InterfaceKeysFollowRemap)
{
    FControls Controls;
    TArray<FWidgetKeyBinding> Bindings;
    const auto Does = [&Bindings](FKey Key)
    {
        const auto Found = std::ranges::find(Bindings, Key, &FWidgetKeyBinding::Key);
        return Found != Bindings.end() ? Found->Action : EWidgetAction::None;
    };
    ApplyInterfaceBindings(Controls.Config, Controls.Mapper, Bindings);
    FARO_EXPECT(Does(EKeys::Enter) == EWidgetAction::Accept);
    FARO_EXPECT(Controls.Mapper.Remap("Interfaz", "UIElegir", 0, EKeys::Letter('J')));
    ApplyInterfaceBindings(Controls.Config, Controls.Mapper, Bindings);
    FARO_EXPECT(Does(EKeys::Letter('J')) == EWidgetAction::Accept);
    // Aunque el ratón se lleve todas las teclas de elegir y volver, cada dispositivo conserva una.
    FARO_EXPECT(Controls.Mapper.Remap("Interfaz", "UIElegir", 2, EKeys::MouseLeft));
    FARO_EXPECT(Controls.Mapper.Remap("Interfaz", "UIVolver", 0, EKeys::MouseRight));
    ApplyInterfaceBindings(Controls.Config, Controls.Mapper, Bindings);
    FARO_EXPECT(Does(EKeys::Enter) == EWidgetAction::Accept && Does(EKeys::GamepadA) == EWidgetAction::Accept);
    FARO_EXPECT(Does(EKeys::GamepadB) == EWidgetAction::Cancel);
    // Pero si el jugador le ha dado otro uso, manda el suyo.
    FARO_EXPECT(Controls.Mapper.Remap("Interfaz", "UIAbajo", 0, EKeys::Enter));
    ApplyInterfaceBindings(Controls.Config, Controls.Mapper, Bindings);
    FARO_EXPECT(Does(EKeys::Enter) == EWidgetAction::Down);
    FARO_EXPECT(Does(EKeys::Tab) == EWidgetAction::Next && Does(EKeys::Escape) == EWidgetAction::Cancel);
}

FARO_TEST(GameOptions, MenuNamesEverything)
{
    const FMenu Menu;
    TArray<FString> Problems;
    FindWidgetAccessibilityProblems(*Menu.Root, Problems);
    for (const FString& Problem : Problems)
    {
        Tests::ReportFailure(__FILE__, __LINE__, Problem.ToStdString());
    }
}

FARO_TEST(GameOptions, MenuWorksWithKeyboard)
{
    FMenu Menu;
    FARO_EXPECT(Menu.GoTo("Juego"));
    Menu.Navigator.DoAction(EWidgetAction::Accept);
    FARO_EXPECT(Menu.Options.GetPage() == EOptionsPage::Game);
    FARO_EXPECT(Menu.GoTo("Velocidad"));
    Menu.Navigator.DoAction(EWidgetAction::Left);
    FARO_EXPECT_NEAR(Menu.Settings.GameSpeed, 0.9f, 0.001f);
    FARO_EXPECT(Menu.Changes == 1);
    // Refrescar no es elegir: no debe avisar ni guardar.
    Menu.Settings.GameSpeed = 0.5f;
    Menu.Options.Refresh(false);
    FARO_EXPECT(Menu.Changes == 1);

    // Volver deja el foco en el botón por el que se entró.
    FARO_EXPECT(Menu.Options.GoBack());
    FARO_EXPECT(Menu.Options.GetPage() == EOptionsPage::Index);
    FARO_EXPECT(Menu.Navigator.GetFocus() != nullptr && Menu.Navigator.GetFocus()->GetName() == FName("Juego"));
    FARO_EXPECT(Menu.Options.GoBack());
    FARO_EXPECT(Menu.Closed == 1 && !Menu.Options.IsOpen());
    FARO_EXPECT(!Menu.Options.GoBack());
}

FARO_TEST(GameOptions, ResetCanBeUndone)
{
    FMenu Menu;
    Menu.Settings.InterfaceScale = 2.0f;
    Menu.Controls.Mapper.GetOptions().bHoldToToggle = true;
    FARO_EXPECT(!Menu.GoTo("DeshacerRestablecer")); // sin nada que deshacer, no está
    FARO_EXPECT(Menu.GoTo("RestablecerTodo"));
    Menu.Navigator.DoAction(EWidgetAction::Accept);
    Menu.Navigator.DoAction(EWidgetAction::Accept); // dos veces sin querer
    FARO_EXPECT_NEAR(Menu.Settings.InterfaceScale, 1.0f);
    FARO_EXPECT(!Menu.Controls.Mapper.GetOptions().bHoldToToggle);
    FARO_EXPECT(Menu.GoTo("DeshacerRestablecer"));
    Menu.Navigator.DoAction(EWidgetAction::Accept);
    FARO_EXPECT_NEAR(Menu.Settings.InterfaceScale, 2.0f);
    FARO_EXPECT(Menu.Controls.Mapper.GetOptions().bHoldToToggle);
    FARO_EXPECT(Menu.Navigator.GetFocus() != nullptr && Menu.Navigator.GetFocus()->GetName() == FName("RestablecerTodo"));
}

FARO_TEST(GameOptions, MenuListsEveryRemappableKey)
{
    FMenu Menu;
    size_t Expected = 0;
    for (const FInputContextDesc& Context : Menu.Controls.Config.Contexts)
    {
        Expected += static_cast<size_t>(std::ranges::count_if(Context.Bindings, IsBindingRemappable));
    }
    Menu.Options.ShowPage(EOptionsPage::Controls);
    FARO_EXPECT(Menu.GoTo("Tecla_Saltar_0"));
    const FString Before = Menu.Navigator.GetFocus()->GetAccessibleName();
    Menu.Navigator.DoAction(EWidgetAction::Accept);
    FARO_EXPECT(Menu.Remaps.size() == 1 && Menu.Remaps[0].Action == FName("Saltar") && Menu.Remaps[0].Slot == 0);
    FARO_EXPECT(Menu.Controls.Mapper.Remap("Juego", "Saltar", 0, EKeys::Letter('V')));
    Menu.Options.RefreshBindings();
    FARO_EXPECT(Menu.Navigator.GetFocus()->GetAccessibleName() != Before);

    size_t Found = 0;
    const auto Count = [&Found](const auto& Self, const UWidget& Widget) -> void
    {
        Found += Widget.GetRole() == EWidgetRole::Button && Widget.GetName().ToString().View().starts_with("Tecla_") ? 1u : 0u;
        for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
        {
            Self(Self, *Widget.GetChildAt(Index));
        }
    };
    Count(Count, *Menu.Root);
    FARO_EXPECT(Found == Expected);
}
