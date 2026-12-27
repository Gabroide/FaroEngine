// PackageTests.cpp — etapa 14C: empaquetar un proyecto y volver a abrirlo como lo haría el Runtime. El programa, los shaders y
// las DLL son archivos de mentira: compilar de verdad no es cosa de las pruebas.
#include <algorithm>
#include <fstream>
#include <iterator>

#include "Assets/AssetCooker.h"
#include "Assets/AssetRegistry.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Input/InputConfig.h"
#include "Package/PackageJob.h"
#include "Paths.h"
#include "Project/ProjectPackager.h"
#include "TestFramework.h"

using namespace Faro;

namespace
{
    namespace fs = std::filesystem;

    void Write(const fs::path& File, std::string_view Text)
    {
        fs::create_directories(File.parent_path());
        std::ofstream(File, std::ios::binary) << Text;
    }

    std::string Read(const fs::path& File)
    {
        std::ifstream Stream(File, std::ios::binary);
        return {std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>()};
    }

    // Un proyecto recién creado y lo que saldría de compilar.
    struct FFixture
    {
        fs::path Root;
        FPackageRequest Request;
        FPackageResult Result;
        FString Error;

        explicit FFixture(const wchar_t* Name) : Root(fs::temp_directory_path() / Name)
        {
            std::error_code Ignored;
            fs::remove_all(Root, Ignored);
            fs::create_directories(Root);
            CreateProject({.Name = "Niño & Faro", .Folder = Root, .Template = EProjectTemplate::AudioGame}, Request.Project, Error);
            Request.Destination = Root;
            Request.EngineContent = FPaths::FindEngineContentDir();
            Request.Program = Root / L"Hecho" / L"Runtime.exe";
            Request.Shaders = Root / L"Hecho" / L"Shaders";
            Request.RuntimeLibraries = Root / L"Hecho" / L"CRT";
            Write(Request.Program, "programa");
            Write(Request.Shaders / L"Basic_VS.cso", "shader");
            Write(Request.Shaders / L"Basic_VS.pdb", "no se reparte");
            Write(Request.RuntimeLibraries / L"vcruntime140.dll", "dll");
        }
        ~FFixture()
        {
            std::error_code Ignored;
            fs::remove_all(Root, Ignored);
        }

        bool Package(const FPackageProgress& Progress = {}) { return PackageProject(Request, Result, Progress); }
        // Las carpetas a medio hacer llevan su apellido entre paréntesis.
        [[nodiscard]] bool HasLeftovers() const
        {
            return std::any_of(fs::directory_iterator(Root), fs::directory_iterator(),
                               [](const fs::directory_entry& Entry) { return Entry.path().filename().wstring().find(L'(') != std::wstring::npos; });
        }
    };
}

