// EditorCommandsTests.cpp — registro de Comandos del editor (etapa 03B).
//
// Lógica pura: acordes de teclas, conflictos de atajos, archivo de atajos en JSON, menús como
// única fuente y búsqueda difusa de la paleta.
#include <windows.h>

#include "EditorCommands.h"
#include "Serialization/Serialization.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    // Registro pequeño con menús, como el del editor.
    FCommandRegistry MakeRegistry(int32* Counter = nullptr)
    {
        FCommandRegistry Registry;
        Registry.AddMenu("Archivo", FText::AsCultureInvariant("&Archivo"));
        Registry.AddSubmenu(FCommandRegistry::RootMenu, "Archivo");
        Registry.AddMenu("Ver", FText::AsCultureInvariant("&Ver"));
        Registry.AddSubmenu(FCommandRegistry::RootMenu, "Ver");
        Registry.AddMenu("Ver.Mover", FText::AsCultureInvariant("&Mover panel activo a"));
        Registry.AddSubmenu("Ver", "Ver.Mover");

        Registry.Register({.Id = "Archivo.Guardar",
                           .Label = FText::AsCultureInvariant("&Guardar"),
                           .DefaultChord = {'S', FKeyChord::Control},
                           .Execute = [Counter] { if (Counter != nullptr) { ++*Counter; } }});
        Registry.AddMenuCommand("Archivo", "Archivo.Guardar");
        Registry.Register({.Id = "Archivo.Abrir", .Label = FText::AsCultureInvariant("&Abrir nivel..."), .DefaultChord = {'O', FKeyChord::Control}});
        Registry.AddMenuCommand("Archivo", "Archivo.Abrir");
        Registry.Register({.Id = "Editar.Deshacer",
                           .Label = FText::AsCultureInvariant("&Deshacer"),
                           .DefaultChord = {'Z', FKeyChord::Control},
                           .bTextInputPassThrough = true});
        Registry.AddMenuCommand("Archivo", "Editar.Deshacer");
        Registry.Register({.Id = "Ver.Mover.Izquierda", .Label = FText::AsCultureInvariant("Izquierda")});
        Registry.AddMenuCommand("Ver.Mover", "Ver.Mover.Izquierda");
        Registry.Register({.Id = "Ver.Siguiente", .Label = FText::AsCultureInvariant("Panel &siguiente"), .DefaultChord = {VK_F6, 0}});
        Registry.AddMenuCommand("Ver", "Ver.Siguiente");
        Registry.Register({.Id = "Ver.Contextual",
                           .Label = FText::AsCultureInvariant("Menú &contextual"),
                           .DefaultChord = {VK_F10, FKeyChord::Shift},
                           .bNativeChord = true});
        Registry.AddMenuCommand("Ver", "Ver.Contextual");
        Registry.Register({.Id = "Viewport.Enfocar",
                           .Label = FText::AsCultureInvariant("Enfocar selección"),
                           .DefaultChord = {'F', FKeyChord::Control},
                           .Context = "Viewport"});
        Registry.AddMenuCommand("Ver", "Viewport.Enfocar");
        return Registry;
    }

    FShortcutBinding Bind(const char* Command, const char* Chord)
    {
        FShortcutBinding Binding;
        Binding.Command = Command;
        Binding.Chord = Chord;
        return Binding;
    }
}

