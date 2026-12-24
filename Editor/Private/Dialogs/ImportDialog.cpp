// ImportDialog.cpp — ver ImportDialog.h. Misma estructura modal que TransformDialog.cpp.
#include "Dialogs/ImportDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "Dialogs/TextViewerDialog.h"
#include "EditorContext.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Preferences/EditorTheme.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t ImportClassName[] = L"FaroEditorImport";
        constexpr int FolderId = 201;
        constexpr int ScaleId = 202;
        constexpr int FirstCheckId = 203;
        constexpr UINT_PTR ComplaintTimer = 1;
        constexpr UINT ComplaintDelayMs = 400; // que el lector diga antes el campo al que vuelve el foco

        struct FCheck
        {
            HWND Control = nullptr;
            bool FAssetImportSettings::*Flag = nullptr;
        };

        struct FImportState
        {
            FImportDialogValues Values;
            HFONT Font = nullptr;
            float DpiScale = 1.0f;
            HWND Window = nullptr;
            HWND Intro = nullptr;
            HWND FolderLabel = nullptr;
            HWND Folder = nullptr;
            HWND ScaleLabel = nullptr; // nulo si no hay mallas
            HWND Scale = nullptr;
            TArray<FCheck> Checks;
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
            FString Complaint; // error pendiente de anunciar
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

        HWND GetComboEdit(HWND Combo)
        {
            COMBOBOXINFO Info = {};
            Info.cbSize = sizeof(Info);
            return GetComboBoxInfo(Combo, &Info) ? Info.hwndItem : nullptr;
        }

        // Carpetas que ya existen en /Game, para elegirlas sin escribir.
        TArray<FString> FindFolders()
        {
            TArray<FString> Folders;
            Folders.push_back("/Game");
            const FVirtualFileSystem& Files = FVirtualFileSystem::Get();
            if (const std::optional<std::filesystem::path> Root = Files.Resolve("/Game"))
            {
                std::error_code Error;
                std::filesystem::recursive_directory_iterator It(*Root, std::filesystem::directory_options::skip_permission_denied, Error);
                for (const std::filesystem::recursive_directory_iterator End; !Error && It != End; It.increment(Error))
                {
                    std::error_code EntryError;
                    if (It->is_directory(EntryError))
                    {
                        Folders.push_back(FString::Printf("/Game/{}", FString::FromWide(It->path().lexically_relative(*Root).generic_wstring())));
                    }
                }
            }
            std::sort(Folders.begin(), Folders.end(), [](const FString& A, const FString& B) { return A.View() < B.View(); });
            return Folders;
        }

        [[nodiscard]] bool IsValidFolder(const FString& Folder)
        {
            const FString Lower = Folder.ToLower();
            return (Lower.View() == "/game" || Lower.StartsWith("/game/")) && Folder.View().find_first_of("<>:\"|?*") == std::string_view::npos &&
                   FVirtualFileSystem::Get().Resolve(Folder.View()).has_value();
        }

        void Complain(FImportState& State, HWND Combo, const FString& Text)
        {
            // También a la vista, donde estaba la introducción: el anuncio solo lo oye quien usa lector.
            SetWindowTextW(State.Intro, Text.ToWide().c_str());
            SetFocus(Combo);
            SendMessageW(Combo, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
            State.Complaint = Text;
            SetTimer(State.Window, ComplaintTimer, ComplaintDelayMs, nullptr);
        }

        // La escala se escribe entera (2,54 y 0,01): FormatEditorNumber redondea a un decimal.
        FString FormatScale(float Scale)
        {
            std::string Text = std::format("{:.6f}", Scale);
            // De float a texto con 6 decimales aparecen cifras de relleno (2.540000): se quitan.
            Text.erase(Text.find_last_not_of('0') + 1);
            if (Text.ends_with('.'))
            {
                Text.pop_back();
            }
            return FString(Text).Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
        }

        void Accept(FImportState& State)
        {
            const FString Folder = GetText(State.Folder).TrimStartAndEnd().Replace("\\", "/");
            if (!IsValidFolder(Folder))
            {
                Complain(State, State.Folder,
                         FARO_TEXT("Editor", "ImportarCarpetaMal",
                                   "La carpeta de destino no es válida. Tiene que empezar por /Game, por ejemplo /Game/Casas.")
                             .ToString());
                return;
            }
            float Scale = State.Values.Settings.UnitScale;
            if (State.Scale != nullptr && (!TryParseEditorNumber(GetText(State.Scale), Scale) || Scale <= 0.0f))
            {
                Complain(State, State.Scale,
                         FARO_TEXT("Editor", "ImportarEscalaMal", "La escala tiene que ser un número mayor que cero, por ejemplo 100 o 2,54.")
                             .ToString());
                return;
            }
            State.Values.Folder = Folder;
            State.Values.Settings.UnitScale = Scale;
            for (const FCheck& Check : State.Checks)
            {
                State.Values.Settings.*Check.Flag = SendMessageW(Check.Control, BM_GETCHECK, 0, 0) == BST_CHECKED;
            }
            State.bAccepted = true;
            State.bDone = true;
        }

        // La ayuda va en F1 y no como descripción UIA: NVDA la leería entera en cada Tab.
        void ShowFocusedHelp(FImportState& State)
        {
            HWND Focus = GetFocus();
            FString Text = AccessibilityKit::GetContextHelp(Focus);
            if (Text.IsEmpty())
            {
                Text = FARO_TEXT("Editor", "ImportarAyudaGeneral",
                                 "Tab y Mayús+Tab recorren las opciones; Alt más la letra subrayada salta a una. Importar crea los assets; "
                                 "Cancelar cierra sin importar nada.")
                           .ToString();
            }
            ShowTextViewer(State.Window, FARO_TEXT("Editor", "ImportarAyudaTitulo", "Ayuda de importación").ToString(), Text, State.Font,
                           State.DpiScale);
            if (Focus != nullptr && IsWindow(Focus))
            {
                SetFocus(Focus);
            }
        }

        void LayoutControls(FImportState& State)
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
            const int CheckMark = GetSystemMetricsForDpi(SM_CXMENUCHECK, GetDpiForWindow(State.Window)) + State.Px(12.0f);
            const int CharWidth = static_cast<int>(Metrics.tmAveCharWidth);
            int ContentWidth = std::max({State.Px(380.0f), CharWidth * 52, Measure(State.FolderLabel)});
            if (State.Scale != nullptr)
            {
                ContentWidth = std::max(ContentWidth, Measure(State.ScaleLabel));
            }
            for (const FCheck& Check : State.Checks)
            {
                ContentWidth = std::max(ContentWidth, Measure(Check.Control) + CheckMark);
            }
            const int ButtonWidth = std::max({State.Px(100.0f), Measure(State.OkButton) + State.Px(28.0f), Measure(State.CancelButton) + State.Px(28.0f)});
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);

            const int Margin = std::max(State.Px(12.0f), Theme::GetDialogFocusMargin(State.Window) + 1);
            const int Focus = Theme::GetDialogFocusMargin(State.Window); // hueco para el marco de foco
            const int Gap = std::max(State.Px(8.0f), Focus + 1);
            const int LineHeight = static_cast<int>(Metrics.tmHeight) + State.Px(2.0f);
            const int RowHeight = static_cast<int>(Metrics.tmHeight) + State.Px(10.0f);
            int Y = Margin;
            MoveWindow(State.Intro, Margin, Y, ContentWidth, LineHeight * 3, TRUE);
            Y += LineHeight * 3 + Gap;
            // La altura de un combo incluye su lista desplegada.
            MoveWindow(State.FolderLabel, Margin, Y, ContentWidth, LineHeight, TRUE);
            Y += LineHeight + Focus;
            MoveWindow(State.Folder, Margin, Y, ContentWidth, RowHeight * 9, TRUE);
            Y += RowHeight + Gap * 2;
            if (State.Scale != nullptr)
            {
                MoveWindow(State.ScaleLabel, Margin, Y, ContentWidth, LineHeight, TRUE);
                Y += LineHeight + Focus;
                MoveWindow(State.Scale, Margin, Y, std::max(State.Px(140.0f), CharWidth * 16), RowHeight * 6, TRUE);
                Y += RowHeight + Gap * 2;
            }
            for (const FCheck& Check : State.Checks)
            {
                MoveWindow(Check.Control, Margin, Y, ContentWidth, RowHeight, TRUE);
                Y += RowHeight + std::max(Gap / 2, Focus + 1);
            }
            Y += Gap;
            const int Right = Margin + ContentWidth;
            MoveWindow(State.OkButton, Right - ButtonWidth * 2 - Gap, Y, ButtonWidth, RowHeight, TRUE);
            MoveWindow(State.CancelButton, Right - ButtonWidth, Y, ButtonWidth, RowHeight, TRUE);
            Y += RowHeight + Margin;

            RECT Frame = {0, 0, ContentWidth + Margin * 2, Y};
            AdjustWindowRectExForDpi(&Frame, static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_STYLE)), FALSE,
                                     static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_EXSTYLE)), GetDpiForWindow(State.Window));
            MONITORINFO Monitor = {};
            Monitor.cbSize = sizeof(Monitor);
            GetMonitorInfoW(MonitorFromWindow(State.Window, MONITOR_DEFAULTTONEAREST), &Monitor);
            const RECT& Work = Monitor.rcWork;
            const int Width = std::min<int>(Frame.right - Frame.left, Work.right - Work.left);
            const int Height = std::min<int>(Frame.bottom - Frame.top, Work.bottom - Work.top);
            SetWindowPos(State.Window, nullptr, Work.left + ((Work.right - Work.left) - Width) / 2,
                         Work.top + ((Work.bottom - Work.top) - Height) / 2, Width, Height, SWP_NOZORDER | SWP_NOACTIVATE);
        }

        LRESULT CALLBACK ImportWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FImportState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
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
                                                .ActivityId = "Faro.Importar"},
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
                for (const HWND Combo : {State->Folder, State->Scale})
                {
                    if (Combo != nullptr)
                    {
                        AccessibilityKit::ClearAccessibleProperties(GetComboEdit(Combo));
                        AccessibilityKit::ClearAccessibleProperties(Combo);
                    }
                }
                for (const FCheck& Check : State->Checks)
                {
                    AccessibilityKit::ClearAccessibleProperties(Check.Control);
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

        HWND CreateControl(FImportState& State, const wchar_t* ClassName, DWORD Style, int Id, const FString& Text)
        {
            HWND Control = CreateWindowExW(0, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, State.Window,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }

        // Combo en el que se puede escribir. El foco lo recibe su cuadro interior: nombre y ayuda van en los dos.
        HWND CreateCombo(FImportState& State, int Id, const TArray<FString>& Items, const FString& Value, const FString& Name, const FString& Help)
        {
            HWND Combo = CreateControl(State, WC_COMBOBOXW, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL, Id, FString());
            for (const FString& Item : Items)
            {
                SendMessageW(Combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Item.ToWide().c_str()));
            }
            SetWindowTextW(Combo, Value.ToWide().c_str());
            for (const HWND Target : {Combo, GetComboEdit(Combo)})
            {
                AccessibilityKit::SetAccessibleName(Target, Name);
                AccessibilityKit::SetContextHelp(Target, Help);
            }
            return Combo;
        }

        void AddCheck(FImportState& State, bool FAssetImportSettings::*Flag, const FText& Label, const FText& Help)
        {
            HWND Control = CreateControl(State, L"Button", WS_TABSTOP | BS_AUTOCHECKBOX, FirstCheckId + static_cast<int>(State.Checks.size()),
                                         Label.ToString());
            SendMessageW(Control, BM_SETCHECK, State.Values.Settings.*Flag ? BST_CHECKED : BST_UNCHECKED, 0);
            AccessibilityKit::SetContextHelp(Control, Help.ToString());
            State.Checks.push_back({Control, Flag});
        }
    }

    bool RunImportDialog(HWND Owner, FImportDialogValues& InOutValues, HFONT Font)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = ImportWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.lpszClassName = ImportClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return false;
            }
        }

        FImportState State;
        State.Values = InOutValues;
        State.Font = Font;
        const FString Title = FARO_TEXT("Editor", "ImportarTitulo", "Importar assets").ToString();
        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        State.Window = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, ImportClassName, Title.ToWide().c_str(),
                                       WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, (OwnerRect.left + OwnerRect.right) / 2,
                                       (OwnerRect.top + OwnerRect.bottom) / 2, 100, 100, Owner, nullptr, GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return false;
        }
        State.DpiScale = static_cast<float>(GetDpiForWindow(State.Window)) / 96.0f;
        const FString Intro =
            FormatText(FARO_TEXT("Editor", "ImportarIntro", "Opciones para {}. Intro importa, Esc cancela y F1 explica la opción con el foco."), InOutValues.Subject);
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(FString::Printf("{}: {}", Title, InOutValues.Subject));
        State.Root->SetDescription(Intro);

        // Orden Z = orden de Tab.
        State.Intro = CreateControl(State, L"Static", SS_LEFT | SS_NOPREFIX, -1, Intro);
        State.FolderLabel =
            CreateControl(State, L"Static", SS_LEFT, -1, FARO_TEXT("Editor", "ImportarCarpeta", "&Carpeta de destino:").ToString());
        State.Folder = CreateCombo(State, FolderId, FindFolders(), InOutValues.Folder,
                                   FARO_TEXT("Editor", "ImportarCarpetaNombre", "Carpeta de destino").ToString(),
                                   FARO_TEXT("Editor", "ImportarCarpetaAyuda",
                                             "Elige una carpeta de la lista o escribe una nueva que empiece por /Game; si no existe, se crea.")
                                       .ToString());
        if (InOutValues.bHasMeshes)
        {
            State.ScaleLabel = CreateControl(State, L"Static", SS_LEFT, -1,
                                             FARO_TEXT("Editor", "ImportarEscala", "&Escala, en centímetros por unidad del archivo:").ToString());
            TArray<FString> Scales;
            for (const float Scale : {0.1f, 1.0f, 2.54f, 100.0f})
            {
                Scales.push_back(FormatScale(Scale));
            }
            State.Scale = CreateCombo(State, ScaleId, Scales, FormatScale(InOutValues.Settings.UnitScale),
                                      FARO_TEXT("Editor", "ImportarEscalaNombre", "Escala, en centímetros por unidad del archivo").ToString(),
                                      FARO_TEXT("Editor", "ImportarEscalaAyuda",
                                                "100 si el archivo está en metros, como todos los glTF; 1 si está en centímetros; 0,1 en "
                                                "milímetros; 2,54 en pulgadas.")
                                          .ToString());
            AddCheck(State, &FAssetImportSettings::bImportMaterials, FARO_TEXT("Editor", "ImportarMateriales", "Importar &materiales y texturas"),
                     FARO_TEXT("Editor", "ImportarMaterialesAyuda", "Crea también un asset por cada material de la malla y por cada textura que usan."));
            AddCheck(State, &FAssetImportSettings::bRecomputeNormals, FARO_TEXT("Editor", "ImportarNormales", "&Recalcular las normales"),
                     FARO_TEXT("Editor", "ImportarNormalesAyuda",
                               "Ignora las normales del archivo y las calcula de nuevo. Útil si la malla se ve con sombras extrañas."));
        }
        if (InOutValues.bHasMeshes || InOutValues.bHasTextures)
        {
            AddCheck(State, &FAssetImportSettings::bGenerateMipmaps, FARO_TEXT("Editor", "ImportarMipmaps", "&Generar mipmaps de las texturas"),
                     FARO_TEXT("Editor", "ImportarMipmapsAyuda",
                               "Versiones reducidas de cada textura, para que no parpadee de lejos. Desactívalo solo en imágenes de interfaz."));
        }
        if (InOutValues.bHasSounds)
        {
            AddCheck(State, &FAssetImportSettings::bForceMono, FARO_TEXT("Editor", "ImportarMono", "Convertir los sonidos a m&ono"),
                     FARO_TEXT("Editor", "ImportarMonoAyuda",
                               "Mezcla los canales en uno. Ahorra memoria en los sonidos que salen de un punto de la escena; no lo uses en la música."));
            AddCheck(State, &FAssetImportSettings::bStreamOgg, FARO_TEXT("Editor", "ImportarStreaming", "Música: dejar los OGG &comprimidos"),
                     FARO_TEXT("Editor", "ImportarStreamingAyuda",
                               "Se descomprimen mientras suenan y ocupan unas diez veces menos memoria. Para música y sonidos largos. "
                               "No afecta a los WAV, y con esta opción los OGG no se convierten a mono."));
        }
        State.OkButton =
            CreateControl(State, L"Button", WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, FARO_TEXT("Editor", "ImportarAceptar", "Importar").ToString());
        State.CancelButton =
            CreateControl(State, L"Button", WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL, FARO_TEXT("Editor", "ImportarCancelar", "Cancelar").ToString());
        LayoutControls(State);
        Theme::ApplyToWindowTree(State.Window);

        EnableWindow(Owner, FALSE);
        ShowWindow(State.Window, SW_SHOW);
        if (State.Scale != nullptr)
        {
            // Al cambiar de tamaño, el combo marca su texto aunque no tenga el foco: parecería tenerlo.
            SendMessageW(State.Scale, CB_SETEDITSEL, 0, MAKELPARAM(-1, 0));
        }
        SetFocus(State.Folder);
        SendMessageW(State.Folder, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));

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
                ShowFocusedHelp(State);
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
        if (State.bAccepted)
        {
            InOutValues = State.Values;
        }
        return State.bAccepted;
    }
}
