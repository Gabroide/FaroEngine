// Window.cpp — implementación de FWindow (ver Window.h).
#include "Window.h"

#include <windows.h>

#include <algorithm>

#include "Assert.h"
#include "PlatformLog.h"
#include "String/Text.h"
#include "SystemSettings.h"

namespace Faro
{
    namespace
    {
        constexpr wchar_t WindowClassName[] = L"FaroWindow";

        // Los identificadores propios del menú de sistema deben ser menores que 0xF000 y tener
        // a cero los 4 bits bajos (Windows los usa internamente en WM_SYSCOMMAND).
        constexpr UINT_PTR IdmToggleFullscreen = 0x0010;

        // Tamaño mínimo del área de cliente, en DIP.
        constexpr int32 MinClientWidthDip = 320;
        constexpr int32 MinClientHeightDip = 240;

        DWORD GetWindowedStyle(bool bResizable)
        {
            DWORD Style = WS_OVERLAPPEDWINDOW;
            if (!bResizable)
            {
                Style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
            }
            return Style;
        }

        int32 ScaleDip(int32 Dip, uint32 Dpi)
        {
            return MulDiv(Dip, static_cast<int>(Dpi), USER_DEFAULT_SCREEN_DPI);
        }

        LRESULT CALLBACK WindowProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                // El puntero a FWindow viaja en CreateWindowExW (lpParam) y se guarda en la ventana
                // para recuperarlo en cada mensaje.
                const auto* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* Window = reinterpret_cast<FWindow*>(GetWindowLongPtrW(Hwnd, GWLP_USERDATA));
            if (Window == nullptr)
            {
                return DefWindowProcW(Hwnd, Message, WParam, LParam);
            }
            return Window->HandleMessage(Hwnd, Message, WParam, LParam);
        }

        bool RegisterWindowClass()
        {
            static const bool bRegistered = [] {
                WNDCLASSEXW Class{};
                Class.cbSize = sizeof(Class);
                Class.style = CS_HREDRAW | CS_VREDRAW;
                Class.lpfnWndProc = &WindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                // Sin pincel de fondo: el motor dibuja todo el área (evita parpadeo).
                Class.hbrBackground = nullptr;
                Class.lpszClassName = WindowClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }
    }

    FWindow::~FWindow()
    {
        Destroy();
    }

