// PreferencesDialog.cpp — ver PreferencesDialog.h.
//
// Ventana modal propia (no una plantilla .rc): se crea con la fuente y la escala del editor y
// usa el mismo bucle con IsDialogMessage que la paleta y el visor de texto, con el dueño
// desactivado mientras está abierta.
#include "Dialogs/PreferencesDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "Dialogs/TextViewerDialog.h"
#include "EditorContext.h"
#include "Preferences/EditorTheme.h"
#include "SystemSettings.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t DialogClassName[] = L"FaroEditorPreferences";

        enum EControlId : int
        {
            IdVerbosity = 101,
            IdScheme,
            IdFont,
            IdSize,
            IdFocus,
            IdSounds,
            IdMotion,
            IdTraversal,
            IdMoveStep,
            IdRotateStep,
            IdScaleStep,
            IdSnapSound,
            IdOverlapSound,
            IdSpatialSound,
            IdApply = 120,
            IdReset,
            IdVolume,
        };

        // Una fila: etiqueta visible (con letra de acceso) y su control.
        struct FRow
        {
            HWND Label = nullptr;
            HWND Control = nullptr;
        };
        constexpr int RowCount = 14;

        struct FDialogState
        {
            FEditorPreferences Original;
            FEditorPreferences Current;
            const FPreferencesDialogCallbacks* Callbacks = nullptr;
            HWND Window = nullptr;
            HFONT Font = nullptr; // copia propia: la del editor se recrea al aplicar
            float DpiScale = 1.0f;
            FRow Rows[RowCount];
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
            HWND ApplyButton = nullptr;
            HWND ResetButton = nullptr;
            HWND VolumeButton = nullptr;
            std::vector<std::wstring> FontFaces; // [0] = "" (fuente del sistema)
            bool bDone = false;
            bool bAccepted = false;
            bool bApplied = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        HFONT CopyFont(HFONT Source)
        {
            LOGFONTW Font = {};
            if (Source == nullptr || GetObjectW(Source, sizeof(Font), &Font) == 0)
            {
                return nullptr;
            }
            return CreateFontIndirectW(&Font);
        }

        // Familias instaladas, sin las verticales ("@…"), ordenadas y sin repetir.
        std::vector<std::wstring> EnumerateFontFaces()
        {
            std::vector<std::wstring> Faces;
            LOGFONTW Filter = {};
            Filter.lfCharSet = DEFAULT_CHARSET;
            HDC Dc = GetDC(nullptr);
            EnumFontFamiliesExW(
                Dc, &Filter,
                [](const LOGFONTW* Font, const TEXTMETRICW*, DWORD, LPARAM Param) -> int
                {
                    auto* Out = reinterpret_cast<std::vector<std::wstring>*>(Param);
                    // Sin verticales ("@…") ni de símbolos (Wingdings…): con ellas el propio
                    // diálogo quedaría ilegible tras Aplicar, justo cuando hay que deshacerlo.
                    if (Font->lfFaceName[0] != L'@' && Font->lfCharSet != SYMBOL_CHARSET)
                    {
                        Out->emplace_back(Font->lfFaceName);
                    }
                    return 1;
                },
                reinterpret_cast<LPARAM>(&Faces), 0);
            ReleaseDC(nullptr, Dc);
            std::sort(Faces.begin(), Faces.end(),
                      [](const std::wstring& A, const std::wstring& B) { return lstrcmpiW(A.c_str(), B.c_str()) < 0; });
            Faces.erase(std::unique(Faces.begin(), Faces.end(),
                                    [](const std::wstring& A, const std::wstring& B) { return lstrcmpiW(A.c_str(), B.c_str()) == 0; }),
                        Faces.end());
            Faces.insert(Faces.begin(), std::wstring());
            return Faces;
        }

        void AddItem(HWND Combo, const FString& Text)
        {
            SendMessageW(Combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
        }

        int GetSelection(HWND Combo)
        {
            return std::max(0, static_cast<int>(SendMessageW(Combo, CB_GETCURSEL, 0, 0)));
        }

        // Pasos del viewport (06B): índice en la lista ↔ valor.
        template <size_t N>
        WPARAM StepIndex(const int32 (&Steps)[N], int32 Value)
        {
            for (size_t Index = 0; Index < N; ++Index)
            {
                if (Steps[Index] == Value)
                {
                    return Index;
                }
            }
            return 0;
        }

        template <size_t N>
        int32 StepAt(const int32 (&Steps)[N], HWND Combo)
        {
            return Steps[std::min(static_cast<size_t>(GetSelection(Combo)), N - 1)];
        }

        // Preferencias -> controles.
        void ShowValues(FDialogState& State, const FEditorPreferences& Prefs)
        {
            SendMessageW(State.Rows[0].Control, CB_SETCURSEL, static_cast<WPARAM>(Prefs.Verbosity), 0);
            SendMessageW(State.Rows[1].Control, CB_SETCURSEL, static_cast<WPARAM>(Prefs.ColorScheme), 0);
            size_t FaceIndex = 0;
            const std::wstring Face = Prefs.FontFace.ToWide();
            for (size_t Index = 1; Index < State.FontFaces.size(); ++Index)
            {
                FaceIndex = lstrcmpiW(State.FontFaces[Index].c_str(), Face.c_str()) == 0 ? Index : FaceIndex;
            }
            SendMessageW(State.Rows[2].Control, CB_SETCURSEL, FaceIndex, 0);
            SendMessageW(State.Rows[3].Control, CB_SETCURSEL,
                         static_cast<WPARAM>((Prefs.FontScalePercent - MinFontScalePercent) / FontScaleStepPercent), 0);
            SendMessageW(State.Rows[4].Control, CB_SETCURSEL, static_cast<WPARAM>(Prefs.FocusThickness - MinFocusThicknessDip), 0);
            SendMessageW(State.Rows[5].Control, BM_SETCHECK, Prefs.bUiSounds ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(State.Rows[6].Control, CB_SETCURSEL, static_cast<WPARAM>(Prefs.ReduceMotion), 0);
            SendMessageW(State.Rows[7].Control, CB_SETCURSEL, static_cast<WPARAM>(Prefs.ViewportTraversal), 0);
            SendMessageW(State.Rows[8].Control, CB_SETCURSEL, StepIndex(ViewportMoveSteps, Prefs.ViewportMoveStep), 0);
            SendMessageW(State.Rows[9].Control, CB_SETCURSEL, StepIndex(ViewportRotateSteps, Prefs.ViewportRotateStep), 0);
            SendMessageW(State.Rows[10].Control, CB_SETCURSEL, StepIndex(ViewportScaleSteps, Prefs.ViewportScaleStep), 0);
            SendMessageW(State.Rows[11].Control, BM_SETCHECK, Prefs.bViewportSnapSound ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(State.Rows[12].Control, BM_SETCHECK, Prefs.bViewportOverlapSound ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(State.Rows[13].Control, BM_SETCHECK, Prefs.bViewportSpatialSound ? BST_CHECKED : BST_UNCHECKED, 0);
        }

        // Controles -> preferencias.
        FEditorPreferences ReadValues(const FDialogState& State)
        {
            FEditorPreferences Prefs = State.Current;
            Prefs.Verbosity = static_cast<AccessibilityKit::EVerbosity>(GetSelection(State.Rows[0].Control));
            Prefs.ColorScheme = static_cast<EEditorColorScheme>(GetSelection(State.Rows[1].Control));
            const size_t FaceIndex = static_cast<size_t>(GetSelection(State.Rows[2].Control));
            Prefs.FontFace = FaceIndex < State.FontFaces.size() ? FString::FromWide(State.FontFaces[FaceIndex]) : FString();
            Prefs.FontScalePercent = MinFontScalePercent + GetSelection(State.Rows[3].Control) * FontScaleStepPercent;
            Prefs.FocusThickness = MinFocusThicknessDip + GetSelection(State.Rows[4].Control);
            Prefs.bUiSounds = SendMessageW(State.Rows[5].Control, BM_GETCHECK, 0, 0) == BST_CHECKED;
            Prefs.ReduceMotion = static_cast<EReduceMotionMode>(GetSelection(State.Rows[6].Control));
            Prefs.ViewportTraversal = static_cast<EViewportTraversalOrder>(GetSelection(State.Rows[7].Control));
            Prefs.ViewportMoveStep = StepAt(ViewportMoveSteps, State.Rows[8].Control);
            Prefs.ViewportRotateStep = StepAt(ViewportRotateSteps, State.Rows[9].Control);
            Prefs.ViewportScaleStep = StepAt(ViewportScaleSteps, State.Rows[10].Control);
            Prefs.bViewportSnapSound = SendMessageW(State.Rows[11].Control, BM_GETCHECK, 0, 0) == BST_CHECKED;
            Prefs.bViewportOverlapSound = SendMessageW(State.Rows[12].Control, BM_GETCHECK, 0, 0) == BST_CHECKED;
            Prefs.bViewportSpatialSound = SendMessageW(State.Rows[13].Control, BM_GETCHECK, 0, 0) == BST_CHECKED;
            Prefs.Sanitize();
            return Prefs;
        }

        void LayoutControls(FDialogState& State, bool bResizeWindow)
        {
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            // Columna de etiquetas tan ancha como la más larga: nada se corta al 200 %.
            int LabelWidth = 0;
            for (const FRow& Row : State.Rows)
            {
                if (Row.Label == nullptr)
                {
                    continue;
                }
                wchar_t Text[128] = {};
                GetWindowTextW(Row.Label, Text, 128);
                RECT Measure = {};
                DrawTextW(Dc, Text, -1, &Measure, DT_CALCRECT | DT_SINGLELINE);
                LabelWidth = std::max(LabelWidth, static_cast<int>(Measure.right));
            }
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);

            const int Margin = State.Px(12.0f);
            const int Gap = State.Px(8.0f);
            const int RowHeight = static_cast<int>(Metrics.tmHeight) + State.Px(12.0f);
            const int ControlWidth = std::max(State.Px(260.0f), static_cast<int>(Metrics.tmAveCharWidth) * 34);
            const int ButtonWidth = std::max(State.Px(100.0f), static_cast<int>(Metrics.tmAveCharWidth) * 13);
            const int ClientWidth = std::max(Margin * 2 + LabelWidth + Gap + ControlWidth, Margin * 2 + ButtonWidth * 5 + Gap * 4);
            const int ClientHeight = Margin * 2 + RowCount * (RowHeight + Gap) + RowHeight + Gap;

            if (bResizeWindow)
            {
                // Tamaño del cliente a los PPP del monitor, limitado al área de trabajo y centrado.
                const DWORD Style = static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_STYLE));
                const DWORD ExStyle = static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_EXSTYLE));
                RECT Frame = {0, 0, ClientWidth, ClientHeight};
                AdjustWindowRectExForDpi(&Frame, Style, FALSE, ExStyle, GetDpiForWindow(State.Window));
                MONITORINFO Monitor = {};
                Monitor.cbSize = sizeof(Monitor);
                GetMonitorInfoW(MonitorFromWindow(State.Window, MONITOR_DEFAULTTONEAREST), &Monitor);
                const RECT& Work = Monitor.rcWork;
                const int Width = std::min<int>(Frame.right - Frame.left, Work.right - Work.left);
                const int Height = std::min<int>(Frame.bottom - Frame.top, Work.bottom - Work.top);
                SetWindowPos(State.Window, nullptr, Work.left + ((Work.right - Work.left) - Width) / 2,
                             Work.top + ((Work.bottom - Work.top) - Height) / 2, Width, Height, SWP_NOZORDER | SWP_NOACTIVATE);
            }

            int Y = Margin;
            const int ControlX = Margin + LabelWidth + Gap;
            for (const FRow& Row : State.Rows)
            {
                if (Row.Label != nullptr)
                {
                    MoveWindow(Row.Label, Margin, Y, LabelWidth, RowHeight, TRUE);
                    // Altura de un cuadro combinado = cuadro + lista desplegada.
                    MoveWindow(Row.Control, ControlX, Y, ControlWidth, RowHeight + State.Px(240.0f), TRUE);
                }
                else
                {
                    // Casilla: su propio texto es la etiqueta; ocupa las dos columnas.
                    MoveWindow(Row.Control, Margin, Y, LabelWidth + Gap + ControlWidth, RowHeight, TRUE);
                }
                Y += RowHeight + Gap;
            }
            Y += Gap;
            RECT Client = {};
            GetClientRect(State.Window, &Client);
            int X = Client.right - Margin - ButtonWidth;
            // Se colocan de derecha a izquierda para que, leídos de izquierda a derecha, queden
            // Aceptar, Cancelar, Aplicar, Restablecer: el mismo orden que el de Tab.
            const HWND Order[4] = {State.ResetButton, State.ApplyButton, State.CancelButton, State.OkButton};
            for (HWND Button : Order)
            {
                MoveWindow(Button, X, Y, ButtonWidth, RowHeight, TRUE);
                X -= ButtonWidth + Gap;
            }
            MoveWindow(State.VolumeButton, Margin, Y, ButtonWidth, RowHeight, TRUE);
        }

        void ApplyFontToChildren(FDialogState& State)
        {
            EnumChildWindows(
                State.Window,
                [](HWND Child, LPARAM Font) -> BOOL
                {
                    SendMessageW(Child, WM_SETFONT, static_cast<WPARAM>(Font), TRUE);
                    return TRUE;
                },
                reinterpret_cast<LPARAM>(State.Font));
        }

        void ApplyNow(FDialogState& State)
        {
            State.Current = ReadValues(State);
            State.Callbacks->Apply(State.Current);
            State.bApplied = true;

            // La fuente del editor pudo cambiar: el diálogo toma la nueva y se recoloca.
            HFONT NewFont = CopyFont(State.Callbacks->GetFont());
            if (NewFont != nullptr)
            {
                DeleteObject(State.Font);
                State.Font = NewFont;
            }
            State.DpiScale = State.Callbacks->GetDpiScale();
            ApplyFontToChildren(State);
            LayoutControls(State, true);
            Theme::ApplyToWindowTree(State.Window);
            AccessibilityKit::Announce({.Text = FARO_TEXT("Editor", "PrefAplicadas", "Preferencias aplicadas.").ToString(),
                                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .Cue = AccessibilityKit::EAnnounceCue::Success,
                                        .ActivityId = "Faro.Preferencias"},
                                       State.Root.get());
        }

        void Close(FDialogState& State, bool bAccept)
        {
            if (bAccept)
            {
                State.Current = ReadValues(State);
                State.Callbacks->Apply(State.Current);
            }
            else if (State.bApplied)
            {
                State.Callbacks->Apply(State.Original); // Cancelar deshace lo aplicado
            }
            State.bAccepted = bAccept;
            State.bDone = true;
        }

        void ShowFocusedHelp(FDialogState& State)
        {
            HWND Focus = GetFocus();
            std::string Text(AccessibilityKit::GetContextHelp(Focus).View());
            if (!Text.empty())
            {
                Text += "\n\n";
            }
            Text += FARO_TEXT("Editor", "PrefAyudaGeneral",
                              "Tab y Mayús+Tab recorren las opciones; Alt más la letra subrayada salta a una. "
                              "Aplicar muestra el cambio sin cerrar; Aceptar (Intro) lo guarda; Cancelar (Esc) lo deshace.")
                        .ToString()
                        .View();
            ShowTextViewer(State.Window, FARO_TEXT("Editor", "PrefAyudaTitulo", "Ayuda de preferencias").ToString(), FString(std::move(Text)),
                           State.Font, State.DpiScale);
            if (Focus != nullptr && IsWindow(Focus))
            {
                SetFocus(Focus);
            }
        }

        LRESULT CALLBACK DialogWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FDialogState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            if (State == nullptr)
            {
                return DefWindowProcW(Window, Message, WParam, LParam);
            }
            if (State->Root)
            {
                intptr_t UiaResult = 0;
                if (State->Root->HandleMessage(Message, WParam, LParam, UiaResult))
                {
                    return UiaResult;
                }
            }
            switch (Message)
            {
            case WM_COMMAND:
                switch (LOWORD(WParam))
                {
                case IDOK:
                    Close(*State, true);
                    return 0;
                case IDCANCEL:
                    Close(*State, false);
                    return 0;
                case IdApply:
                    ApplyNow(*State);
                    return 0;
                case IdVolume:
                    State->Callbacks->OpenVolume(Window);
                    return 0;
                case IdReset:
                    ShowValues(*State, FEditorPreferences());
                    AccessibilityKit::Announce({.Text = FARO_TEXT("Editor", "PrefRestablecidas",
                                                                  "Valores iniciales puestos. Pulsa Aplicar o Aceptar para usarlos.")
                                                            .ToString(),
                                                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                                .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                                .ActivityId = "Faro.Preferencias"},
                                               State->Root.get());
                    return 0;
                default:
                    break;
                }
                break;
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
                Close(*State, false);
                return 0;
            case WM_DPICHANGED:
            {
                // Per-Monitor v2: rectángulo propuesto por Windows y nueva escala.
                const RECT* Suggested = reinterpret_cast<const RECT*>(LParam);
                State->DpiScale = static_cast<float>(HIWORD(WParam)) / 96.0f;
                SetWindowPos(Window, nullptr, Suggested->left, Suggested->top, Suggested->right - Suggested->left,
                             Suggested->bottom - Suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
                LayoutControls(*State, false);
                return 0;
            }
            case WM_DESTROY:
                // Todos los hijos: también la ayuda F1 de los botones (si no, quedaría en el mapa
                // HWND -> texto y otra ventana que reutilizara el HWND mostraría ayuda ajena).
                EnumChildWindows(
                    Window,
                    [](HWND Child, LPARAM) -> BOOL
                    {
                        AccessibilityKit::ClearAccessibleProperties(Child);
                        return TRUE;
                    },
                    0);
                break;
            default:
                break;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }

        HWND CreateControl(FDialogState& State, const wchar_t* Class, const FString& Text, DWORD Style, int Id)
        {
            HWND Control = CreateWindowExW(0, Class, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, State.Window,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }

        // Etiqueta + cuadro combinado. La etiqueta va justo antes en el orden Z: UIA la usa como
        // nombre del cuadro y Alt+letra de la etiqueta lleva el foco al cuadro.
        FRow CreateComboRow(FDialogState& State, const FText& Label, int Id, const FText& Help)
        {
            FRow Row;
            Row.Label = CreateControl(State, L"STATIC", Label.ToString(), SS_LEFT | SS_CENTERIMAGE, -1);
            Row.Control = CreateControl(State, WC_COMBOBOXW, FString(), WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, Id);
            // Ayuda solo para F1: como descripción UIA, NVDA la leería entera en cada Tab.
            AccessibilityKit::SetContextHelp(Row.Control, Help.ToString());
            return Row;
        }
    }

    bool RunPreferencesDialog(HWND Owner, FEditorPreferences& InOutPreferences, const FPreferencesDialogCallbacks& Callbacks)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = DialogWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.hbrBackground = nullptr; // lo pinta WM_ERASEBKGND con el color del tema
            Class.lpszClassName = DialogClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return false;
            }
        }

        FDialogState State;
        State.Original = InOutPreferences;
        State.Current = InOutPreferences;
        State.Callbacks = &Callbacks;
        State.Font = CopyFont(Callbacks.GetFont());
        State.DpiScale = Callbacks.GetDpiScale();

        const FString Title = FARO_TEXT("Editor", "PrefTitulo", "Preferencias de accesibilidad").ToString();
        const DWORD Style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        const DWORD ExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
        // Se crea sobre el centro del editor: así nace en su monitor y GetDpiForWindow da los
        // PPP de ese monitor (en (0,0) serían los del primario). LayoutControls lo centra después.
        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        State.Window = CreateWindowExW(ExStyle, DialogClassName, Title.ToWide().c_str(), Style, (OwnerRect.left + OwnerRect.right) / 2,
                                       (OwnerRect.top + OwnerRect.bottom) / 2, 100, 100, Owner, nullptr, GetModuleHandleW(nullptr),
                                       &State);
        if (State.Window == nullptr)
        {
            DeleteObject(State.Font);
            return false;
        }
        State.DpiScale = static_cast<float>(GetDpiForWindow(State.Window)) / 96.0f;
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(Title);

        // --- Filas -------------------------------------------------------------------------
        State.Rows[0] = CreateComboRow(State, FARO_TEXT("Editor", "PrefVerbosidad", "&Verbosidad de los anuncios:"), IdVerbosity,
                                       FARO_TEXT("Editor", "PrefVerbosidadAyuda",
                                                 "Mínima: solo errores y respuestas a lo que pides. Normal: además, confirmaciones. "
                                                 "Detallada: además, explicaciones y consejos. Todo queda en el historial (Ctrl+Mayús+H)."));
        AddItem(State.Rows[0].Control, FARO_TEXT("Editor", "PrefVerbMinima", "Mínima").ToString());
        AddItem(State.Rows[0].Control, FARO_TEXT("Editor", "PrefVerbNormal", "Normal").ToString());
        AddItem(State.Rows[0].Control, FARO_TEXT("Editor", "PrefVerbDetallada", "Detallada").ToString());

        const bool bHighContrast = FSystemSettings::Get().IsHighContrast();
        FText SchemeHelp = FARO_TEXT("Editor", "PrefEsquemaAyuda",
                                     "Colores de los paneles, listas y diálogos del editor. Del sistema usa los de Windows. "
                                     "Menús, botones y pestañas siguen siempre a Windows.");
        if (bHighContrast)
        {
            SchemeHelp = FARO_TEXT("Editor", "PrefEsquemaAyudaHC",
                                   "Alto contraste de Windows activo: el editor usa sus colores y este valor se aplicará "
                                   "cuando lo desactives.");
        }
        State.Rows[1] = CreateComboRow(State, FARO_TEXT("Editor", "PrefEsquema", "&Esquema de colores:"), IdScheme, SchemeHelp);
        if (bHighContrast)
        {
            // Esto sí se dice al llegar al cuadro: explica por qué cambiarlo no tiene efecto ahora.
            AccessibilityKit::SetAccessibleHelpText(State.Rows[1].Control, SchemeHelp.ToString());
        }
        AddItem(State.Rows[1].Control, FARO_TEXT("Editor", "PrefEsquemaSistema", "Del sistema").ToString());
        AddItem(State.Rows[1].Control, FARO_TEXT("Editor", "PrefEsquemaClaro", "Claro").ToString());
        AddItem(State.Rows[1].Control, FARO_TEXT("Editor", "PrefEsquemaOscuro", "Oscuro").ToString());

        State.Rows[2] = CreateComboRow(State, FARO_TEXT("Editor", "PrefFuente", "&Fuente del editor:"), IdFont,
                                       FARO_TEXT("Editor", "PrefFuenteAyuda",
                                                 "Familia de letra del editor. Escribe las primeras letras para saltar a una. "
                                                 "Fuente del sistema usa la de los mensajes de Windows."));
        State.FontFaces = EnumerateFontFaces();
        AddItem(State.Rows[2].Control, FARO_TEXT("Editor", "PrefFuenteSistema", "Fuente del sistema").ToString());
        for (size_t Index = 1; Index < State.FontFaces.size(); ++Index)
        {
            SendMessageW(State.Rows[2].Control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(State.FontFaces[Index].c_str()));
        }

        State.Rows[3] = CreateComboRow(State, FARO_TEXT("Editor", "PrefTamano", "&Tamaño del texto:"), IdSize,
                                       FARO_TEXT("Editor", "PrefTamanoAyuda",
                                                 "Tamaño de la letra sobre el de Windows, que ya incluye su ajuste Tamaño del texto."));
        for (int32 Percent = MinFontScalePercent; Percent <= MaxFontScalePercent; Percent += FontScaleStepPercent)
        {
            AddItem(State.Rows[3].Control, FString::Printf("{} %", Percent));
        }

        State.Rows[4] = CreateComboRow(State, FARO_TEXT("Editor", "PrefFoco", "&Grosor del marco de foco:"), IdFocus,
                                       FARO_TEXT("Editor", "PrefFocoAyuda",
                                                 "Grosor del marco que rodea el panel activo y el control con el foco, a escala 100 %."));
        for (int32 Thickness = MinFocusThicknessDip; Thickness <= MaxFocusThicknessDip; ++Thickness)
        {
            AddItem(State.Rows[4].Control, FormatText(FARO_TEXT("Editor", "PrefFocoValor", "{} píxeles"), Thickness));
        }

        State.Rows[5].Control = CreateControl(State, L"BUTTON",
                                              FARO_TEXT("Editor", "PrefSonidos", "&Sonidos de interfaz").ToString(),
                                              WS_TABSTOP | BS_AUTOCHECKBOX, IdSounds);
        AccessibilityKit::SetContextHelp(State.Rows[5].Control,
                                                FARO_TEXT("Editor", "PrefSonidosAyuda",
                                                          "Señales con los sonidos de Windows para errores, avisos y acciones completadas, "
                                                          "también sin lector de pantalla.")
                                                    .ToString());

        State.Rows[6] = CreateComboRow(State, FARO_TEXT("Editor", "PrefAnimaciones", "&Reducir animaciones:"), IdMotion,
                                       FARO_TEXT("Editor", "PrefAnimacionesAyuda",
                                                 "Seguir a Windows usa su ajuste Efectos de animación. Afecta a las transiciones "
                                                 "del editor y del viewport."));
        AddItem(State.Rows[6].Control, FARO_TEXT("Editor", "PrefAnimSistema", "Seguir a Windows").ToString());
        AddItem(State.Rows[6].Control, FARO_TEXT("Editor", "PrefAnimSiempre", "Reducir siempre").ToString());
        AddItem(State.Rows[6].Control, FARO_TEXT("Editor", "PrefAnimNunca", "No reducir").ToString());

        // Edición del viewport con teclado (06B).
        State.Rows[7] = CreateComboRow(State, FARO_TEXT("Editor", "PrefOrdenTab", "&Orden de Tab en el viewport:"), IdTraversal,
                                       FARO_TEXT("Editor", "PrefOrdenTabAyuda",
                                                 "Con el foco en la vista 3D, Tab y Mayús+Tab recorren los actores: del más cercano "
                                                 "a la cámara al más lejano, o por nombre."));
        AddItem(State.Rows[7].Control, FARO_TEXT("Editor", "PrefOrdenDistancia", "Por distancia a la cámara").ToString());
        AddItem(State.Rows[7].Control, FARO_TEXT("Editor", "PrefOrdenNombre", "Por nombre").ToString());
        State.Rows[8] = CreateComboRow(State, FARO_TEXT("Editor", "PrefPasoMover", "Paso al &mover con flechas:"), IdMoveStep,
                                       FARO_TEXT("Editor", "PrefPasoMoverAyuda",
                                                 "Distancia que mueve cada flecha o Re Pág/Av Pág con el gizmo de mover. Con Ctrl, "
                                                 "la décima parte."));
        for (const int32 Step : ViewportMoveSteps)
        {
            AddItem(State.Rows[8].Control, FormatText(FARO_TEXT("Editor", "PrefPasoCm", "{} centímetros"), Step));
        }
        State.Rows[9] = CreateComboRow(State, FARO_TEXT("Editor", "PrefPasoRotar", "Paso al g&irar:"), IdRotateStep,
                                       FARO_TEXT("Editor", "PrefPasoRotarAyuda",
                                                 "Ángulo que gira cada pulsación con el gizmo de rotar. Con Ctrl, la décima parte."));
        for (const int32 Step : ViewportRotateSteps)
        {
            AddItem(State.Rows[9].Control, FormatText(FARO_TEXT("Editor", "PrefPasoGrados", "{} grados"), Step));
        }
        State.Rows[10] = CreateComboRow(State, FARO_TEXT("Editor", "PrefPasoEscalar", "Paso al es&calar:"), IdScaleStep,
                                        FARO_TEXT("Editor", "PrefPasoEscalarAyuda",
                                                  "Cuánto cambia la escala de un eje en cada pulsación con el gizmo de escalar. Con "
                                                  "Ctrl, la décima parte."));
        for (const int32 Step : ViewportScaleSteps)
        {
            AddItem(State.Rows[10].Control, FormatText(FARO_TEXT("Editor", "PrefPasoPorcentaje", "{} %"), Step));
        }

        // Sonidos del viewport (06C): casillas, como Sonidos de interfaz, que es su interruptor general.
        const struct
        {
            int Row;
            int Id;
            FText Label;
            FText Help;
        } SoundRows[] = {
            {11, IdSnapSound, FARO_TEXT("Editor", "PrefSonidoRejilla", "Tono al saltar de re&jilla en el viewport"),
             FARO_TEXT("Editor", "PrefSonidoRejillaAyuda",
                       "Un tono corto cada vez que el gizmo salta al siguiente paso de la rejilla. Necesita Sonidos de interfaz.")},
            {12, IdOverlapSound, FARO_TEXT("Editor", "PrefSonidoSolape", "Aviso sonoro de so&lape entre actores"),
             FARO_TEXT("Editor", "PrefSonidoSolapeAyuda",
                       "Un tono grave cuando el actor movido se mete dentro de otro; el solape también se anuncia con texto. "
                       "Necesita Sonidos de interfaz.")},
            {13, IdSpatialSound, FARO_TEXT("Editor", "PrefSonidoEspacial", "So&nido espacial de la selección"),
             FARO_TEXT("Editor", "PrefSonidoEspacialAyuda",
                       "Al cambiar la selección suena un tono a la izquierda o a la derecha según dónde esté el actor, más agudo "
                       "si está por encima de la cámara y más suave si está detrás o lejos. Necesita Sonidos de interfaz.")},
        };
        for (const auto& Entry : SoundRows)
        {
            State.Rows[Entry.Row].Control =
                CreateControl(State, L"BUTTON", Entry.Label.ToString(), WS_TABSTOP | BS_AUTOCHECKBOX, Entry.Id);
            AccessibilityKit::SetContextHelp(State.Rows[Entry.Row].Control, Entry.Help.ToString());
        }

        State.VolumeButton = CreateControl(State, L"BUTTON", FARO_TEXT("Editor", "PrefVolumen", "Vol&umen...").ToString(),
                                           WS_TABSTOP | BS_PUSHBUTTON, IdVolume);
        AccessibilityKit::SetContextHelp(State.VolumeButton,
                                         FARO_TEXT("Editor", "PrefVolumenAyuda",
                                                   "Volumen de la música, los efectos, la voz, la interfaz y los avisos de accesibilidad. Se guarda "
                                                   "aparte y vale también para el juego.")
                                             .ToString());

        // --- Botones (orden de Tab: Aceptar, Cancelar, Aplicar, Restablecer) ------------------
        State.OkButton = CreateControl(State, L"BUTTON", FARO_TEXT("Editor", "PrefAceptar", "Aceptar").ToString(),
                                       WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK);
        State.CancelButton = CreateControl(State, L"BUTTON", FARO_TEXT("Editor", "PrefCancelar", "Cancelar").ToString(),
                                           WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);
        State.ApplyButton = CreateControl(State, L"BUTTON", FARO_TEXT("Editor", "PrefAplicar", "A&plicar").ToString(),
                                          WS_TABSTOP | BS_PUSHBUTTON, IdApply);
        State.ResetButton = CreateControl(State, L"BUTTON", FARO_TEXT("Editor", "PrefRestablecer", "Resta&blecer").ToString(),
                                          WS_TABSTOP | BS_PUSHBUTTON, IdReset);
        AccessibilityKit::SetContextHelp(State.ApplyButton,
                                         FARO_TEXT("Editor", "PrefAplicarAyuda", "Aplica los cambios sin cerrar, para probarlos.").ToString());
        AccessibilityKit::SetContextHelp(State.ResetButton,
                                         FARO_TEXT("Editor", "PrefRestablecerAyuda",
                                                   "Pone los valores iniciales del editor; se usan al pulsar Aplicar o Aceptar.")
                                             .ToString());

        ShowValues(State, State.Current);
        LayoutControls(State, true);
        Theme::ApplyToWindowTree(State.Window);

        EnableWindow(Owner, FALSE);
        ShowWindow(State.Window, SW_SHOW);
        SetFocus(State.Rows[0].Control);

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
            // F1: ayuda del control con el foco (como en la ventana principal).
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
        }
        EnableWindow(Owner, TRUE);
        DestroyWindow(State.Window);
        DeleteObject(State.Font);
        if (bQuit)
        {
            PostQuitMessage(static_cast<int>(Message.wParam));
        }
        InOutPreferences = State.bAccepted ? State.Current : State.Original;
        return State.bAccepted;
    }
}
