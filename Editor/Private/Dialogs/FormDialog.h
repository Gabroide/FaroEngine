// FormDialog.h — diálogos hechos de una columna de campos: etiqueta y control (etapa 13B; aparte desde la 13D).
//
// Cada diálogo añade sus campos en el orden de Tab y no coloca nada. Aquí están los números con botones de subir y bajar,
// las listas, los mensajes de error que llevan al campo y el reparto del sitio.
#pragma once

#include <windows.h>

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "AccessibleControls.h"
#include "Animation/AnimStateMachine.h" // FormatAnimNumber
#include "Dialogs/ModalDialog.h"

namespace Faro::Editor
{
    inline constexpr int FormSpinOffset = 1000; // el botón de subir y bajar de un campo: su número más esto

    // Una columna de filas: etiqueta y control. Cada diálogo las añade en el orden de Tab y no coloca nada.
    class FFormDialog : public FModalDialog
    {
    protected:
        HWND AddEdit(int Id, const FText& Label, const FString& Value)
        {
            FRow& Row = Rows.emplace_back();
            Row.Label = CreateLabel(Label);
            Row.Control = CreateControl(L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, Id, Value);
            return Row.Control;
        }

        // Step: lo que suben y bajan las flechas y los botones.
        HWND AddNumber(int Id, const FText& Label, float Value, float Step)
        {
            AddEdit(Id, Label, FormatAnimNumber(Value));
            FRow& Row = Rows.back();
            Row.Step = Step;
            Row.Spin = CreateControl(UPDOWN_CLASSW, UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, Id + FormSpinOffset, FString());
            SendMessageW(Row.Spin, UDM_SETBUDDY, reinterpret_cast<WPARAM>(Row.Control), 0);
            SendMessageW(Row.Spin, UDM_SETRANGE32, static_cast<WPARAM>(-1000000), 1000000);
            // Con el nombre del campo: en un mismo diálogo hay varios.
            AccessibilityKit::SetAccessibleName(
                Row.Spin, FString::Printf("{}: {}", FARO_TEXT("Editor", "GrafoSubirBajar", "Subir o bajar el valor").ToString(), Label.ToString().Replace("&", "").Replace(":", "")));
            return Row.Control;
        }

        // Al quitar el último de una lista, el foco salta a otro control y el lector lo dice antes.
        void SayRemoved(const FString& What, bool bFocusMoved)
        {
            const FString Text = FormatText(FARO_TEXT("Animacion", "DlgQuitado", "Quitado {}."), What);
            bFocusMoved ? SayLater(Text) : Say(Text);
        }

        // Lo que no esté en la lista se añade: abrir un diálogo no debe cambiar un valor que ya no existe.
        HWND AddCombo(int Id, const FText& Label, const TArray<FString>& Items, const FString& Selected, bool bEditable = false)
        {
            FRow& Row = Rows.emplace_back();
            Row.Label = CreateLabel(Label);
            Row.Control = CreateControl(L"ComboBox", WS_TABSTOP | WS_VSCROLL | (bEditable ? CBS_DROPDOWN | CBS_AUTOHSCROLL : CBS_DROPDOWNLIST), 0, Id, FString());
            Row.bCombo = true;
            FillCombo(Row.Control, Items, Selected);
            return Row.Control;
        }

        HWND AddCheck(int Id, const FText& Label, bool bChecked)
        {
            FRow& Row = Rows.emplace_back();
            Row.Control = CreateControl(L"Button", WS_TABSTOP | BS_AUTOCHECKBOX, 0, Id, Label.ToString());
            SendMessageW(Row.Control, BM_SETCHECK, bChecked ? BST_CHECKED : BST_UNCHECKED, 0);
            return Row.Control;
        }

        HWND AddList(int Id, const FText& Label, int Lines = 4)
        {
            FRow& Row = Rows.emplace_back();
            Row.Label = CreateLabel(Label);
            Row.Control = CreateControl(L"ListBox", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, Id, FString());
            Row.Lines = Lines;
            return Row.Control;
        }

        // Texto largo que se puede recorrer, sin poder cambiarlo.
        HWND AddReadOnly(int Id, const FText& Label, int Lines)
        {
            FRow& Row = Rows.emplace_back();
            Row.Label = CreateLabel(Label);
            Row.Control = CreateReadOnlyText(Id, Label);
            Row.Lines = Lines;
            return Row.Control;
        }

        void AddButtons(std::initializer_list<std::pair<int, FText>> Items)
        {
            FRow& Row = Rows.emplace_back();
            for (const auto& [Id, Text] : Items)
            {
                Row.Buttons.push_back(CreateButton(Id, Text));
            }
        }

