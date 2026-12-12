// EditorPreferencesTests.cpp — preferencias de accesibilidad y lista de atajos (etapa 03C).
//
// Lógica pura: límites y guardado de las preferencias, contraste WCAG de los esquemas claro y
// oscuro, y la tabla de atajos generada desde el registro de comandos.
#include <windows.h>

#include "EditorCommands.h"
#include "Preferences/EditorPreferences.h"
#include "Serialization/Serialization.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;

FARO_TEST(EditorPreferences, SanitizeLlevaALosLimites)
{
    FEditorPreferences Prefs;
    FARO_EXPECT(!Prefs.Sanitize()); // los valores iniciales ya son válidos
    Prefs.FontScalePercent = 999;
    Prefs.FocusThickness = 1; // menos de 3 px incumpliría el foco visible mínimo
    FARO_EXPECT(Prefs.Sanitize());
    FARO_EXPECT(Prefs.FontScalePercent == MaxFontScalePercent);
    FARO_EXPECT(Prefs.FocusThickness == MinFocusThicknessDip);
    Prefs.FontScalePercent = 140; // se redondea al paso del diálogo
    Prefs.Sanitize();
    FARO_EXPECT(Prefs.FontScalePercent == 150);
    Prefs.FontFace = FString("Un nombre de fuente demasiado largo para LOGFONT");
    Prefs.Sanitize();
    FARO_EXPECT(Prefs.FontFace.IsEmpty());
    // Pasos del teclado del viewport (06B): al valor más cercano que ofrece el diálogo.
    Prefs.ViewportMoveStep = 12;
    Prefs.ViewportRotateStep = -4;
    Prefs.ViewportScaleStep = 1000;
    FARO_EXPECT(Prefs.Sanitize());
    FARO_EXPECT(Prefs.ViewportMoveStep == 10 && Prefs.ViewportRotateStep == 1 && Prefs.ViewportScaleStep == 100);
}

FARO_TEST(EditorPreferences, JsonIdaYVuelta)
{
    FEditorPreferences Prefs;
    Prefs.Verbosity = AccessibilityKit::EVerbosity::Detailed;
    Prefs.ColorScheme = EEditorColorScheme::Dark;
    Prefs.ReduceMotion = EReduceMotionMode::Always;
    Prefs.FontFace = FString("Verdana");
    Prefs.FocusThickness = 6;
    Prefs.bUiSounds = false;
    const FString Json = FJsonSerializer::ToString(Prefs);
    FARO_EXPECT(Json.Contains("\"Detailed\"")); // enums por nombre: el archivo se lee y edita a mano

    FEditorPreferences Loaded;
    FString Error;
    FARO_EXPECT(FJsonSerializer::FromString(Json.View(), Loaded, &Error));
    FARO_EXPECT(Loaded.Verbosity == AccessibilityKit::EVerbosity::Detailed);
    FARO_EXPECT(Loaded.ColorScheme == EEditorColorScheme::Dark);
    FARO_EXPECT(Loaded.ReduceMotion == EReduceMotionMode::Always);
    FARO_EXPECT(Loaded.FontFace == FString("Verdana"));
    FARO_EXPECT(Loaded.FocusThickness == 6);
    FARO_EXPECT(!Loaded.bUiSounds);
}

FARO_TEST(EditorPreferences, ReducirAnimacionesYAltoContraste)
{
    FEditorPreferences Prefs;
    FARO_EXPECT(Prefs.ShouldReduceMotion(true));
    FARO_EXPECT(!Prefs.ShouldReduceMotion(false));
    Prefs.ReduceMotion = EReduceMotionMode::Never;
    FARO_EXPECT(!Prefs.ShouldReduceMotion(true));
    Prefs.ReduceMotion = EReduceMotionMode::Always;
    FARO_EXPECT(Prefs.ShouldReduceMotion(false));
    // Con alto contraste de Windows mandan sus colores, se elija lo que se elija.
    FARO_EXPECT(ResolveColorScheme(EEditorColorScheme::Dark, true) == EEditorColorScheme::System);
    FARO_EXPECT(ResolveColorScheme(EEditorColorScheme::Dark, false) == EEditorColorScheme::Dark);
    FARO_EXPECT(GetSchemePalette(EEditorColorScheme::System) == nullptr);
}

FARO_TEST(EditorPreferences, PaletasCumplenContrasteWcag)
{
    auto Ratio = [](const FThemePalette& Palette, EThemeColor A, EThemeColor B)
    { return FLinearColor::ContrastRatio(Palette.Get(A).ToLinear(), Palette.Get(B).ToLinear()); };
    for (const EEditorColorScheme Scheme : {EEditorColorScheme::Light, EEditorColorScheme::Dark})
    {
        const FThemePalette* Palette = GetSchemePalette(Scheme);
        FARO_EXPECT(Palette != nullptr);
        // Texto: 4,5:1 (WCAG AA).
        FARO_EXPECT(Ratio(*Palette, EThemeColor::WindowText, EThemeColor::Window) >= 4.5f);
        FARO_EXPECT(Ratio(*Palette, EThemeColor::FaceText, EThemeColor::Face) >= 4.5f);
        FARO_EXPECT(Ratio(*Palette, EThemeColor::HighlightText, EThemeColor::Highlight) >= 4.5f);
        // Indicador de foco y bordes: 3:1 contra los fondos donde se dibujan (WCAG 1.4.11).
        FARO_EXPECT(Ratio(*Palette, EThemeColor::Highlight, EThemeColor::Face) >= 3.0f);
        FARO_EXPECT(Ratio(*Palette, EThemeColor::Highlight, EThemeColor::Window) >= 3.0f);
        FARO_EXPECT(Ratio(*Palette, EThemeColor::Border, EThemeColor::Face) >= 3.0f);
    }
}

FARO_TEST(EditorPreferences, TablaDeAtajosDesdeElRegistro)
{
    FCommandRegistry Registry;
    Registry.AddMenu("Archivo", FText::AsCultureInvariant("&Archivo"));
    Registry.AddSubmenu(FCommandRegistry::RootMenu, "Archivo");
    Registry.AddMenu("Ayuda", FText::AsCultureInvariant("A&yuda"));
    Registry.AddSubmenu(FCommandRegistry::RootMenu, "Ayuda");
    Registry.Register({.Id = "Archivo.Guardar",
                       .Label = FText::AsCultureInvariant("&Guardar"),
                       .Description = FText::AsCultureInvariant("Guarda | el nivel."),
                       .DefaultChord = {'S', FKeyChord::Control}});
    Registry.AddMenuCommand("Archivo", "Archivo.Guardar");
    Registry.Register({.Id = "Ayuda.AcercaDe", .Label = FText::AsCultureInvariant("A&cerca de")});
    Registry.AddMenuCommand("Ayuda", "Ayuda.AcercaDe");

    FARO_EXPECT(Registry.GetTopMenuName(0) == FString("Archivo"));
    const FString Markdown = Registry.DescribeShortcuts(EShortcutListFormat::Markdown);
    FARO_EXPECT(Markdown.Contains("#### Archivo"));
    FARO_EXPECT(Markdown.Contains("#### Ayuda"));
    FARO_EXPECT(Markdown.Contains("| Guardar | Ctrl+S | Guarda \\| el nivel. |")); // la barra no rompe la tabla
    const FString Plain = Registry.DescribeShortcuts(EShortcutListFormat::PlainText);
    FARO_EXPECT(Plain.Contains("  Guardar: Ctrl+S. Guarda | el nivel."));
    FARO_EXPECT(Plain.Find("Archivo") < Plain.Find("Ayuda")); // orden de los menús
}
