// ScriptingTests.cpp — módulos de juego en C++ y recarga en caliente (etapa 11A).
//
// La última prueba hace lo mismo que el editor, con MSBuild y una DLL de verdad: crear el módulo,
// compilarlo, cargarlo, cambiar el código y recargar con actores en el nivel. Tarda unos segundos.
#include <fstream>
#include <iterator>
#include <string>

#include <windows.h>

#include "BuildOutput.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/World.h"
#include "GameModuleBuilder.h"
#include "GameModuleLoader.h"
#include "GameModuleTemplate.h"
#include "Paths.h"
#include "Scripting/GameReload.h"
#include "TestFramework.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using namespace Faro::Editor;
using namespace Faro::Scripting;

namespace
{
    std::string ReadText(const std::filesystem::path& Path)
    {
        std::ifstream Stream(Path, std::ios::binary);
        return {std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>()};
    }

    void ReplaceInFile(const std::filesystem::path& Path, std::string_view Old, std::string_view New)
    {
        std::string Text = ReadText(Path);
        FARO_EXPECT(Text.find(Old) != std::string::npos);
        for (size_t Found = Text.find(Old); Found != std::string::npos; Found = Text.find(Old, Found + New.size()))
        {
            Text.replace(Found, Old.size(), New);
        }
        std::ofstream(Path, std::ios::binary) << Text;
    }

    // Carpeta temporal propia de este proceso; se borra al salir.
    struct FTemporaryFolder
    {
        FTemporaryFolder() : Path(std::filesystem::temp_directory_path() / (L"FaroScriptingTests-" + std::to_wstring(GetCurrentProcessId()))) {}
        ~FTemporaryFolder()
        {
            std::error_code Ignored;
            std::filesystem::remove_all(Path, Ignored);
        }
        FTemporaryFolder(const FTemporaryFolder&) = delete;
        FTemporaryFolder& operator=(const FTemporaryFolder&) = delete;
        std::filesystem::path Path;
    };

    FGameBuildResult BuildAndWait(FGameModuleBuilder& Builder, const std::filesystem::path& Project)
    {
        FARO_EXPECT(Builder.Start({.Project = Project, .Host = "Tests"}));
        FARO_EXPECT(!Builder.Start({.Project = Project})); // de una en una
        for (;;)
        {
            if (std::optional<FGameBuildResult> Result = Builder.Poll())
            {
                return *Result;
            }
            Sleep(20);
        }
    }

    template <typename T>
    T ReadProperty(const AActor& Actor, const char* Name)
    {
        const FProperty* const Property = Actor.GetClass().FindProperty(FName(Name));
        FARO_EXPECT(Property != nullptr);
        return Property != nullptr ? *static_cast<const T*>(Property->GetValuePtr(dynamic_cast<const void*>(&Actor))) : T{};
    }
}

FARO_TEST(Scripting, ParseCompilerError)
{
    const std::filesystem::path Folder = L"C:\\Mis juegos\\Isla";
    const auto Error = ParseBuildError("  3>C:\\Mis juegos\\Isla\\Source\\Faro (2).cpp(12,5): error C2065: 'x': identificador no declarado "
                                       "[C:\\Mis juegos\\Isla\\Isla.vcxproj]",
                                       Folder);
    FARO_EXPECT(Error.has_value());
    if (Error)
    {
        FARO_EXPECT(Error->File == FString("Source\\Faro (2).cpp"));
        FARO_EXPECT(Error->Line == 12);
        FARO_EXPECT(Error->Column == 5);
        FARO_EXPECT(Error->Code == FString("C2065"));
        FARO_EXPECT(Error->Message == FString("'x': identificador no declarado"));
        const FString Text = DescribeBuildError(*Error);
        FARO_EXPECT(Text.Contains("Source\\Faro (2).cpp"));
        FARO_EXPECT(Text.Contains("12"));
        FARO_EXPECT(Text.Contains("identificador no declarado"));
    }
}

