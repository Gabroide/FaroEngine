// PackageJob.cpp — ver PackageJob.h.
#include "Package/PackageJob.h"

#include <algorithm>
#include <vector>

#include "Accessibility/ProjectValidator.h"
#include "Assets/AssetRegistry.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Object/GarbageCollector.h"

namespace Faro::Editor
{
    namespace
    {
        // La primera compilación tarda minutos y montar la carpeta, segundos.
        constexpr int32 BuildPercent = 70;
        // Runtime y las nueve bibliotecas que usa.
        constexpr int32 RuntimeProjectCount = 10;
    }

    FPackageJob::~FPackageJob()
    {
        Cancel();
        if (Worker.joinable())
        {
            Worker.join();
        }
    }

    bool FPackageJob::Start(const FProjectFile& Project, const std::filesystem::path& Destination, const std::filesystem::path& InEngineRoot, TArray<FString> InWarnings)
    {
        if (bBusy)
        {
            return false;
        }
        if (Worker.joinable())
        {
            Worker.join();
        }
        EngineRoot = InEngineRoot;
        Warnings = std::move(InWarnings);
        Request = {};
        Request.Project = Project;
        Request.Destination = Destination;
        Request.EngineContent = EngineRoot / L"Content";
        bCancel = false;
        {
            std::scoped_lock Lock(Mutex);
            State = {};
            Result.reset();
        }
        // Antes de compilar: esperar minutos para saber que la carpeta no vale sería una burla.
        if (const FString Problem = CheckPackageRequest(Request); !Problem.IsEmpty())
        {
            std::scoped_lock Lock(Mutex);
            Result = FPackageJobResult{.Error = Problem};
            bBusy = true;
            return true;
        }
        // Siempre Release, sea cual sea la del editor.
        bBusy = Builder.Start({.Project = EngineRoot / L"Runtime" / L"Runtime.vcxproj", .Host = FString(), .Configuration = "Release", .Root = EngineRoot});
        return bBusy;
    }

    void FPackageJob::Cancel()
    {
        bCancel = true;
        Builder.Cancel();
    }

    FPackageState FPackageJob::GetState() const
    {
        std::scoped_lock Lock(Mutex);
        FPackageState Now = State;
        if (Now.Phase == EPackagePhase::Building)
        {
            Now.Percent = BuildPercent * std::min(Builder.GetFinishedProjects(), RuntimeProjectCount) / RuntimeProjectCount;
        }
        return Now;
    }

    std::optional<FPackageJobResult> FPackageJob::Poll()
    {
        std::optional<FPackageJobResult> Done;
        if (Builder.IsRunning())
        {
            if (const std::optional<Scripting::FGameBuildResult> Build = Builder.Poll())
            {
                Done = OnBuilt(*Build);
            }
        }
        else
        {
            std::scoped_lock Lock(Mutex);
            Done = std::move(Result);
            Result.reset();
        }
        if (Done)
        {
            bBusy = false;
        }
        return Done;
    }

    std::optional<FPackageJobResult> FPackageJob::OnBuilt(const Scripting::FGameBuildResult& Build)
    {
        if (Build.bCancelled || bCancel)
        {
            return FPackageJobResult{.bCancelled = true};
        }
        if (!Build.bSuccess)
        {
            return FPackageJobResult{.Error = DescribePackageBuildError(Build.Errors), .BuildErrors = Build.Errors};
        }
        const std::filesystem::path Binaries = EngineRoot / L"Binaries" / L"x64" / L"Release";
        Request.Program = Binaries / L"Runtime.exe";
        Request.Shaders = Binaries / L"Shaders";
        Request.RuntimeLibraries = FindRuntimeLibraries(Build.VisualStudio);
        if (Request.RuntimeLibraries.empty())
        {
            return FPackageJobResult{.Error = FARO_TEXT("Empaquetar", "SinBibliotecas",
                                                        "A Visual Studio le faltan las bibliotecas que se reparten con el juego. Añade en su instalador el "
                                                        "componente Archivos redistribuibles de C++ y vuelve a empaquetar.")
                                                  .ToString()};
        }
        {
            std::scoped_lock Lock(Mutex);
            State = {.Phase = EPackagePhase::Cooking, .Percent = BuildPercent};
        }
        Worker = std::thread(
            [this]
            {
                FPackageJobResult Done;
                Done.bSuccess = PackageProject(Request, Done.Package,
                                               [this](EPackagePhase Phase, float Fraction)
                                               {
                                                   std::scoped_lock Lock(Mutex);
                                                   State = {.Phase = Phase, .Percent = BuildPercent + static_cast<int32>(Fraction * (100 - BuildPercent))};
                                                   return !bCancel;
                                               });
                Done.Error = Done.Package.Error;
                Done.Package.Warnings.insert(Done.Package.Warnings.begin(), Warnings.begin(), Warnings.end());
                Done.bCancelled = !Done.bSuccess && Done.Error.IsEmpty();
                std::scoped_lock Lock(Mutex);
                Result = std::move(Done);
            });
        return std::nullopt;
    }

