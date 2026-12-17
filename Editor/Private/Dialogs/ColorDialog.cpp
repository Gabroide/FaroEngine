// ColorDialog.cpp — ver ColorDialog.h. Ventana modal propia, con el mismo bucle que los demás
// diálogos del editor (IsDialogMessage, dueño desactivado, Esc y Cancelar salen siempre).
#include "Dialogs/ColorDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleWindowRoot.h"
#include "Details/ColorText.h"
#include "Details/DetailsModel.h"
#include "EditorContext.h"
#include "Preferences/EditorTheme.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t ColorClassName[] = L"FaroEditorColor";
        constexpr UINT_PTR AnnounceTimer = 1;
        constexpr UINT AnnounceDelayMs = 450; // como en la paleta: no pisar el eco de escritura

        // Orden de filas = orden de Tab.
        enum ERow : int
        {
            RowNamed,
            RowHue,
            RowSaturation,
            RowValue,
            RowRed,
            RowGreen,
            RowBlue,
            RowAlpha,
            RowHex,
            RowCount,
        };
        constexpr int FirstControlId = 201;

        constexpr bool IsSlider(int Row) { return Row >= RowHue && Row <= RowValue; }
        constexpr bool IsNumber(int Row) { return Row >= RowRed && Row <= RowAlpha; }

        struct FRowControls
        {
            HWND Label = nullptr;
            HWND Control = nullptr;
            HWND Value = nullptr; // texto del deslizador: "30 grados"
            FText Name;
        };

        struct FColorState
        {
            FLinearColor Color;
            FHsvColor Hsv; // aparte: con saturación 0 el color no recuerda su tono
            bool bTouched = false;
            bool bUpdating = false; // los cambios que escribe el propio diálogo no son del usuario
            HFONT Font = nullptr;
            float DpiScale = 1.0f;
            HWND Window = nullptr;
            HWND Intro = nullptr;
            FRowControls Rows[RowCount];
            HWND Description = nullptr;
            RECT Swatch = {};
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
            bool bDone = false;
            bool bAccepted = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        FString GetText(HWND Edit)
        {
            const int Length = GetWindowTextLengthW(Edit);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(Edit, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text);
        }

        void SetText(HWND Control, const FString& Text) { SetWindowTextW(Control, Text.ToWide().c_str()); }

        FString DescribeCurrent(const FColorState& State)
        {
            return FString::Printf("{}, {}", DescribeColor(State.Color), FormatHexColor(State.Color));
        }

        void Announce(FColorState& State, const FString& Text, AccessibilityKit::EAnnounceCue Cue)
        {
            AccessibilityKit::Announce({.Text = Text,
                                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .Cue = Cue,
                                        .ActivityId = "Faro.Color",
                                        .bRecord = false},
                                       State.Root.get());
        }

        // Escribe el color actual en todos los controles menos el que lo ha cambiado: reescribir
        // un cuadro mientras se teclea en él movería el cursor.
        void ShowColor(FColorState& State, int SourceRow)
        {
            State.bUpdating = true;
            const FColor Srgb = State.Color.ToFColor(true);
            const auto& NamedColors = GetNamedColors();
            if (SourceRow != RowNamed)
            {
                // La última opción es "Personalizado".
                size_t Match = NamedColors.size();
                for (size_t Index = 0; Index < NamedColors.size(); ++Index)
                {
                    const FColor& Named = NamedColors[Index].Color;
                    if (Named.R == Srgb.R && Named.G == Srgb.G && Named.B == Srgb.B)
                    {
                        Match = Index;
                    }
                }
                SendMessageW(State.Rows[RowNamed].Control, CB_SETCURSEL, Match, 0);
            }
            const float SliderValues[3] = {State.Hsv.Hue, State.Hsv.Saturation * 100.0f, State.Hsv.Value * 100.0f};
            for (int Row = RowHue; Row <= RowValue; ++Row)
            {
                const int Position = static_cast<int>(std::lround(SliderValues[Row - RowHue]));
                if (Row != SourceRow)
                {
                    SendMessageW(State.Rows[Row].Control, TBM_SETPOS, TRUE, Position);
                }
                SetText(State.Rows[Row].Value, Row == RowHue ? FormatText(FARO_TEXT("Editor", "ColorGrados", "{} grados"), Position)
                                                             : FormatText(FARO_TEXT("Editor", "ColorPorCiento", "{} por ciento"), Position));
            }
            const int Channels[4] = {Srgb.R, Srgb.G, Srgb.B, static_cast<int>(std::lround(State.Color.A * 100.0f))};
            for (int Row = RowRed; Row <= RowAlpha; ++Row)
            {
                if (Row != SourceRow)
                {
                    SetText(State.Rows[Row].Control, FString::Printf("{}", Channels[Row - RowRed]));
                }
            }
            if (SourceRow != RowHex)
            {
                SetText(State.Rows[RowHex].Control, FormatHexColor(State.Color));
            }
            SetText(State.Description, DescribeCurrent(State));
            InvalidateRect(State.Window, &State.Swatch, FALSE);
            State.bUpdating = false;
        }

        // Lee un canal: 0–255, u opacidad 0–100. false si no es un entero en ese rango.
        bool ReadNumber(const FColorState& State, int Row, int& OutValue)
        {
            double Value = 0.0;
            const double Max = Row == RowAlpha ? 100.0 : 255.0;
            if (!TryParsePropertyNumber(GetText(State.Rows[Row].Control), FText(), Value) || Value < 0.0 || Value > Max)
            {
                return false;
            }
            OutValue = static_cast<int>(std::lround(Value));
            return true;
        }

        void OnRowChanged(FColorState& State, int Row)
        {
            if (State.bUpdating)
            {
                return;
            }
            FLinearColor NewColor = State.Color;
            if (Row == RowNamed)
            {
                const LRESULT Selected = SendMessageW(State.Rows[Row].Control, CB_GETCURSEL, 0, 0);
                if (Selected < 0 || static_cast<size_t>(Selected) >= GetNamedColors().size())
                {
                    return; // "Personalizado" deja el color como está
                }
                NewColor = GetNamedColors()[static_cast<size_t>(Selected)].Color.ToLinear();
                NewColor.A = State.Color.A;
            }
            else if (IsSlider(Row))
            {
                const auto Position = static_cast<float>(SendMessageW(State.Rows[Row].Control, TBM_GETPOS, 0, 0));
                (Row == RowHue ? State.Hsv.Hue : Row == RowSaturation ? State.Hsv.Saturation : State.Hsv.Value) =
                    Row == RowHue ? Position : Position / 100.0f;
                NewColor = HsvToLinear(State.Hsv, State.Color.A);
            }
            else if (IsNumber(Row))
            {
                int Value = 0;
                if (!ReadNumber(State, Row, Value))
                {
                    return; // a medio escribir; Aceptar lo comprueba
                }
                if (Row == RowAlpha)
                {
                    NewColor.A = static_cast<float>(Value) / 100.0f;
                }
                else
                {
                    FColor Srgb = State.Color.ToFColor(true);
                    (Row == RowRed ? Srgb.R : Row == RowGreen ? Srgb.G : Srgb.B) = static_cast<uint8>(Value);
                    NewColor = Srgb.ToLinear();
                    NewColor.A = State.Color.A;
                }
            }
            else if (!TryParseHexColor(GetText(State.Rows[RowHex].Control), NewColor))
            {
                return;
            }
            State.Color = NewColor;
            State.bTouched = true;
            if (!IsSlider(Row) && Row != RowAlpha)
            {
                const FHsvColor Hsv = LinearToHsv(NewColor);
                // Un gris no tiene tono: se conserva el que había para no perderlo.
                State.Hsv = {Hsv.Saturation > 0.0f ? Hsv.Hue : State.Hsv.Hue, Hsv.Saturation, Hsv.Value};
            }
            ShowColor(State, Row);
            SetTimer(State.Window, AnnounceTimer, AnnounceDelayMs, nullptr);
        }

        void Accept(FColorState& State)
        {
            for (int Row = RowRed; Row <= RowHex; ++Row)
            {
                int Value = 0;
                FLinearColor Parsed;
                const bool bValid = Row == RowHex ? TryParseHexColor(GetText(State.Rows[Row].Control), Parsed) : ReadNumber(State, Row, Value);
                if (bValid)
                {
                    continue;
                }
                const FString Name = State.Rows[Row].Name.ToString();
                KillTimer(State.Window, AnnounceTimer);
                SetFocus(State.Rows[Row].Control);
                SendMessageW(State.Rows[Row].Control, EM_SETSEL, 0, -1);
                Announce(State,
                         Row == RowHex ? FormatText(FARO_TEXT("Editor", "ColorHexMal", "{} no es válido. Escribe seis cifras, por ejemplo #FF8000."), Name)
                                       : FormatText(FARO_TEXT("Editor", "ColorNumeroMal", "{} tiene que ser un número de 0 a {}."), Name,
                                                    Row == RowAlpha ? 100 : 255),
                         AccessibilityKit::EAnnounceCue::Error);
                return;
            }
            State.bAccepted = true;
            State.bDone = true;
        }

        void LayoutControls(FColorState& State, bool bResizeWindow)
        {
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            int LabelWidth = 0;
            for (const FRowControls& Row : State.Rows)
            {
                wchar_t Text[160] = {};
                GetWindowTextW(Row.Label, Text, 160);
                RECT Measure = {};
                DrawTextW(Dc, Text, -1, &Measure, DT_CALCRECT | DT_SINGLELINE);
                LabelWidth = std::max(LabelWidth, static_cast<int>(Measure.right));
            }
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);

            const int Margin = State.Px(12.0f);
            const int Gap = State.Px(8.0f);
            const int Char = static_cast<int>(Metrics.tmAveCharWidth);
            const int RowHeight = static_cast<int>(Metrics.tmHeight) + State.Px(10.0f);
            const int ControlWidth = std::max(State.Px(200.0f), Char * 24);
            const int ValueWidth = Char * 18;
            const int ButtonWidth = std::max(State.Px(100.0f), Char * 13);
            const int ContentWidth = LabelWidth + Gap + ControlWidth + Gap + ValueWidth;
            const int IntroHeight = RowHeight * 2;
            const int ClientHeight = Margin * 2 + IntroHeight + Gap + (RowCount + 2) * (RowHeight + Gap);
            if (bResizeWindow)
            {
                const DWORD Style = static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_STYLE));
                const DWORD ExStyle = static_cast<DWORD>(GetWindowLongPtrW(State.Window, GWL_EXSTYLE));
                RECT Frame = {0, 0, Margin * 2 + ContentWidth, ClientHeight};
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
            MoveWindow(State.Intro, Margin, Y, ContentWidth, IntroHeight, TRUE);
            Y += IntroHeight + Gap;
            const int ControlX = Margin + LabelWidth + Gap;
            for (int Row = 0; Row < RowCount; ++Row)
            {
                const FRowControls& Controls = State.Rows[Row];
                MoveWindow(Controls.Label, Margin, Y, LabelWidth, RowHeight, TRUE);
                // El alto de un cuadro combinado incluye su lista desplegada.
                MoveWindow(Controls.Control, ControlX, Y, ControlWidth, Row == RowNamed ? RowHeight * 10 : RowHeight, TRUE);
                if (Controls.Value != nullptr)
                {
                    MoveWindow(Controls.Value, ControlX + ControlWidth + Gap, Y, ValueWidth, RowHeight, TRUE);
                }
                Y += RowHeight + Gap;
            }
            State.Swatch = {Margin, Y, Margin + LabelWidth, Y + RowHeight};
            MoveWindow(State.Description, ControlX, Y, ControlWidth + Gap + ValueWidth, RowHeight, TRUE);
            Y += RowHeight + Gap;
            const int Right = Margin + ContentWidth;
            MoveWindow(State.CancelButton, Right - ButtonWidth, Y, ButtonWidth, RowHeight, TRUE);
            MoveWindow(State.OkButton, Right - ButtonWidth * 2 - Gap, Y, ButtonWidth, RowHeight, TRUE);
        }

        LRESULT CALLBACK ColorWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FColorState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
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
            {
                const int Id = LOWORD(WParam);
                const int Code = HIWORD(WParam);
                const int Row = Id - FirstControlId;
                if (Id == IDOK)
                {
                    Accept(*State);
                }
                else if (Id == IDCANCEL)
                {
                    State->bDone = true;
                }
                else if ((Row == RowNamed && Code == CBN_SELCHANGE) || (Row >= RowRed && Row < RowCount && Code == EN_CHANGE))
                {
                    OnRowChanged(*State, Row);
                }
                return 0;
            }
            case WM_HSCROLL:
                for (int Row = RowHue; Row <= RowValue; ++Row)
                {
                    if (State->Rows[Row].Control == reinterpret_cast<HWND>(LParam))
                    {
                        OnRowChanged(*State, Row);
                    }
                }
                return 0;
            case WM_TIMER:
                if (WParam == AnnounceTimer)
                {
                    KillTimer(Window, AnnounceTimer);
                    Announce(*State, DescribeCurrent(*State), AccessibilityKit::EAnnounceCue::None);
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
            case WM_PAINT:
            {
                PAINTSTRUCT Paint;
                HDC Dc = BeginPaint(Window, &Paint);
                const FColor Srgb = State->Color.ToFColor(true);
                HBRUSH Brush = CreateSolidBrush(RGB(Srgb.R, Srgb.G, Srgb.B));
                FillRect(Dc, &State->Swatch, Brush);
                DeleteObject(Brush);
                // Borde: un color igual al fondo seguiría viéndose como un recuadro.
                FrameRect(Dc, &State->Swatch, Theme::GetBrush(EThemeColor::FaceText));
                EndPaint(Window, &Paint);
                return 0;
            }
            case WM_CLOSE:
                State->bDone = true;
                return 0;
            case WM_DESTROY:
                KillTimer(Window, AnnounceTimer);
                for (const FRowControls& Row : State->Rows)
                {
                    AccessibilityKit::ClearAccessibleProperties(Row.Control);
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

        HWND CreateControl(FColorState& State, const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text)
        {
            HWND Control = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, State.Window,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }
    }

    bool RunColorDialog(HWND Owner, const FString& Subject, FLinearColor& InOutColor, HFONT Font, float DpiScale)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = ColorWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.lpszClassName = ColorClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return false;
            }
        }

        FColorState State;
        State.Color = InOutColor;
        State.Hsv = LinearToHsv(InOutColor);
        State.Font = Font;
        State.DpiScale = DpiScale;

        const FString Title = FARO_TEXT("Editor", "ColorTitulo", "Elegir color").ToString();
        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        State.Window = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, ColorClassName, Title.ToWide().c_str(),
                                       WS_POPUP | WS_CAPTION | WS_SYSMENU, (OwnerRect.left + OwnerRect.right) / 2,
                                       (OwnerRect.top + OwnerRect.bottom) / 2, 100, 100, Owner, nullptr, GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return false;
        }
        State.DpiScale = static_cast<float>(GetDpiForWindow(State.Window)) / 96.0f;
        const FString Intro = FormatText(
            FARO_TEXT("Editor", "ColorIntro", "{}. Cambia cualquiera de los campos y los demás se ajustan. Intro acepta y Esc cancela."), Subject);
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(FString::Printf("{}: {}", Title, Subject));
        State.Root->SetDescription(Intro);
        State.Intro = CreateControl(State, L"Static", SS_LEFT | SS_NOPREFIX, 0, -1, Intro);

        struct FRowInfo
        {
            FText Label; // con letra de acceso
            FText Name;  // nombre accesible, con el rango
        };
        const FRowInfo Infos[RowCount] = {
            {FARO_TEXT("Editor", "ColorNombrado", "Color con &nombre:"), FARO_TEXT("Editor", "ColorNombradoNombre", "Color con nombre")},
            {FARO_TEXT("Editor", "ColorTono", "&Tono:"), FARO_TEXT("Editor", "ColorTonoNombre", "Tono, en grados")},
            {FARO_TEXT("Editor", "ColorSaturacion", "&Saturación:"), FARO_TEXT("Editor", "ColorSaturacionNombre", "Saturación, por ciento")},
            {FARO_TEXT("Editor", "ColorBrillo", "&Brillo:"), FARO_TEXT("Editor", "ColorBrilloNombre", "Brillo, por ciento")},
            {FARO_TEXT("Editor", "ColorRojo", "&Rojo (0 a 255):"), FARO_TEXT("Editor", "ColorRojoNombre", "Rojo, de 0 a 255")},
            {FARO_TEXT("Editor", "ColorVerde", "&Verde (0 a 255):"), FARO_TEXT("Editor", "ColorVerdeNombre", "Verde, de 0 a 255")},
            {FARO_TEXT("Editor", "ColorAzul", "A&zul (0 a 255):"), FARO_TEXT("Editor", "ColorAzulNombre", "Azul, de 0 a 255")},
            {FARO_TEXT("Editor", "ColorOpacidad", "&Opacidad (0 a 100):"), FARO_TEXT("Editor", "ColorOpacidadNombre", "Opacidad, de 0 a 100")},
            {FARO_TEXT("Editor", "ColorHex", "&Hexadecimal:"), FARO_TEXT("Editor", "ColorHexNombre", "Hexadecimal")},
        };
        for (int Row = 0; Row < RowCount; ++Row)
        {
            FRowControls& Controls = State.Rows[Row];
            Controls.Name = Infos[Row].Name;
            Controls.Label = CreateControl(State, L"Static", SS_LEFT | SS_CENTERIMAGE, 0, -1, Infos[Row].Label.ToString());
            if (Row == RowNamed)
            {
                Controls.Control = CreateControl(State, L"ComboBox", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, FirstControlId + Row, FString());
                for (const FNamedColor& Named : GetNamedColors())
                {
                    SendMessageW(Controls.Control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Named.Name.ToString().ToWide().c_str()));
                }
                const std::wstring Custom = FARO_TEXT("Editor", "ColorPersonalizado", "personalizado").ToString().ToWide();
                SendMessageW(Controls.Control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Custom.c_str()));
            }
            else if (IsSlider(Row))
            {
                Controls.Control = CreateControl(State, TRACKBAR_CLASSW, WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, 0, FirstControlId + Row, FString());
                SendMessageW(Controls.Control, TBM_SETRANGE, FALSE, MAKELPARAM(0, Row == RowHue ? 359 : 100));
                SendMessageW(Controls.Control, TBM_SETPAGESIZE, 0, 10);
                Controls.Value = CreateControl(State, L"Static", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, -1, FString());
            }
            else
            {
                Controls.Control = CreateControl(State, L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, FirstControlId + Row, FString());
            }
            AccessibilityKit::SetAccessibleName(Controls.Control, Controls.Name.ToString());
        }
        State.Description = CreateControl(State, L"Static", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, -1, FString());
        State.OkButton = CreateControl(State, L"Button", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK,
                                       FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar").ToString());
        State.CancelButton = CreateControl(State, L"Button", WS_TABSTOP | BS_PUSHBUTTON, 0, IDCANCEL,
                                           FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar").ToString());
        LayoutControls(State, true);
        ShowColor(State, RowCount);
        Theme::ApplyToWindowTree(State.Window);

        EnableWindow(Owner, FALSE);
        ShowWindow(State.Window, SW_SHOW);
        SetFocus(State.Rows[RowNamed].Control);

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
            return false;
        }
        // Sin tocar nada, el color original queda intacto: puede tener más precisión (o más brillo)
        // de la que cabe en ocho bits por canal.
        if (State.bAccepted && State.bTouched)
        {
            InOutColor = State.Color;
        }
        return State.bAccepted;
    }
}
