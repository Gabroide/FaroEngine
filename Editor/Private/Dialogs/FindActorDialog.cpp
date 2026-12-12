// FindActorDialog.cpp — ver FindActorDialog.h. Misma estructura que la paleta de comandos
// (CommandPalette.cpp): ventana modal propia con IsDialogMessage y el dueño desactivado.
#include "Dialogs/FindActorDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <memory>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "EditorContext.h"
#include "Preferences/EditorTheme.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t FindClassName[] = L"FaroEditorFindActor";
        constexpr int EditId = 101;
        constexpr int CountId = 102;
        constexpr int ListId = 103;
        constexpr UINT_PTR AnnounceTimer = 1;
        constexpr UINT AnnounceDelayMs = 450; // como en la paleta: no pisar el eco de escritura

        struct FFindState
        {
            const TArray<AActor*>* Actors = nullptr;
            const std::function<FString(const AActor*)>* Describe = nullptr;
            HFONT Font = nullptr;
            float DpiScale = 1.0f;
            HWND Window = nullptr;
            HWND SearchLabel = nullptr;
            HWND Edit = nullptr;
            HWND Count = nullptr;
            HWND ListLabel = nullptr;
            HWND List = nullptr;
            HWND SelectButton = nullptr;
            HWND CancelButton = nullptr;
            TArray<AActor*> Results;
            AActor* Chosen = nullptr;
            bool bDone = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        FString DescribeCount(size_t Count)
        {
            if (Count == 0)
            {
                return FARO_TEXT("Editor", "BuscarActorSinResultados", "Ningún actor coincide.").ToString();
            }
            if (Count == 1)
            {
                return FARO_TEXT("Editor", "BuscarActorUno", "1 actor.").ToString();
            }
            return FormatText(FARO_TEXT("Editor", "BuscarActorVarios", "{} actores."), Count);
        }

        int GetLineHeight(const FFindState& State)
        {
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);
            return static_cast<int>(Metrics.tmHeight);
        }

        void LayoutControls(FFindState& State)
        {
            RECT Client = {};
            GetClientRect(State.Window, &Client);
            const int Margin = State.Px(10.0f);
            const int Gap = State.Px(4.0f);
            const int Line = GetLineHeight(State);
            const int Width = Client.right - 2 * Margin;
            const int ButtonWidth = std::max(State.Px(110.0f), Line * 6);
            const int ButtonHeight = Line + State.Px(12.0f);
            int Y = Margin;
            MoveWindow(State.SearchLabel, Margin, Y, Width, Line, TRUE);
            Y += Line + Gap;
            MoveWindow(State.Edit, Margin, Y, Width, Line + State.Px(10.0f), TRUE);
            Y += Line + State.Px(10.0f) + Gap;
            MoveWindow(State.Count, Margin, Y, Width, Line, TRUE);
            Y += Line + Gap * 2;
            MoveWindow(State.ListLabel, Margin, Y, Width, Line, TRUE);
            Y += Line + Gap;
            const int ButtonY = Client.bottom - Margin - ButtonHeight;
            MoveWindow(State.List, Margin, Y, Width, std::max(Line * 3, ButtonY - Gap * 2 - Y), TRUE);
            MoveWindow(State.CancelButton, Client.right - Margin - ButtonWidth, ButtonY, ButtonWidth, ButtonHeight, TRUE);
            MoveWindow(State.SelectButton, Client.right - Margin - 2 * ButtonWidth - Gap * 2, ButtonY, ButtonWidth, ButtonHeight, TRUE);
        }

        FString GetEditText(HWND Edit)
        {
            const int Length = GetWindowTextLengthW(Edit);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(Edit, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text);
        }

        void Refilter(FFindState& State, bool bAnnounce)
        {
            State.Results = FilterActorsByName(*State.Actors, GetEditText(State.Edit));
            SendMessageW(State.List, WM_SETREDRAW, FALSE, 0);
            SendMessageW(State.List, LB_RESETCONTENT, 0, 0);
            for (const AActor* Actor : State.Results)
            {
                const std::wstring Text = (*State.Describe)(Actor).ToWide();
                SendMessageW(State.List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.c_str()));
            }
            if (!State.Results.empty())
            {
                SendMessageW(State.List, LB_SETCURSEL, 0, 0);
            }
            SendMessageW(State.List, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(State.List, nullptr, TRUE);
            SetWindowTextW(State.Count, DescribeCount(State.Results.size()).ToWide().c_str());
            if (bAnnounce)
            {
                SetTimer(State.Window, AnnounceTimer, AnnounceDelayMs, nullptr);
            }
        }

        void AnnounceText(FFindState& State, const FString& Text, const char* Activity, AccessibilityKit::EAnnounceCue Cue)
        {
            // Respuesta directa a lo que se escribe o se elige: esencial pero efímera.
            AccessibilityKit::Announce({.Text = Text,
                                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .Cue = Cue,
                                        .ActivityId = Activity,
                                        .bRecord = false},
                                       State.Root.get());
        }

        void AnnounceResults(FFindState& State)
        {
            FString Text = DescribeCount(State.Results.size());
            if (!State.Results.empty())
            {
                Text = FString::Printf("{} {}", Text,
                                       FormatText(FARO_TEXT("Editor", "BuscarActorPrimero", "Primero: {}."), (*State.Describe)(State.Results.front())));
            }
            AnnounceText(State, Text, "Faro.BuscarActor.Resultados", AccessibilityKit::EAnnounceCue::None);
        }

        void Choose(FFindState& State)
        {
            const LRESULT Selected = SendMessageW(State.List, LB_GETCURSEL, 0, 0);
            if (Selected < 0 || static_cast<size_t>(Selected) >= State.Results.size())
            {
                AnnounceText(State, FARO_TEXT("Editor", "BuscarActorNada", "No hay ningún actor elegido en la lista.").ToString(),
                             "Faro.BuscarActor.Resultados", AccessibilityKit::EAnnounceCue::Warning);
                return;
            }
            State.Chosen = State.Results[static_cast<size_t>(Selected)];
            State.bDone = true;
        }

        LRESULT CALLBACK FindWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FFindState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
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
                if (State->List != nullptr)
                {
                    LayoutControls(*State);
                }
                return 0;
            case WM_COMMAND:
            {
                const int Id = LOWORD(WParam);
                const int Code = HIWORD(WParam);
                if (Id == IDOK)
                {
                    Choose(*State);
                }
                else if (Id == IDCANCEL)
                {
                    State->bDone = true;
                }
                else if (Id == EditId && Code == EN_CHANGE)
                {
                    Refilter(*State, true);
                }
                else if (Id == ListId && Code == LBN_DBLCLK)
                {
                    Choose(*State);
                }
                else if (Id == ListId && Code == LBN_SELCHANGE && GetFocus() == State->Edit)
                {
                    // El foco sigue en el cuadro: el lector no ve la lista, se le dice cuál quedó elegido.
                    const LRESULT Selected = SendMessageW(State->List, LB_GETCURSEL, 0, 0);
                    if (Selected >= 0 && static_cast<size_t>(Selected) < State->Results.size())
                    {
                        KillTimer(Window, AnnounceTimer);
                        AnnounceText(*State, (*State->Describe)(State->Results[static_cast<size_t>(Selected)]), "Faro.BuscarActor.Seleccion",
                                     AccessibilityKit::EAnnounceCue::None);
                    }
                }
                return 0;
            }
            case WM_TIMER:
                if (WParam == AnnounceTimer)
                {
                    KillTimer(Window, AnnounceTimer);
                    AnnounceResults(*State);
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
                State->bDone = true;
                return 0;
            case WM_DESTROY:
                KillTimer(Window, AnnounceTimer);
                for (HWND Control : {State->Edit, State->List})
                {
                    AccessibilityKit::ClearAccessibleProperties(Control);
                }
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

        HWND CreateControl(FFindState& State, const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text)
        {
            HWND Control = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, State.Window,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }
    }

    AActor* RunFindActorDialog(HWND Owner, const TArray<AActor*>& Actors, const std::function<FString(const AActor*)>& Describe, HFONT Font,
                               float DpiScale)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = FindWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
            Class.lpszClassName = FindClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return nullptr;
            }
        }

        FFindState State;
        State.Actors = &Actors;
        State.Describe = &Describe;
        State.Font = Font;
        State.DpiScale = DpiScale;

        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        RECT Frame = {0, 0, State.Px(560.0f), State.Px(400.0f)};
        const DWORD Style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
        const DWORD ExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
        AdjustWindowRectExForDpi(&Frame, Style, FALSE, ExStyle, GetDpiForWindow(Owner));
        const int Width = Frame.right - Frame.left;
        const int Height = Frame.bottom - Frame.top;
        const int X = OwnerRect.left + ((OwnerRect.right - OwnerRect.left) - Width) / 2;
        const int Y = OwnerRect.top + std::max<int>(0, ((OwnerRect.bottom - OwnerRect.top) - Height) / 4);

        const FString Title = FARO_TEXT("Editor", "BuscarActorTitulo", "Buscar actor").ToString();
        State.Window = CreateWindowExW(ExStyle, FindClassName, Title.ToWide().c_str(), Style, X, Y, Width, Height, Owner, nullptr,
                                       GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return nullptr;
        }
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(Title);
        State.Root->SetDescription(FARO_TEXT("Editor", "BuscarActorDescripcion",
                                             "Escribe parte del nombre de un actor. Flechas para elegir, Intro para seleccionarlo, Esc para cerrar.")
                                       .ToString());

        State.SearchLabel = CreateControl(State, L"Static", SS_LEFT, 0, -1, FARO_TEXT("Editor", "BuscarActorNombre", "&Nombre del actor:").ToString());
        State.Edit = CreateControl(State, L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, EditId, FString());
        AccessibilityKit::SetAccessibleName(State.Edit, FARO_TEXT("Editor", "BuscarActorNombreAccesible", "Nombre del actor").ToString());
        AccessibilityKit::SetAccessibleHelpText(
            State.Edit, FARO_TEXT("Editor", "BuscarActorAyuda", "Flechas arriba y abajo eligen un actor de la lista; Intro lo selecciona; Esc cierra.")
                            .ToString());
        State.Count = CreateControl(State, L"Static", SS_LEFT, 0, CountId, FString());
        State.ListLabel = CreateControl(State, L"Static", SS_LEFT, 0, -1, FARO_TEXT("Editor", "BuscarActorLista", "&Actores:").ToString());
        State.List = CreateControl(State, L"ListBox", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, ListId,
                                   FString());
        AccessibilityKit::SetAccessibleName(State.List, FARO_TEXT("Editor", "BuscarActorListaNombre", "Actores").ToString());
        State.SelectButton = CreateControl(State, L"Button", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK,
                                           FARO_TEXT("Editor", "BuscarActorSeleccionar", "&Seleccionar").ToString());
        State.CancelButton = CreateControl(State, L"Button", WS_TABSTOP | BS_PUSHBUTTON, 0, IDCANCEL,
                                           FARO_TEXT("Editor", "BuscarActorCancelar", "Cancelar").ToString());
        LayoutControls(State);
        Refilter(State, false);

        EnableWindow(Owner, FALSE);
        Theme::ApplyToWindowTree(State.Window);
        ShowWindow(State.Window, SW_SHOW);
        SetFocus(State.Edit);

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
            // Flechas y Re/Av Pág en el cuadro de búsqueda mueven la selección de la lista.
            if (Message.message == WM_KEYDOWN && Message.hwnd == State.Edit &&
                (Message.wParam == VK_UP || Message.wParam == VK_DOWN || Message.wParam == VK_PRIOR || Message.wParam == VK_NEXT))
            {
                SendMessageW(State.List, WM_KEYDOWN, Message.wParam, Message.lParam);
                continue;
            }
            if (!IsDialogMessageW(State.Window, &Message))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
        }
        EnableWindow(Owner, TRUE);
        DestroyWindow(State.Window);
        if (bQuit)
        {
            PostQuitMessage(static_cast<int>(Message.wParam));
            return nullptr;
        }
        return State.Chosen;
    }
}
