// ColorDialog.cpp — ver ColorDialog.h. Desde la 15B deriva de FModalDialog: marco de foco, F1, desplazamiento y el error a la vista.
#include "Dialogs/ColorDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "AccessibleControls.h"
#include "Details/ColorText.h"
#include "Details/DetailsModel.h"
#include "Dialogs/ModalDialog.h"
#include "Preferences/EditorTheme.h"

namespace Faro::Editor
{
    namespace
    {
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

        FString GetText(HWND Edit)
        {
            const int Length = GetWindowTextLengthW(Edit);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(Edit, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text);
        }

        void SetText(HWND Control, const FString& Text) { SetWindowTextW(Control, Text.ToWide().c_str()); }

        class FColorDialog final : public FModalDialog
        {
        public:
            bool Open(HWND Owner, const FString& Subject, FLinearColor& InOutColor, HFONT InFont)
            {
                Color = InOutColor;
                Hsv = LinearToHsv(InOutColor);
                Intro = FormatText(
                    FARO_TEXT("Editor", "ColorIntro", "{}. Cambia cualquiera de los campos y los demás se ajustan. Intro acepta y Esc cancela."), Subject);
                if (!Run(Owner, InFont, FString::Printf("{}: {}", FARO_TEXT("Editor", "ColorTitulo", "Elegir color").ToString(), Subject), Intro))
                {
                    return false;
                }
                // Sin tocar nada, el color original queda intacto: puede tener más precisión (o más brillo)
                // de la que cabe en ocho bits por canal.
                if (bTouched)
                {
                    InOutColor = Color;
                }
                return true;
            }

        private:
            [[nodiscard]] FString DescribeCurrent() const { return FString::Printf("{}, {}", DescribeColor(Color), FormatHexColor(Color)); }

            // Escribe el color actual en todos los controles menos el que lo ha cambiado: reescribir
            // un cuadro mientras se teclea en él movería el cursor.
            void ShowColor(int SourceRow)
            {
                bUpdating = true;
                const FColor Srgb = Color.ToFColor(true);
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
                    SendMessageW(Rows[RowNamed].Control, CB_SETCURSEL, Match, 0);
                }
                const float SliderValues[3] = {Hsv.Hue, Hsv.Saturation * 100.0f, Hsv.Value * 100.0f};
                for (int Row = RowHue; Row <= RowValue; ++Row)
                {
                    const int Position = static_cast<int>(std::lround(SliderValues[Row - RowHue]));
                    if (Row != SourceRow)
                    {
                        SendMessageW(Rows[Row].Control, TBM_SETPOS, TRUE, Position);
                    }
                    SetText(Rows[Row].Value, Row == RowHue ? FormatText(FARO_TEXT("Editor", "ColorGrados", "{} grados"), Position)
                                                                 : FormatText(FARO_TEXT("Editor", "ColorPorCiento", "{} por ciento"), Position));
                }
                const int Channels[4] = {Srgb.R, Srgb.G, Srgb.B, static_cast<int>(std::lround(Color.A * 100.0f))};
                for (int Row = RowRed; Row <= RowAlpha; ++Row)
                {
                    if (Row != SourceRow)
                    {
                        SetText(Rows[Row].Control, FString::Printf("{}", Channels[Row - RowRed]));
                    }
                }
                if (SourceRow != RowHex)
                {
                    SetText(Rows[RowHex].Control, FormatHexColor(Color));
                }
                SetText(Description, DescribeCurrent());
                InvalidateRect(Swatch, nullptr, FALSE);
                bUpdating = false;
            }

            // Lee un canal: 0–255, u opacidad 0–100. false si no es un entero en ese rango.
            bool ReadNumber(int Row, int& OutValue) const
            {
                double Value = 0.0;
                const double Max = Row == RowAlpha ? 100.0 : 255.0;
                if (!TryParsePropertyNumber(GetText(Rows[Row].Control), FText(), Value) || Value < 0.0 || Value > Max)
                {
                    return false;
                }
                OutValue = static_cast<int>(std::lround(Value));
                return true;
            }