FARO_TEST(Package, SeAbreComoLoHaceElRuntime)
{
    FFixture Fixture(L"FaroPaqueteAbrir");
    // Un asset, con su original, y otro archivo suelto que un nivel nombra por su ruta.
    const fs::path Content = Fixture.Request.Project.GetContentDir();
    FAsset Asset;
    Asset.Header.Id = FGuid::NewGuid();
    Asset.Header.Type = EAssetType::Texture;
    Asset.Header.Sources = {{.Path = "/Game/Origen/Foto.png"}};
    Asset.Payload = {1, 2, 3};
    {
        FVirtualFileSystem Files;
        Fixture.Request.Project.Mount(Files);
        FAssetRegistry Registry(Files);
        FARO_EXPECT(Registry.Save("/Game/Foto", Asset, Fixture.Error));
    }
    Write(Content / L"Origen" / L"Foto.png", "original");
    Write(Content / L"Datos" / L"Suelto.txt", "suelto");

    FARO_EXPECT(Fixture.Package());
    FARO_EXPECT(Fixture.Result.Error.IsEmpty());
    FARO_EXPECT(Fixture.Result.AssetCount >= 1);
    const fs::path Folder = Fixture.Result.Folder;
    FARO_EXPECT(Read(Fixture.Result.Program) == "programa");
    FARO_EXPECT(Fixture.Result.Program.filename() == Fixture.Request.Project.File.stem().wstring() + L".exe");
    FARO_EXPECT(fs::exists(Folder / L"vcruntime140.dll"));
    FARO_EXPECT(fs::exists(Folder / L"Shaders" / L"Basic_VS.cso"));
    FARO_EXPECT(!fs::exists(Folder / L"Shaders" / L"Basic_VS.pdb"));
    FARO_EXPECT(fs::exists(Folder / L"Content" / L"Config" / L"Controles.json"));
    FARO_EXPECT(fs::exists(Folder / L"Content" / L"Meshes" / L"Cubo.bin"));
    FARO_EXPECT(!fs::exists(Folder / L"Content" / L"Shaders"));
    FARO_EXPECT(fs::exists(Folder / L"Juego" / L"Content" / L"Datos" / L"Suelto.txt"));
    FARO_EXPECT(!fs::exists(Folder / L"Juego" / L"Content" / L"Origen" / L"Foto.png")); // ya está en lo cocinado
    FARO_EXPECT(!Fixture.HasLeftovers());

    FProjectFile Packaged;
    FARO_EXPECT(LoadProject(FindPackagedProject(Folder), Packaged, Fixture.Error));
    FARO_EXPECT(CheckProjectSettings(Packaged).IsEmpty());
    FCookedAssets Cooked;
    FARO_EXPECT(Cooked.Open(GetCookedDir(Packaged), Fixture.Error));
    const FCookedAssets::FEntry* const Entry = Cooked.FindByPath("/Game/Foto");
    FARO_EXPECT(Entry != nullptr);
    FAsset Loaded;
    FARO_EXPECT(Entry != nullptr && Cooked.Load(Entry->Id, Loaded, Fixture.Error) && Loaded.Payload == Asset.Payload);
    FARO_EXPECT(FindPackagedProject(Fixture.Root).empty());
    // Sin el archivo del proyecto sigue siendo un paquete, pero no se abre.
    fs::remove(Packaged.File);
    const fs::path Missing = FindPackagedProject(Folder);
    FARO_EXPECT(!Missing.empty());
    FARO_EXPECT(!LoadProject(Missing, Packaged, Fixture.Error));
}

FARO_TEST(Package, ElOriginalQueUsaUnNivelSiSeReparte)
{
    FFixture Fixture(L"FaroPaqueteOriginal");
    const fs::path Content = Fixture.Request.Project.GetContentDir();
    FAsset Asset;
    Asset.Header.Id = FGuid::NewGuid();
    Asset.Header.Type = EAssetType::Texture;
    Asset.Header.Sources = {{.Path = "/Game/Origen/Casa.gltf"}, {.Path = "/Game/Origen/Casa.bin"}};
    {
        FVirtualFileSystem Files;
        Fixture.Request.Project.Mount(Files);
        FAssetRegistry Registry(Files);
        FARO_EXPECT(Registry.Save("/Game/Casa", Asset, Fixture.Error));
    }
    Write(Content / L"Origen" / L"Casa.gltf", "malla");
    Write(Content / L"Origen" / L"Casa.bin", "datos");
    Write(Content / L"Niveles" / L"Otro.json", R"({"MeshPath": "/Game/Origen/Casa.gltf"})");
    FARO_EXPECT(Fixture.Package());
    const fs::path Origin = Fixture.Result.Folder / L"Juego" / L"Content" / L"Origen";
    FARO_EXPECT(fs::exists(Origin / L"Casa.gltf"));
    FARO_EXPECT(fs::exists(Origin / L"Casa.bin"));
}