        void AddFooter(const FText& Accept = FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar"),
                       const FText& Cancel = FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar"))
        {
            Error = CreateControl(L"Static", SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 0, -1, FString());
            OkButton = CreateButton(IDOK, Accept, true);
            CancelButton = CreateButton(IDCANCEL, Cancel);
        }

        static void FillCombo(HWND Combo, const TArray<FString>& Items, const FString& Selected)
        {
            SendMessageW(Combo, CB_RESETCONTENT, 0, 0);
            int Index = -1;
            for (const FString& Item : Items)
            {
                const LRESULT Added = SendMessageW(Combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Item.ToWide().c_str()));
                Index = Item == Selected && Index < 0 ? static_cast<int>(Added) : Index;
            }
            if (Index < 0 && !Selected.IsEmpty())
            {
                Index = static_cast<int>(SendMessageW(Combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Selected.ToWide().c_str())));
            }
            SendMessageW(Combo, CB_SETCURSEL, static_cast<WPARAM>(Index), 0);
        }

        [[nodiscard]] static FString GetText(HWND Control)
        {
            const int Length = GetWindowTextLengthW(Control);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(Control, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text).TrimStartAndEnd();
        }
        // Mientras avisa de que ha cambiado, el texto de una lista desplegable es todavía el de antes.
        [[nodiscard]] static FString GetComboText(HWND Combo)
        {
            const LRESULT Index = SendMessageW(Combo, CB_GETCURSEL, 0, 0);
            if (Index == CB_ERR)
            {
                return GetText(Combo);
            }
            std::wstring Text(static_cast<size_t>(SendMessageW(Combo, CB_GETLBTEXTLEN, static_cast<WPARAM>(Index), 0)) + 1, L'\0');
            SendMessageW(Combo, CB_GETLBTEXT, static_cast<WPARAM>(Index), reinterpret_cast<LPARAM>(Text.data()));
            Text.pop_back();
            return FString::FromWide(Text);
        }
        [[nodiscard]] static int GetIndex(HWND Combo) { return static_cast<int>(SendMessageW(Combo, CB_GETCURSEL, 0, 0)); }
        [[nodiscard]] static bool IsChecked(HWND Check) { return SendMessageW(Check, BM_GETCHECK, 0, 0) == BST_CHECKED; }
        static bool ReadNumber(HWND Field, float& Out)
        {
            double Number = 0.0;
            if (!GetText(Field).Replace(",", ".").ToDouble(Number) || !std::isfinite(Number))
            {
                return false;
            }
            Out = static_cast<float>(Number);
            return true;
        }
        // Falso, con el motivo ya dicho y el foco en el campo.
        bool RequireNumber(HWND Field, float Low, float High, float& Out)
        {
            if (ReadNumber(Field, Out) && Out >= Low && Out <= High)
            {
                return true;
            }
            Complain(Field, FormatText(FARO_TEXT("Animacion", "DlgNumero", "Escribe un número entre {} y {}."), FormatAnimNumber(Low), FormatAnimNumber(High)));
            return false;
        }

        // Entero, ocupe las líneas que ocupe: un motivo con una ruta no cabe en dos.
        void ShowProblem(const FString& Text)
        {
            if (Error == nullptr || (Text.IsEmpty() && GetWindowTextLengthW(Error) == 0))
            {
                return;
            }
            SetWindowTextW(Error, Text.ToWide().c_str());
            if (ErrorHeight > 0 && MeasureWrapped(Error, ErrorWidth) > ErrorHeight)
            {
                Relayout();
            }
        }

        void Complain(HWND Field, const FString& Text)
        {
            ShowProblem(Text);
            SetFocus(Field);
            MessageBeep(MB_ICONERROR);
            SayLater(Text); // después del campo, que el lector dice al recibir el foco
        }

        // La fila entera, con sus botones: un campo que ahora no cuenta se ve y se dice desactivado.
        void SetRowEnabled(HWND Control, bool bEnabled)
        {
            for (const FRow& Row : Rows)
            {
                if (Row.Control == Control)
                {
                    SetEnabled(Control, bEnabled, OkButton);
                    if (Row.Spin != nullptr)
                    {
                        EnableWindow(Row.Spin, bEnabled);
                    }
                }
            }
        }

