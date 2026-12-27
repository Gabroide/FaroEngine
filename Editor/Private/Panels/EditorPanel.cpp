// EditorPanel.cpp — ventana contenedora común de los paneles (ver EditorPanel.h).
#include "Panels/EditorPanel.h"

#include <windows.h>

#include <commctrl.h>

#include "AccessibleControls.h"
#include "Preferences/EditorTheme.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t PanelClassName[] = L"FaroEditorPanel";

        LRESULT CALLBACK PanelWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* Panel = reinterpret_cast<FEditorPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            if (Panel != nullptr && Panel->GetHandle() == Window)
            {
                return Panel->HandleMessage(Message, WParam, LParam);
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }

        bool RegisterPanelClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_HREDRAW | CS_VREDRAW;
                Class.lpfnWndProc = PanelWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                Class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
                Class.lpszClassName = PanelClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }
    }

    // Cada panel vive en su .cpp; aquí solo se elige cuál crear.
    std::unique_ptr<FEditorPanel> CreateViewportPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateOutlinerPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateDetailsPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateContentBrowserPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateOutputLogPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateHistoryPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateGraphPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateWidgetPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateAnimationPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateEffectsPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateSequencerPanel(FEditorContext& Context);
    std::unique_ptr<FEditorPanel> CreateProfilerPanel(FEditorContext& Context);

    std::unique_ptr<FEditorPanel> CreateEditorPanel(EEditorPanelId Id, FEditorContext& Context)
    {
        switch (Id)
        {
        case EEditorPanelId::Viewport: return CreateViewportPanel(Context);
        case EEditorPanelId::Outliner: return CreateOutlinerPanel(Context);
        case EEditorPanelId::Details: return CreateDetailsPanel(Context);
        case EEditorPanelId::ContentBrowser: return CreateContentBrowserPanel(Context);
        case EEditorPanelId::OutputLog: return CreateOutputLogPanel(Context);
        case EEditorPanelId::History: return CreateHistoryPanel(Context);
        case EEditorPanelId::Graph: return CreateGraphPanel(Context);
        case EEditorPanelId::Widget: return CreateWidgetPanel(Context);
        case EEditorPanelId::Animation: return CreateAnimationPanel(Context);
        case EEditorPanelId::Effects: return CreateEffectsPanel(Context);
        case EEditorPanelId::Sequencer: return CreateSequencerPanel(Context);
        case EEditorPanelId::Performance: return CreateProfilerPanel(Context);
        }
        return nullptr;
    }

    FEditorPanel::~FEditorPanel()
    {
        if (Hwnd != nullptr)
        {
            DestroyWindow(Hwnd);
        }
    }

    bool FEditorPanel::Create(HWND Parent)
    {
        if (!RegisterPanelClass())
        {
            return false;
        }
        const std::wstring Title = GetDisplayName().ToString().ToWide();
        HWND Window = CreateWindowExW(WS_EX_CONTROLPARENT, PanelClassName, Title.c_str(),
                                      WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, Parent, nullptr,
                                      GetModuleHandleW(nullptr), this);
        if (Window == nullptr)
        {
            return false;
        }
        Hwnd = Window;
        AccessibleRoot = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(Hwnd);
        AccessibleRoot->SetName(GetDisplayName().ToString());
        AccessibleRoot->SetDescription(GetDescription().ToString());
        OnCreate();
        ApplyFont();
        return true;
    }

    void FEditorPanel::SetActive(bool bActive)
    {
        if (bIsActive != bActive)
        {
            bIsActive = bActive;
            // Solo el marco cambia; RDW_FRAME no basta porque el marco se pinta en el cliente.
            InvalidateRect(Hwnd, nullptr, TRUE);
        }
    }

    bool FEditorPanel::Contains(HWND Window) const
    {
        return Window != nullptr && (Window == Hwnd || IsChild(Hwnd, Window));
    }

    void FEditorPanel::RememberFocus(HWND Focused)
    {
        if (Focused != Hwnd && Contains(Focused))
        {
            LastFocus = Focused;
        }
    }

    void FEditorPanel::FocusContent()
    {
        HWND Target = LastFocus;
        if (Target == nullptr || !IsWindow(Target) || !IsWindowVisible(Target) || !IsWindowEnabled(Target) ||
            !Contains(Target))
        {
            // Primer control con WS_TABSTOP del panel, como haría un diálogo.
            Target = GetNextDlgTabItem(Hwnd, nullptr, FALSE);
        }
        SetFocus(Target != nullptr ? Target : Hwnd);
    }

    void FEditorPanel::ApplyFont()
    {
        EnumChildWindows(
            Hwnd,
            [](HWND Child, LPARAM Font) -> BOOL
            {
                SendMessageW(Child, WM_SETFONT, static_cast<WPARAM>(Font), TRUE);
                return TRUE;
            },
            reinterpret_cast<LPARAM>(Context.Font));
        Relayout();
    }

    void FEditorPanel::Relayout()
    {
        RECT Client;
        GetClientRect(Hwnd, &Client);
        // El marco tiene el grosor de foco de las preferencias (3 a 8 DIP): el contenido se
        // aparta lo mismo para que el marco nunca lo tape.
        const int Inset = Theme::GetFocusThickness(Hwnd) + Px(3.0f);
        RECT Inner = {Client.left + Inset, Client.top + Inset, Client.right - Inset, Client.bottom - Inset};
        if (Inner.right < Inner.left)
        {
            Inner.right = Inner.left;
        }
        if (Inner.bottom < Inner.top)
        {
            Inner.bottom = Inner.top;
        }
        OnLayout(Inner);
    }

    int FEditorPanel::GetLineHeight() const
    {
        HDC Dc = GetDC(Hwnd);
        HGDIOBJ Old = SelectObject(Dc, Context.Font);
        TEXTMETRICW Metrics = {};
        GetTextMetricsW(Dc, &Metrics);
        SelectObject(Dc, Old);
        ReleaseDC(Hwnd, Dc);
        return Metrics.tmHeight + Px(8.0f);
    }

    HWND FEditorPanel::CreateChild(const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int ControlId,
                                   const FString& AccessibleName, const FString& Text)
    {
        HWND Child = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0,
                                     Hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ControlId)),
                                     GetModuleHandleW(nullptr), nullptr);
        if (Child != nullptr)
        {
            SendMessageW(Child, WM_SETFONT, reinterpret_cast<WPARAM>(Context.Font), FALSE);
            if (!AccessibleName.IsEmpty())
            {
                AccessibilityKit::SetAccessibleName(Child, AccessibleName);
            }
        }
        return Child;
    }

    HWND FEditorPanel::CreateLabel(const FString& Text)
    {
        // SS_NOPREFIX: un "&" del texto se muestra tal cual en vez de crear un atajo.
        return CreateChild(L"STATIC", SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, 0, -1, FString(), Text);
    }

    LRESULT FEditorPanel::OnMessage(UINT, WPARAM, LPARAM, bool& bHandled)
    {
        bHandled = false;
        return 0;
    }

    LRESULT FEditorPanel::HandleMessage(UINT Message, WPARAM WParam, LPARAM LParam)
    {
        intptr_t UiaResult = 0;
        if (AccessibleRoot && AccessibleRoot->HandleMessage(Message, WParam, LParam, UiaResult))
        {
            return UiaResult;
        }

        bool bHandled = false;
        const LRESULT Result = OnMessage(Message, WParam, LParam, bHandled);
        if (bHandled)
        {
            return Result;
        }

        switch (Message)
        {
        case WM_SIZE:
            Relayout();
            return 0;
        case WM_SETFOCUS:
            // El panel en sí no recibe teclas: pasa el foco a su contenido.
            FocusContent();
            return 0;
        case WM_PAINT:
        {
            PAINTSTRUCT Paint;
            HDC Dc = BeginPaint(Hwnd, &Paint);
            RECT Client;
            GetClientRect(Hwnd, &Client);
            FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Face));
            // Activo: marco del grosor de foco elegido con el color de resaltado. Inactivo: línea
            // de 1 px para delimitar el panel. No es solo color: también cambia el grosor.
            if (bIsActive)
            {
                Theme::DrawFocusFrame(Dc, Client, Theme::GetFocusThickness(Hwnd));
            }
            else
            {
                Theme::DrawFocusFrame(Dc, Client, 1, EThemeColor::Border);
            }
            OnPaint(Dc);
            EndPaint(Hwnd, &Paint);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLORBTN:
            // Etiquetas y cuadros de texto con los colores del esquema elegido.
            return Theme::HandleCtlColor(Message, reinterpret_cast<HDC>(WParam), reinterpret_cast<HWND>(LParam));
        case WM_DESTROY:
            EnumChildWindows(
                Hwnd,
                [](HWND Child, LPARAM) -> BOOL
                {
                    AccessibilityKit::ClearAccessibleProperties(Child);
                    return TRUE;
                },
                0);
            break;
        case WM_NCDESTROY:
        {
            HWND Window = Hwnd;
            SetWindowLongPtrW(Window, GWLP_USERDATA, 0);
            Hwnd = nullptr;
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
        default:
            break;
        }
        return DefWindowProcW(Hwnd, Message, WParam, LParam);
    }
}
