// TextViewerDialog.cpp — ver TextViewerDialog.h.
#include "Dialogs/TextViewerDialog.h"

#include <algorithm>
#include <memory>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "EditorContext.h"
#include "Preferences/EditorTheme.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t ViewerClassName[] = L"FaroEditorTextViewer";
        constexpr int TextId = 101;

        struct FViewerState
        {
            HFONT Font = nullptr;
            float DpiScale = 1.0f;
            HWND Window = nullptr;
            HWND TextBox = nullptr;
            HWND CloseButton = nullptr;
            bool bDone = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        void LayoutControls(FViewerState& State)
        {
            RECT Client = {};
            GetClientRect(State.Window, &Client);
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);

            // Sitio para el marco de foco alrededor de cada control.
            const int Margin = std::max(State.Px(10.0f), Theme::GetDialogFocusMargin(State.Window) + 1);
            const int ButtonHeight = static_cast<int>(Metrics.tmHeight) + State.Px(12.0f);
            const int ButtonWidth = std::max(State.Px(110.0f), static_cast<int>(Metrics.tmAveCharWidth) * 12);
            const int ButtonY = Client.bottom - Margin - ButtonHeight;
            MoveWindow(State.TextBox, Margin, Margin, Client.right - 2 * Margin, std::max(0, ButtonY - 2 * Margin), TRUE);
            MoveWindow(State.CloseButton, Client.right - Margin - ButtonWidth, ButtonY, ButtonWidth, ButtonHeight, TRUE);
        }

        LRESULT CALLBACK ViewerWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FViewerState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            if (State == nullptr)
            {
                return DefWindowProcW(Window, Message, WParam, LParam);
            }
            intptr_t UiaResult = 0;
            if (State->Root && State->Root->HandleMessage(Message, WParam, LParam, UiaResult))
            {
                return UiaResult;
            }
            switch (Message)
            {
            case WM_SIZE:
                if (State->CloseButton != nullptr)
                {
                    LayoutControls(*State);
                }
                return 0;
            case WM_PAINT:
                Theme::PaintDialogFocus(Window);
                return 0;
            case WM_COMMAND:
                // Intro (IDOK vía IsDialogMessage), Esc (IDCANCEL) y el botón Cerrar.
                if (LOWORD(WParam) == IDOK || LOWORD(WParam) == IDCANCEL)
                {
                    State->bDone = true;
                }
                return 0;
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLORBTN:
                // Un cuadro de edición de solo lectura se pinta como estático (fondo gris): el
                // tema le da colores de ventana para leerlo como texto normal (con alto
                // contraste, los del sistema).
                return Theme::HandleCtlColor(Message, reinterpret_cast<HDC>(WParam), reinterpret_cast<HWND>(LParam));
            case WM_ERASEBKGND:
            {
                RECT Client = {};
                GetClientRect(Window, &Client);
                FillRect(reinterpret_cast<HDC>(WParam), &Client, Theme::GetBrush(EThemeColor::Face));
                return 1;
            }
            case WM_CLOSE:
                State->bDone = true;
                return 0;
            case WM_DESTROY:
                AccessibilityKit::ClearAccessibleProperties(State->TextBox);
                State->Root.reset();
                break;
            case WM_NCDESTROY:
                SetWindowLongPtrW(Window, GWLP_USERDATA, 0);
                break;
            default:
                break;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }

    void ShowTextViewer(HWND Owner, const FString& Title, const FString& Text, HFONT Font, float DpiScale)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = ViewerWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
            Class.lpszClassName = ViewerClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return;
            }
        }

        FViewerState State;
        State.Font = Font;
        State.DpiScale = DpiScale;

        // Tamaño en DIP, limitado al área de trabajo del monitor del editor.
        MONITORINFO Monitor = {};
        Monitor.cbSize = sizeof(Monitor);
        GetMonitorInfoW(MonitorFromWindow(Owner, MONITOR_DEFAULTTONEAREST), &Monitor);
        const RECT& Work = Monitor.rcWork;
        const DWORD Style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
        const DWORD ExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
        RECT Frame = {0, 0, State.Px(720.0f), State.Px(520.0f)};
        AdjustWindowRectExForDpi(&Frame, Style, FALSE, ExStyle, GetDpiForWindow(Owner));
        const int Width = std::min<int>(Frame.right - Frame.left, Work.right - Work.left);
        const int Height = std::min<int>(Frame.bottom - Frame.top, Work.bottom - Work.top);
        const int X = Work.left + ((Work.right - Work.left) - Width) / 2;
        const int Y = Work.top + ((Work.bottom - Work.top) - Height) / 2;

        State.Window = CreateWindowExW(ExStyle, ViewerClassName, Title.ToWide().c_str(), Style, X, Y, Width, Height, Owner, nullptr,
                                       GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return;
        }
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(Title);

        // El cuadro de edición necesita \r\n como salto de línea.
        std::wstring Wide;
        for (const wchar_t Char : Text.ToWide())
        {
            if (Char == L'\n')
            {
                Wide += L'\r';
            }
            Wide += Char;
        }
        State.TextBox = CreateWindowExW(WS_EX_CLIENTEDGE, L"Edit", Wide.c_str(),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                        0, 0, 0, 0, State.Window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(TextId)),
                                        GetModuleHandleW(nullptr), nullptr);
        SendMessageW(State.TextBox, WM_SETFONT, reinterpret_cast<WPARAM>(Font), FALSE);
        AccessibilityKit::SetAccessibleName(State.TextBox, Title);
        AccessibilityKit::SetAccessibleHelpText(
            State.TextBox,
            FARO_TEXT("Editor", "VisorAyuda", "Texto de solo lectura: recórrelo con las flechas. Esc o Intro para cerrar.").ToString());
        State.CloseButton = CreateWindowExW(0, L"Button", FARO_TEXT("Editor", "VisorCerrar", "Cerrar").ToString().ToWide().c_str(),
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 0, 0, State.Window,
                                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDCANCEL)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(State.CloseButton, WM_SETFONT, reinterpret_cast<WPARAM>(Font), FALSE);
        LayoutControls(State);

        Theme::ApplyToWindowTree(State.Window); // barra de título oscura si toca
        EnableWindow(Owner, FALSE);
        ShowWindow(State.Window, SW_SHOW);
        SetFocus(State.TextBox);
        SendMessageW(State.TextBox, EM_SETSEL, 0, 0); // cursor al principio, sin seleccionar todo

        HWND LastFocus = nullptr;
        MSG Message = {};
        bool bQuit = false;
        while (!State.bDone)
        {
            const BOOL Got = GetMessageW(&Message, nullptr, 0, 0);
            if (Got == 0 || Got == -1)
            {
                bQuit = Got == 0;
                break;
            }
            // Un cuadro multilínea pide todas las teclas (también Tab, Intro y Esc): sin esto,
            // Tab no saldría de él (trampa de foco). Tab y Mayús+Tab van al botón; Intro y Esc cierran.
            if (Message.message == WM_KEYDOWN && Message.hwnd == State.TextBox)
            {
                if (Message.wParam == VK_TAB)
                {
                    SetFocus(State.CloseButton);
                    Theme::UpdateDialogFocus(State.Window, LastFocus);
                    continue;
                }
                if (Message.wParam == VK_ESCAPE || Message.wParam == VK_RETURN)
                {
                    State.bDone = true;
                    continue;
                }
            }
            if (!IsDialogMessageW(State.Window, &Message))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
            Theme::UpdateDialogFocus(State.Window, LastFocus);
        }
        EnableWindow(Owner, TRUE);
        DestroyWindow(State.Window);
        if (bQuit)
        {
            PostQuitMessage(static_cast<int>(Message.wParam));
        }
    }
}