FARO_TEST(Package, SustituyeElAnteriorPeroNuncaLoAjeno)
{
    FFixture Fixture(L"FaroPaqueteSustituir");
    FARO_EXPECT(Fixture.Package());
    const fs::path Program = Fixture.Result.Program;
    const fs::path Folder = Fixture.Result.Folder;
    Write(Fixture.Request.Program, "programa nuevo");
    FARO_EXPECT(Fixture.Package());
    FARO_EXPECT(Read(Program) == "programa nuevo");
    FARO_EXPECT(!Fixture.HasLeftovers());

    // Un archivo que alguien dejó dentro: no se toca nada y se dice cuál es.
    Write(Folder / L"notas.txt", "mías");
    Write(Fixture.Request.Program, "programa tercero");
    FARO_EXPECT(!Fixture.Package());
    FARO_EXPECT(Fixture.Result.Error.Contains("notas.txt"));
    FARO_EXPECT(Read(Folder / L"notas.txt") == "mías");
    FARO_EXPECT(Read(Program) == "programa nuevo");

    // Una carpeta con ese nombre que nunca fue un paquete.
    fs::remove_all(Folder);
    Write(Folder / L"foto.png", "mía");
    FARO_EXPECT(!Fixture.Package());
    FARO_EXPECT(Read(Folder / L"foto.png") == "mía");
    FARO_EXPECT(!Fixture.HasLeftovers());
}

FARO_TEST(Package, CancelarOFallarDejaElAnteriorEntero)
{
    FFixture Fixture(L"FaroPaqueteCancelar");
    FARO_EXPECT(Fixture.Package());
    const fs::path Program = Fixture.Result.Program;
    Write(Fixture.Request.Program, "otro");
    FARO_EXPECT(!Fixture.Package([](EPackagePhase Phase, float) { return Phase != EPackagePhase::Copying; }));
    FARO_EXPECT(Fixture.Result.Error.IsEmpty()); // cancelado no es un error
    FARO_EXPECT(Read(Program) == "programa");
    FARO_EXPECT(!Fixture.HasLeftovers());

    fs::remove(Fixture.Request.Program);
    FARO_EXPECT(!Fixture.Package());
    FARO_EXPECT(Fixture.Result.Error.Contains("Runtime.exe"));
    FARO_EXPECT(Read(Program) == "programa");
    FARO_EXPECT(!Fixture.HasLeftovers());
}

FARO_TEST(Package, CompruebaAntesDeCompilar)
{
    FFixture Fixture(L"FaroPaqueteComprobar");
    FARO_EXPECT(CheckPackageRequest(Fixture.Request).IsEmpty());
    FPackageRequest Inside = Fixture.Request;
    Inside.Destination = Fixture.Request.Project.GetContentDir() / L"Salida";
    FARO_EXPECT(!CheckPackageRequest(Inside).IsEmpty());
    FPackageRequest Relative = Fixture.Request;
    Relative.Destination = L"Salida";
    FARO_EXPECT(!CheckPackageRequest(Relative).IsEmpty());
    FPackageRequest NoLevel = Fixture.Request;
    NoLevel.Project.StartLevel = "/Game/Niveles/NoEsta.json";
    FARO_EXPECT(CheckPackageRequest(NoLevel).Contains("NoEsta.json"));
}

FARO_TEST(Package, ElProgresoNuncaBajaYLlegaAlFinal)
{
    FFixture Fixture(L"FaroPaqueteProgreso");
    float Last = 0.0f;
    bool bForward = true;
    FARO_EXPECT(Fixture.Package(
        [&](EPackagePhase, float Fraction)
        {
            bForward = bForward && Fraction >= Last;
            Last = Fraction;
            return true;
        }));
    FARO_EXPECT(bForward);
    FARO_EXPECT_NEAR(Last, 1.0f, 0.0001f);
}