        SIZE LayoutControls() override
        {
            const int Margin = GetMargin();
            const int Gap = GetGap();
            const int Height = GetRowHeight();
            const int SpinWidth = Px(28.0f);
            int LabelWidth = 0;
            int Wide = 0;
            for (const FRow& Row : Rows)
            {
                if (Row.Label != nullptr)
                {
                    LabelWidth = std::max(LabelWidth, MeasureText(Row.Label) + Px(4.0f));
                }
                else if (Row.Control != nullptr)
                {
                    Wide = std::max(Wide, MeasureText(Row.Control) + Px(32.0f)); // la casilla
                }
            }
            int FieldWidth = std::max({Px(300.0f), GetLineHeight() * 15, Wide - LabelWidth - Gap});
            int Width = LabelWidth + Gap + FieldWidth;
            int Left = Margin + LabelWidth + Gap;
            // Con letra muy grande no caben lado a lado: cada etiqueta, encima de su campo.
            const int Available = GetMaxClientWidth() - Margin * 2;
            const bool bStacked = Width > Available;
            if (bStacked)
            {
                FieldWidth = std::min(std::max(FieldWidth, LabelWidth), Available);
                Width = FieldWidth;
                Left = Margin;
            }
            int Y = Margin;
            for (const FRow& Row : Rows)
            {
                int RowHeight = Height;
                if (!Row.Buttons.empty())
                {
                    int X = Left;
                    for (HWND Button : Row.Buttons)
                    {
                        const int ButtonWidth = MeasureButton(Button);
                        if (X > Left && X + ButtonWidth > Left + FieldWidth)
                        {
                            X = Left;
                            Y += Height + Gap;
                        }
                        MoveWindow(Button, X, Y, ButtonWidth, Height, TRUE);
                        X += ButtonWidth + Gap;
                    }
                }
                else if (Row.Label == nullptr)
                {
                    MoveWindow(Row.Control, Margin, Y, Width, Height, TRUE);
                }
                else
                {
                    MoveWindow(Row.Label, Margin, Y, std::min(LabelWidth, Width), Height, TRUE);
                    Y += bStacked ? Height : 0;
                    if (Row.Lines > 1)
                    {
                        SendMessageW(Row.Control, LB_SETITEMHEIGHT, 0, std::max(GetLineHeight(), Px(24.0f)));
                        RowHeight = std::max(GetLineHeight(), Px(24.0f)) * Row.Lines + Px(4.0f);
                    }
                    MoveWindow(Row.Control, Left, Y, FieldWidth - (Row.Spin != nullptr ? SpinWidth : 0), Row.bCombo ? Height * 10 : RowHeight, TRUE);
                    if (Row.Spin != nullptr)
                    {
                        MoveWindow(Row.Spin, Left + FieldWidth - SpinWidth, Y, SpinWidth, Height, TRUE);
                    }
                }
                Y += RowHeight + Gap;
            }
            // Nunca mengua: que la ventana encoja al borrarse el mensaje, mientras se escribe, despista.
            ErrorWidth = Width;
            ErrorHeight = std::max({ErrorHeight, GetLineHeight() * 2, MeasureWrapped(Error, Width)});
            MoveWindow(Error, Margin, Y, Width, ErrorHeight, TRUE);
            Y += ErrorHeight + Gap;
            const int ButtonWidth = std::max(MeasureButton(OkButton), MeasureButton(CancelButton));
            if (ButtonWidth * 2 + Gap > Width)
            {
                MoveWindow(OkButton, Margin, Y, std::min(ButtonWidth, Width), Height, TRUE);
                Y += Height + Gap;
                MoveWindow(CancelButton, Margin, Y, std::min(ButtonWidth, Width), Height, TRUE);
                return {Width + Margin * 2, Y + Height + Margin};
            }
            MoveWindow(OkButton, Margin + Width - ButtonWidth * 2 - Gap, Y, ButtonWidth, Height, TRUE);
            MoveWindow(CancelButton, Margin + Width - ButtonWidth, Y, ButtonWidth, Height, TRUE);
            return {Width + Margin * 2, Y + Height + Margin};
        }

        void OnNotify(const NMHDR& Header) override
        {
            if (Header.code != UDN_DELTAPOS)
            {
                return;
            }
            for (const FRow& Row : Rows)
            {
                if (Row.Spin == Header.hwndFrom)
                {
                    float Number = 0.0f;
                    ReadNumber(Row.Control, Number); // si no lo es, se parte de cero
                    Number += Row.Step * static_cast<float>(reinterpret_cast<const NMUPDOWN&>(Header).iDelta);
                    const FString Text = FormatAnimNumber(std::round(Number * 1000.0f) / 1000.0f);
                    SetWindowTextW(Row.Control, Text.ToWide().c_str());
                    Say(Text); // el lector no siempre lee un cuadro que cambia solo
                }
            }
        }

        void OnCommand(int Id, int Code) override
        {
            if (Id == IDCANCEL)
            {
                Close(false);
            }
            else if (Id == IDOK)
            {
                if (Accept())
                {
                    Close(true);
                }
            }
            else if (!bSyncing)
            {
                static_assert(LBN_SELCHANGE == CBN_SELCHANGE);
                if (Code == EN_CHANGE || Code == BN_CLICKED || Code == LBN_SELCHANGE)
                {
                    ShowProblem({}); // era de lo que había antes de este cambio
                }
                OnControl(Id, Code);
            }
        }
        virtual bool Accept() = 0;
        virtual void OnControl(int /*Id*/, int /*Code*/) {}

        bool bSyncing = false; // cambia controles el programa, no la persona

    private:
        struct FRow
        {
            HWND Label = nullptr;
            HWND Control = nullptr;
            HWND Spin = nullptr;
            TArray<HWND> Buttons;
            int Lines = 1;
            float Step = 1.0f;
            bool bCombo = false;
        };
        TArray<FRow> Rows;
        HWND Error = nullptr;
        int ErrorWidth = 0;
        int ErrorHeight = 0; // 0: todavía no se ha colocado nada
        HWND OkButton = nullptr;
        HWND CancelButton = nullptr;
    };
}
