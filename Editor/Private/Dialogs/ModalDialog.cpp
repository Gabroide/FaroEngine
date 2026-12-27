// ModalDialog.cpp — ver ModalDialog.h.
#include "Dialogs/ModalDialog.h"

#include <commctrl.h>

#include "AccessibleControls.h"
#include "Dialogs/TextViewerDialog.h"
#include "Preferences/EditorTheme.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t ModalClassName[] = L"FaroEditorModal";
        constexpr UINT_PTR LaterTimer = 1;
        constexpr UINT LaterDelayMs = 350;
    }

    bool FModalDialog::Run(HWND Owner, HFONT InFont, const FString& InTitle, const FString& Help)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = WindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.lpszClassName = ModalClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return false;
            }
        }
        Font = InFont;
        RECT OwnerRect = {};
        if (Owner != nullptr)
        {
            GetWindowRect(Owner, &OwnerRect);
        }
        else
        {
            // Al arrancar aún no hay ventana principal: el monitor en el que está el puntero.
            POINT Cursor = {};
            GetCursorPos(&Cursor);
            OwnerRect = {Cursor.x, Cursor.y, Cursor.x, Cursor.y};
        }
        CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, ModalClassName, InTitle.ToWide().c_str(),
                        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, (OwnerRect.left + OwnerRect.right) / 2,
                        (OwnerRect.top + OwnerRect.bottom) / 2, 100, 100, Owner, nullptr, GetModuleHandleW(nullptr), this);
        if (Window == nullptr)
        {
            return false;
        }
        DpiScale = static_cast<float>(GetDpiForWindow(Window)) / 96.0f;
        Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(Window);
        Root->SetName(InTitle);
        CreateControls();
        Resize(true);
        Theme::ApplyToWindowTree(Window);

        EnableWindow(Owner, FALSE);
        ShowWindow(Window, SW_SHOW);
        const HWND First = GetNextDlgTabItem(Window, nullptr, FALSE);
        SetFocus(First);
        // Como al llegar con Tab: el valor, elegido entero, para que escribir lo sustituya.
        if ((SendMessageW(First, WM_GETDLGCODE, 0, 0) & DLGC_HASSETSEL) != 0)
        {
            SendMessageW(First, EM_SETSEL, 0, -1);
        }
        ScrollToFocus();

        HWND LastFocus = nullptr;
        MSG Message = {};
        bool bQuit = false;
        while (!bDone)
        {
            const BOOL Got = GetMessageW(&Message, nullptr, 0, 0);
            if (Got == 0 || Got == -1)
            {
                bQuit = Got == 0;
                break;
            }
            if ((Message.message == WM_KEYDOWN || Message.message == WM_SYSKEYDOWN) && IsChild(Window, Message.hwnd))
            {
                const UINT Key = static_cast<UINT>(Message.wParam);
                const HWND Focus = GetFocus();
                if (Key == VK_F1)
                {
                    const FString Own = AccessibilityKit::GetContextHelp(Focus);
                    ShowTextViewer(Window, InTitle, Own.IsEmpty() ? Help : FString::Printf("{}\n\n{}", Own, Help), Font, DpiScale);
                    if (Focus != nullptr && IsWindow(Focus))
                    {
                        SetFocus(Focus);
                    }
                    continue;
                }
                // Intro sobre un botón es ese botón. Sin esto, si el foco ha llegado por código (al volver de Examinar, por
                // ejemplo), Windows pulsaría el predeterminado: se crearía un proyecto sin querer.
                if (Key == VK_RETURN && Message.message == WM_KEYDOWN &&
                    (SendMessageW(Focus, WM_GETDLGCODE, 0, 0) & (DLGC_DEFPUSHBUTTON | DLGC_UNDEFPUSHBUTTON)) != 0)
                {
                    if ((Message.lParam & (1 << 30)) == 0)
                    {
                        SendMessageW(Window, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(Focus), BN_CLICKED), reinterpret_cast<LPARAM>(Focus));
                    }
                    continue;
                }
                if (OnKey(Message.hwnd, Key, Message.message == WM_SYSKEYDOWN, (Message.lParam & (1 << 30)) != 0))
                {
                    continue;
                }
            }
            if (!IsDialogMessageW(Window, &Message))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
            if (GetFocus() != LastFocus)
            {
                ScrollToFocus();
            }
            Theme::UpdateDialogFocus(Window, LastFocus);
        }
        EnableWindow(Owner, TRUE);
        DestroyWindow(Window);
        Window = nullptr;
        if (bQuit)
        {
            PostQuitMessage(static_cast<int>(Message.wParam));
            return false;
        }
        return bAccepted;
    }

    void FModalDialog::Close(bool bAccept)
    {
        bAccepted = bAccept;
        bDone = true;
    }

    void FModalDialog::Resize(bool bCenter)
    {
        const SIZE Client = LayoutControls();
        MONITORINFO Monitor = {};
        Monitor.cbSize = sizeof(Monitor);
        GetMonitorInfoW(MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST), &Monitor);
        const RECT& Work = Monitor.rcWork;
        RECT Frame = {0, 0, Client.cx, Client.cy};
        AdjustWindowRectExForDpi(&Frame, static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_STYLE)), FALSE,
                                 static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_EXSTYLE)), GetDpiForWindow(Window));
        const int Height = std::min<int>(Frame.bottom - Frame.top, Work.bottom - Work.top);
        ScrollRange = (Frame.bottom - Frame.top) - Height;
        const int BarWidth = ScrollRange > 0 ? GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(Window)) : 0;
        const int Width = std::min<int>(Frame.right - Frame.left + BarWidth, Work.right - Work.left);
        POINT Corner = {Work.left + ((Work.right - Work.left) - Width) / 2, Work.top + ((Work.bottom - Work.top) - Height) / 2};
        if (!bCenter)
        {
            // Ya abierta, se queda donde está: quien usa la lupa o la ha movido no debe tener que buscarla.
            RECT Current = {};
            GetWindowRect(Window, &Current);
            Corner = {std::clamp<LONG>(Current.left, Work.left, Work.right - Width), std::clamp<LONG>(Current.top, Work.top, Work.bottom - Height)};
        }
        SetWindowPos(Window, nullptr, Corner.x, Corner.y, Width, Height, SWP_NOZORDER | SWP_NOACTIVATE);
        if (ScrollRange > 0)
        {
            SCROLLINFO Info = {};
            Info.cbSize = sizeof(Info);
            Info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
            Info.nMax = Client.cy - 1;
            Info.nPage = static_cast<UINT>(Client.cy - ScrollRange);
            SetScrollInfo(Window, SB_VERT, &Info, TRUE); // muestra la barra
        }
        else
        {
            ShowScrollBar(Window, SB_VERT, FALSE); // la de antes, si con menos controles ya cabe todo
        }
    }

    void FModalDialog::Relayout()
    {
        ScrollTo(0); // los controles se colocan contando desde arriba
        Resize(false);
        RedrawWindow(Window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        ScrollToFocus();
    }

    void FModalDialog::ScrollTo(int Position)
    {
        Position = std::clamp(Position, 0, ScrollRange);
        const int Delta = ScrollPosition - Position;
        if (Delta == 0)
        {
            return;
        }
        ScrollPosition = Position;
        SetScrollPos(Window, SB_VERT, Position, TRUE);
        ScrollWindowEx(Window, 0, Delta, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
        // El marco de foco se pinta en el diálogo: entero, para que no quede un trozo del anterior.
        RedrawWindow(Window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }

    void FModalDialog::RevealWithFocus(HWND Control)
    {
        RECT Rect = {};
        RECT Client = {};
        GetWindowRect(Control, &Rect);
        MapWindowPoints(nullptr, Window, reinterpret_cast<POINT*>(&Rect), 2);
        GetClientRect(Window, &Client);
        if (const int Hidden = static_cast<int>(Rect.bottom - Client.bottom) + GetMargin(); Hidden > 0)
        {
            ScrollTo(ScrollPosition + Hidden);
        }
        ScrollToFocus(); // si no caben los dos, gana el foco
    }

    void FModalDialog::ScrollToFocus()
    {
        const HWND Focus = GetFocus();
        if (ScrollRange <= 0 || Focus == nullptr || !IsChild(Window, Focus))
        {
            return;
        }
        RECT Rect = {};
        GetWindowRect(Focus, &Rect);
        MapWindowPoints(nullptr, Window, reinterpret_cast<POINT*>(&Rect), 2);
        RECT Client = {};
        GetClientRect(Window, &Client);
        const int Margin = GetMargin();
        if (Rect.bottom + Margin > Client.bottom)
        {
            ScrollTo(ScrollPosition + static_cast<int>(Rect.bottom) + Margin - static_cast<int>(Client.bottom));
            GetWindowRect(Focus, &Rect);
            MapWindowPoints(nullptr, Window, reinterpret_cast<POINT*>(&Rect), 2);
        }
        if (Rect.top - Margin < 0)
        {
            ScrollTo(ScrollPosition + static_cast<int>(Rect.top) - Margin);
        }
    }

    LRESULT CALLBACK FModalDialog::WindowProc(HWND Handle, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        if (Message == WM_NCCREATE)
        {
            const CREATESTRUCTW* const Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
            SetWindowLongPtrW(Handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            static_cast<FModalDialog*>(Create->lpCreateParams)->Window = Handle;
        }
        auto* const Dialog = reinterpret_cast<FModalDialog*>(GetWindowLongPtrW(Handle, GWLP_USERDATA));
        return Dialog != nullptr ? Dialog->HandleMessage(Message, WParam, LParam) : DefWindowProcW(Handle, Message, WParam, LParam);
    }

    LRESULT FModalDialog::HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam)
    {
        intptr_t UiaResult = 0;
        if (Root && Root->HandleMessage(Message, WParam, LParam, UiaResult))
        {
            return UiaResult;
        }
        switch (Message)
        {
        case WM_COMMAND:
            OnCommand(LOWORD(WParam), HIWORD(WParam));
            return 0;
        case WM_NOTIFY:
            OnNotify(*reinterpret_cast<const NMHDR*>(LParam));
            return 0;
        case WM_HSCROLL:
            OnScroll(reinterpret_cast<HWND>(LParam), LOWORD(WParam));
            return 0;
        case WM_VSCROLL:
            if (LParam == 0)
            {
                SCROLLINFO Info = {};
                Info.cbSize = sizeof(Info);
                Info.fMask = SIF_TRACKPOS | SIF_PAGE;
                GetScrollInfo(Window, SB_VERT, &Info);
                const int Step = GetRowHeight();
                switch (LOWORD(WParam))
                {
                case SB_LINEUP: ScrollTo(ScrollPosition - Step); break;
                case SB_LINEDOWN: ScrollTo(ScrollPosition + Step); break;
                case SB_PAGEUP: ScrollTo(ScrollPosition - static_cast<int>(Info.nPage)); break;
                case SB_PAGEDOWN: ScrollTo(ScrollPosition + static_cast<int>(Info.nPage)); break;
                case SB_THUMBPOSITION:
                case SB_THUMBTRACK: ScrollTo(Info.nTrackPos); break;
                default: break;
                }
            }
            return 0;
        case WM_MOUSEWHEEL:
            ScrollTo(ScrollPosition - GET_WHEEL_DELTA_WPARAM(WParam) * GetRowHeight() * 2 / WHEEL_DELTA);
            return 0;
        case WM_TIMER:
            if (WParam == LaterTimer)
            {
                KillTimer(Window, LaterTimer);
                Say(LaterText, LaterCue);
            }
            return 0;
        case WM_PAINT:
            Theme::PaintDialogFocus(Window);
            // Los marcos de grupo son transparentes: el fondo del diálogo se pinta encima y hay que rehacerlos.
            for (HWND Child = GetWindow(Window, GW_CHILD); Child != nullptr; Child = GetWindow(Child, GW_HWNDNEXT))
            {
                if ((GetWindowLongPtrW(Child, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0)
                {
                    InvalidateRect(Child, nullptr, FALSE);
                }
            }
            return 0;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLORBTN:
            return Theme::HandleCtlColor(Message, reinterpret_cast<HDC>(WParam), reinterpret_cast<HWND>(LParam));
        case WM_ERASEBKGND:
        {
            RECT Client = {};
            GetClientRect(Window, &Client);
            FillRect(reinterpret_cast<HDC>(WParam), &Client, Theme::GetBrush(EThemeColor::Face));
            return 1;
        }
        case WM_CLOSE:
            OnCommand(IDCANCEL, 0);
            return 0;
        case WM_DESTROY:
            EnumChildWindows(
                Window,
                [](HWND Child, LPARAM) -> BOOL
                {
                    AccessibilityKit::ClearAccessibleProperties(Child);
                    return TRUE;
                },
                0);
            Root.reset();
            break;
        case WM_NCDESTROY:
            SetWindowLongPtrW(Window, GWLP_USERDATA, 0);
            break;
        default:
            break;
        }
        return DefWindowProcW(Window, Message, WParam, LParam);
    }

    HWND FModalDialog::CreateControl(const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text) const
    {
        HWND Control = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, Window,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(Font), FALSE);
        return Control;
    }

    HWND FModalDialog::CreateLabel(const FText& Text) const { return CreateControl(L"Static", SS_LEFT | SS_CENTERIMAGE, 0, -1, Text.ToString()); }

    HWND FModalDialog::CreateReadOnlyText(int Id, const FText& AccessibleName) const
    {
        HWND Control = CreateControl(L"Edit", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY, WS_EX_CLIENTEDGE, Id, FString());
        AccessibilityKit::SetAccessibleName(Control, AccessibleName.ToString());
        // Un cuadro de varias líneas pide todas las teclas y se quedaría con Tab, Intro y Esc: una trampa de foco.
        SetWindowSubclass(
            Control,
            [](HWND Handle, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR, DWORD_PTR) -> LRESULT
            {
                const LRESULT Result = DefSubclassProc(Handle, Message, WParam, LParam);
                return Message == WM_GETDLGCODE ? Result & ~static_cast<LRESULT>(DLGC_WANTALLKEYS | DLGC_WANTTAB) : Result;
            },
            1, 0);
        return Control;
    }

    HWND FModalDialog::CreateButton(int Id, const FText& Text, bool bDefault) const
    {
        return CreateControl(L"Button", WS_TABSTOP | (bDefault ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), 0, Id, Text.ToString());
    }

    void FModalDialog::SetEnabled(HWND Control, bool bEnabled, HWND Fallback) const
    {
        if (!bEnabled && GetFocus() == Control)
        {
            SetFocus(Fallback);
        }
        EnableWindow(Control, bEnabled);
    }

    void FModalDialog::Say(const FString& Text, AccessibilityKit::EAnnounceCue Cue) const
    {
        AccessibilityKit::Announce({.Text = Text,
                                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                    .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                    .Cue = Cue,
                                    .ActivityId = "Faro.Dialogo"},
                                   Root.get());
    }

    void FModalDialog::SayLater(const FString& Text, AccessibilityKit::EAnnounceCue Cue)
    {
        LaterCue = Cue;
        LaterText = Text;
        SetTimer(Window, LaterTimer, LaterDelayMs, nullptr);
    }

    void FModalDialog::ForgetLater() const { KillTimer(Window, LaterTimer); }

    void FModalDialog::SetDescription(const FString& Text) const { Root->SetDescription(Text); }

    int FModalDialog::MeasureText(HWND Control) const
    {
        wchar_t Text[256] = {};
        GetWindowTextW(Control, Text, 256);
        HDC Dc = GetDC(Window);
        HGDIOBJ Old = SelectObject(Dc, Font);
        RECT Rect = {};
        DrawTextW(Dc, Text, -1, &Rect, DT_CALCRECT | DT_SINGLELINE);
        SelectObject(Dc, Old);
        ReleaseDC(Window, Dc);
        return Rect.right;
    }

    int FModalDialog::GetMaxClientWidth() const
    {
        MONITORINFO Monitor = {};
        Monitor.cbSize = sizeof(Monitor);
        GetMonitorInfoW(MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST), &Monitor);
        RECT Frame = {};
        AdjustWindowRectExForDpi(&Frame, static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_STYLE)), FALSE,
                                 static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_EXSTYLE)), GetDpiForWindow(Window));
        // Con la barra de desplazamiento, que sale si tampoco cabe a lo alto.
        return (Monitor.rcWork.right - Monitor.rcWork.left) - (Frame.right - Frame.left) - GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(Window));
    }

    int FModalDialog::GetMaxClientHeight() const
    {
        MONITORINFO Monitor = {};
        Monitor.cbSize = sizeof(Monitor);
        GetMonitorInfoW(MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST), &Monitor);
        RECT Frame = {};
        AdjustWindowRectExForDpi(&Frame, static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_STYLE)), FALSE,
                                 static_cast<DWORD>(GetWindowLongPtrW(Window, GWL_EXSTYLE)), GetDpiForWindow(Window));
        return (Monitor.rcWork.bottom - Monitor.rcWork.top) - (Frame.bottom - Frame.top);
    }

    void FModalDialog::ChangeFont(HFONT NewFont)
    {
        Font = NewFont;
        EnumChildWindows(
            Window,
            [](HWND Child, LPARAM Param) -> BOOL
            {
                SendMessageW(Child, WM_SETFONT, static_cast<WPARAM>(Param), FALSE);
                return TRUE;
            },
            reinterpret_cast<LPARAM>(NewFont));
        Theme::ApplyToWindowTree(Window);
        Relayout();
    }

    int FModalDialog::MeasureWrapped(HWND Control, int Width) const
    {
        std::wstring Text(static_cast<size_t>(GetWindowTextLengthW(Control)) + 1, L'\0');
        GetWindowTextW(Control, Text.data(), static_cast<int>(Text.size()));
        HDC Dc = GetDC(Window);
        HGDIOBJ Old = SelectObject(Dc, Font);
        RECT Rect = {0, 0, Width, 0};
        DrawTextW(Dc, Text.c_str(), -1, &Rect, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
        SelectObject(Dc, Old);
        ReleaseDC(Window, Dc);
        return Rect.bottom;
    }

    int FModalDialog::GetLineHeight() const
    {
        HDC Dc = GetDC(Window);
        HGDIOBJ Old = SelectObject(Dc, Font);
        TEXTMETRICW Metrics = {};
        GetTextMetricsW(Dc, &Metrics);
        SelectObject(Dc, Old);
        ReleaseDC(Window, Dc);
        return Metrics.tmHeight + Px(2.0f);
    }

    int FModalDialog::GetMargin() const { return std::max(Px(12.0f), Theme::GetDialogFocusMargin(Window) + 1); }
    int FModalDialog::GetGap() const { return std::max(Px(8.0f), Theme::GetDialogFocusMargin(Window) * 2 + 1); }
}
