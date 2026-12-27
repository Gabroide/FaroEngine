// AccessibilityAuditTests.cpp — reglas de accesibilidad que se pueden comprobar solas (etapa 15B).
//
// Las órdenes de verdad las revisa «Editor.exe --exportar-atajos», que tiene el registro completo: aquí se prueba que
// esa revisión encuentra cada fallo. Las opciones del juego sí se recorren enteras.
#include <windows.h>

#include <algorithm>
#include <set>
#include <string>

#include "AudioMixer.h"
#include "EditorCommands.h"
#include "Input/InputRemapping.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "UI/ControlWidgets.h"
#include "UI/OptionsMenu.h"
#include "UI/PanelWidgets.h"
#include "UI/Subtitles.h"
#include "WidgetAccessibility.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    FText Plain(const char* Text) { return FText::AsCultureInvariant(Text); }

    // El menú de opciones completo, con los volúmenes de un juego.
    struct FOptionsScreen
    {
        FInputConfig Config;
        FInputMapper Mapper;
        FGameAccessibilitySettings Settings;
        Audio::FAudioMixSettings Mix;
        TArray<int32> MixChanges;
        UScrollBox* Root = NewObject<UScrollBox>(nullptr, "Raiz");
        FWidgetNavigator Navigator;
        FOptionsMenu Options;

        FOptionsScreen()
        {
            Root->AddToRoot();
            Options.Build(*Root, Settings, Config, Mapper, Navigator, {.Mix = &Mix, .OnMixChanged = [this](int32 Group) { MixChanges.push_back(Group); }});
            Navigator.SetRoot(Root);
            Options.Open();
        }
        ~FOptionsScreen()
        {
            Navigator.SetRoot(nullptr);
            Root->RemoveFromRoot();
            CollectGarbage();
        }

        bool GoTo(const char* Name)
        {
            for (int32 Step = 0; Step < 100; ++Step)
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

FARO_TEST(AccessibilityAudit, CommandsNobodyCanFindAreReported)
{
    FCommandRegistry Registry;
    Registry.AddMenu("Ver", Plain("&Ver"));
    Registry.AddSubmenu(FCommandRegistry::RootMenu, "Ver");
    Registry.Register({.Id = "Bien", .Label = Plain("&Bien"), .Description = Plain("Hace algo."), .DefaultChord = {VK_F6}});
    Registry.AddMenuCommand("Ver", "Bien");
    FARO_EXPECT(Registry.FindAccessibilityProblems().empty());

    Registry.Register({.Id = "SinNombre", .Description = Plain("Hace algo.")});
    Registry.AddMenuCommand("Ver", "SinNombre");
    Registry.Register({.Id = "SinDescripcion", .Label = Plain("Misterio")});
    Registry.AddMenuCommand("Ver", "SinDescripcion");
    Registry.Register({.Id = "SinMenu", .Label = Plain("Escondida"), .Description = Plain("Solo con el teclado.")});
    Registry.Register({.Id = "Repetida", .Label = Plain("Repetida"), .Description = Plain("Hace algo."), .DefaultChord = {VK_F6}});
    Registry.AddMenuCommand("Ver", "Repetida");
    const TArray<FString> Problems = Registry.FindAccessibilityProblems();
    FARO_EXPECT(Problems.size() == 4);
    for (const char* const Text : {"SinNombre: no tiene nombre", "SinDescripcion: no tiene descripción", "SinMenu: no está", "Bien y Repetida: comparten"})
    {
        FARO_EXPECT(std::any_of(Problems.begin(), Problems.end(), [Text](const FString& Problem) { return Problem.Contains(Text); }));
    }
}

// Todo lo que recibe el foco en las opciones del juego tiene nombre y papel, y no hay dos controles que suenen igual.
FARO_TEST(AccessibilityAudit, EveryGameOptionHasItsOwnName)
{
    FOptionsScreen Screen;
    for (int32 Page = 0; Page < static_cast<int32>(EOptionsPage::Count); ++Page)
    {
        Screen.Options.ShowPage(static_cast<EOptionsPage>(Page));
        FARO_EXPECT(Screen.Options.GetPage() == static_cast<EOptionsPage>(Page));
        std::set<std::string> Names;
        std::set<const UWidget*> Seen;
        while (Screen.Navigator.GetFocus() != nullptr && Seen.insert(Screen.Navigator.GetFocus()).second)
        {
            const FWidgetAccessibleInfo Info = Screen.Navigator.GetFocus()->GetAccessibleInfo();
            FARO_EXPECT(!Info.Name.IsEmpty() && !Info.RoleName.IsEmpty());
            FARO_EXPECT(Names.insert(Info.Name.ToStdString()).second);
            Screen.Navigator.DoAction(EWidgetAction::Next);
        }
        FARO_EXPECT(!Seen.empty());
    }
}

// Solo con las acciones que da un mando: bajar un volumen, silenciarlo y restablecerlo todo.
FARO_TEST(AccessibilityAudit, VolumesWorkWithoutKeyboard)
{
    FOptionsScreen Screen;
    Screen.Options.ShowPage(EOptionsPage::Sound);
    FARO_EXPECT(Screen.GoTo("Volumen_1"));
    const int32 Before = Screen.Mix.MusicVolume;
    Screen.Navigator.DoAction(EWidgetAction::Left);
    FARO_EXPECT(Screen.Mix.MusicVolume == Before - 5);
    FARO_EXPECT(Screen.GoTo("Silencio_1"));
    Screen.Navigator.DoAction(EWidgetAction::Accept);
    FARO_EXPECT(Screen.Mix.bMusicMuted);
    FARO_EXPECT((Screen.MixChanges == TArray<int32>{1, 1}));

    // Lo que cambia por fuera (F9, + y −) se ve al refrescar, y refrescar no cuenta como cambio.
    Screen.Mix.MasterVolume = 40;
    Screen.Options.Refresh(false);
    FARO_EXPECT(Screen.GoTo("Volumen_0") && Cast<USlider>(Screen.Navigator.GetFocus())->GetValue() == 40.0f);
    FARO_EXPECT(Screen.MixChanges.size() == 2);

    Screen.Options.ShowPage(EOptionsPage::Index);
    FARO_EXPECT(Screen.GoTo("RestablecerTodo"));
    Screen.Navigator.DoAction(EWidgetAction::Accept);
    FARO_EXPECT(!Screen.Mix.bMusicMuted && Screen.Mix.MasterVolume == 100);
    FARO_EXPECT(Screen.GoTo("DeshacerRestablecer"));
    Screen.Navigator.DoAction(EWidgetAction::Accept);
    FARO_EXPECT(Screen.Mix.bMusicMuted && Screen.Mix.MasterVolume == 40);
}

// Con el menú cerrado, los subtítulos son texto para el lector y su línea braille, y no se llevan el foco.
FARO_TEST(AccessibilityAudit, SubtitlesAreReadableWithTheMenuClosed)
{
    FWidgetNavigator Navigator;
    FWidgetElementSource Source(Navigator);
    USubtitleBox* const Box = NewObject<USubtitleBox>();
    Box->AddToRoot();
    Source.SetOverlay(Box);
    FARO_EXPECT(Source.GetElementChildren(0).empty());

    Box->Lines.push_back({.Text = "Farera: Sube."});
    const TArray<uint64> Children = Source.GetElementChildren(0);
    FARO_EXPECT(Children.size() == 1);
    AccessibilityKit::FElementInfo Info;
    FARO_EXPECT(!Children.empty() && Source.GetElementInfo(Children.front(), Info));
    FARO_EXPECT(Info.Role == AccessibilityKit::EElementRole::Text && Info.Name == FString("Farera: Sube.") && !Info.bFocusable);
    FARO_EXPECT(Source.GetFocusedElement() == 0);

    Source.SetOverlay(nullptr);
    FARO_EXPECT(Source.GetElementChildren(0).empty());
    Box->RemoveFromRoot();
    CollectGarbage();
}
