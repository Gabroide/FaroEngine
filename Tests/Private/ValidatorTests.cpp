// ValidatorTests.cpp — el validador de accesibilidad del proyecto (12D).
#include <algorithm>
#include <filesystem>
#include <fstream>

#include "Accessibility/ProjectValidator.h"
#include "Assets/AssetRegistry.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"
#include "UI/WidgetAsset.h"

using namespace Faro;

namespace
{
    [[nodiscard]] FText Plain(const char* Text) { return FText::AsCultureInvariant(Text); }

    // Una pantalla correcta: panel con fondo, título y botón con etiqueta.
    struct FScreen
    {
        UVerticalBox* Root = NewObject<UVerticalBox>(nullptr, "Pantalla");
        UTextBlock* Title = nullptr;
        UButton* Button = nullptr;
        FScreen()
        {
            Root->AddToRoot();
            Root->bDrawBackground = true;
            Title = Root->Add<UTextBlock>("Titulo");
            Title->Text = Plain("Opciones");
            Button = Root->Add<UButton>("BotonJugar");
            Button->Label = Plain("Jugar");
        }
        ~FScreen()
        {
            Root->RemoveFromRoot();
            CollectGarbage();
        }
        [[nodiscard]] FValidationReport Validate() const
        {
            FValidationReport Report;
            ValidateWidgets(*Root, "Interfaz de prueba", Report);
            return Report;
        }
    };

    [[nodiscard]] FInputBindingDesc Bind(const char* Action, const char* Key)
    {
        FInputBindingDesc Binding;
        Binding.Action = Action;
        Binding.Key = Key;
        return Binding;
    }

    [[nodiscard]] FInputConfig MakeConfig()
    {
        FInputConfig Config;
        FInputActionDesc Jump;
        Jump.Name = "Saltar";
        Jump.DisplayName = Plain("Saltar");
        Config.Actions.push_back(Jump);
        FInputContextDesc Context;
        Context.Name = "Juego";
        Context.Bindings = {Bind("Saltar", "SpaceBar"), Bind("Saltar", "RightMouseButton"), Bind("Saltar", "Gamepad_A")};
        Config.Contexts.push_back(Context);
        return Config;
    }

    [[nodiscard]] FValidationReport Validate(const FInputConfig& Config)
    {
        FValidationReport Report;
        ValidateInputConfig(Config, Report);
        return Report;
    }
}

FARO_TEST(Validator, AcceptsGoodScreen)
{
    const FScreen Screen;
    const FValidationReport Report = Screen.Validate();
    FARO_EXPECT(Report.Issues.empty());
    FARO_EXPECT(Report.WidgetCount == 3);
}

// Criterio de aceptación de la 12D.
FARO_TEST(Validator, FindsButtonWithoutLabel)
{
    FScreen Screen;
    Screen.Button->Label = FText();
    const FValidationReport Report = Screen.Validate();
    FARO_EXPECT(Report.GetErrorCount() == 1);
    if (!Report.Issues.empty())
    {
        // Dónde, qué y cómo se arregla.
        FARO_EXPECT(Report.Issues[0].Where.View().find("BotonJugar") != std::string_view::npos);
        FARO_EXPECT(!Report.Issues[0].Problem.IsEmpty() && !Report.Issues[0].Fix.IsEmpty());
        FARO_EXPECT(Report.ToText().View().find("BotonJugar") != std::string_view::npos);
    }
    // Un nombre solo para el lector también vale, y oculto cuenta igual: se enseñará en algún momento.
    Screen.Button->Visibility = EWidgetVisibility::Collapsed;
    FARO_EXPECT(Screen.Validate().GetErrorCount() == 1);
    Screen.Button->AccessibleName = Plain("Jugar");
    FARO_EXPECT(Screen.Validate().Issues.empty());
}