FARO_TEST(EditorCommands, ChordParseAndFormatRoundTrip)
{
    FKeyChord Chord;
    FARO_EXPECT(FKeyChord::Parse("Ctrl+Shift+P", Chord));
    FARO_EXPECT(Chord.Key == 'P' && Chord.Modifiers == (FKeyChord::Control | FKeyChord::Shift));
    FARO_EXPECT(Chord.ToConfigString() == FString("Ctrl+Shift+P"));

    FARO_EXPECT(FKeyChord::Parse(" alt + shift + right ", Chord));
    FARO_EXPECT(Chord.Key == VK_RIGHT && Chord.Has(FKeyChord::Alt) && Chord.Has(FKeyChord::Shift));
    FARO_EXPECT(Chord.ToConfigString() == FString("Alt+Shift+Right"));

    FARO_EXPECT(FKeyChord::Parse("Mayús+F6", Chord) && Chord.Key == VK_F6 && Chord.Modifiers == FKeyChord::Shift);
    FARO_EXPECT(FKeyChord::Parse("Esc", Chord) && Chord.Key == VK_ESCAPE && Chord.Modifiers == 0);
    FARO_EXPECT(FKeyChord::Parse("Ctrl+1", Chord) && Chord.Key == '1');
    FARO_EXPECT(FKeyChord::Parse("None", Chord) && !Chord.IsValid());
    FARO_EXPECT(FKeyChord::Parse("", Chord) && !Chord.IsValid());

    FARO_EXPECT(!FKeyChord::Parse("Ctrl+", Chord));
    FARO_EXPECT(!FKeyChord::Parse("Hiper+K", Chord));
    FARO_EXPECT(!FKeyChord::Parse("F25", Chord));
    FARO_EXPECT(!FKeyChord::Parse("Ctrl+Tecla", Chord));
}

FARO_TEST(EditorCommands, ChordDisplayIsReadable)
{
    // Sin tabla de idioma cargada, FText usa el texto fuente (español).
    const FKeyChord Chord{VK_RIGHT, FKeyChord::Alt | FKeyChord::Shift};
    FARO_EXPECT(Chord.ToDisplayString() == FString("Alt+Mayús+Flecha derecha"));
    const FKeyChord Palette{'P', FKeyChord::Control | FKeyChord::Shift};
    FARO_EXPECT(Palette.ToDisplayString() == FString("Ctrl+Mayús+P"));
}

FARO_TEST(EditorCommands, ReservedChordsProtectNavigation)
{
    FARO_EXPECT(IsReservedChord({VK_TAB, 0}));
    FARO_EXPECT(IsReservedChord({'A', 0}));
    FARO_EXPECT(IsReservedChord({'A', FKeyChord::Shift}));
    FARO_EXPECT(IsReservedChord({VK_F4, FKeyChord::Alt}));
    FARO_EXPECT(IsReservedChord({VK_F10, FKeyChord::Shift}));
    FARO_EXPECT(IsReservedChord({VK_APPS, 0}));
    FARO_EXPECT(IsReservedChord({'V', FKeyChord::Alt})); // letra de acceso del menú Ver
    FARO_EXPECT(!IsReservedChord({'V', FKeyChord::Alt | FKeyChord::Shift}));
    FARO_EXPECT(!IsReservedChord({'A', FKeyChord::Control}));
    FARO_EXPECT(!IsReservedChord({VK_F6, 0}));
    FARO_EXPECT(!IsReservedChord({VK_ESCAPE, 0}));
}

FARO_TEST(EditorCommands, FindByChordRespectsContextAndTextInput)
{
    int32 Counter = 0;
    const FCommandRegistry Registry = MakeRegistry(&Counter);
    const int32 Save = Registry.FindByChord({'S', FKeyChord::Control}, "Global", false);
    FARO_EXPECT(Save == Registry.FindIndex("Archivo.Guardar"));
    FARO_EXPECT(Registry.Execute(Save) && Counter == 1);

    // Ctrl+Z en un cuadro de texto es del cuadro.
    FARO_EXPECT(Registry.FindByChord({'Z', FKeyChord::Control}, "Global", true) == INDEX_NONE);
    FARO_EXPECT(Registry.FindByChord({'Z', FKeyChord::Control}, "Global", false) == Registry.FindIndex("Editar.Deshacer"));
    // El atajo nativo nunca se intercepta.
    FARO_EXPECT(Registry.FindByChord({VK_F10, FKeyChord::Shift}, "Global", false) == INDEX_NONE);
    // Atajo de contexto: solo con ese panel activo.
    FARO_EXPECT(Registry.FindByChord({'F', FKeyChord::Control}, "Outliner", false) == INDEX_NONE);
    FARO_EXPECT(Registry.FindByChord({'F', FKeyChord::Control}, "Viewport", false) == Registry.FindIndex("Viewport.Enfocar"));
}