    TArray<FString> FindPackageAccessibilityErrors(const FProjectFile& Project)
    {
        FVirtualFileSystem Files;
        Project.Mount(Files);
        FAssetRegistry Registry(Files);
        [[maybe_unused]] const auto Unreadable = Registry.Scan(); // de lo que no se lee ya avisa PackageProject
        TArray<FString> Lines;
        const FValidationReport Report = ValidateProject(Registry, GetInputConfigFile(), &Project);
        CollectGarbage(); // los niveles y las interfaces leídos ya no hacen falta
        for (const FValidationIssue& Issue : Report.Issues)
        {
            if (Issue.bError)
            {
                Lines.push_back(FString::Printf("{}: {} {}", Issue.Where, Issue.Problem, Issue.Fix));
            }
        }
        if (!Lines.empty())
        {
            Lines.insert(Lines.begin(), FormatText(FARO_TEXT("Empaquetar", "Accesibilidad",
                                                             "El juego tiene errores de accesibilidad: {}. Ctrl+F7 abre el informe, con cómo arreglarlos."),
                                                   Lines.size()));
        }
        return Lines;
    }

    std::filesystem::path FindRuntimeLibraries(const std::filesystem::path& VisualStudio)
    {
        // <VS>/VC/Redist/MSVC/14.51.36231/x64/Microsoft.VC145.CRT. Valen las más nuevas: son compatibles con lo anterior.
        std::filesystem::path Best;
        std::vector<int32> BestVersion;
        std::error_code Problem;
        for (std::filesystem::directory_iterator It(VisualStudio / L"VC" / L"Redist" / L"MSVC", Problem), End; !Problem && It != End; It.increment(Problem))
        {
            // Por números, no por letras: 14.9 es anterior a 14.10. Hay también una carpeta «v145», que no es una versión.
            std::vector<int32> Version;
            for (const wchar_t Letter : L"." + It->path().filename().wstring())
            {
                if (Letter == L'.')
                {
                    Version.push_back(0);
                }
                else if (Letter >= L'0' && Letter <= L'9')
                {
                    Version.back() = Version.back() * 10 + (Letter - L'0');
                }
                else
                {
                    Version.clear();
                    break;
                }
            }
            const std::filesystem::path Folder = It->path() / L"x64" / L"Microsoft.VC145.CRT";
            std::error_code Ignored;
            if (Version > BestVersion && std::filesystem::exists(Folder / L"vcruntime140.dll", Ignored))
            {
                Best = Folder;
                BestVersion = Version;
            }
        }
        return Best;
    }

    FString DescribePackageBuildError(const TArray<Scripting::FBuildDiagnostic>& Errors)
    {
        if (Errors.empty())
        {
            return FARO_TEXT("Scripting", "MsBuildFallo", "MSBuild ha fallado sin decir por qué.").ToString();
        }
        const Scripting::FBuildDiagnostic& First = Errors.front();
        if (First.Code == "LNK1168" || (First.Code == "LNK1104" && First.Message.Contains("Runtime.exe")))
        {
            return FARO_TEXT("Empaquetar", "RuntimeAbierto", "Hay un juego abierto que usa el mismo programa. Ciérralo y vuelve a empaquetar.").ToString();
        }
        if (First.Code.IsEmpty() && First.File.IsEmpty())
        {
            return First.Message; // no es de una línea: ya es una frase, como que falta Visual Studio
        }
        return FormatText(FARO_TEXT("Empaquetar", "MotorNoCompila",
                                    "El programa del juego no compila. No es por tu proyecto, sino por el código del motor. Errores: {}. F8 los recorre en el Output Log."),
                          Errors.size());
    }

    FString FPackageProgressAnnouncer::Update(const FPackageState& State)
    {
        const int32 Step = State.Percent / 10;
        const bool bPhase = LastPhase != State.Phase;
        if (!bPhase && Step <= LastStep)
        {
            return {};
        }
        LastPhase = State.Phase;
        LastStep = std::max(Step, LastStep);
        return bPhase ? FormatText(FARO_TEXT("Empaquetar", "ProgresoFase", "{}, {} %."), GetPackagePhaseName(State.Phase), State.Percent)
                      : FormatText(FARO_TEXT("Empaquetar", "Progreso", "{} %."), State.Percent);
    }
}