FARO_TEST(Scripting, ParseOtherErrors)
{
    const auto Fatal = ParseBuildError("C:\\Motor\\A.h(3): fatal error C1083: No se puede abrir 'B.h': error 2", L"C:\\Juego");
    FARO_EXPECT(Fatal && Fatal->File == FString("C:\\Motor\\A.h") && Fatal->Line == 3 && Fatal->Column == 0 && Fatal->Code == FString("C1083"));
    FARO_EXPECT(Fatal && Fatal->Message == FString("No se puede abrir 'B.h': error 2"));
    const auto Link = ParseBuildError("LINK : fatal error LNK1104: no se puede abrir 'Editor.lib' [C:\\Juego\\Juego.vcxproj]", L"C:\\Juego");
    FARO_EXPECT(Link && Link->File == FString("LINK") && Link->Line == 0 && Link->Code == FString("LNK1104"));
    const auto NoCode = ParseBuildError("C:\\x.targets(8,2): error : falta algo", L"C:\\Juego");
    FARO_EXPECT(NoCode && NoCode->Code.IsEmpty() && NoCode->Message == FString("falta algo"));
    FARO_EXPECT(!ParseBuildError("A.cpp(1,2): warning C4100: 'y': sin usar", {}));
    FARO_EXPECT(!ParseBuildError("  0 errores", {}));
    FARO_EXPECT(!ParseBuildError("", {}));
    // Un mensaje de plantillas larguísimo no puede agotar la pila.
    FARO_EXPECT(ParseBuildError("A.cpp(1): error C2784: " + std::string(200000, '<'), {}).has_value());
}

FARO_TEST(Scripting, ErrorsAreNotRepeated)
{
    const std::string One = "A.h(1,2): error C1: uno\r\n";
    const TArray<FBuildDiagnostic> Errors = ParseBuildErrors("\xEF\xBB\xBF" + One + "\r\n" + One + "B.cpp(3): error C2: dos", {});
    FARO_EXPECT(Errors.size() == 2);
    FARO_EXPECT(!Errors.empty() && Errors.front().File == FString("A.h"));
}

FARO_TEST(Scripting, WarningsTreatedAsErrors)
{
    // Lo que importa es el aviso, no que "un aviso se trate como error".
    const TArray<FBuildDiagnostic> Errors =
        ParseBuildErrors("A.cpp(21,18): error C2220: la siguiente advertencia se trata como un error\r\n"
                         "A.cpp(21,18): warning C4458: la declaración oculta el miembro de clase\r\n",
                         {});
    FARO_EXPECT(Errors.size() == 1 && Errors.front().Code == FString("C4458") && Errors.front().Line == 21);
    // Sin esa marca, un aviso no impide compilar y no se cuenta.
    FARO_EXPECT(ParseBuildErrors("A.cpp(1): warning C4100: sin usar\r\nB.cpp(2): error C1: roto", {}).size() == 1);
}

FARO_TEST(Scripting, ModuleNames)
{
    FARO_EXPECT(CheckGameModuleName("MiJuego_2").IsEmpty());
    for (const char* Bad : {"", "2Juego", "Mi juego", "Peñón", "Editor", "engine", "con", "Com1", "..\\Fuera", "UnNombreDemasiadoLargoParaServirDeNada"})
    {
        FARO_EXPECT(!CheckGameModuleName(Bad).IsEmpty());
    }
}

FARO_TEST(Scripting, TypesLeaveTheRegistry)
{
    {
        const UEnum Enum("EScriptingTemporary", "A, B", false, 1, "identidad-enum");
        const UClass Class("UScriptingTemporary", nullptr, nullptr, 1, nullptr, nullptr, "identidad-clase");
        FARO_EXPECT(FReflectionRegistry::FindSharedEnum("identidad-enum") == &Enum);
        FARO_EXPECT(FReflectionRegistry::FindSharedClass("identidad-clase") == &Class);
        FARO_EXPECT(FReflectionRegistry::FindClass("UScriptingTemporary") == &Class);
    }
    FARO_EXPECT(FReflectionRegistry::FindClass("UScriptingTemporary") == nullptr);
    FARO_EXPECT(FReflectionRegistry::FindEnum("EScriptingTemporary") == nullptr);
    FARO_EXPECT(FReflectionRegistry::FindSharedClass(AActor::StaticClass().GetIdentity()) == &AActor::StaticClass());
}