FARO_TEST(EditorCommands, DefaultRegistryHasNoConflicts)
{
    const FCommandRegistry Registry = MakeRegistry();
    FARO_EXPECT(Registry.FindConflicts().empty());
}

FARO_TEST(EditorCommands, ConflictIsDetectedAndReported)
{
    FCommandRegistry Registry = MakeRegistry();
    FShortcutSettings Settings;
    Settings.Bindings.push_back(Bind("Archivo.Abrir", "Ctrl+S")); // choca con Guardar
    const FShortcutReport Report = Registry.ApplySettings(Settings);

    FARO_EXPECT(Report.Conflicts.size() == 1);
    FARO_EXPECT(Report.Problems.size() == 1);
    FARO_EXPECT(Report.Problems[0].Contains("Conflicto"));
    FARO_EXPECT(Report.Problems[0].Contains("Ctrl+S"));
    // Gana el predeterminado; el que cambió el usuario queda sin atajo.
    FARO_EXPECT(Registry.Get(Registry.FindIndex("Archivo.Guardar")).Chord == (FKeyChord{'S', FKeyChord::Control}));
    FARO_EXPECT(!Registry.Get(Registry.FindIndex("Archivo.Abrir")).Chord.IsValid());
    FARO_EXPECT(Registry.FindConflicts().empty());
}

FARO_TEST(EditorCommands, ConflictsOnlyWhenContextsOverlap)
{
    FCommandRegistry Registry = MakeRegistry();
    FShortcutSettings Settings;
    // Global contra Viewport: se solapan (el global también vale en el viewport).
    Settings.Bindings.push_back(Bind("Archivo.Abrir", "Ctrl+F"));
    FARO_EXPECT(Registry.ApplySettings(Settings).Conflicts.size() == 1);

    FCommandRegistry Other;
    Other.Register({.Id = "A", .Label = FText::AsCultureInvariant("A"), .DefaultChord = {'K', FKeyChord::Control}, .Context = "Viewport"});
    Other.Register({.Id = "B", .Label = FText::AsCultureInvariant("B"), .DefaultChord = {'K', FKeyChord::Control}, .Context = "Outliner"});
    FARO_EXPECT(Other.FindConflicts().empty());
}

FARO_TEST(EditorCommands, BadBindingsAreIgnoredWithReason)
{
    FCommandRegistry Registry = MakeRegistry();
    FShortcutSettings Settings;
    Settings.Bindings.push_back(Bind("No.Existe", "Ctrl+K"));
    Settings.Bindings.push_back(Bind("Archivo.Guardar", "Ctrl+Patata"));
    Settings.Bindings.push_back(Bind("Archivo.Abrir", "Tab"));
    Settings.Bindings.push_back(Bind("Ver.Contextual", "Ctrl+M"));
    Settings.Bindings.push_back(Bind("Ver.Siguiente", "Ctrl+F7"));
    const FShortcutReport Report = Registry.ApplySettings(Settings);
    FARO_EXPECT(Report.Problems.size() == 4);
    FARO_EXPECT(Report.Applied == 1);
    FARO_EXPECT(Registry.Get(Registry.FindIndex("Archivo.Guardar")).Chord == (FKeyChord{'S', FKeyChord::Control}));
    FARO_EXPECT(Registry.Get(Registry.FindIndex("Archivo.Abrir")).Chord == (FKeyChord{'O', FKeyChord::Control}));
    FARO_EXPECT(Registry.Get(Registry.FindIndex("Ver.Siguiente")).Chord == (FKeyChord{VK_F7, FKeyChord::Control}));
}