            void OnRowChanged(int Row)
            {
                if (bUpdating)
                {
                    return;
                }
                SetText(Error, FString()); // era de lo que había antes de este cambio
                FLinearColor NewColor = Color;
                if (Row == RowNamed)
                {
                    const LRESULT Selected = SendMessageW(Rows[Row].Control, CB_GETCURSEL, 0, 0);
                    if (Selected < 0 || static_cast<size_t>(Selected) >= GetNamedColors().size())
                    {
                        return; // "Personalizado" deja el color como está
                    }
                    NewColor = GetNamedColors()[static_cast<size_t>(Selected)].Color.ToLinear();
                    NewColor.A = Color.A;
                }
                else if (IsSlider(Row))
                {
                    const auto Position = static_cast<float>(SendMessageW(Rows[Row].Control, TBM_GETPOS, 0, 0));
                    (Row == RowHue ? Hsv.Hue : Row == RowSaturation ? Hsv.Saturation : Hsv.Value) =
                        Row == RowHue ? Position : Position / 100.0f;
                    NewColor = HsvToLinear(Hsv, Color.A);
                }
                else if (IsNumber(Row))
                {
                    int Value = 0;
                    if (!ReadNumber(Row, Value))
                    {
                        return; // a medio escribir; Aceptar lo comprueba
                    }
                    if (Row == RowAlpha)
                    {
                        NewColor.A = static_cast<float>(Value) / 100.0f;
                    }
                    else
                    {
                        FColor Srgb = Color.ToFColor(true);
                        (Row == RowRed ? Srgb.R : Row == RowGreen ? Srgb.G : Srgb.B) = static_cast<uint8>(Value);
                        NewColor = Srgb.ToLinear();
                        NewColor.A = Color.A;
                    }
                }
                else if (!TryParseHexColor(GetText(Rows[RowHex].Control), NewColor))
                {
                    return;
                }
                Color = NewColor;
                bTouched = true;
                if (!IsSlider(Row) && Row != RowAlpha)
                {
                    const FHsvColor Fresh = LinearToHsv(NewColor);
                    // Un gris no tiene tono: se conserva el que había para no perderlo.
                    Hsv = {Fresh.Saturation > 0.0f ? Fresh.Hue : Hsv.Hue, Fresh.Saturation, Fresh.Value};
                }
                ShowColor(Row);
                SayLater(DescribeCurrent()); // empieza de nuevo con cada cambio: no pisa el eco de escritura
            }

            void Accept()
            {
                for (int Row = RowRed; Row <= RowHex; ++Row)
                {
                    int Value = 0;
                    FLinearColor Parsed;
                    if (Row == RowHex ? TryParseHexColor(GetText(Rows[Row].Control), Parsed) : ReadNumber(Row, Value))
                    {
                        continue;
                    }
                    const FString Name = Rows[Row].Name.ToString();
                    const FString Text = Row == RowHex
                                             ? FormatText(FARO_TEXT("Editor", "ColorHexMal", "{} no es válido. Escribe seis cifras, por ejemplo #FF8000."), Name)
                                             : FormatText(FARO_TEXT("Editor", "ColorNumeroMal", "{} tiene que ser un número de 0 a {}."), Name, Row == RowAlpha ? 100 : 255);
                    SetText(Error, Text);
                    SetFocus(Rows[Row].Control);
                    SendMessageW(Rows[Row].Control, EM_SETSEL, 0, -1);
                    RevealWithFocus(Error);
                    SayLater(Text, AccessibilityKit::EAnnounceCue::Error); // después del campo, que el lector dice al recibir el foco
                    return;
                }
                Close(true);
            }

