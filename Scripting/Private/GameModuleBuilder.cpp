// GameModuleBuilder.cpp — ver GameModuleBuilder.h.
#include "GameModuleBuilder.h"

#include <windows.h>

#include <chrono>
#include <fstream>
#include <iterator>
#include <string>

#include "GameModule.h"
#include "String/Text.h"

namespace Faro::Scripting
{
    namespace
    {
        // Cierra el HANDLE al salir del bloque.
        struct FScopedHandle
        {
            explicit FScopedHandle(HANDLE InHandle) : Handle(InHandle) {}
            ~FScopedHandle()
            {
                if (Handle != nullptr && Handle != INVALID_HANDLE_VALUE)
                {
                    CloseHandle(Handle);
                }
            }
            FScopedHandle(const FScopedHandle&) = delete;
            FScopedHandle& operator=(const FScopedHandle&) = delete;
            HANDLE Handle;
        };

        std::string ReadFile(const std::filesystem::path& Path)
        {
            std::ifstream Stream(Path, std::ios::binary);
            return {std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>()};
        }

        FGameBuildResult Failure(const FText& Message)
        {
            FGameBuildResult Result;
            Result.Errors.push_back({.Message = Message.ToString()});
            return Result;
        }
    }

    FGameModuleBuilder::~FGameModuleBuilder()
    {
        Cancel();
        if (Worker.joinable())
        {
            Worker.join();
        }
    }

