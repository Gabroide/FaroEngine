// EditorMain.cpp — punto de entrada del editor de Faro.
//
// Prepara los servicios que necesita la interfaz (COM para UI Automation y anotaciones,
// controles comunes, traducciones, sistema de archivos virtual y registro en memoria para el
// Output Log), crea la ventana principal y ejecuta el bucle de mensajes.
//
// El bucle usa IsDialogMessage aunque la ventana no sea un diálogo: así Tab y Mayús+Tab
// recorren los controles de los paneles igual que en cualquier diálogo de Windows. Antes se dan
// los atajos globales del editor (F6, Ctrl+Tab, Alt+Mayús+flechas) y después se comprueba si el
// foco cambió de panel.
//
// Faro-Editor.exe [archivo.faroproject] abre ese proyecto; sin él, enseña el Project Browser (14A). Las órdenes --cocinar y
// --validar admiten también el proyecto, al final.
//
// Faro-Editor.exe --exportar-atajos <archivo.md> no abre ventana: escribe la tabla de todas las
// órdenes con su atajo (la de docs/ACCESIBILIDAD.md) generada desde el registro de comandos. Termina con código 2, y
// dice cuáles, si alguna orden no tiene nombre, descripción o menú, o si dos comparten atajo.
//
// Faro-Editor.exe --cocinar <carpeta> tampoco: prepara los assets para el Runtime y termina con código
// 0 si todo fue bien. El resultado se escribe en la salida estándar, si la hay, para usarlo en scripts.
//
// Faro-Editor.exe --validar <informe.md> escribe el informe de accesibilidad del proyecto y termina con código 0 si no
// hay errores (los avisos no cuentan): así, un script puede negarse a publicar un juego con botones sin nombre.
#include <windows.h>

#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>

#include <fstream>

#include "AccessibleControls.h"
#include "Accessibility/ProjectValidator.h"
#include "Assets/AssetCooker.h"
#include "EditorContext.h"
#include "EditorMainWindow.h"
#include "AudioEngine.h"
#include "FaroBuild.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Paths.h"
#include "Package/PackageJob.h"
#include "Project/ProjectFile.h"
#include "String/TextLocalization.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