            void CreateControls() override
            {
                SetDescription(Intro);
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
                    FRowControls& Controls = Rows[Row];
                    Controls.Name = Infos[Row].Name;
                    Controls.Label = CreateLabel(Infos[Row].Label);
                    if (Row == RowNamed)
                    {
                        Controls.Control = CreateControl(L"ComboBox", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, FirstControlId + Row, FString());
                        for (const FNamedColor& Named : GetNamedColors())
                        {
                            SendMessageW(Controls.Control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Named.Name.ToString().ToWide().c_str()));
                        }
                        const std::wstring Custom = FARO_TEXT("Editor", "ColorPersonalizado", "personalizado").ToString().ToWide();
                        SendMessageW(Controls.Control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Custom.c_str()));
                    }
                    else if (IsSlider(Row))
                    {
                        // DOWNISLEFT: arriba sube y abajo baja, como en todos los deslizadores del editor.
                        Controls.Control = CreateControl(TRACKBAR_CLASSW, WS_TABSTOP | TBS_HORZ | TBS_NOTICKS | TBS_DOWNISLEFT, 0, FirstControlId + Row, FString());
                        SendMessageW(Controls.Control, TBM_SETRANGE, FALSE, MAKELPARAM(0, Row == RowHue ? 359 : 100));
                        SendMessageW(Controls.Control, TBM_SETPAGESIZE, 0, 10);
                        Controls.Value = CreateControl(L"Static", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, -1, FString());
                    }
                    else
                    {
                        Controls.Control = CreateControl(L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, FirstControlId + Row, FString());
                    }
                    AccessibilityKit::SetAccessibleName(Controls.Control, Controls.Name.ToString());
                }
                // El texto de la muestra no se pinta: es su nombre para el lector. El color en palabras va al lado.
                Swatch = CreateControl(L"Static", SS_LEFT, 0, -1, FARO_TEXT("Editor", "ColorMuestra", "Muestra del color").ToString());
                SetWindowSubclass(Swatch, PaintSwatch, 1, reinterpret_cast<DWORD_PTR>(this));
                Description = CreateControl(L"Static", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, -1, FString());
                Error = CreateControl(L"Static", SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 0, -1, FString());
                OkButton = CreateButton(IDOK, FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar"), true);
                CancelButton = CreateButton(IDCANCEL, FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar"));
                ShowColor(RowCount);
            }

            static LRESULT CALLBACK PaintSwatch(HWND Handle, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR, DWORD_PTR Data)
            {
                if (Message != WM_PAINT)
                {
                    return DefSubclassProc(Handle, Message, WParam, LParam);
                }
                PAINTSTRUCT Paint = {};
                HDC Dc = BeginPaint(Handle, &Paint);
                RECT Rect = {};
                GetClientRect(Handle, &Rect);
                const FColor Srgb = reinterpret_cast<const FColorDialog*>(Data)->Color.ToFColor(true);
                HBRUSH Brush = CreateSolidBrush(RGB(Srgb.R, Srgb.G, Srgb.B));
                FillRect(Dc, &Rect, Brush);
                DeleteObject(Brush);
                // Borde: un color igual al fondo seguiría viéndose como un recuadro.
                FrameRect(Dc, &Rect, Theme::GetBrush(EThemeColor::FaceText));
                EndPaint(Handle, &Paint);
                return 0;
            }

            SIZE LayoutControls() override
            {
                const int Margin = GetMargin();
                const int Gap = GetGap();
                const int Line = GetLineHeight();
                const int RowHeight = GetRowHeight();
                int LabelWidth = 0;
                for (const FRowControls& Row : Rows)
                {
                    LabelWidth = std::max(LabelWidth, MeasureText(Row.Label));
                }
                const int ValueWidth = Line * 7;
                const int ButtonWidth = std::max(MeasureButton(OkButton), MeasureButton(CancelButton));
                // Si la pantalla no da para más, lo que cede es el ancho de los campos.
                const int Available = GetMaxClientWidth() - Margin * 2 - LabelWidth - ValueWidth - Gap * 2;
                const int ControlWidth = std::max(Px(80.0f), std::min(std::max(Px(200.0f), Line * 10), Available));
                const int ContentWidth = std::max(LabelWidth + ControlWidth + ValueWidth + Gap * 2, ButtonWidth * 2 + Gap);
                const int ControlX = Margin + LabelWidth + Gap;
                int Y = Margin;
                for (int Row = 0; Row < RowCount; ++Row)
                {
                    const FRowControls& Controls = Rows[Row];
                    MoveWindow(Controls.Label, Margin, Y, LabelWidth, RowHeight, TRUE);
                    // El alto de un cuadro combinado incluye su lista desplegada.
                    MoveWindow(Controls.Control, ControlX, Y, ControlWidth, Row == RowNamed ? RowHeight * 10 : RowHeight, TRUE);
                    if (Controls.Value != nullptr)
                    {
                        MoveWindow(Controls.Value, ControlX + ControlWidth + Gap, Y, ValueWidth, RowHeight, TRUE);
                    }
                    Y += RowHeight + Gap;
                }
                MoveWindow(Swatch, Margin, Y, LabelWidth, RowHeight, TRUE);
                MoveWindow(Description, ControlX, Y, ControlWidth + Gap + ValueWidth, RowHeight, TRUE);
                Y += RowHeight + Gap;
                MoveWindow(Error, Margin, Y, ContentWidth, Line * 2, TRUE);
                Y += Line * 2 + Gap;
                MoveWindow(OkButton, Margin + ContentWidth - ButtonWidth * 2 - Gap, Y, ButtonWidth, RowHeight, TRUE);
                MoveWindow(CancelButton, Margin + ContentWidth - ButtonWidth, Y, ButtonWidth, RowHeight, TRUE);
                return {ContentWidth + Margin * 2, Y + RowHeight + Margin};
            }

            void OnCommand(int Id, int Code) override
            {
                const int Row = Id - FirstControlId;
                if (Id == IDOK)
                {
                    Accept();
                }
                else if (Id == IDCANCEL)
                {
                    Close(false);
                }
                else if ((Row == RowNamed && Code == CBN_SELCHANGE) || (Row >= RowRed && Row < RowCount && Code == EN_CHANGE))
                {
                    OnRowChanged(Row);
                }
            }

            void OnScroll(HWND Control, int /*Code*/) override
            {
                for (int Row = RowHue; Row <= RowValue; ++Row)
                {
                    if (Rows[Row].Control == Control)
                    {
                        OnRowChanged(Row);
                    }
                }
            }

            FLinearColor Color;
            FHsvColor Hsv; // aparte: con saturación 0 el color no recuerda su tono
            FString Intro;
            bool bTouched = false;
            bool bUpdating = false; // los cambios que escribe el propio diálogo no son de la persona
            FRowControls Rows[RowCount];
            HWND Swatch = nullptr;
            HWND Description = nullptr;
            HWND Error = nullptr;
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
        };
    }

    bool RunColorDialog(HWND Owner, const FString& Subject, FLinearColor& InOutColor, HFONT Font)
    {
        FColorDialog Dialog;
        return Dialog.Open(Owner, Subject, InOutColor, Font);
    }
}