FARO_TEST(EditorCommands, SettingsRoundTripThroughJson)
{
    FCommandRegistry Registry = MakeRegistry();
    FShortcutSettings Settings;
    Settings.Bindings.push_back(Bind("Archivo.Guardar", "Ctrl+Shift+S"));
    Settings.Bindings.push_back(Bind("Archivo.Abrir", "None"));
    Registry.ApplySettings(Settings);

    const FString Json = FJsonSerializer::ToString(Registry.MakeSettings());
    FShortcutSettings Loaded;
    FARO_EXPECT(FJsonSerializer::FromString(Json.View(), Loaded));

    FCommandRegistry Fresh = MakeRegistry();
    const FShortcutReport Report = Fresh.ApplySettings(Loaded);
    FARO_EXPECT(Report.Problems.empty());
    FARO_EXPECT(Fresh.Get(Fresh.FindIndex("Archivo.Guardar")).Chord == (FKeyChord{'S', FKeyChord::Control | FKeyChord::Shift}));
    FARO_EXPECT(!Fresh.Get(Fresh.FindIndex("Archivo.Abrir")).Chord.IsValid());
    // Los atajos nativos no se escriben (no se pueden cambiar).
    for (const FShortcutBinding& Binding : Loaded.Bindings)
    {
        FARO_EXPECT(Binding.Command != FString("Ver.Contextual"));
    }
}

FARO_TEST(EditorCommands, DisplayPathComesFromMenus)
{
    const FCommandRegistry Registry = MakeRegistry();
    FARO_EXPECT(Registry.GetDisplayPath(Registry.FindIndex("Ver.Mover.Izquierda")) == FString("Ver: Mover panel activo a: Izquierda"));
    FARO_EXPECT(Registry.GetPlainName(Registry.FindIndex("Archivo.Abrir")) == FString("Abrir nivel"));
    FARO_EXPECT(Registry.GetDisplayPath(Registry.FindIndex("Archivo.Guardar")) == FString("Archivo: Guardar"));
}

FARO_TEST(EditorCommands, FuzzySearchFindsAndRanks)
{
    FARO_EXPECT(FuzzyMatchScore("guar", "Guardar") > 0);
    FARO_EXPECT(FuzzyMatchScore("gdr", "Guardar") > 0);
    FARO_EXPECT(FuzzyMatchScore("xyz", "Guardar") < 0);
    // Sin tildes ni mayúsculas.
    FARO_EXPECT(FuzzyMatchScore("menu contex", "Menú contextual") > 0);
    // Principio de palabra y letras seguidas puntúan más que letras sueltas.
    FARO_EXPECT(FuzzyMatchScore("ps", "Panel siguiente") > FuzzyMatchScore("ps", "Mover panel activo a: Izquierda"));

    const FCommandRegistry Registry = MakeRegistry();
    const TArray<int32> All = Registry.Search("");
    FARO_EXPECT(All.size() == static_cast<size_t>(Registry.Num()));
    FARO_EXPECT(All.front() == Registry.FindIndex("Archivo.Guardar")); // orden de los menús

    const TArray<int32> Found = Registry.Search("guardar");
    FARO_EXPECT(!Found.empty() && Found.front() == Registry.FindIndex("Archivo.Guardar"));
    // Por ruta de menú y por atajo.
    const TArray<int32> ByMenu = Registry.Search("mover izq");
    FARO_EXPECT(ByMenu.size() == 1 && ByMenu.front() == Registry.FindIndex("Ver.Mover.Izquierda"));
    const TArray<int32> ByChord = Registry.Search("f6");
    FARO_EXPECT(!ByChord.empty() && ByChord.front() == Registry.FindIndex("Ver.Siguiente"));
    FARO_EXPECT(Registry.Search("zzzz").empty());
}