FARO_TEST(Validator, FindsButtonWithoutLabelInSavedProject)
{
    const std::filesystem::path Directory = std::filesystem::temp_directory_path() / "FaroValidatorTest";
    std::filesystem::remove_all(Directory);
    std::filesystem::create_directories(Directory);
    FVirtualFileSystem FileSystem;
    FARO_EXPECT(FileSystem.Mount("/Validador", Directory));
    {
        FScreen Screen;
        Screen.Button->Label = FText();
        FAssetRegistry Registry(FileSystem);
        FAsset Asset;
        Asset.Header.Id = FGuid::NewGuid();
        Asset.Header.Type = EAssetType::Widget;
        Asset.Payload = WriteWidgetPayload({.Tree = WriteWidgetTree(*Screen.Root)});
        FString Error;
        FARO_EXPECT(Registry.Save("/Validador/Menu", Asset, Error));
        const FValidationReport Report = ValidateProject(Registry, GetInputConfigFile());
        FARO_EXPECT(Report.InterfaceCount == 1);
        FARO_EXPECT(Report.GetErrorCount() == 1);
        FARO_EXPECT(!Report.Issues.empty() && Report.Issues[0].Where.View().find("/Validador/Menu") != std::string_view::npos);
    }
    std::filesystem::remove_all(Directory);
}

FARO_TEST(Validator, MeasuresContrast)
{
    FARO_EXPECT_NEAR(ComputeWorstContrast(FColor::White, FColor::Black), 21.0f, 0.1f);
    FARO_EXPECT_NEAR(ComputeWorstContrast(FColor::White, FColor::White), 1.0f, 0.01f);
    // Blanco sobre negro translúcido: en una escena clara, el fondo se aclara.
    FARO_EXPECT(ComputeWorstContrast(FColor::White, FColor(0, 0, 0, 64)) < 2.0f);

    FScreen Screen;
    Screen.Title->bCustomColor = true;
    Screen.Title->Color = FColor(90, 90, 100).ToLinear();
    FARO_EXPECT(Screen.Validate().GetErrorCount() == 1);
    // Este gris da entre 3 y 4,5: solo vale con letra grande.
    Screen.Title->Color = FColor(120, 120, 120).ToLinear();
    FARO_EXPECT(Screen.Validate().GetErrorCount() == 1);
    Screen.Title->TextSize = 28.0f;
    FARO_EXPECT(Screen.Validate().Issues.empty());
    // Con el fondo propio cambia el cálculo.
    Screen.Root->bCustomBackground = true;
    Screen.Root->BackgroundColor = FColor(120, 120, 120).ToLinear();
    FARO_EXPECT(Screen.Validate().GetErrorCount() == 1);
    // Sin fondo no se puede saber: es un aviso.
    Screen.Root->bDrawBackground = false;
    FARO_EXPECT(Screen.Validate().GetErrorCount() == 0);
    FARO_EXPECT(Screen.Validate().GetWarningCount() == 1);
}

FARO_TEST(Validator, MeasuresLabelsOnPanel)
{
    // Una casilla escribe su etiqueta sobre el panel; el botón, en su propio marco.
    FScreen Screen;
    Screen.Root->Add<UCheckBox>("Casilla")->Label = Plain("Subtítulos");
    FARO_EXPECT(Screen.Validate().Issues.empty());
    Screen.Title->bCustomColor = true;
    Screen.Title->Color = FColor::Black.ToLinear();
    Screen.Root->bCustomBackground = true;
    Screen.Root->BackgroundColor = FLinearColor::White;
    const FValidationReport Report = Screen.Validate();
    FARO_EXPECT(Report.GetErrorCount() == 1);
    FARO_EXPECT(!Report.Issues.empty() && Report.Issues[0].Where.View().find("Casilla") != std::string_view::npos);
}

FARO_TEST(Validator, WarnsAboutDecorativeText)
{
    FScreen Screen;
    Screen.Title->bDecorative = true;
    FARO_EXPECT(Screen.Validate().GetErrorCount() == 0);
    FARO_EXPECT(Screen.Validate().GetWarningCount() == 1);
}

