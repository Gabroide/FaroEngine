// TransformDialog.cpp — ver TransformDialog.h. Ventana modal propia, con el mismo bucle que
// las preferencias y la paleta (IsDialogMessage, dueño desactivado, Esc y Cancelar salen siempre).
#include "Dialogs/TransformDialog.h"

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
        constexpr wchar_t TransformClassName[] = L"FaroEditorTransform";
        constexpr int FieldCount = 9;
        constexpr int FirstEditId = 201;

        enum class EUnit : uint8
        {
            Centimeters,
            Degrees,
            Times,
        };

        struct FFieldInfo
        {
            FText Label;      // visible, con letra de acceso
            FText Name;       // nombre accesible sin "&"
            EUnit Unit;
        };

        struct FField
        {
            HWND Label = nullptr;
            HWND Edit = nullptr;
            HWND Unit = nullptr;
        };

        struct FTransformState
        {
            FTransformDialogValues Values;
            HFONT Font = nullptr;
            float DpiScale = 1.0f;
            HWND Window = nullptr;
            HWND Intro = nullptr;
            FField Fields[FieldCount];
            FText FieldNames[FieldCount];
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
            bool bDone = false;
            bool bAccepted = false;
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> Root;

            [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
        };

        FText UnitText(EUnit Unit)
        {
            switch (Unit)
            {
            case EUnit::Centimeters:
                return FARO_TEXT("Editor", "UnidadCentimetros", "centímetros");
            case EUnit::Degrees:
                return FARO_TEXT("Editor", "UnidadGrados", "grados");
            case EUnit::Times:
            default:
                return FARO_TEXT("Editor", "UnidadVeces", "veces");
            }
        }

        float* ValueSlot(FTransformDialogValues& Values, int Index)
        {
            float* Slots[FieldCount] = {&Values.Location.X, &Values.Location.Y, &Values.Location.Z,
                                        &Values.Rotation.Pitch, &Values.Rotation.Yaw, &Values.Rotation.Roll,
                                        &Values.Scale.X, &Values.Scale.Y, &Values.Scale.Z};
            return Slots[Index];
        }

        FString GetText(HWND Edit)
        {
            const int Length = GetWindowTextLengthW(Edit);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(Edit, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text);
        }

        void Complain(FTransformState& State, int Index, const FString& Text)
        {
            AccessibilityKit::Announce({.Text = Text,
                                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .Cue = AccessibilityKit::EAnnounceCue::Error,
                                        .ActivityId = "Faro.Transformacion"},
                                       State.Root.get());
            SetFocus(State.Fields[Index].Edit);
            SendMessageW(State.Fields[Index].Edit, EM_SETSEL, 0, -1);
        }

        void Accept(FTransformState& State)
        {
            FTransformDialogValues Result = State.Values;
            for (int Index = 0; Index < FieldCount; ++Index)
            {
                float Value = 0.0f;
                if (!TryParseEditorNumber(GetText(State.Fields[Index].Edit), Value))
                {
                    Complain(State, Index,
                             FormatText(FARO_TEXT("Editor", "TransformacionNoNumero", "{} no es un número. Escribe, por ejemplo, 150 o 2,5."),
                                        State.FieldNames[Index].ToString()));
                    return;
                }
                if (Index >= 6 && Value < MinNudgeScale)
                {
                    // Escala cero o negativa: la malla desaparecería o se daría la vuelta.
                    Complain(State, Index,
                             FormatText(FARO_TEXT("Editor", "TransformacionEscalaMinima", "{} tiene que ser mayor que cero (como mínimo {})."),
                                        State.FieldNames[Index].ToString(), FormatEditorNumber(MinNudgeScale)));
                    return;
                }
                *ValueSlot(Result, Index) = Value;
            }
            State.Values = Result;
            State.bAccepted = true;
            State.bDone = true;
        }

        void LayoutControls(FTransformState& State, bool bResizeWindow)
        {
            HDC Dc = GetDC(State.Window);
            HGDIOBJ Old = SelectObject(Dc, State.Font);
            TEXTMETRICW Metrics = {};
            GetTextMetricsW(Dc, &Metrics);
            // Columnas de etiqueta y de unidad tan anchas como su texto más largo: nada se corta al 200 %.
            const auto Widest = [Dc](const HWND* Windows, int Count) {
                int Width = 0;
                for (int Index = 0; Index < Count; ++Index)
                {
                    wchar_t Text[160] = {};
                    GetWindowTextW(Windows[Index], Text, 160);
                    RECT Measure = {};
                    DrawTextW(Dc, Text, -1, &Measure, DT_CALCRECT | DT_SINGLELINE);
                    Width = std::max(Width, static_cast<int>(Measure.right));
                }
                return Width;
            };
            HWND Labels[FieldCount];
            HWND Units[FieldCount];
            for (int Index = 0; Index < FieldCount; ++Index)
            {
                Labels[Index] = State.Fields[Index].Label;
                Units[Index] = State.Fields[Index].Unit;
            }
            const int LabelWidth = Widest(Labels, FieldCount);
            const int UnitWidth = Widest(Units, FieldCount);
            SelectObject(Dc, Old);
            ReleaseDC(State.Window, Dc);

            const int Margin = State.Px(12.0f);
            const int Gap = State.Px(8.0f);
            const int RowHeight = static_cast<int>(Metrics.tmHeight) + State.Px(10.0f);
            const int EditWidth = std::max(State.Px(120.0f), static_cast<int>(Metrics.tmAveCharWidth) * 14);
            const int ButtonWidth = std::max(State.Px(100.0f), static_cast<int>(Metrics.tmAveCharWidth) * 13);
            const int ContentWidth = std::max(LabelWidth + Gap + EditWidth + Gap + UnitWidth, ButtonWidth * 2 + Gap);
            const int IntroHeight = RowHeight * 2;
            // Una línea de separación entre bloques (posición, rotación, escala).
            const int ClientWidth = Margin * 2 + ContentWidth;
            const int ClientHeight = Margin * 2 + IntroHeight + Gap + FieldCount * (RowHeight + Gap) + 2 * Gap * 2 + Gap + RowHeight;

            if (bResizeWindow)
            {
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
            MoveWindow(State.Intro, Margin, Y, ContentWidth, IntroHeight, TRUE);
            Y += IntroHeight + Gap;
            for (int Index = 0; Index < FieldCount; ++Index)
            {
                if (Index == 3 || Index == 6)
                {
                    Y += Gap * 2;
                }
                const FField& Field = State.Fields[Index];
                MoveWindow(Field.Label, Margin, Y, LabelWidth, RowHeight, TRUE);
                MoveWindow(Field.Edit, Margin + LabelWidth + Gap, Y, EditWidth, RowHeight, TRUE);
                MoveWindow(Field.Unit, Margin + LabelWidth + Gap + EditWidth + Gap, Y, UnitWidth, RowHeight, TRUE);
                Y += RowHeight + Gap;
            }
            Y += Gap;
            RECT Client = {};
            GetClientRect(State.Window, &Client);
            // Aceptar a la izquierda de Cancelar: el mismo orden que el de Tab.
            MoveWindow(State.CancelButton, Client.right - Margin - ButtonWidth, Y, ButtonWidth, RowHeight, TRUE);
            MoveWindow(State.OkButton, Client.right - Margin - ButtonWidth * 2 - Gap, Y, ButtonWidth, RowHeight, TRUE);
        }

        LRESULT CALLBACK TransformWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* State = reinterpret_cast<FTransformState*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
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
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLOREDIT:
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
                for (const FField& Field : State->Fields)
                {
                    AccessibilityKit::ClearAccessibleProperties(Field.Edit);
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

        HWND CreateControl(FTransformState& State, const wchar_t* ClassName, DWORD Style, DWORD ExStyle, int Id, const FString& Text)
        {
            HWND Control = CreateWindowExW(ExStyle, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, State.Window,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(Id)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(State.Font), FALSE);
            return Control;
        }
    }

    bool RunTransformDialog(HWND Owner, const FString& Subject, FTransformDialogValues& InOutValues, HFONT Font, float DpiScale)
    {
        static bool bRegistered = false;
        if (!bRegistered)
        {
            WNDCLASSEXW Class = {};
            Class.cbSize = sizeof(Class);
            Class.lpfnWndProc = TransformWindowProc;
            Class.hInstance = GetModuleHandleW(nullptr);
            Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            Class.hbrBackground = nullptr; // lo pinta WM_ERASEBKGND con el color del tema
            Class.lpszClassName = TransformClassName;
            bRegistered = RegisterClassExW(&Class) != 0;
            if (!bRegistered)
            {
                return false;
            }
        }

        FTransformState State;
        State.Values = InOutValues;
        State.Font = Font;
        State.DpiScale = DpiScale;

        const FString Title = FARO_TEXT("Editor", "TransformacionTitulo", "Transformación exacta").ToString();
        const DWORD Style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        const DWORD ExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
        RECT OwnerRect = {};
        GetWindowRect(Owner, &OwnerRect);
        State.Window = CreateWindowExW(ExStyle, TransformClassName, Title.ToWide().c_str(), Style, (OwnerRect.left + OwnerRect.right) / 2,
                                       (OwnerRect.top + OwnerRect.bottom) / 2, 100, 100, Owner, nullptr, GetModuleHandleW(nullptr), &State);
        if (State.Window == nullptr)
        {
            return false;
        }
        State.DpiScale = static_cast<float>(GetDpiForWindow(State.Window)) / 96.0f;
        const FString Intro = FormatText(FARO_TEXT("Editor", "TransformacionIntro",
                                                   "Valores exactos de {}. Usa coma o punto para los decimales; Intro acepta y Esc cancela."),
                                         Subject);
        State.Root = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(State.Window);
        State.Root->SetName(FString::Printf("{}: {}", Title, Subject));
        State.Root->SetDescription(Intro);

        State.Intro = CreateControl(State, L"Static", SS_LEFT, 0, -1, Intro);
        const FFieldInfo Infos[FieldCount] = {
            {FARO_TEXT("Editor", "TrPosX", "Posición &X:"), FARO_TEXT("Editor", "TrPosXNombre", "Posición X"), EUnit::Centimeters},
            {FARO_TEXT("Editor", "TrPosY", "Posición &Y:"), FARO_TEXT("Editor", "TrPosYNombre", "Posición Y"), EUnit::Centimeters},
            {FARO_TEXT("Editor", "TrPosZ", "Posición &Z:"), FARO_TEXT("Editor", "TrPosZNombre", "Posición Z"), EUnit::Centimeters},
            {FARO_TEXT("Editor", "TrCabeceo", "&Cabeceo (eje Y):"), FARO_TEXT("Editor", "TrCabeceoNombre", "Cabeceo"), EUnit::Degrees},
            {FARO_TEXT("Editor", "TrGuinada", "&Guiñada (eje Z):"), FARO_TEXT("Editor", "TrGuinadaNombre", "Guiñada"), EUnit::Degrees},
            {FARO_TEXT("Editor", "TrAlabeo", "A&labeo (eje X):"), FARO_TEXT("Editor", "TrAlabeoNombre", "Alabeo"), EUnit::Degrees},
            {FARO_TEXT("Editor", "TrEscX", "&Escala en X:"), FARO_TEXT("Editor", "TrEscXNombre", "Escala en X"), EUnit::Times},
            {FARO_TEXT("Editor", "TrEscY", "Esc&ala en Y:"), FARO_TEXT("Editor", "TrEscYNombre", "Escala en Y"), EUnit::Times},
            {FARO_TEXT("Editor", "TrEscZ", "Escala e&n Z:"), FARO_TEXT("Editor", "TrEscZNombre", "Escala en Z"), EUnit::Times},
        };
        // Orden Z = orden de Tab: etiqueta, cuadro y unidad de cada fila, luego los botones.
        for (int Index = 0; Index < FieldCount; ++Index)
        {
            FField& Field = State.Fields[Index];
            State.FieldNames[Index] = Infos[Index].Name;
            Field.Label = CreateControl(State, L"Static", SS_LEFT | SS_CENTERIMAGE, 0, -1, Infos[Index].Label.ToString());
            Field.Edit = CreateControl(State, L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, FirstEditId + Index,
                                       FormatEditorNumber(*ValueSlot(State.Values, Index)));
            const FString Unit = UnitText(Infos[Index].Unit).ToString();
            Field.Unit = CreateControl(State, L"Static", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, -1, Unit);
            // Nombre con la unidad: el lector dice "Posición X, en centímetros".
            AccessibilityKit::SetAccessibleName(Field.Edit, FormatText(FARO_TEXT("Editor", "TrCampoConUnidad", "{}, en {}"),
                                                                       Infos[Index].Name.ToString(), Unit));
        }
        // Sin decimales que se pierdan: si el valor real tiene más precisión que la que se
        // muestra, se escribe completo (así aceptar sin tocar nada no mueve el actor).
        for (int Index = 0; Index < FieldCount; ++Index)
        {
            const float Value = *ValueSlot(State.Values, Index);
            float Shown = 0.0f;
            if (TryParseEditorNumber(FormatEditorNumber(Value), Shown) && FMath::Abs(Shown - Value) > 1.e-4f)
            {
                SetWindowTextW(State.Fields[Index].Edit,
                               FString::Printf("{:.4f}", Value).Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View())
                                   .ToWide()
                                   .c_str());
            }
        }
        State.OkButton = CreateControl(State, L"Button", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK,
                                       FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar").ToString());
        State.CancelButton = CreateControl(State, L"Button", WS_TABSTOP | BS_PUSHBUTTON, 0, IDCANCEL,
                                           FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar").ToString());
        LayoutControls(State, true);
        Theme::ApplyToWindowTree(State.Window);

        EnableWindow(Owner, FALSE);
        ShowWindow(State.Window, SW_SHOW);
        SetFocus(State.Fields[0].Edit);
        SendMessageW(State.Fields[0].Edit, EM_SETSEL, 0, -1);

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
            // IsDialogMessage marca el texto de cada cuadro al entrar con Tab: se escribe encima.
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
        if (State.bAccepted)
        {
            InOutValues = State.Values;
        }
        return State.bAccepted;
    }
}
