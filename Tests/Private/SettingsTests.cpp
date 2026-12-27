// SettingsTests.cpp — etapa 14B: ajustes generados por reflexión. Ninguno puede quedarse sin nombre, sin explicación o sin
// una forma de encontrarlo, tampoco los que se añadan después: por eso se recorren todos y no una lista.
#include <fstream>

#include "Details/DetailsModel.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Serialization/JsonSerializer.h"
#include "Settings/EditorSettings.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    const FDetailsRow* FindRow(const FDetailsModel& Model, std::string_view Property)
    {
        for (const FDetailsRow& Row : Model.GetRows())
        {
            if (Row.GetLeaf().GetName() == FName(Property))
            {
                return &Row;
            }
        }
        return nullptr;
    }

    void CheckEveryRow(const FDetailsModel& Model)
    {
        FARO_EXPECT(!Model.GetRows().empty());
        TArray<FString> Names;
        for (const FDetailsRow& Row : Model.GetRows())
        {
            FARO_EXPECT(!Row.Name.IsEmpty() && !Row.GetLeaf().GetTooltip().IsEmpty());
            FARO_EXPECT(std::find(Names.begin(), Names.end(), Row.Name) == Names.end()); // dos iguales no se distinguen de oído
            Names.push_back(Row.Name);
            FARO_EXPECT(!Model.GetCategories()[static_cast<size_t>(Row.Category)].Title.IsEmpty());
            const TArray<int32> Found = Model.Filter(Row.Name, false);
            FARO_EXPECT(std::any_of(Found.begin(), Found.end(), [&](int32 Index) { return &Model.GetRows()[static_cast<size_t>(Index)] == &Row; }));
        }
    }
}

FARO_TEST(Settings, EverySettingHasNameHelpAndIsFound)
{
    const TSettingsObject<UEditorSettings> Preferences;
    FDetailsModel Model;
    Model.SetObject(Preferences.Get());
    CheckEveryRow(Model);
    FARO_EXPECT(FindRow(Model, "Version") == nullptr); // del archivo, no de las personas
    // Todas las propiedades de la estructura menos esa.
    FARO_EXPECT(Model.GetRows().size() + 1 == FEditorPreferences::StaticStruct().GetProperties().size());

    const TSettingsObject<UProjectSettings> Project;
    FDetailsModel ProjectModel;
    ProjectModel.SetObject(Project.Get());
    CheckEveryRow(ProjectModel);
    FARO_EXPECT(FindRow(ProjectModel, "Template")->bReadOnly);
}

FARO_TEST(Settings, SearchLooksAtTheExplanationToo)
{
    const TSettingsObject<UEditorSettings> Object;
    FDetailsModel Model;
    Model.SetObject(Object.Get());
    const auto Finds = [&Model](const char* Query, std::string_view Property)
    {
        const TArray<int32> Found = Model.Filter(Query, false);
        return Found.size() < Model.GetRows().size() &&
               std::any_of(Found.begin(), Found.end(), [&](int32 Index) { return Model.GetRows()[static_cast<size_t>(Index)].GetLeaf().GetName() == FName(Property); });
    };
    FARO_EXPECT(Finds("tamano texto", "FontScalePercent")); // sin tildes ni eñe
    FARO_EXPECT(Finds("confirmaciones", "Verbosity"));      // solo está en la explicación
    FARO_EXPECT(Finds("viewport", "bViewportShadows"));     // por la categoría
    FARO_EXPECT(Model.Filter("zzz", false).empty());
}

FARO_TEST(Settings, EditingWritesTheStructAndResets)
{
    const TSettingsObject<UEditorSettings> Object;
    FDetailsModel Model;
    Model.SetObject(Object.Get());
    FARO_EXPECT(Model.Filter("", true).empty()); // de serie, nada cambiado
    const FDetailsRow& Sounds = *FindRow(Model, "bUiSounds");
    const FDetailsRow& Focus = *FindRow(Model, "FocusThickness");
    Model.SetBool(Sounds, false);
    FARO_EXPECT(!Object->Values.bUiSounds);
    // Fuera de los límites se guarda el límite, y se dice.
    const FDetailsEditResult Result = Model.SetFromText(Focus, "50");
    FARO_EXPECT(Result.bSuccess && Result.bAdjusted && Object->Values.FocusThickness == MaxFocusThicknessDip);
    FARO_EXPECT(Model.Filter("", true).size() == 2);
    Model.ResetToDefault(Focus);
    FARO_EXPECT(Object->Values.FocusThickness == MinFocusThicknessDip);
}

// Lo que ofrece una lista tiene que ser lo que se guarda: si no, elegirlo daría otra cosa.
FARO_TEST(Settings, ChoicesSurviveSanitize)
{
    const TSettingsObject<UEditorSettings> Object;
    FDetailsModel Model;
    Model.SetObject(Object.Get());
    size_t Lists = 0;
    for (const FDetailsRow& Row : Model.GetRows())
    {
        const TArray<FSettingChoice> Choices = GetEditorSettingChoices(Row.GetLeaf(), {L"Arial", L"Verdana"});
        Lists += Choices.empty() ? 0 : 1;
        for (const FSettingChoice& Choice : Choices)
        {
            FARO_EXPECT(!Choice.Label.IsEmpty() && Model.SetFromText(Row, Choice.Value).bSuccess && !Object->Values.Sanitize());
        }
    }
    FARO_EXPECT(Lists == 7);
}

FARO_TEST(Settings, ProjectIsSavedWholeOrNotAtAll)
{
    const std::filesystem::path Folder = std::filesystem::temp_directory_path() / L"FaroAjustesPrueba";
    std::error_code Ignored;
    std::filesystem::remove_all(Folder, Ignored);
    std::filesystem::create_directories(Folder);
    FProjectFile Project;
    FString Error;
    FARO_EXPECT(CreateProject({"Juego", Folder, EProjectTemplate::Empty}, Project, Error));
    FARO_EXPECT(FindProjectLevels(Project).size() == 1 && FindProjectLevels(Project)[0] == Project.StartLevel);
    Project.Name = "La isla";
    Project.Description = "Una isla que se recorre de oído.";
    Project.WindowWidth = 1600;
    FARO_EXPECT(SaveProject(Project, Error) && Error.IsEmpty());
    FProjectFile Loaded;
    FARO_EXPECT(LoadProject(Project.File, Loaded, Error));
    FARO_EXPECT(Loaded.Name == "La isla" && Loaded.Description == Project.Description && Loaded.WindowWidth == 1600 && Loaded.GameVersion == "1.0");

    // Lo que no vale no llega al disco.
    FProjectFile Bad = Project;
    Bad.StartLevel = "/Game/Niveles/NoExiste.json";
    FARO_EXPECT(!SaveProject(Bad, Error) && Error.Contains("NoExiste"));
    Bad = Project;
    Bad.Name = FString();
    FARO_EXPECT(!SaveProject(Bad, Error) && !Error.IsEmpty());
    FARO_EXPECT(LoadProject(Project.File, Loaded, Error) && Loaded.Name == "La isla");

    // Un proyecto de la 14A, sin los ajustes nuevos, y uno con una ventana imposible.
    std::ofstream(Project.File, std::ios::binary) << R"({"Version": 1, "Name": "Antiguo", "WindowWidth": 3})";
    FARO_EXPECT(LoadProject(Project.File, Loaded, Error) && Loaded.WindowWidth == 640 && Loaded.WindowHeight == 720);
    std::filesystem::remove_all(Folder, Ignored);
}