FARO_TEST(Validator, ChecksDirections)
{
    FInputConfig Config = MakeConfig();
    Config.Actions[0].Type = EInputValueType::Axis2D;
    Config.Actions[0].Exception = Plain("Una excepción no explica que falte media acción.");
    FARO_EXPECT(Validate(Config).GetErrorCount() == 1);
    TArray<FInputBindingDesc>& Bindings = Config.Contexts[0].Bindings;
    Bindings = {Bind("Saltar", "D"), Bind("Saltar", "A"), Bind("Saltar", "W"), Bind("Saltar", "S"), Bind("Saltar", "Gamepad_LeftX"), Bind("Saltar", "Gamepad_LeftY")};
    Bindings[1].Modifiers.bInvert = true;
    Bindings[2].Modifiers.bToYAxis = true;
    Bindings[3].Modifiers.bToYAxis = true;
    Bindings[5].Modifiers.bToYAxis = true;
    FARO_EXPECT(Validate(Config).GetErrorCount() == 1); // S no está invertida: no hay marcha atrás
    Bindings[3].Modifiers.bInvert = true;
    FARO_EXPECT(Validate(Config).Issues.empty());
}

FARO_TEST(Validator, ChecksControls)
{
    FARO_EXPECT(Validate(MakeConfig()).Issues.empty());

    FInputConfig Fixed = MakeConfig();
    Fixed.Contexts[0].Bindings[0].bRemappable = false;
    FARO_EXPECT(Validate(Fixed).GetErrorCount() == 1);
    Fixed.Actions[0].Exception = Plain("Se hace también desde el menú.");
    FARO_EXPECT(Validate(Fixed).Issues.empty());
    FARO_EXPECT(Validate(Fixed).Exceptions.size() == 1);

    FInputConfig NoGamepad = MakeConfig();
    NoGamepad.Contexts[0].Bindings.pop_back();
    FARO_EXPECT(Validate(NoGamepad).GetErrorCount() == 1);

    FInputConfig NoMouse = MakeConfig();
    NoMouse.Contexts[0].Bindings.erase(NoMouse.Contexts[0].Bindings.begin() + 1);
    FARO_EXPECT(Validate(NoMouse).GetErrorCount() == 1);
    NoMouse.Contexts[0].bInterface = true; // en un menú, el ratón señala
    FARO_EXPECT(Validate(NoMouse).Issues.empty());

    FInputConfig Taken = MakeConfig();
    Taken.ReservedKeys = {"F5"};
    Taken.Contexts[0].Bindings.push_back(Bind("Saltar", "F5"));
    Taken.Contexts[0].Bindings.push_back(Bind("Saltar", "LeftControl"));
    FARO_EXPECT(Validate(Taken).GetErrorCount() == 1);
    FARO_EXPECT(Validate(Taken).GetWarningCount() == 1);

    FInputConfig Unused = MakeConfig();
    Unused.Contexts[0].Bindings.clear();
    FARO_EXPECT(Validate(Unused).GetErrorCount() == 1);

    FInputConfig Wrong = MakeConfig();
    Wrong.Contexts[0].Bindings.push_back(Bind("Volar", "SpaceBar")); // ni existe la acción ni está libre la tecla
    Wrong.Contexts[0].Bindings.push_back(Bind("Saltar", "TeclaInventada"));
    FARO_EXPECT(Validate(Wrong).GetErrorCount() == 3);
}

FARO_TEST(Validator, EngineControlsAreValid)
{
    FInputConfig Config;
    FString Error;
    FARO_EXPECT(LoadInputConfig(GetInputConfigFile(), Config, Error));
    const FValidationReport Report = Validate(Config);
    for (const FValidationIssue& Issue : Report.Issues)
    {
        Tests::ReportFailure(__FILE__, __LINE__, FString::Printf("{}: {}", Issue.Where, Issue.Problem).ToStdString());
    }
    FARO_EXPECT(Report.ActionCount >= 16);
}