FARO_TEST(Package, ElProgresoSeDiceCadaDiezPorCientoYAlCambiarDeFase)
{
    Editor::FPackageProgressAnnouncer Announcer;
    FARO_EXPECT(Announcer.Update({EPackagePhase::Building, 0}).Contains("Compilando"));
    FARO_EXPECT(Announcer.Update({EPackagePhase::Building, 0}).IsEmpty());
    FARO_EXPECT(Announcer.Update({EPackagePhase::Building, 9}).IsEmpty());
    FARO_EXPECT(Announcer.Update({EPackagePhase::Building, 10}).Contains("10"));
    FARO_EXPECT(Announcer.Update({EPackagePhase::Building, 19}).IsEmpty());
    FARO_EXPECT(Announcer.Update({EPackagePhase::Building, 42}).Contains("42"));
    FARO_EXPECT(Announcer.Update({EPackagePhase::Cooking, 42}).Contains("assets"));
    FARO_EXPECT(Announcer.Update({EPackagePhase::Cooking, 42}).IsEmpty());
}

FARO_TEST(Package, LeemeConEstructuraYTodasLasTeclas)
{
    FInputConfig Controls;
    FString Error;
    FARO_EXPECT(LoadInputConfig(GetInputConfigFile(), Controls, Error));
    FProjectFile Project;
    Project.File = L"C:\\Juegos\\Faro.faroproject";
    Project.Name = "Luz & <sombra>";
    const FString Html = BuildPackageReadme(Project, Controls);
    FARO_EXPECT(Html.Contains("<html lang=\"es\">"));
    FARO_EXPECT(Html.Contains("<h1>Luz &amp; &lt;sombra&gt;</h1>"));
    FARO_EXPECT(!Html.Contains("<sombra>"));
    FARO_EXPECT(Html.Contains("Faro.exe"));
    FARO_EXPECT(Html.Contains("<th scope=\"col\">"));
    FARO_EXPECT(!Html.Contains("<td></td>"));
    for (const FInputContextDesc& Context : Controls.Contexts)
    {
        for (const FInputBindingDesc& Binding : Context.Bindings)
        {
            if (Binding.Action == FName("Disparar") || Binding.Action == FName("Interactuar") || Binding.Action == FName("Inspeccionar"))
            {
                FARO_EXPECT(!Html.Contains(FString::Printf("<th scope=\"row\">{}</th>", Controls.FindAction(Binding.Action)->DisplayName.ToString()).View()));
                continue; // el juego empaquetado no las atiende
            }
            FARO_EXPECT(Html.Contains(Controls.FindAction(Binding.Action)->DisplayName.ToString().View()));
            FARO_EXPECT(Html.Contains(FKey::FromName(Binding.Key.View()).GetDisplayName().View()));
        }
    }
}

FARO_TEST(Package, BibliotecasPorVersionYNoPorLetras)
{
    const FFixture Fixture(L"FaroPaqueteCrt");
    const fs::path Redist = Fixture.Root / L"VC" / L"Redist" / L"MSVC";
    for (const wchar_t* const Version : {L"14.9.1", L"14.52.2", L"14.51.36231", L"v145"})
    {
        Write(Redist / Version / L"x64" / L"Microsoft.VC145.CRT" / L"vcruntime140.dll", "dll");
    }
    Write(Redist / L"14.99.1" / L"x64" / L"Microsoft.VC143.CRT" / L"vcruntime140.dll", "otra");
    FARO_EXPECT(Editor::FindRuntimeLibraries(Fixture.Root) == Redist / L"14.52.2" / L"x64" / L"Microsoft.VC145.CRT");
    FARO_EXPECT(Editor::FindRuntimeLibraries(Fixture.Root / L"NoEsta").empty());
}

FARO_TEST(Package, ErroresDeCompilarEnPalabras)
{
    FARO_EXPECT(Editor::DescribePackageBuildError({{.File = "LINK", .Code = "LNK1168", .Message = "no se puede abrir Runtime.exe"}}).Contains("abierto"));
    FARO_EXPECT(Editor::DescribePackageBuildError({{.Message = "Falta Visual Studio."}}) == "Falta Visual Studio.");
    FARO_EXPECT(Editor::DescribePackageBuildError({{.File = "a.cpp", .Line = 1, .Code = "C2065", .Message = "x"}}).Contains("F8"));
}
