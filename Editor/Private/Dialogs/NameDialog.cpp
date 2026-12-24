// NameDialog.cpp — ver NameDialog.h. Misma estructura modal que ImportDialog.cpp.
#include "Dialogs/NameDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <memory>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "Announcer.h"
#include "Dialogs/TextViewerDialog.h"
#include "Preferences/EditorTheme.h"
#include "String/Text.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t NameClassName[] = L"FaroEditorName";
        constexpr int FieldId = 201;
        constexpr UINT_PTR ComplaintTimer = 1;
        constexpr UINT ComplaintDelayMs = 400; // que el lector diga antes el campo al que vuelve el foco

        struct FNameState
        {
            const FNameDialogDesc* Desc = nullptr;
            HFONT Font = nullptr;
            float DpiScale = 1.0f;
            HWND Window = nullptr;
            HWND Label = nullptr;
            HWND Field = nullptr;
            HWND Message = nullptr; // el error, también a la vista
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
            FString Complaint;
            HWND LastFocus = nullptr;
            bool bDone = false;
            bool bAccepted = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        FString GetText(HWND Control)
        {
            const int Length = GetWindowTextLengthW(Control);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(Control, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text);
        }

        // En un combo, el foco lo tiene su cuadro interior.
        HWND GetEdit(const FNameState& State)
        {
            COMBOBOXINFO Info = {};
            Info.cbSize = sizeof(Info);
            return !State.Desc->Items.empty() && GetComboBoxInfo(State.Field, &Info) ? Info.hwndItem : State.Field;
        }

        void Accept(FNameState& State)
        {
            const FString Error = State.Desc->Apply(GetText(State.Field).TrimStartAndEnd());
            if (Error.IsEmpty())
            {
                State.bAccepted = true;
                State.bDone = true;
                return;
            }
            SetWindowTextW(State.Message, Error.ToWide().c_str());
            SetFocus(State.Field);
            SendMessageW(GetEdit(State), EM_SETSEL, 0, -1);
            State.Complaint = Error;
            SetTimer(State.Window, ComplaintTimer, ComplaintDelayMs, nullptr);
        }

        void LayoutControls(FNameState& State)
        {
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            const auto Measure = [Dc](HWND Control)
            {
                RECT Rect = {};
                DrawTextW(Dc, GetText(Control).ToWide().c_str(), -1, &Rect, DT_CALCRECT | DT_SINGLELINE);
                return static_cast<int>(Rect.right);
            };
            const int ButtonWidth = std::max({State.Px(100.0f), Measure(State.OkButton) + State.Px(28.0f), Measure(State.CancelButton) + State.Px(28.0f)});
            MONITORINFO Monitor = {};
            Monitor.cbSize = sizeof(Monitor);
            GetMonitorInfoW(MonitorFromWindow(State.Window, MONITOR_DEFAULTTONEAREST), &Monitor);
            const RECT& Work = Monitor.rcWork;
            const int Focus = Theme::GetDialogFocusMargin(State.Window);
            const int Margin = std::max(State.Px(12.0f), Focus + 1);
            const int Gap = std::max(State.Px(8.0f), Focus + 1);
            const int ContentWidth = std::min<int>(std::max({State.Px(380.0f), static_cast<int>(Metrics.tmAveCharWidth) * 52, ButtonWidth * 2 + Gap}),
                                                   Work.right - Work.left - Margin * 2 - State.Px(16.0f));
            // Los nombres pueden ser largos: la etiqueta ocupa las líneas que necesite.
            RECT LabelRect = {0, 0, ContentWidth, 0};
            DrawTextW(Dc, GetText(State.Label).ToWide().c_str(), -1, &LabelRect, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL);
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);

            const int LineHeight = static_cast<int>(Metrics.tmHeight) + State.Px(2.0f);
            const int RowHeight = static_cast<int>(Metrics.tmHeight) + State.Px(10.0f);
            int Y = Margin;
            MoveWindow(State.Label, Margin, Y, ContentWidth, LabelRect.bottom + State.Px(2.0f), TRUE);
            Y += LabelRect.bottom + State.Px(2.0f) + Focus;
            MoveWindow(State.Field, Margin, Y, ContentWidth, State.Desc->Items.empty() ? RowHeight : RowHeight * 9, TRUE);
            Y += RowHeight + Gap;
            MoveWindow(State.Message, Margin, Y, ContentWidth, LineHeight * 3, TRUE);
            Y += LineHeight * 3 + Gap;
            const int Right = Margin + ContentWidth;
            MoveWindow(State.OkButton, Right - ButtonWidth * 2 - Gap, Y, ButtonWidth, RowHeight, TRUE);
            MoveWindow(State.CancelButton, Right - ButtonWidth, Y, ButtonWidth, RowHeight, TRUE);
            Y += RowHeight + Margin;

            RECT Frame = {0, 0, ContentWidth + Margin * 2, Y};
            AdjustWindowRectExForDpi(&Frame, static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_STYLE)), FALSE,
                                     static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_EXSTYLE)), GetDpiForWindow(State.Window));
            const int Width = Frame.right - Frame.left;
            const int Height = std::min<int>(Frame.bottom - Frame.top, Work.bottom - Work.top);
            SetWindowPos(State.Window, nullptr, Work.left + ((Work.right - Work.left) - Width) / 2,
                         Work.top + ((Work.bottom - Work.top) - Height) / 2, Width, Height, SWP_NOZORDER | SWP_NOACTIVATE);
        }

        LRESULT CALLBACK NameWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FNameState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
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
            case WM_COMMAND:
                if (LOWORD(WParam) == IDOK)
                {
                    Accept(*State);
                }
                else if (LOWORD(WParam) == IDCANCEL)
                {
                    State->bDone = true;
                }
                return 0;
            case WM_TIMER:
                if (WParam == ComplaintTimer)
                {
                    KillTimer(Window, ComplaintTimer);
                    AccessibilityKit::Announce({.Text = State->Complaint,
                                                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                                .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                                .Cue = AccessibilityKit::EAnnounceCue::Error,
                                                .ActivityId = "Faro.Nombre"},
                                               State->Root.get());
                }
                return 0;
            case WM_PAINT:
                Theme::PaintDialogFocus(Window);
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
                State->bDone = true;
                return 0;
            case WM_DESTROY:
                KillTimer(Window, ComplaintTimer);
                AccessibilityKit::ClearAccessibleProperties(GetEdit(*State));
                AccessibilityKit::ClearAccessibleProperties(State->Field);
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

        HWND CreateControl(const FNameState& State, const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text)
        {
            HWND Control = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, State.Window,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }
    }

    bool RunNameDialog(HWND Owner, const FNameDialogDesc& Desc, HFONT Font)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = NameWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.lpszClassName = NameClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return false;
            }
        }
        FNameState State;
        State.Desc = &Desc;
        State.Font = Font;
        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        State.Window = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, NameClassName, Desc.Title.ToWide().c_str(),
                                       WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, (OwnerRect.left + OwnerRect.right) / 2,
                                       (OwnerRect.top + OwnerRect.bottom) / 2, 100, 100, Owner, nullptr, GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return false;
        }
        State.DpiScale = static_cast<float>(GetDpiForWindow(State.Window)) / 96.0f;
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(Desc.Title);

        // Orden Z = orden de Tab.
        State.Label = CreateControl(State, L"Static", SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 0, -1, FString::Printf("{}:", Desc.Label));
        if (Desc.Items.empty())
        {
            State.Field = CreateControl(State, L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, FieldId, Desc.Value);
        }
        else
        {
            State.Field = CreateControl(State, WC_COMBOBOXW, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL, 0, FieldId, FString());
            for (const FString& Item : Desc.Items)
            {
                SendMessageW(State.Field, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Item.ToWide().c_str()));
            }
            SetWindowTextW(State.Field, Desc.Value.ToWide().c_str());
        }
        for (const HWND Target : {State.Field, GetEdit(State)})
        {
            AccessibilityKit::SetAccessibleName(Target, Desc.Label);
        }
        State.Message = CreateControl(State, L"Static", SS_LEFT | SS_NOPREFIX, 0, -1, FString());
        State.OkButton = CreateControl(State, L"Button", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK, Desc.Accept);
        State.CancelButton = CreateControl(State, L"Button", WS_TABSTOP | BS_PUSHBUTTON, 0, IDCANCEL,
                                           FARO_TEXT("Editor", "ImportarCancelar", "Cancelar").ToString());
        LayoutControls(State);
        Theme::ApplyToWindowTree(State.Window);

        EnableWindow(Owner, FALSE);
        ShowWindow(State.Window, SW_SHOW);
        SetFocus(State.Field);
        SendMessageW(GetEdit(State), EM_SETSEL, 0, -1);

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
            if (Message.message == WM_KEYDOWN && Message.wParam == VK_F1 && IsChild(State.Window, Message.hwnd))
            {
                HWND Focus = GetFocus();
                ShowTextViewer(State.Window, Desc.Title, Desc.Help, State.Font, State.DpiScale);
                if (Focus != nullptr && IsWindow(Focus))
                {
                    SetFocus(Focus);
                }
                continue;
            }
            if (!IsDialogMessageW(State.Window, &Message))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
            Theme::UpdateDialogFocus(State.Window, State.LastFocus);
        }
        EnableWindow(Owner, TRUE);
        DestroyWindow(State.Window);
        if (bQuit)
        {
            PostQuitMessage(static_cast<int>(Message.wParam));
            return false;
        }
        return State.bAccepted;
    }
}
