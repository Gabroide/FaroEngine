// CommandPalette.cpp — paleta de comandos modal (ver CommandPalette.h).
#include "Commands/CommandPalette.h"

#include <commctrl.h>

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
        constexpr wchar_t PaletteClassName[] = L"FaroEditorCommandPalette";
        constexpr int EditId = 101;
        constexpr int CountId = 102;
        constexpr int ListId = 103;
        constexpr UINT_PTR AnnounceTimer = 1;
        // Tras la última tecla se espera un poco antes de anunciar el número de resultados:
        // anunciar con cada letra taparía el eco de escritura del lector.
        constexpr UINT AnnounceDelayMs = 450;

        struct FPaletteState
        {
            const FCommandRegistry* Registry = nullptr;
            HFONT Font = nullptr;
            float DpiScale = 1.0f;
            HWND Window = nullptr;
            HWND SearchLabel = nullptr;
            HWND Edit = nullptr;
            HWND Count = nullptr;
            HWND ListLabel = nullptr;
            HWND List = nullptr;
            HWND RunButton = nullptr;
            HWND CancelButton = nullptr;
            TArray<int32> Results;
            int32 Chosen = INDEX_NONE;
            bool bDone = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        // Texto de cada orden en la lista. Lo que decide va primero, porque el lector lo lee de
        // izquierda a derecha y se puede pasar al siguiente en cuanto se oye el nombre: nombre,
        // "no disponible" si toca, atajo, menú en el que está y, al final, la descripción.
        FString DescribeCommand(const FCommandRegistry& Registry, int32 Index)
        {
            const FCommand& Command = Registry.Get(Index);
            const FString Name = Registry.GetPlainName(Index);
            std::string Text(Name.View());
            if (!Registry.IsEnabled(Index))
            {
                Text += " ";
                Text += FARO_TEXT("Editor", "PaletaNoDisponible", "(no disponible ahora)").ToString().View();
            }
            if (Command.Chord.IsValid())
            {
                Text += ", ";
                Text += Command.Chord.ToDisplayString().View();
            }
            // Ruta del menú sin el propio nombre: "Ver: Mover panel activo a".
            const FString Path = Registry.GetDisplayPath(Index);
            const std::string_view PathView = Path.View();
            if (PathView.size() > Name.View().size() + 2 && PathView.ends_with(Name.View()))
            {
                Text += " — ";
                Text += PathView.substr(0, PathView.size() - Name.View().size() - 2);
            }
            if (!Command.Description.IsEmpty())
            {
                Text += ". ";
                Text += Command.Description.ToString().View();
            }
            return FString(std::move(Text));
        }

        FString DescribeCount(size_t Count)
        {
            if (Count == 0)
            {
                return FARO_TEXT("Editor", "PaletaSinResultados", "Ninguna orden coincide.").ToString();
            }
            if (Count == 1)
            {
                return FARO_TEXT("Editor", "PaletaUnResultado", "1 resultado.").ToString();
            }
            return FormatText(FARO_TEXT("Editor", "PaletaResultados", "{} resultados."), Count);
        }

        int GetLineHeight(const FPaletteState& State)
        {
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);
            return static_cast<int>(Metrics.tmHeight);
        }

        void LayoutControls(FPaletteState& State)
        {
            RECT Client = {};
            GetClientRect(State.Window, &Client);
            const int Focus = Theme::GetDialogFocusMargin(State.Window); // hueco para el marco de foco
            const int Margin = std::max(State.Px(10.0f), Focus + 1);
            const int Gap = std::max(State.Px(4.0f), Focus + 1);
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
            MoveWindow(State.RunButton, Client.right - Margin - 2 * ButtonWidth - Gap * 2, ButtonY, ButtonWidth, ButtonHeight, TRUE);
        }

        // bAnnounce = false al abrir: el lector ya lee el título, la descripción y el cuadro de
        // búsqueda, y el número de resultados se pisaría con todo eso (la etiqueta lo muestra).
        void Refilter(FPaletteState& State, bool bAnnounce)
        {
            const int Length = GetWindowTextLengthW(State.Edit);
            std::wstring Query(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(State.Edit, Query.data(), Length + 1);
            Query.resize(static_cast<size_t>(Length));

            State.Results = State.Registry->Search(FString::FromWide(Query).View());
            SendMessageW(State.List, WM_SETREDRAW, FALSE, 0);
            SendMessageW(State.List, LB_RESETCONTENT, 0, 0);
            for (const int32 Index : State.Results)
            {
                const std::wstring Text = DescribeCommand(*State.Registry, Index).ToWide();
                SendMessageW(State.List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.c_str()));
            }
            if (!State.Results.empty())
            {
                SendMessageW(State.List, LB_SETCURSEL, 0, 0);
            }
            SendMessageW(State.List, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(State.List, nullptr, TRUE);

            // Etiqueta visible al momento; anuncio con retraso (se reinicia con cada tecla).
            SetWindowTextW(State.Count, DescribeCount(State.Results.size()).ToWide().c_str());
            if (bAnnounce)
            {
                SetTimer(State.Window, AnnounceTimer, AnnounceDelayMs, nullptr);
            }
        }

        void AnnounceResults(FPaletteState& State)
        {
            std::string Text(DescribeCount(State.Results.size()).View());
            if (!State.Results.empty())
            {
                // Lo mismo que se oiría al elegirla: así se sabe si está disponible antes de pulsar Intro.
                std::string First(State.Registry->GetDisplayPath(State.Results.front()).View());
                if (!State.Registry->IsEnabled(State.Results.front()))
                {
                    First += " ";
                    First += FARO_TEXT("Editor", "PaletaNoDisponible", "(no disponible ahora)").ToString().View();
                }
                Text += " ";
                Text += FormatText(FARO_TEXT("Editor", "PaletaPrimero", "Primero: {}."), FString(std::move(First))).View();
            }
            // Respuesta directa a lo que se escribe: esencial (se dice con cualquier verbosidad),
            // pero efímera, así que no se guarda en el historial.
            AccessibilityKit::Announce({.Text = FString(std::move(Text)),
                                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .ActivityId = "Faro.Paleta.Resultados",
                                        .bRecord = false},
                                       State.Root.get());
        }

        void Choose(FPaletteState& State)
        {
            const LRESULT Selected = SendMessageW(State.List, LB_GETCURSEL, 0, 0);
            if (Selected < 0 || static_cast<size_t>(Selected) >= State.Results.size())
            {
                // Sin selección no se cierra en silencio: se dice por qué no pasa nada.
                AccessibilityKit::Announce({.Text = FARO_TEXT("Editor", "PaletaNadaQueEjecutar", "No hay ninguna orden seleccionada.").ToString(),
                                            .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                            .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                            .Cue = AccessibilityKit::EAnnounceCue::Warning,
                                            .ActivityId = "Faro.Paleta.Resultados"},
                                           State.Root.get());
                return;
            }
            State.Chosen = State.Results[static_cast<size_t>(Selected)];
            State.bDone = true;
        }

        LRESULT CALLBACK PaletteWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FPaletteState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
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
            case WM_PAINT:
                Theme::PaintDialogFocus(Window);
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
                    // El foco sigue en el cuadro de búsqueda: el lector no ve el cambio de
                    // selección de la lista, así que se le dice qué orden quedó elegida.
                    const LRESULT Selected = SendMessageW(State->List, LB_GETCURSEL, 0, 0);
                    if (Selected >= 0 && static_cast<size_t>(Selected) < State->Results.size())
                    {
                        KillTimer(Window, AnnounceTimer);
                        AccessibilityKit::Announce({.Text = DescribeCommand(*State->Registry, State->Results[static_cast<size_t>(Selected)]),
                                                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                                    .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                                    .ActivityId = "Faro.Paleta.Seleccion",
                                                    .bRecord = false},
                                                   State->Root.get());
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
                // Colores del esquema elegido en preferencias (con alto contraste, los de Windows).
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

        HWND CreateControl(FPaletteState& State, const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text)
        {
            HWND Control = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0,
                                           State.Window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)),
                                           GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }
    }

    int32 RunCommandPalette(HWND Owner, const FCommandRegistry& Registry, HFONT Font, float DpiScale)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = PaletteWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
            Class.lpszClassName = PaletteClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return INDEX_NONE;
            }
        }

        FPaletteState State;
        State.Registry = &Registry;
        State.Font = Font;
        State.DpiScale = DpiScale;

        // Tamaño en DIP, centrada en horizontal sobre la ventana del editor y en su tercio superior.
        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        RECT Frame = {0, 0, State.Px(640.0f), State.Px(440.0f)};
        const DWORD Style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
        const DWORD ExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
        AdjustWindowRectExForDpi(&Frame, Style, FALSE, ExStyle, GetDpiForWindow(Owner));
        const int Width = Frame.right - Frame.left;
        const int Height = Frame.bottom - Frame.top;
        const int X = OwnerRect.left + ((OwnerRect.right - OwnerRect.left) - Width) / 2;
        const int Y = OwnerRect.top + std::max<int>(0, ((OwnerRect.bottom - OwnerRect.top) - Height) / 4);

        const FString Title = FARO_TEXT("Editor", "PaletaTitulo", "Paleta de comandos").ToString();
        State.Window = CreateWindowExW(ExStyle, PaletteClassName, Title.ToWide().c_str(), Style, X, Y, Width, Height, Owner, nullptr,
                                       GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return INDEX_NONE;
        }
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(Title);
        State.Root->SetDescription(FARO_TEXT("Editor", "PaletaDescripcion",
                                             "Escribe parte del nombre de una orden. Flechas para elegir, Intro para ejecutar, Esc para cerrar.")
                                       .ToString());

        // Etiquetas visibles justo antes de su control (los lectores las usan como nombre) y,
        // además, nombre accesible explícito.
        const FString SearchName = FARO_TEXT("Editor", "PaletaBuscar", "&Buscar orden:").ToString();
        State.SearchLabel = CreateControl(State, L"Static", SS_LEFT, 0, -1, SearchName);
        State.Edit = CreateControl(State, L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, EditId, FString());
        AccessibilityKit::SetAccessibleName(State.Edit, FARO_TEXT("Editor", "PaletaBuscarNombre", "Buscar orden").ToString());
        AccessibilityKit::SetAccessibleHelpText(
            State.Edit, FARO_TEXT("Editor", "PaletaBuscarAyuda",
                                  "Flechas arriba y abajo eligen una orden de la lista; Intro la ejecuta; Esc cierra la paleta.")
                            .ToString());
        // Etiqueta de resultados: texto visible que cambia con cada búsqueda.
        State.Count = CreateControl(State, L"Static", SS_LEFT, 0, CountId, FString());
        State.ListLabel = CreateControl(State, L"Static", SS_LEFT, 0, -1, FARO_TEXT("Editor", "PaletaLista", "Ó&rdenes:").ToString());
        State.List = CreateControl(State, L"ListBox", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE,
                                   ListId, FString());
        AccessibilityKit::SetAccessibleName(State.List, FARO_TEXT("Editor", "PaletaListaNombre", "Órdenes").ToString());
        State.RunButton = CreateControl(State, L"Button", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK,
                                        FARO_TEXT("Editor", "PaletaEjecutar", "&Ejecutar").ToString());
        State.CancelButton = CreateControl(State, L"Button", WS_TABSTOP | BS_PUSHBUTTON, 0, IDCANCEL,
                                           FARO_TEXT("Editor", "PaletaCancelar", "Cancelar").ToString());
        LayoutControls(State);
        Refilter(State, false);

        // Modal: el editor queda desactivado mientras la paleta está abierta (no hay trampa de
        // foco: Esc, Cancelar y el botón de cerrar salen siempre).
        EnableWindow(Owner, FALSE);
        Theme::ApplyToWindowTree(State.Window); // barra de título oscura si toca
        ShowWindow(State.Window, SW_SHOW);
        SetFocus(State.Edit);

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
            Theme::UpdateDialogFocus(State.Window, LastFocus);
        }

        // El editor se reactiva antes de destruir la paleta: así Windows le devuelve la activación.
        EnableWindow(Owner, TRUE);
        DestroyWindow(State.Window);
        if (bQuit)
        {
            PostQuitMessage(static_cast<int>(Message.wParam));
            return INDEX_NONE;
        }
        return State.Chosen;
    }
}