    bool FGameModuleBuilder::Start(const FGameBuildRequest& Request, std::function<void()> OnFinished)
    {
        if (bBusy)
        {
            return false;
        }
        if (Worker.joinable())
        {
            Worker.join();
        }
        bBusy = true;
        bCancel = false;
        Worker = std::thread([this, Request, OnFinished = std::move(OnFinished)] {
            const auto Begin = std::chrono::steady_clock::now();
            FGameBuildResult Done = Run(Request);
            Done.Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - Begin).count();
            Done.bCancelled = bCancel;
            Done.bSuccess = Done.bSuccess && !Done.bCancelled;
            {
                std::scoped_lock Lock(Mutex);
                Result = std::move(Done);
            }
            if (OnFinished)
            {
                OnFinished();
            }
        });
        return true;
    }

    std::optional<FGameBuildResult> FGameModuleBuilder::Poll()
    {
        std::scoped_lock Lock(Mutex);
        std::optional<FGameBuildResult> Done = std::move(Result);
        Result.reset();
        if (Done)
        {
            bBusy = false;
        }
        return Done;
    }

    void FGameModuleBuilder::Cancel()
    {
        std::scoped_lock Lock(Mutex);
        bCancel = true;
        if (Job != nullptr)
        {
            TerminateJobObject(Job, 1); // MSBuild y los compiladores que haya lanzado
        }
    }

    bool FGameModuleBuilder::RunProcess(const std::wstring& CommandLine, void* Output, uint32& OutExitCode)
    {
        const FScopedHandle NewJob(CreateJobObjectW(nullptr, nullptr));
        STARTUPINFOW Startup = {};
        Startup.cb = sizeof(Startup);
        if (Output != nullptr)
        {
            Startup.dwFlags = STARTF_USESTDHANDLES;
            Startup.hStdOutput = Output;
            Startup.hStdError = Output;
        }
        PROCESS_INFORMATION Info = {};
        std::wstring Mutable = CommandLine; // CreateProcessW escribe en ella
        // Suspendido hasta estar en el grupo: así ningún hijo suyo queda fuera.
        if (!CreateProcessW(nullptr, Mutable.data(), nullptr, nullptr, Output != nullptr, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr,
                            &Startup, &Info))
        {
            return false;
        }
        const FScopedHandle Process(Info.hProcess);
        const FScopedHandle Thread(Info.hThread);
        AssignProcessToJobObject(NewJob.Handle, Process.Handle);
        {
            std::scoped_lock Lock(Mutex);
            if (bCancel)
            {
                TerminateProcess(Process.Handle, 1);
                return false;
            }
            Job = NewJob.Handle;
        }
        ResumeThread(Thread.Handle);
        WaitForSingleObject(Process.Handle, INFINITE);
        {
            std::scoped_lock Lock(Mutex);
            Job = nullptr;
        }
        DWORD ExitCode = 1;
        GetExitCodeProcess(Process.Handle, &ExitCode);
        OutExitCode = ExitCode;
        return !bCancel;
    }

    FGameBuildResult FGameModuleBuilder::Run(const FGameBuildRequest& Request)
    {
        const std::filesystem::path Folder = Request.Project.parent_path();
        const std::filesystem::path Work = Folder / L"Intermediate" / L"Editor";
        std::error_code Problem;
        std::filesystem::create_directories(Work, Problem);
        if (Problem)
        {
            return Failure(FARO_TEXT("Scripting", "SinCarpeta", "No se puede escribir en la carpeta del módulo de juego."));
        }

        // 1. MSBuild: vswhere viene con el instalador de Visual Studio, siempre en la misma carpeta.
        const std::filesystem::path Found = Work / L"msbuild.txt";
        std::filesystem::path MsBuild;
        {
            wchar_t ProgramFiles[MAX_PATH] = {};
            GetEnvironmentVariableW(L"ProgramFiles(x86)", ProgramFiles, MAX_PATH);
            const std::wstring Command = L"\"" + std::wstring(ProgramFiles) +
                                         L"\\Microsoft Visual Studio\\Installer\\vswhere.exe\" -latest -utf8 "
                                         L"-requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\\Current\\Bin\\MSBuild.exe";
            SECURITY_ATTRIBUTES Inherit = {sizeof(Inherit), nullptr, TRUE};
            uint32 ExitCode = 1;
            {
                const FScopedHandle Output(
                    CreateFileW(Found.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &Inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
                if (Output.Handle != INVALID_HANDLE_VALUE)
                {
                    RunProcess(Command, Output.Handle, ExitCode);
                }
            }
            const std::string Text = ReadFile(Found);
            MsBuild = FString(std::string_view(Text).substr(0, Text.find_first_of("\r\n"))).ToWide();
        }
        if (MsBuild.empty())
        {
            return Failure(FARO_TEXT("Scripting", "SinVisualStudio",
                                     "No se encuentra Visual Studio con las herramientas de C++. Instálalo para compilar el código del juego."));
        }

        // 2. Compilar. Sin reutilizar procesos de MSBuild: uno que quedara vivo tendría abiertos los archivos.
        const std::filesystem::path Log = Work / L"compilacion.log";
        std::filesystem::remove(Log, Problem);
        const std::wstring Command = L"\"" + MsBuild.wstring() + L"\" \"" + Request.Project.wstring() +
                                     L"\" /m /nologo /nodeReuse:false /noConsoleLogger /p:Platform=x64 /p:Configuration=" +
                                     FString(FARO_GAME_MODULE_CONFIGURATION).ToWide() + L" /p:FaroHost=" + Request.Host.ToWide() +
                                     L" /fl \"/flp:LogFile=" + Log.wstring() + L";Encoding=UTF-8;ErrorsOnly;WarningsOnly;NoSummary\"";
        uint32 ExitCode = 1;
        const bool bRan = RunProcess(Command, nullptr, ExitCode);

        FGameBuildResult Done;
        Done.bSuccess = bRan && ExitCode == 0;
        Done.Module = Folder / L"Binaries" / L"x64" / FString(FARO_GAME_MODULE_CONFIGURATION).ToWide() / Request.Project.stem();
        Done.Module += L".dll";
        if (!Done.bSuccess)
        {
            const std::string Text = ReadFile(Log);
            Done.Errors = ParseBuildErrors(Text, Folder);
            if (Done.Errors.empty())
            {
                const FString Detail = FString(Text).TrimStartAndEnd();
                Done.Errors.push_back({.Message = Detail.IsEmpty() ? FARO_TEXT("Scripting", "MsBuildFallo", "MSBuild ha fallado sin decir por qué.").ToString()
                                                                   : Detail});
            }
        }
        return Done;
    }
}
