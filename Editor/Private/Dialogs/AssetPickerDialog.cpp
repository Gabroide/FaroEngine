// AssetPickerDialog.cpp — ver AssetPickerDialog.h. Misma estructura que FindActorDialog.cpp.
#include "Dialogs/AssetPickerDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "Details/DetailsModel.h"
#include "EditorContext.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Paths.h"
#include "Preferences/EditorTheme.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t PickerClassName[] = L"FaroEditorAssetPicker";
        constexpr int EditId = 101;
        constexpr int ListId = 103;
        constexpr UINT_PTR AnnounceTimer = 1;
        constexpr UINT AnnounceDelayMs = 450; // como en la paleta: no pisar el eco de escritura

        struct FPickerState
        {
            TArray<FString> Assets; // la primera, vacía, es "ninguno" (si se permite)
            TArray<FString> Results;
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
            FString Chosen;
            bool bAccepted = false;
            bool bDone = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        TArray<FString> FindAssets(const FString& Extensions, bool bAllowNone)
        {
            const std::vector<FString> Wanted = Extensions.ToLower().Split(";", true);
            TArray<FString> Assets;
            for (const char* Mount : {"/Engine", "/Game"})
            {
                if (!FVirtualFileSystem::Get().IsMounted(Mount))
                {
                    continue;
                }
                const std::optional<std::filesystem::path> Root = FVirtualFileSystem::Get().Resolve(Mount);
                if (!Root.has_value())
                {
                    continue;
                }
                std::error_code Error;
                for (auto It = std::filesystem::recursive_directory_iterator(*Root, std::filesystem::directory_options::skip_permission_denied, Error);
                     !Error && It != std::filesystem::recursive_directory_iterator(); It.increment(Error))
                {
                    std::error_code EntryError;
                    if (!It->is_regular_file(EntryError))
                    {
                        continue;
                    }
                    const FString Extension = FString::FromWide(It->path().extension().wstring()).ToLower().Replace(".", "");
                    if (std::find(Wanted.begin(), Wanted.end(), Extension) != Wanted.end())
                    {
                        // /Game está dentro de /Engine: MakeVirtual da la misma ruta desde los dos recorridos.
                        if (std::optional<FString> Virtual = FVirtualFileSystem::Get().MakeVirtual(It->path()))
                        {
                            Assets.push_back(std::move(*Virtual));
                        }
                    }
                }
            }
            std::sort(Assets.begin(), Assets.end(), [](const FString& A, const FString& B) { return A.View() < B.View(); });
            Assets.erase(std::unique(Assets.begin(), Assets.end(), [](const FString& A, const FString& B) { return A.View() == B.View(); }),
                         Assets.end());
            if (bAllowNone)
            {
                Assets.insert(Assets.begin(), FString());
            }
            return Assets;
        }

        // "Muestra.gltf, /Engine/Meshes": primero lo que distingue un archivo de otro.
        FString DescribeAsset(const FString& Path)
        {
            if (Path.IsEmpty())
            {
                return FARO_TEXT("Editor", "AssetNinguno", "(ninguno)").ToString();
            }
            const size_t Slash = Path.View().rfind('/');
            return FString::Printf("{}, {}", Path.View().substr(Slash + 1), Path.View().substr(0, Slash));
        }

        FString DescribeCount(const FPickerState& State)
        {
            const size_t Count = State.Results.size() - (!State.Results.empty() && State.Results.front().IsEmpty() ? 1 : 0);
            if (Count == 0)
            {
                return FARO_TEXT("Editor", "AssetSinResultados", "Ningún archivo coincide.").ToString();
            }
            return Count == 1 ? FARO_TEXT("Editor", "AssetUno", "1 archivo.").ToString()
                              : FormatText(FARO_TEXT("Editor", "AssetVarios", "{} archivos."), Count);
        }

        void LayoutControls(FPickerState& State)
        {
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);
            RECT Client = {};
            GetClientRect(State.Window, &Client);
            const int Line = static_cast<int>(Metrics.tmHeight);
            const int Focus = Theme::GetDialogFocusMargin(State.Window); // hueco para el marco de foco
            const int Margin = std::max(State.Px(10.0f), Focus + 1);
            const int Gap = std::max(State.Px(4.0f), Focus);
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

        void Announce(FPickerState& State, const FString& Text, AccessibilityKit::EAnnounceCue Cue = AccessibilityKit::EAnnounceCue::None)
        {
            AccessibilityKit::Announce({.Text = Text,
                                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .Cue = Cue,
                                        .ActivityId = "Faro.BuscarAsset",
                                        .bRecord = false},
                                       State.Root.get());
        }

        // Forma de la lista: una ruta sin barra inicial es relativa a Content, o sea, /Engine.
        FString ToListedPath(const FString& Path)
        {
            return Path.IsEmpty() || Path.StartsWith("/") ? Path : FString::Printf("/Engine/{}", Path);
        }

        // Current: la ruta que tiene ahora la propiedad (solo al abrir). Si no está en la lista no se
        // elige nada: con "(ninguno)" elegido, un Intro sin mirar la borraría.
        void Refilter(FPickerState& State, const FString& Current)
        {
            const int Length = GetWindowTextLengthW(State.Edit);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(State.Edit, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            const std::vector<FString> Words = FoldForSearch(FString::FromWide(Text)).Split(" ", true);
            State.Results.clear();
            SendMessageW(State.List, WM_SETREDRAW, FALSE, 0);
            SendMessageW(State.List, LB_RESETCONTENT, 0, 0);
            size_t Selected = Current.IsEmpty() ? 0 : static_cast<size_t>(-1);
            for (const FString& Asset : State.Assets)
            {
                const FString Label = DescribeAsset(Asset);
                const FString Folded = FoldForSearch(Label);
                if (std::all_of(Words.begin(), Words.end(), [&Folded](const FString& Word) { return Folded.Contains(Word.View()); }))
                {
                    if (!Current.IsEmpty() && Asset == ToListedPath(Current))
                    {
                        Selected = State.Results.size();
                    }
                    State.Results.push_back(Asset);
                    SendMessageW(State.List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Label.ToWide().c_str()));
                }
            }
            SendMessageW(State.List, LB_SETCURSEL, State.Results.empty() ? static_cast<WPARAM>(-1) : Selected, 0);
            SendMessageW(State.List, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(State.List, nullptr, TRUE);
            SetWindowTextW(State.Count, DescribeCount(State).ToWide().c_str());
        }

        const FString* GetSelected(const FPickerState& State)
        {
            const LRESULT Selected = SendMessageW(State.List, LB_GETCURSEL, 0, 0);
            return Selected >= 0 && static_cast<size_t>(Selected) < State.Results.size() ? &State.Results[static_cast<size_t>(Selected)] : nullptr;
        }

        void Choose(FPickerState& State)
        {
            const FString* const Selected = GetSelected(State);
            if (Selected == nullptr)
            {
                Announce(State, FARO_TEXT("Editor", "AssetNada", "No hay ningún archivo elegido en la lista.").ToString(),
                         AccessibilityKit::EAnnounceCue::Warning);
                return;
            }
            State.Chosen = *Selected;
            State.bAccepted = true;
            State.bDone = true;
        }

        LRESULT CALLBACK PickerWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FPickerState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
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
                if (State->CancelButton != nullptr)
                {
                    LayoutControls(*State);
                }
                return 0;
            case WM_COMMAND:
            {
                const int Id = LOWORD(WParam);
                const int Code = HIWORD(WParam);
                if (Id == IDOK || (Id == ListId && Code == LBN_DBLCLK))
                {
                    Choose(*State);
                }
                else if (Id == IDCANCEL)
                {
                    State->bDone = true;
                }
                else if (Id == EditId && Code == EN_CHANGE)
                {
                    Refilter(*State, FString());
                    SetTimer(Window, AnnounceTimer, AnnounceDelayMs, nullptr);
                }
                else if (Id == ListId && Code == LBN_SELCHANGE && GetFocus() == State->Edit)
                {
                    // El foco sigue en el cuadro: el lector no ve la lista, se le dice cuál quedó elegido.
                    if (const FString* Selected = GetSelected(*State))
                    {
                        KillTimer(Window, AnnounceTimer);
                        Announce(*State, DescribeAsset(*Selected));
                    }
                }
                return 0;
            }
            case WM_TIMER:
                if (WParam == AnnounceTimer)
                {
                    KillTimer(Window, AnnounceTimer);
                    const FString* const Selected = GetSelected(*State);
                    Announce(*State, Selected != nullptr
                                         ? FString::Printf("{} {}", DescribeCount(*State),
                                                           FormatText(FARO_TEXT("Editor", "BuscarActorPrimero", "Primero: {}."), DescribeAsset(*Selected)))
                                         : DescribeCount(*State));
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

        HWND CreateControl(FPickerState& State, const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text)
        {
            HWND Control = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, State.Window,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }
    }

    bool DoesAssetExist(const FString& Path)
    {
        if (Path.StartsWith("/"))
        {
            return FVirtualFileSystem::Get().Exists(Path.View());
        }
        std::error_code Error;
        return std::filesystem::exists(FPaths::FindEngineContentDir() / Path.ToWide(), Error);
    }

    bool RunAssetPickerDialog(HWND Owner, const FString& Subject, const FString& Extensions, FString& InOutPath, HFONT Font, float DpiScale,
                              bool bAllowNone, const FAssetPathFilter& Accept)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = PickerWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.lpszClassName = PickerClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return false;
            }
        }

        FPickerState State;
        State.Assets = FindAssets(Extensions, bAllowNone);
        if (Accept)
        {
            std::erase_if(State.Assets, [&Accept](const FString& Path) { return !Path.IsEmpty() && !Accept(Path); });
        }
        State.Font = Font;
        State.DpiScale = DpiScale;

        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        RECT Frame = {0, 0, State.Px(560.0f), State.Px(400.0f)};
        const DWORD Style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
        const DWORD ExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
        AdjustWindowRectExForDpi(&Frame, Style, FALSE, ExStyle, GetDpiForWindow(Owner));
        const int Width = Frame.right - Frame.left;
        const int Height = Frame.bottom - Frame.top;
        const int X = OwnerRect.left + ((OwnerRect.right - OwnerRect.left) - Width) / 2;
        const int Y = OwnerRect.top + std::max<int>(0, ((OwnerRect.bottom - OwnerRect.top) - Height) / 4);
        const FString Title = FString::Printf("{}: {}", FARO_TEXT("Editor", "AssetTitulo", "Elegir archivo"), Subject);
        State.Window = CreateWindowExW(ExStyle, PickerClassName, Title.ToWide().c_str(), Style, X, Y, Width, Height, Owner, nullptr,
                                       GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return false;
        }
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(Title);
        State.Root->SetDescription(FARO_TEXT("Editor", "AssetDescripcion",
                                             "Escribe parte del nombre de un archivo. Flechas para elegir, Intro para aceptar, Esc para cancelar.")
                                       .ToString());
        State.SearchLabel = CreateControl(State, L"Static", SS_LEFT, 0, -1, FARO_TEXT("Editor", "AssetNombre", "&Nombre del archivo:").ToString());
        State.Edit = CreateControl(State, L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, EditId, FString());
        AccessibilityKit::SetAccessibleName(State.Edit, FARO_TEXT("Editor", "AssetNombreAccesible", "Nombre del archivo").ToString());
        AccessibilityKit::SetAccessibleHelpText(
            State.Edit, FARO_TEXT("Editor", "AssetAyuda", "Flechas arriba y abajo eligen un archivo de la lista; Intro lo acepta; Esc cancela.").ToString());
        State.Count = CreateControl(State, L"Static", SS_LEFT, 0, -1, FString());
        State.ListLabel = CreateControl(State, L"Static", SS_LEFT, 0, -1, FARO_TEXT("Editor", "AssetLista", "&Archivos:").ToString());
        State.List = CreateControl(State, L"ListBox", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, ListId,
                                   FString());
        AccessibilityKit::SetAccessibleName(State.List, FARO_TEXT("Editor", "AssetListaNombre", "Archivos").ToString());
        State.SelectButton = CreateControl(State, L"Button", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK,
                                           FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar").ToString());
        State.CancelButton = CreateControl(State, L"Button", WS_TABSTOP | BS_PUSHBUTTON, 0, IDCANCEL,
                                           FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar").ToString());
        LayoutControls(State);
        Refilter(State, InOutPath);

        EnableWindow(Owner, FALSE);
        Theme::ApplyToWindowTree(State.Window);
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
        EnableWindow(Owner, TRUE);
        DestroyWindow(State.Window);
        if (bQuit)
        {
            PostQuitMessage(static_cast<int>(Message.wParam));
            return false;
        }
        // El mismo archivo escrito de otra forma no es un cambio.
        if (State.bAccepted && State.Chosen != ToListedPath(InOutPath))
        {
            InOutPath = State.Chosen;
        }
        return State.bAccepted;
    }
}
