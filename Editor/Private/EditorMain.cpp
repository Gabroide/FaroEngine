// EditorMain.cpp — punto de entrada del editor de Faro.
//
// Etapa 00: solo abre una ventana vacía con título. Aun así ya cumple lo básico de
// accesibilidad que da Windows gratis a una ventana estándar:
//  - El título es el nombre que NVDA, JAWS y Narrador leen al recibir el foco.
//  - El fondo usa el color de sistema COLOR_WINDOW, que respeta el modo de alto contraste.
//  - El manifiesto (Editor.manifest) declara DPI Per-Monitor v2 y Common Controls v6.
#include <windows.h>

#include "FaroBuild.h"

namespace
{
    constexpr wchar_t WindowClassName[] = L"FaroEditorMainWindow";

    LRESULT CALLBACK MainWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        switch (Message)
        {
        case WM_DPICHANGED:
        {
            // Per-Monitor v2: al pasar a un monitor con otra escala, Windows propone un
            // rectángulo ya escalado. Usarlo mantiene el tamaño físico y evita texto borroso.
            const RECT* Suggested = reinterpret_cast<const RECT*>(LParam);
            SetWindowPos(Window, nullptr, Suggested->left, Suggested->top,
                         Suggested->right - Suggested->left, Suggested->bottom - Suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }
}

int WINAPI wWinMain(_In_ HINSTANCE Instance, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int ShowCommand)
{
    WNDCLASSEXW WindowClass = {};
    WindowClass.cbSize = sizeof(WindowClass);
    WindowClass.lpfnWndProc = MainWindowProc;
    WindowClass.hInstance = Instance;
    WindowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    WindowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    // COLOR_WINDOW + 1 es la convención Win32 para "usa el pincel del color de sistema".
    WindowClass.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW + 1));
    WindowClass.lpszClassName = WindowClassName;
    if (RegisterClassExW(&WindowClass) == 0)
    {
        return 1;
    }

    // Título sin símbolos raros: se lee en voz alta tal cual.
    HWND MainWindow = CreateWindowExW(0, WindowClassName, L"Faro Editor", WS_OVERLAPPEDWINDOW,
                                      CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                      nullptr, nullptr, Instance, nullptr);
    if (MainWindow == nullptr)
    {
        return 1;
    }

    ShowWindow(MainWindow, ShowCommand);
    UpdateWindow(MainWindow);

    MSG Message = {};
    while (GetMessageW(&Message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&Message);
        DispatchMessageW(&Message);
    }
    return static_cast<int>(Message.wParam);
}
