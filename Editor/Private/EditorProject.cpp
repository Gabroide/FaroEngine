// EditorProject.cpp — el proyecto abierto en el editor: elegirlo, cambiarlo y jugarlo (etapa 14A).
//
// Cambiar de proyecto reinicia el editor. Hacerlo en caliente obligaría a cada panel a soltar assets, grafos, sonidos y el
// código C++ del juego anterior, y un solo olvido mezclaría dos juegos; arrancar de nuevo cuesta un segundo.
#include "EditorMainWindow.h"

#include <windows.h>

#include <shellscalingapi.h>

#include "Dialogs/ProjectBrowserDialog.h"
#include "Dialogs/SettingsDialog.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Paths.h"
#include "Preferences/EditorTheme.h"
#include "Settings/EditorSettings.h"
#include "SystemSettings.h"

#pragma comment(lib, "shcore.lib")

namespace Faro::Editor
{
    bool LaunchProgram(const wchar_t* Name, const FString& Arguments)
    {
        const std::filesystem::path Program = FPaths::GetExecutableDir() / Name;
        std::wstring CommandLine = L"\"" + Program.wstring() + L"\" " + Arguments.ToWide();
        STARTUPINFOW Startup = {};
        Startup.cb = sizeof(Startup);
        PROCESS_INFORMATION Process = {};
        if (!CreateProcessW(Program.c_str(), CommandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &Startup, &Process))
        {
            FARO_LOG(LogEditor, Error, "No se pudo abrir {} (error {}).", FString::FromWide(Program.wstring()), GetLastError());
            return false;
        }
        AllowSetForegroundWindow(Process.dwProcessId); // si no, se abriría detrás y el lector no la leería
        CloseHandle(Process.hThread);
        CloseHandle(Process.hProcess);
        return true;
    }