    void FWindow::EnsureDpiAwareness()
    {
        const DPI_AWARENESS Awareness = GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext());
        if (Awareness != DPI_AWARENESS_PER_MONITOR_AWARE)
        {
            // Falla (sin daño) si el proceso ya fijó otro modo por manifiesto: no se puede cambiar.
            if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
            {
                FARO_LOG(LogPlatform, Warning, "No se pudo activar DPI por monitor versión 2; el texto puede verse borroso.");
            }
        }
    }

    bool FWindow::Create(const FWindowDesc& Desc)
    {
        check(Handle == nullptr);
        EnsureDpiAwareness();
        if (!RegisterWindowClass())
        {
            FARO_LOG(LogPlatform, Error, "No se pudo registrar la clase de ventana (error {}).", GetLastError());
            return false;
        }

        Title = Desc.Title;
        bResizable = Desc.bResizable;
        const DWORD Style = GetWindowedStyle(bResizable);
        const std::wstring WideTitle = Title.ToWide();

        // Se crea primero en la posición por defecto y luego se ajusta el tamaño con el DPI del
        // monitor donde ha quedado: antes de crearla no se sabe en qué monitor aparecerá.
        HWND Hwnd = CreateWindowExW(0, WindowClassName, WideTitle.c_str(), Style, CW_USEDEFAULT, CW_USEDEFAULT,
                                    CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, GetModuleHandleW(nullptr), this);
        if (Hwnd == nullptr)
        {
            FARO_LOG(LogPlatform, Error, "No se pudo crear la ventana (error {}).", GetLastError());
            return false;
        }
        Handle = Hwnd;
        Dpi = GetDpiForWindow(Hwnd);

        RECT Rect{0, 0, ScaleDip(Desc.Width, Dpi), ScaleDip(Desc.Height, Dpi)};
        AdjustWindowRectExForDpi(&Rect, Style, FALSE, 0, Dpi);
        SetWindowPos(Hwnd, nullptr, 0, 0, Rect.right - Rect.left, Rect.bottom - Rect.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

        AddSystemMenuItems();
        ShowWindow(Hwnd, Desc.bActivate ? SW_SHOW : SW_SHOWNOACTIVATE);
        UpdateClientSize();

        if (Desc.bStartFullscreen)
        {
            SetFullscreen(true);
        }

        FARO_LOG(LogPlatform, Log, "Ventana creada: {} por {} píxeles a {} PPP (escala {} %).", ClientWidth, ClientHeight,
                 Dpi, static_cast<int32>(GetDpiScale() * 100.0f + 0.5f));
        return true;
    }

    void FWindow::Destroy()
    {
        if (Handle != nullptr)
        {
            DestroyWindow(static_cast<HWND>(Handle)); // WM_NCDESTROY pone Handle a nullptr
        }
    }

    bool FWindow::PumpMessages()
    {
        MSG Message{};
        while (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
        {
            if (Message.message == WM_QUIT)
            {
                return false;
            }
            TranslateMessage(&Message);
            DispatchMessageW(&Message);
        }
        return true;
    }

    bool FWindow::IsMinimized() const noexcept
    {
        return Handle != nullptr && IsIconic(static_cast<HWND>(Handle));
    }

    void FWindow::SetTitle(const FString& InTitle)
    {
        Title = InTitle;
        if (Handle != nullptr)
        {
            SetWindowTextW(static_cast<HWND>(Handle), Title.ToWide().c_str());
        }
    }

    void FWindow::SetFullscreen(bool bFullscreen)
    {
        if (Handle == nullptr || bFullscreen == bIsFullscreen)
        {
            return;
        }
        HWND Hwnd = static_cast<HWND>(Handle);

        if (bFullscreen)
        {
            // Se guarda la colocación "normal" (no la maximizada) para restaurarla tal cual.
            WINDOWPLACEMENT Placement{};
            Placement.length = sizeof(Placement);
            GetWindowPlacement(Hwnd, &Placement);
            SavedStyle = static_cast<uint32>(GetWindowLongW(Hwnd, GWL_STYLE));
            SavedRect[0] = Placement.rcNormalPosition.left;
            SavedRect[1] = Placement.rcNormalPosition.top;
            SavedRect[2] = Placement.rcNormalPosition.right;
            SavedRect[3] = Placement.rcNormalPosition.bottom;
            bSavedMaximized = Placement.showCmd == SW_SHOWMAXIMIZED;

            // Pantalla completa "sin bordes": ventana emergente del tamaño del monitor actual.
            // Cambiar de aplicación con Alt+Tab es instantáneo y los lectores de pantalla siguen
            // funcionando, a diferencia de la pantalla completa exclusiva.
            MONITORINFO Monitor{};
            Monitor.cbSize = sizeof(Monitor);
            GetMonitorInfoW(MonitorFromWindow(Hwnd, MONITOR_DEFAULTTONEAREST), &Monitor);
            SetWindowLongW(Hwnd, GWL_STYLE, static_cast<LONG>((SavedStyle & ~WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_SYSMENU)); // con WS_SYSMENU, Alt+Espacio sigue abriendo el menú
            const RECT& Area = Monitor.rcMonitor;
            SetWindowPos(Hwnd, HWND_TOP, Area.left, Area.top, Area.right - Area.left, Area.bottom - Area.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        }
        else
        {
            SetWindowLongW(Hwnd, GWL_STYLE, static_cast<LONG>(SavedStyle));
            WINDOWPLACEMENT Placement{};
            Placement.length = sizeof(Placement);
            Placement.showCmd = bSavedMaximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
            Placement.ptMinPosition = {-1, -1};
            Placement.ptMaxPosition = {-1, -1};
            Placement.rcNormalPosition = {SavedRect[0], SavedRect[1], SavedRect[2], SavedRect[3]};
            SetWindowPlacement(Hwnd, &Placement);
            SetWindowPos(Hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }

        bIsFullscreen = bFullscreen;
        // La marca en el menú de sistema refleja el estado: un lector de pantalla la anuncia
        // como "activado" o "desactivado" al recorrer el menú.
        CheckMenuItem(GetSystemMenu(Hwnd, FALSE), static_cast<UINT>(IdmToggleFullscreen),
                      MF_BYCOMMAND | (bFullscreen ? MF_CHECKED : MF_UNCHECKED));
        UpdateClientSize();
        FARO_LOG(LogPlatform, Log, "Pantalla completa {}.", bFullscreen ? "activada" : "desactivada");
        OnFullscreenChanged.Broadcast(bFullscreen);
    }

    bool FWindow::AddSystemMenuCommand(const FString& Label, std::function<void()> Callback)
    {
        HMENU SystemMenu = Handle != nullptr ? GetSystemMenu(static_cast<HWND>(Handle), FALSE) : nullptr;
        if (SystemMenu == nullptr || !Callback)
        {
            return false;
        }
        // Los identificadores del menú de sistema deben tener a cero los 4 bits bajos (Windows
        // los usa internamente) y quedar por debajo de 0xF000 (órdenes SC_* del sistema).
        const uint32 Id = static_cast<uint32>(IdmToggleFullscreen) + 0x10u * static_cast<uint32>(SystemMenuCommands.size() + 1);
        if (Id >= 0xF000u)
        {
            return false;
        }
        const std::wstring WideLabel = Label.ToWide();
        if (!AppendMenuW(SystemMenu, MF_STRING, Id, WideLabel.c_str()))
        {
            return false;
        }
        SystemMenuCommands.push_back({Id, std::move(Callback)});
        return true;
    }

    void FWindow::AddSystemMenuItems()
    {
        HMENU SystemMenu = GetSystemMenu(static_cast<HWND>(Handle), FALSE);
        if (SystemMenu == nullptr)
        {
            return;
        }
        const std::wstring Label = FARO_TEXT("Plataforma", "MenuPantallaCompleta", "&Pantalla completa\tF11").ToString().ToWide();
        AppendMenuW(SystemMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(SystemMenu, MF_STRING, IdmToggleFullscreen, Label.c_str());
    }

    void FWindow::UpdateClientSize()
    {
        RECT Client{};
        GetClientRect(static_cast<HWND>(Handle), &Client);
        ClientWidth = Client.right - Client.left;
        ClientHeight = Client.bottom - Client.top;
    }

    intptr_t FWindow::HandleMessage(void* NativeHandle, uint32 Message, uintptr_t WParam, intptr_t LParam)
    {
        // Los primeros mensajes (WM_NCCREATE, WM_CREATE...) llegan antes de que CreateWindowExW
        // devuelva el HWND: se toma del propio mensaje.
        if (Handle == nullptr && Message != WM_NCDESTROY)
        {
            Handle = NativeHandle;
        }
        HWND Hwnd = static_cast<HWND>(NativeHandle);
        OnMessage.Broadcast(Message, WParam, LParam);
        if (MessageHook)
        {
            intptr_t HookResult = 0;
            if (MessageHook(Message, WParam, LParam, HookResult))
            {
                return HookResult;
            }
        }
        switch (Message)
        {
        case WM_SIZE:
            if (WParam != SIZE_MINIMIZED)
            {
                UpdateClientSize();
                OnResized.Broadcast(ClientWidth, ClientHeight);
            }
            return 0;

        case WM_DPICHANGED:
        {
            Dpi = HIWORD(WParam);
            if (bIsFullscreen)
            {
                // En pantalla completa el rectángulo sugerido no sirve: se ocupa el monitor entero.
                MONITORINFO Monitor{};
                Monitor.cbSize = sizeof(Monitor);
                GetMonitorInfoW(MonitorFromWindow(Hwnd, MONITOR_DEFAULTTONEAREST), &Monitor);
                const RECT& Area = Monitor.rcMonitor;
                SetWindowPos(Hwnd, nullptr, Area.left, Area.top, Area.right - Area.left, Area.bottom - Area.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            else
            {
                // Windows propone un rectángulo que conserva el tamaño físico aparente: se aplica tal cual.
                const RECT* Suggested = reinterpret_cast<const RECT*>(LParam);
                SetWindowPos(Hwnd, nullptr, Suggested->left, Suggested->top, Suggested->right - Suggested->left,
                             Suggested->bottom - Suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            UpdateClientSize();
            FARO_LOG(LogPlatform, Log, "Cambia la escala de la ventana: {} PPP ({} %).", Dpi,
                     static_cast<int32>(GetDpiScale() * 100.0f + 0.5f));
            OnDpiChanged.Broadcast(Dpi);
            return 0;
        }

        case WM_GETMINMAXINFO:
        {
            auto* Info = reinterpret_cast<MINMAXINFO*>(LParam);
            // El mínimo crece con el tamaño de texto del sistema: con el texto al 225 % una ventana
            // de 320×240 DIP recortaría el contenido.
            const float TextScale = FSystemSettings::Get().GetTextScale();
            const int32 MinWidth = static_cast<int32>(static_cast<float>(MinClientWidthDip) * TextScale);
            const int32 MinHeight = static_cast<int32>(static_cast<float>(MinClientHeightDip) * TextScale);
            RECT Rect{0, 0, ScaleDip(MinWidth, Dpi), ScaleDip(MinHeight, Dpi)};
            AdjustWindowRectExForDpi(&Rect, GetWindowedStyle(bResizable), FALSE, 0, Dpi);
            Info->ptMinTrackSize = {Rect.right - Rect.left, Rect.bottom - Rect.top};
            return 0;
        }

        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
        case WM_SYSCOLORCHANGE:
            // Alto contraste, animaciones o tamaño de texto pueden haber cambiado.
            FSystemSettings::Get().Refresh();
            InvalidateRect(Hwnd, nullptr, FALSE);
            break; // DefWindowProc también debe procesarlos

        case WM_ACTIVATE:
            // Windows no siempre emite WM_SETTINGCHANGE al cambiar el tamaño de texto: se relee
            // también al volver a la ventana (por ejemplo, desde Configuración).
            if (LOWORD(WParam) != WA_INACTIVE && FSystemSettings::Get().Refresh())
            {
                InvalidateRect(Hwnd, nullptr, FALSE);
            }
            break;

        case WM_ERASEBKGND:
            if (OnPaint.IsBound())
            {
                return 1; // quien dibuja cubre todo el área: borrar antes solo produce parpadeo
            }
            break;

        case WM_PAINT:
        {
            PAINTSTRUCT Paint{};
            BeginPaint(Hwnd, &Paint);
            OnPaint.Broadcast();
            EndPaint(Hwnd, &Paint);
            return 0;
        }

        case WM_KEYDOWN:
            if (WParam == VK_F11)
            {
                ToggleFullscreen();
                return 0;
            }
            break;

        case WM_SYSKEYDOWN:
            // Alt+Intro: el bit 29 indica que Alt está pulsada.
            if (WParam == VK_RETURN && (LParam & (1 << 29)) != 0)
            {
                ToggleFullscreen();
                return 0;
            }
            break;

        case WM_SYSCHAR:
            if (WParam == VK_RETURN)
            {
                return 0; // evita el pitido de "tecla sin uso" tras Alt+Intro
            }
            break;

        case WM_SYSCOMMAND:
            if ((WParam & 0xFFF0) == IdmToggleFullscreen)
            {
                ToggleFullscreen();
                return 0;
            }
            for (const FSystemMenuCommand& Command : SystemMenuCommands)
            {
                if ((WParam & 0xFFF0) == Command.Id)
                {
                    Command.Callback();
                    return 0;
                }
            }
            break;

        case WM_DESTROY:
            OnClosed.Broadcast();
            // La ventana del motor es la principal: cerrarla termina la aplicación.
            PostQuitMessage(0);
            return 0;

        case WM_NCDESTROY:
            SetWindowLongPtrW(Hwnd, GWLP_USERDATA, 0);
            Handle = nullptr;
            break;

        default:
            break;
        }
        return DefWindowProcW(Hwnd, Message, WParam, LParam);
    }
}