FARO_TEST(Scripting, HotReload)
{
    const FTemporaryFolder Folder;
    const std::filesystem::path EngineRoot = FPaths::FindEngineContentDir().parent_path();
    FString Error;
    FARO_EXPECT(CreateGameModule(Folder.Path, "Isla", EngineRoot, &Error));
    FARO_EXPECT(!CreateGameModule(Folder.Path, "Isla", EngineRoot, &Error)); // no sustituye nada
    const std::filesystem::path Project = FindGameProject(Folder.Path);
    const std::filesystem::path Header = Folder.Path / "Source" / "FaroGiratorio.h";
    const std::filesystem::path Source = Folder.Path / "Source" / "FaroGiratorio.cpp";
    FARO_EXPECT(Project.filename() == "Isla.vcxproj");

    FGameModuleBuilder Builder;
    FGameBuildResult Build = BuildAndWait(Builder, Project);
    if (!Build.bSuccess)
    {
        Tests::ReportFailure(__FILE__, __LINE__, "La plantilla no compila: " + DescribeBuildError(Build.Errors.front()).ToStdString());
        return;
    }

    FGameModule Module; // antes que el nivel: se destruye después
    FEditorWorld World;
    FTransactionHistory History(World);
    FARO_EXPECT(World.Initialize(100.0f, 1));

    // --- Cargar ---
    FGameReloadResult Reload = ReloadGameModule(Module, Build.Module, &World, &History);
    if (!Reload.bSuccess)
    {
        Tests::ReportFailure(__FILE__, __LINE__, "No se ha cargado: " + Reload.Error.ToStdString());
        return;
    }
    const UClass* Class = FReflectionRegistry::FindClass("AFaroGiratorio");
    FARO_EXPECT(Class != nullptr && Module.Contains(Class));
    FARO_EXPECT(Module.GetClasses().size() == 1); // las del motor no están repetidas
    if (Class == nullptr)
    {
        return;
    }
    FARO_EXPECT(Class->GetSuperClass() == &AActor::StaticClass());

    // --- Un nivel con todo lo que hay que conservar ---
    AActor* const Plain = World.GetAllActors().front();
    const FName PlainName = Plain->GetName();
    AActor* const Edited = World.SpawnClassActor(*Class, {10.0f, 20.0f, 30.0f});
    AActor* const Untouched = World.SpawnClassActor(*Class, FVector3::Zero);
    FARO_EXPECT(Edited != nullptr && Edited->GetName() == FName("FaroGiratorio_1"));
    FARO_EXPECT(ReadProperty<float>(*Edited, "SpinSpeed") == 45.0f);
    static_cast<void>(Class->FindProperty("SpinSpeed")->SetValue(dynamic_cast<void*>(Edited), FValue(10.0f)));
    Plain->AttachToActor(Edited, EAttachmentRule::KeepWorld);
    World.GroupActors({Edited, Untouched});
    World.GetSelection().Set({Untouched, Edited});
    {
        const FScopedTransaction Scope(&History, "Duplicar", {});
        FARO_EXPECT(World.DuplicateActors({Edited}, FVector3::Up).size() == 1);
    }
    FARO_EXPECT(&World.GetWorld()->FindActor("FaroGiratorio_3")->GetClass() == Class);
    FARO_EXPECT(ReadProperty<float>(*World.GetWorld()->FindActor("FaroGiratorio_3"), "SpinSpeed") == 10.0f);
    FARO_EXPECT(!Module.Unload(&Error)); // hay objetos vivos
    FARO_EXPECT(Module.IsLoaded());

    // --- Un error de compilación dice dónde está ---
    ReplaceInFile(Source, "Super::Tick(DeltaSeconds);", "Super::Tick(DeltaSegundos);");
    Build = BuildAndWait(Builder, Project);
    FARO_EXPECT(!Build.bSuccess);
    FARO_EXPECT(!Build.Errors.empty() && Build.Errors.front().File == FString("Source\\FaroGiratorio.cpp"));
    FARO_EXPECT(!Build.Errors.empty() && Build.Errors.front().Line == 20 && Build.Errors.front().Column > 0);
    ReplaceInFile(Source, "DeltaSegundos", "DeltaSeconds");

    // --- Cambiar la clase y recargar ---
    ReplaceInFile(Header, "= 45.0f;", "= 90.0f;\n        FARO_PROPERTY(\"Giro\", int32, Turns) = 7;");
    Build = BuildAndWait(Builder, Project);
    FARO_EXPECT(Build.bSuccess);
    Reload = ReloadGameModule(Module, Build.Module, &World, &History);
    FARO_EXPECT(Reload.bSuccess);
    FARO_EXPECT(Reload.ActorCount == 3);
    FARO_EXPECT(!Reload.bHistoryCleared);
    const auto Find = [&World](const char* Name) { return World.GetWorld()->FindActor(Name); };
    const AActor* const NewEdited = Find("FaroGiratorio_1");
    const AActor* const NewUntouched = Find("FaroGiratorio_2");
    FARO_EXPECT(NewEdited != nullptr && NewUntouched != nullptr);
    if (NewEdited == nullptr || NewUntouched == nullptr)
    {
        return;
    }
    FARO_EXPECT(ReadProperty<float>(*NewEdited, "SpinSpeed") == 10.0f);    // lo editado se conserva
    FARO_EXPECT(ReadProperty<float>(*NewUntouched, "SpinSpeed") == 90.0f); // lo demás, el valor nuevo
    FARO_EXPECT(ReadProperty<int32>(*NewEdited, "Turns") == 7);
    FARO_EXPECT(NewEdited->GetActorLocation().Equals({10.0f, 20.0f, 30.0f}));
    FARO_EXPECT(Find(PlainName.ToString().ToStdString().c_str())->GetAttachParentActor() == NewEdited);
    FARO_EXPECT(World.FindGroup(NewEdited) >= 0 && World.FindGroup(NewEdited) == World.FindGroup(NewUntouched));
    FARO_EXPECT(World.GetSelection().GetPrimary() == NewEdited);

    // --- El historial de antes sigue sirviendo ---
    FARO_EXPECT(History.Undo());
    FARO_EXPECT(Find("FaroGiratorio_3") == nullptr);
    FARO_EXPECT(History.Redo());
    FARO_EXPECT(Find("FaroGiratorio_3") != nullptr && Module.Owns(*Find("FaroGiratorio_3")));

    // --- Si desaparece una clase en uso, se queda la versión anterior ---
    ReplaceInFile(Header, "AFaroGiratorio", "AFaroNuevo");
    ReplaceInFile(Source, "AFaroGiratorio", "AFaroNuevo");
    Build = BuildAndWait(Builder, Project);
    FARO_EXPECT(Build.bSuccess);
    Reload = ReloadGameModule(Module, Build.Module, &World, &History);
    FARO_EXPECT(!Reload.bSuccess && Reload.Error.Contains("AFaroGiratorio"));
    FARO_EXPECT(Reload.LostActors == 0 && !Reload.bHistoryCleared);
    FARO_EXPECT(FReflectionRegistry::FindClass("AFaroNuevo") == nullptr);
    FARO_EXPECT(Find("FaroGiratorio_1") != nullptr && ReadProperty<float>(*Find("FaroGiratorio_1"), "SpinSpeed") == 10.0f);

    // --- Sin actores sí se puede, y el historial que los usaba se olvida ---
    World.DestroyActors({Find("FaroGiratorio_1"), Find("FaroGiratorio_2"), Find("FaroGiratorio_3")});
    Reload = ReloadGameModule(Module, Build.Module, &World, &History);
    FARO_EXPECT(Reload.bSuccess && Reload.bHistoryCleared && History.Num() == 0);
    FARO_EXPECT(FReflectionRegistry::FindClass("AFaroNuevo") != nullptr);

    World.Shutdown();
    FARO_EXPECT(Module.Unload(&Error));
    FARO_EXPECT(FReflectionRegistry::FindClass("AFaroNuevo") == nullptr);
}