FARO_DEFINE_LOG_CATEGORY(LogEditor, Log);

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int ShowCommand)
{
    using namespace Faro;

    // STA: los controles comunes y los proveedores UIA de ventana lo esperan.
    const HRESULT ComResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX Controls = {};
    Controls.dwSize = sizeof(Controls);
    Controls.dwICC = ICC_BAR_CLASSES | ICC_TAB_CLASSES | ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES |
                     ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES;
    InitCommonControlsEx(&Controls);

    // El sink se registra lo primero para que el Output Log muestre también el arranque.
    FMemoryLogSink LogSink;
    FLog::AddSink(LogSink);

    FTextLocalization::LoadCulturesFromDirectory(FPaths::FindEngineContentDir() / L"Localization");
    FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
    if (!FileSystem.IsMounted("/Saved"))
    {
        FileSystem.Mount("/Saved", FPaths::GetExecutableDir() / L"Saved");
    }
    FARO_LOG(LogEditor, Log, "Faro Editor ({}) arrancando.", FARO_CONFIG_NAME);

    int ExitCode = 1;
    int ArgCount = 0;
    LPWSTR* Args = CommandLineToArgvW(GetCommandLineW(), &ArgCount);
    std::filesystem::path ProjectArg;
    if (Args != nullptr && ArgCount >= 2 && lstrcmpiW(std::filesystem::path(Args[ArgCount - 1]).extension().c_str(), ProjectExtension.data()) == 0)
    {
        ProjectArg = Args[ArgCount - 1];
    }
    const bool bCommandLine = Args != nullptr && ArgCount >= 3 && (lstrcmpiW(Args[1], L"--cocinar") == 0 || lstrcmpiW(Args[1], L"--validar") == 0 || lstrcmpiW(Args[1], L"--empaquetar") == 0);
    FProjectFile CommandProject;
    if (bCommandLine)
    {
        // Sin proyecto, el contenido de ejemplo del motor.
        FString Problem;
        if (ProjectArg.empty())
        {
            FileSystem.Mount("/Game", FPaths::FindEngineContentDir() / L"Game");
        }
        else if (LoadProject(ProjectArg, CommandProject, Problem))
        {
            CommandProject.Mount(FileSystem);
        }
        else
        {
            const FString Text = FString::Printf("{}\r\n", Problem);
            DWORD Written = 0;
            WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), Text.View().data(), static_cast<DWORD>(Text.View().size()), &Written, nullptr);
            LocalFree(Args);
            FLog::RemoveSink(LogSink);
            if (SUCCEEDED(ComResult))
            {
                CoUninitialize();
            }
            return 1;
        }
    }
    if (Args != nullptr && ArgCount >= 3 && lstrcmpiW(Args[1], L"--exportar-atajos") == 0)
    {
        // Sin ventana: solo el registro de comandos. Los atajos son los predeterminados (no se
        // lee el archivo del usuario): la documentación describe el editor recién instalado.
        Editor::FEditorMainWindow Exporter(LogSink);
        const FString Table = Exporter.ExportShortcutsMarkdown();
        std::ofstream Out(std::filesystem::path(Args[2]), std::ios::binary);
        Out.write(Table.View().data(), static_cast<std::streamsize>(Table.View().size()));
        ExitCode = Out.good() ? 0 : 1;
        // Y una revisión de todas: así un script se entera de que una orden nueva no se puede encontrar (15B).
        if (const TArray<FString> Problems = Exporter.FindCommandProblems(); !Problems.empty())
        {
            const FString Text = FString::Printf("{}\r\n", FString::Join(Problems, "\r\n"));
            DWORD Written = 0;
            WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), Text.View().data(), static_cast<DWORD>(Text.View().size()), &Written, nullptr);
            ExitCode = 2;
        }
        LocalFree(Args);
        FLog::RemoveSink(LogSink);
        if (SUCCEEDED(ComResult))
        {
            CoUninitialize();
        }
        return ExitCode;
    }
    if (Args != nullptr && ArgCount >= 3 && lstrcmpiW(Args[1], L"--cocinar") == 0)
    {
        FAssetRegistry Registry(FileSystem);
        FCookResult Result;
        std::vector<FString> Messages = Registry.Scan();
        ExitCode = CookAssets(Registry, std::filesystem::path(Args[2]), Result) ? 0 : 1;
        Messages.insert(Messages.end(), Result.Warnings.begin(), Result.Warnings.end());
        Messages.push_back(ExitCode == 0 ? FString::Printf("Assets cocinados: {} ({} bytes).", Result.AssetCount, Result.Bytes) : Result.Error);
        const FString Text = FString::Printf("{}\r\n", FString::Join(Messages, "\r\n"));
        DWORD Written = 0;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), Text.View().data(), static_cast<DWORD>(Text.View().size()), &Written, nullptr);
        LocalFree(Args);
        FLog::RemoveSink(LogSink);
        if (SUCCEEDED(ComResult))
        {
            CoUninitialize();
        }
        return ExitCode;
    }
    // --empaquetar <carpeta> <archivo.faroproject>: lo mismo que la orden del menú Juego (14C).
    if (Args != nullptr && ArgCount >= 3 && lstrcmpiW(Args[1], L"--empaquetar") == 0)
    {
        const auto Print = [](const FString& Line)
        {
            const FString Text = FString::Printf("{}\r\n", Line);
            DWORD Written = 0;
            WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), Text.View().data(), static_cast<DWORD>(Text.View().size()), &Written, nullptr);
        };
        FProjectFile Project;
        FString Problem;
        std::error_code Ignored;
        ExitCode = 1;
        if (ArgCount < 4 || ProjectArg.empty())
        {
            Print("Uso: Editor.exe --empaquetar <carpeta> <archivo.faroproject>");
        }
        else if (!LoadProject(ProjectArg, Project, Problem))
        {
            Print(Problem);
        }
        else
        {
            Editor::FPackageJob Job;
            Editor::FPackageProgressAnnouncer Progress;
            Job.Start(Project, std::filesystem::absolute(Args[2], Ignored), FPaths::FindEngineContentDir().parent_path(),
                      Editor::FindPackageAccessibilityErrors(Project));
            std::optional<Editor::FPackageJobResult> Result;
            while (!Result)
            {
                Result = Job.Poll();
                if (const FString Line = Result ? FString() : Progress.Update(Job.GetState()); !Line.IsEmpty())
                {
                    Print(Line);
                }
                Sleep(Result ? 0 : 100);
            }
            for (const FString& Warning : Result->Package.Warnings)
            {
                Print(Warning);
            }
            for (const Scripting::FBuildDiagnostic& Error : Result->BuildErrors)
            {
                Print(Scripting::DescribeBuildError(Error));
            }
            Print(Result->bSuccess ? FString::Printf("{} ({} bytes)", FString::FromWide(Result->Package.Folder.wstring()), Result->Package.Bytes) : Result->Error);
            ExitCode = Result->bSuccess ? 0 : 1;
        }
        LocalFree(Args);
        FLog::RemoveSink(LogSink);
        if (SUCCEEDED(ComResult))
        {
            CoUninitialize();
        }
        return ExitCode;
    }
    if (Args != nullptr && ArgCount >= 3 && lstrcmpiW(Args[1], L"--validar") == 0)
    {
        FAssetRegistry Registry(FileSystem);
        std::vector<FString> Messages = Registry.Scan(); // un archivo que no se lee tampoco se ha comprobado
        const FValidationReport Report = ValidateProject(Registry, GetInputConfigFile(), ProjectArg.empty() ? nullptr : &CommandProject);
        const FString Text = Report.ToText();
        std::ofstream Out(std::filesystem::path(Args[2]), std::ios::binary);
        Out.write(Text.View().data(), static_cast<std::streamsize>(Text.View().size()));
        Out.close();
        ExitCode = Out.good() && Report.GetErrorCount() == 0 && Messages.empty() ? 0 : 1;
        Messages.push_back(Report.Summarize());
        const FString Console = FString::Printf("{}\r\n", FString::Join(Messages, "\r\n"));
        DWORD Written = 0;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), Console.View().data(), static_cast<DWORD>(Console.View().size()), &Written, nullptr);
        LocalFree(Args);
        FLog::RemoveSink(LogSink);
        if (SUCCEEDED(ComResult))
        {
            CoUninitialize();
        }
        return ExitCode;
    }
    if (Args != nullptr)
    {
        LocalFree(Args);
    }
    std::filesystem::path NextProject;
    {
        Editor::FEditorMainWindow MainWindow(LogSink);
        if (!MainWindow.ChooseProject(ProjectArg))
        {
            ExitCode = 0; // se ha salido sin elegir
        }
        else if (MainWindow.Create(ShowCommand))
        {
            // Bucle mixto: se vacían los mensajes pendientes y luego se da un Tick (el viewport
            // dibuja). Si nadie pide fotogramas seguidos, MsgWaitForMultipleObjectsEx duerme hasta
            // el siguiente mensaje o hasta el plazo que pidió el Tick: sin consumo en reposo.
            MSG Message = {};
            bool bQuit = false;
            while (!bQuit)
            {
                while (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
                {
                    if (Message.message == WM_QUIT)
                    {
                        bQuit = true;
                        break;
                    }
                    if (!MainWindow.PreTranslateMessage(Message) &&
                        (MainWindow.GetHandle() == nullptr || !IsDialogMessageW(MainWindow.GetHandle(), &Message)))
                    {
                        TranslateMessage(&Message);
                        DispatchMessageW(&Message);
                    }
                    MainWindow.TrackFocus();
                }
                if (bQuit)
                {
                    break;
                }
                const DWORD Wait = MainWindow.Tick();
                if (Wait != 0)
                {
                    MsgWaitForMultipleObjectsEx(0, nullptr, Wait, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                }
            }
            ExitCode = static_cast<int>(Message.wParam);
            NextProject = MainWindow.GetNextProject();
        }
    }

    Audio::FAudioEngine::Get().Shutdown(); // antes de cerrar COM, del que depende XAudio2
    FLog::RemoveSink(LogSink);
    AccessibilityKit::ShutdownAccessibleControls();
    if (!NextProject.empty())
    {
        // Otro proceso, con todo ya guardado y cerrado: el proyecto nuevo empieza de cero, sin restos del anterior.
        if (!Editor::LaunchProgram(L"Editor.exe", FString::Printf("\"{}\"", FString::FromWide(NextProject.wstring()))))
        {
            // Ya no queda ventana ni registro: sin este cuadro, el editor desaparecería sin explicación.
            const std::wstring Text =
                FormatText(FARO_TEXT("Proyecto", "SinReinicio", "El editor se ha cerrado, pero no ha podido volver a abrirse con {}. Ábrelo a mano: el proyecto está en la lista de recientes."),
                           FString::FromWide(NextProject.stem().wstring())).ToWide();
            MessageBoxW(nullptr, Text.c_str(), FARO_TEXT("Editor", "TituloVentana", "Faro Editor").ToString().ToWide().c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
            ExitCode = 1;
        }
    }
    if (SUCCEEDED(ComResult))
    {
        CoUninitialize();
    }
    return ExitCode;
}
