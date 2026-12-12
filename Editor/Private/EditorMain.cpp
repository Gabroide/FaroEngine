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
// Faro-Editor.exe --exportar-atajos <archivo.md> no abre ventana: escribe la tabla de todas las
// órdenes con su atajo (la de docs/ACCESIBILIDAD.md) generada desde el registro de comandos.
#include <windows.h>

#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>

#include <fstream>

#include "AccessibleControls.h"
#include "EditorContext.h"
#include "EditorMainWindow.h"
#include "FaroBuild.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Paths.h"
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
    if (Args != nullptr && ArgCount >= 3 && lstrcmpiW(Args[1], L"--exportar-atajos") == 0)
    {
        // Sin ventana: solo el registro de comandos. Los atajos son los predeterminados (no se
        // lee el archivo del usuario): la documentación describe el editor recién instalado.
        Editor::FEditorMainWindow Exporter(LogSink);
        const FString Table = Exporter.ExportShortcutsMarkdown();
        std::ofstream Out(std::filesystem::path(Args[2]), std::ios::binary);
        Out.write(Table.View().data(), static_cast<std::streamsize>(Table.View().size()));
        ExitCode = Out.good() ? 0 : 1;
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
    {
        Editor::FEditorMainWindow MainWindow(LogSink);
        if (MainWindow.Create(ShowCommand))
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
        }
    }

    FLog::RemoveSink(LogSink);
    AccessibilityKit::ShutdownAccessibleControls();
    if (SUCCEEDED(ComResult))
    {
        CoUninitialize();
    }
    return ExitCode;
}