    bool FEditorMainWindow::ChooseProject(const std::filesystem::path& File)
    {
        LoadPreferences();
        // Antes de crear nada: los controles nacen ya con los colores y el foco elegidos.
        Theme::Apply(Preferences, FSystemSettings::Get().IsHighContrast(), FSystemSettings::Get().ShouldReduceMotion());

        FString Problem;
        if (File.empty() || !LoadProject(File, Project, Problem))
        {
            POINT Cursor = {};
            GetCursorPos(&Cursor);
            UINT Dpi = USER_DEFAULT_SCREEN_DPI;
            UINT DpiY = 0;
            GetDpiForMonitor(MonitorFromPoint(Cursor, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &Dpi, &DpiY);
            const HFONT DialogFont = CreateEditorFont(Preferences, Dpi);
            const bool bChosen = RunProjectBrowser(nullptr, DialogFont, false, Problem, Project);
            DeleteObject(DialogFont);
            if (!bChosen)
            {
                return false;
            }
        }
        FRecentProjects Recent = LoadRecentProjects();
        Recent.Add(Project.File);
        SaveRecentProjects(Recent);
        Project.Mount(FVirtualFileSystem::Get());
        FARO_LOG(LogEditor, Log, "Proyecto {}, en {}.", Project.Name, FString::FromWide(Project.GetRoot().wstring()));
        return true;
    }

    bool FEditorMainWindow::ConfirmCloseAll()
    {
        for (const std::function<bool()>* const Confirm :
             {&Context.ConfirmCloseGraph, &Context.ConfirmCloseWidget, &Context.ConfirmCloseAnimation, &Context.ConfirmCloseEffect, &Context.ConfirmCloseSequence,
              &Context.ConfirmCloseLevel})
        {
            if (*Confirm && !(*Confirm)())
            {
                return false;
            }
        }
        return true;
    }

    void FEditorMainWindow::SwitchProject(bool bCreate)
    {
        const HWND Previous = GetFocus();
        FProjectFile Next;
        const bool bChosen = RunProjectBrowser(Hwnd, Font, bCreate, FString(), Next);
        if (Previous != nullptr && IsWindow(Previous))
        {
            SetFocus(Previous);
        }
        if (!bChosen)
        {
            return;
        }
        if (Next.File == Project.File)
        {
            NotifyWhenReady({.Text = FormatText(FARO_TEXT("Proyecto", "YaAbierto", "{} ya está abierto."), Project.Name),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .ActivityId = "Faro.Proyecto"});
            return;
        }
        // Si al preguntar por los cambios se elige seguir editando, el proyecto nuevo queda en recientes.
        FRecentProjects Recent = LoadRecentProjects();
        Recent.Add(Next.File);
        SaveRecentProjects(Recent);
        Notify({.Text = FormatText(FARO_TEXT("Proyecto", "Reiniciando", "Para abrir {}, el editor se cierra y vuelve a abrirse."), Next.Name),
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .ActivityId = "Faro.Proyecto"});
        NextProject = Next.File;
        PostMessageW(Hwnd, WM_CLOSE, 0, 0);
    }

    void FEditorMainWindow::OpenProjectSettings()
    {
        const HWND Previous = GetFocus();
        const TSettingsObject<UProjectSettings> Settings;
        Settings->Values = Project;
        FSettingsDialogDesc Desc;
        Desc.Title = FARO_TEXT("Ajustes", "TituloProyecto", "Ajustes del proyecto").ToString();
        Desc.Object = Settings.Get();
        Desc.GetChoices = [Levels = FindProjectLevels(Project)](const FDetailsRow& Row) { return GetProjectSettingChoices(Row.GetLeaf(), Levels); };
        // Se guarda con el diálogo aún abierto: si no se puede, lo escrito no se pierde.
        Desc.Accept = [&Settings](FName& OutProperty)
        {
            FString Error;
            if (!CheckProjectSettings(Settings->Values).IsEmpty())
            {
                OutProperty = FName(Settings->Values.Name.IsEmpty() ? "Name" : "StartLevel");
            }
            SaveProject(Settings->Values, Error);
            return Error;
        };
        if (RunSettingsDialog(Hwnd, Font, Desc))
        {
            const bool bLevelChanged = Project.StartLevel != Settings->Values.StartLevel;
            Project = Settings->Values;
            SetWindowTextW(Hwnd, MakeWindowTitle().ToWide().c_str());
            AccessibleRoot->SetName(MakeWindowTitle());
            FString Text = FARO_TEXT("Ajustes", "ProyectoGuardado", "Ajustes del proyecto guardados.").ToString();
            if (bLevelChanged)
            {
                Text = FString::Printf("{} {}", Text, FARO_TEXT("Ajustes", "NivelAlReabrir", "El nivel inicial nuevo se abrirá la próxima vez que abras el proyecto.").ToString());
            }
            NotifyWhenReady({.Text = Text,
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .Cue = AccessibilityKit::EAnnounceCue::Success,
                             .ActivityId = "Faro.Proyecto"});
        }
        if (Previous != nullptr && IsWindow(Previous) && IsWindowVisible(Previous))
        {
            SetFocus(Previous);
        }
    }

    void FEditorMainWindow::PlayProject()
    {
        // El juego lee del disco: también cuentan los grafos, interfaces y demás que haya abiertos.
        if (!ConfirmCloseAll())
        {
            return;
        }
        const bool bLaunched = LaunchProgram(L"Runtime.exe", FString::Printf("--proyecto \"{}\"", FString::FromWide(Project.File.wstring())));
        Notify({.Text = bLaunched ? FormatText(FARO_TEXT("Proyecto", "Jugando", "Abriendo {} en su ventana."), Project.Name)
                                  : FARO_TEXT("Proyecto", "SinRuntime", "No se ha podido abrir el juego: falta Runtime.exe junto al editor.").ToString(),
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .Cue = bLaunched ? AccessibilityKit::EAnnounceCue::None : AccessibilityKit::EAnnounceCue::Error,
                .ActivityId = "Faro.Proyecto"});
    }
}
