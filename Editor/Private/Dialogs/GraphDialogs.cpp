// GraphDialogs.cpp — ver GraphDialogs.h.
#include "Dialogs/GraphDialogs.h"

#include <commctrl.h>

#include <cmath>
#include <string>

#include "AccessibleControls.h"
#include "Dialogs/ModalDialog.h"

namespace Faro::Editor
{
    using namespace Faro::Scripting;

    namespace
    {
        constexpr int SearchId = 101;
        constexpr int ListId = 102;
        constexpr int FirstFieldId = 201;
        constexpr int FirstSpinId = 211;
        constexpr int TypeId = 221;

        FString GetText(HWND Control)
        {
            const int Length = GetWindowTextLengthW(Control);
            std::wstring Text(static_cast<size_t>(Length) + 1, L'\0');
            GetWindowTextW(Control, Text.data(), Length + 1);
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text);
        }

        // --- Buscador de nodos --------------------------------------------------------------------
        class FNodeSearchDialog final : public FModalDialog
        {
        public:
            int32 Open(HWND Owner, const FString& Title, const TArray<FGraphCatalogEntry>& InEntries, HFONT InFont, const FText* InPinAccept = nullptr)
            {
                Entries = &InEntries;
                PinAccept = InPinAccept;
                const FText Help = PinAccept != nullptr
                                       ? FARO_TEXT("Editor", "GrafoBuscarPinAyuda",
                                                   "Escribe parte del nombre del pin o de su nodo para acortar la lista. Las flechas eligen sin salir del cuadro de "
                                                   "búsqueda e Intro acepta. Con el ratón, doble clic en la lista, o un clic y el botón.")
                                       : FARO_TEXT("Editor", "GrafoBuscarAyuda",
                                                   "Escribe parte del nombre para acortar la lista. Las flechas eligen sin salir del cuadro de búsqueda e "
                                                   "Intro añade el nodo. Con el ratón, doble clic en la lista, o un clic y el botón Añadir. Si has "
                                                   "partido de un pin, solo aparecen los nodos que se pueden conectar a él.");
                const bool bOk = Run(Owner, InFont, Title, Help.ToString());
                return bOk ? Chosen : INDEX_NONE;
            }

        private:
            void CreateControls() override
            {
                SearchLabel = CreateLabel(FARO_TEXT("Editor", "GrafoBuscar", "&Buscar:"));
                Search = CreateControl(L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, SearchId, FString());
                AccessibilityKit::SetAccessibleName(Search, (PinAccept != nullptr ? FARO_TEXT("Editor", "GrafoBuscarPines", "Buscar pines") : FARO_TEXT("Editor", "GrafoBuscarNombre", "Buscar nodos")).ToString());
                Count = CreateLabel(FText());
                List = CreateControl(L"ListBox", WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, ListId, FString());
                AccessibilityKit::SetAccessibleName(List, (PinAccept != nullptr ? FARO_TEXT("Editor", "GrafoPines", "Pines") : FARO_TEXT("Editor", "GrafoNodos", "Nodos")).ToString());
                AddButton = CreateButton(IDOK, PinAccept != nullptr ? *PinAccept : FARO_TEXT("Editor", "GrafoAnadir", "Añadir"), true);
                CancelButton = CreateButton(IDCANCEL, FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar"));
                Refresh();
            }

            SIZE LayoutControls() override
            {
                const int Margin = GetMargin();
                const int Gap = GetGap();
                const int Row = GetRowHeight();
                const int Width = std::max(Px(480.0f), GetLineHeight() * 26);
                const int LabelWidth = MeasureText(SearchLabel) + Px(4.0f);
                int Y = Margin;
                MoveWindow(SearchLabel, Margin, Y, LabelWidth, Row, TRUE);
                MoveWindow(Search, Margin + LabelWidth + Gap, Y, Width - LabelWidth - Gap, Row, TRUE);
                Y += Row + Gap;
                MoveWindow(Count, Margin, Y, Width, Row, TRUE);
                Y += Row;
                SendMessageW(List, LB_SETITEMHEIGHT, 0, std::max(GetLineHeight(), Px(24.0f)));
                const int ListHeight = std::max(GetLineHeight(), Px(24.0f)) * 14;
                MoveWindow(List, Margin, Y, Width, ListHeight, TRUE);
                Y += ListHeight + Gap;
                const int ButtonWidth = std::max(MeasureButton(AddButton), MeasureButton(CancelButton));
                MoveWindow(AddButton, Margin + Width - ButtonWidth * 2 - Gap, Y, ButtonWidth, Row, TRUE);
                MoveWindow(CancelButton, Margin + Width - ButtonWidth, Y, ButtonWidth, Row, TRUE);
                return {Width + Margin * 2, Y + Row + Margin};
            }

            void Refresh()
            {
                Shown = SearchGraphCatalog(*Entries, GetText(Search).TrimStartAndEnd().View());
                SendMessageW(List, WM_SETREDRAW, FALSE, 0);
                SendMessageW(List, LB_RESETCONTENT, 0, 0);
                HDC Dc = GetDC(List);
                HGDIOBJ Old = SelectObject(Dc, reinterpret_cast<HFONT>(SendMessageW(List, WM_GETFONT, 0, 0)));
                LONG Widest = 0;
                for (const int32 Index : Shown)
                {
                    const std::wstring Line = Describe(Index).ToWide();
                    SendMessageW(List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Line.c_str()));
                    SIZE Size = {};
                    GetTextExtentPoint32W(Dc, Line.c_str(), static_cast<int>(Line.size()), &Size);
                    Widest = std::max(Widest, Size.cx);
                }
                SelectObject(Dc, Old);
                ReleaseDC(List, Dc);
                SendMessageW(List, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(Widest + Px(8.0f)), 0); // los nombres largos se pueden desplazar
                SendMessageW(List, LB_SETCURSEL, 0, 0);
                SendMessageW(List, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(List, nullptr, TRUE);
                const FString Text = Shown.empty() ? FARO_TEXT("Editor", "GrafoSinCoincidencias", "Nada coincide.").ToString()
                                                   : FormatText(FARO_TEXT("Editor", "GrafoNumCoincidencias", "Coincidencias: {}."), Shown.size());
                SetWindowTextW(Count, Text.ToWide().c_str());
                SetEnabled(AddButton, !Shown.empty(), Search);
                // Con un retraso, para no tapar el eco de lo que se escribe.
                SayLater(Shown.empty() ? Text : FString::Printf("{} {}", Text, Describe(Shown.front())));
            }

            [[nodiscard]] FString Describe(int32 Index) const
            {
                const FGraphCatalogEntry& Entry = (*Entries)[static_cast<size_t>(Index)];
                return FString::Printf("{} ({})", Entry.Name, Entry.Category);
            }

            bool OnKey(HWND Control, UINT Key, bool bAlt, bool /*bRepeat*/) override
            {
                if (Control != Search || bAlt || Shown.empty() || (Key != VK_UP && Key != VK_DOWN && Key != VK_PRIOR && Key != VK_NEXT))
                {
                    return false;
                }
                const int Step = Key == VK_UP ? -1 : Key == VK_DOWN ? 1 : Key == VK_PRIOR ? -10 : 10;
                const int Row = std::clamp(static_cast<int>(SendMessageW(List, LB_GETCURSEL, 0, 0)) + Step, 0, static_cast<int>(Shown.size()) - 1);
                SendMessageW(List, LB_SETCURSEL, static_cast<WPARAM>(Row), 0);
                Say(Describe(Shown[static_cast<size_t>(Row)])); // el foco sigue en el cuadro: el lector no lo diría
                return true;
            }

            void OnCommand(int Id, int Code) override
            {
                if (Id == IDCANCEL)
                {
                    Close(false);
                }
                else if (Id == IDOK || (Id == ListId && Code == LBN_DBLCLK))
                {
                    const LRESULT Row = SendMessageW(List, LB_GETCURSEL, 0, 0);
                    if (Row != LB_ERR && static_cast<size_t>(Row) < Shown.size())
                    {
                        Chosen = Shown[static_cast<size_t>(Row)];
                        Close(true);
                    }
                }
                else if (Id == SearchId && Code == EN_CHANGE && List != nullptr)
                {
                    Refresh();
                }
            }

            const TArray<FGraphCatalogEntry>* Entries = nullptr;
            const FText* PinAccept = nullptr; // con valor, se eligen pines y no nodos
            TArray<int32> Shown;
            int32 Chosen = INDEX_NONE;
            HWND SearchLabel = nullptr;
            HWND Search = nullptr;
            HWND Count = nullptr;
            HWND List = nullptr;
            HWND AddButton = nullptr;
            HWND CancelButton = nullptr;
        };

        // Diálogo con campos, una línea para el error y Aceptar y Cancelar.
        class FFieldsDialog : public FModalDialog
        {
        protected:
            struct FRow
            {
                HWND Label = nullptr;
                HWND Field = nullptr;
                HWND Spin = nullptr;
            };

            FRow& AddRow(const FText& Label, const FString& Value)
            {
                FRow& Row = Rows[RowCount];
                Row.Label = CreateLabel(Label);
                Row.Field = CreateControl(L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, FirstFieldId + RowCount, Value);
                ++RowCount;
                return Row;
            }

            void AddFooter()
            {
                Error = CreateLabel(FText());
                OkButton = CreateButton(IDOK, FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar"), true);
                CancelButton = CreateButton(IDCANCEL, FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar"));
            }

            SIZE LayoutControls() override
            {
                const int Margin = GetMargin();
                const int Gap = GetGap();
                const int Height = GetRowHeight();
                const int SpinWidth = Px(28.0f);
                int LabelWidth = 0;
                for (int Index = 0; Index < RowCount; ++Index)
                {
                    LabelWidth = std::max(LabelWidth, MeasureText(Rows[Index].Label) + Px(4.0f));
                }
                const int FieldWidth = std::max(Px(280.0f), GetLineHeight() * 14);
                const int Width = LabelWidth + Gap + FieldWidth;
                int Y = Margin;
                for (int Index = 0; Index < RowCount; ++Index)
                {
                    const FRow& Row = Rows[Index];
                    MoveWindow(Row.Label, Margin, Y, LabelWidth, Height, TRUE);
                    const int Left = Margin + LabelWidth + Gap;
                    const bool bCombo = Index == ComboRow;
                    MoveWindow(Row.Field, Left, Y, Row.Spin != nullptr ? FieldWidth - SpinWidth : FieldWidth, bCombo ? Height * 10 : Height, TRUE);
                    if (Row.Spin != nullptr)
                    {
                        MoveWindow(Row.Spin, Left + FieldWidth - SpinWidth, Y, SpinWidth, Height, TRUE);
                    }
                    Y += Height + Gap;
                }
                MoveWindow(Error, Margin, Y, Width, Height * 2, TRUE);
                Y += Height * 2 + Gap;
                const int ButtonWidth = std::max(MeasureButton(OkButton), MeasureButton(CancelButton));
                MoveWindow(OkButton, Margin + Width - ButtonWidth * 2 - Gap, Y, ButtonWidth, Height, TRUE);
                MoveWindow(CancelButton, Margin + Width - ButtonWidth, Y, ButtonWidth, Height, TRUE);
                return {Width + Margin * 2, Y + Height + Margin};
            }

            void Complain(HWND Field, const FString& Text)
            {
                // Sin centrar en vertical, que obliga a una sola línea: el motivo puede ser largo.
                SetWindowLongPtrW(Error, GWL_STYLE, (GetWindowLongPtrW(Error, GWL_STYLE) & ~SS_CENTERIMAGE) | SS_NOPREFIX);
                SetWindowTextW(Error, Text.ToWide().c_str());
                AccessibilityKit::SetAccessibleHelpText(Field, Text);
                SetFocus(Field);
                SendMessageW(Field, EM_SETSEL, 0, -1);
                MessageBeep(MB_ICONERROR);
                SayLater(Text); // después del campo, que el lector dice al recibir el foco
            }

            FRow Rows[3];
            int RowCount = 0;
            int ComboRow = -1;
            HWND Error = nullptr;
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
        };

        // --- Valor de un pin ----------------------------------------------------------------------
        class FPinValueDialog final : public FFieldsDialog
        {
        public:
            bool Open(HWND Owner, const FString& Title, EGraphType InType, FGraphValue& InOutValue, HFONT InFont)
            {
                Type = InType;
                Value = InOutValue;
                const bool bOk = Run(Owner, InFont, Title,
                                           FARO_TEXT("Editor", "GrafoValorAyuda",
                                                     "El valor que usa el nodo mientras el pin esté sin conectar. En los números, las flechas arriba y abajo "
                                                     "o los botones de al lado suben y bajan de uno en uno (los ángulos, de 5 en 5), y más deprisa si se mantienen "
                                                     "pulsados. También se pueden escribir, con decimales.")
                                               .ToString());
                if (bOk)
                {
                    InOutValue = Value;
                }
                return bOk;
            }

        private:
            [[nodiscard]] bool IsNumeric() const
            {
                return Type == EGraphType::Integer || Type == EGraphType::Number || Type == EGraphType::Vector || Type == EGraphType::Rotator;
            }

            void CreateControls() override
            {
                const FValue& Data = Value.GetValue();
                const FText Label = FARO_TEXT("Editor", "GrafoValor", "&Valor:");
                if (const FVector3* const Vector = std::get_if<FVector3>(&Data))
                {
                    AddRow(FText::AsCultureInvariant("&X:"), FString::Printf("{}", Vector->X));
                    AddRow(FText::AsCultureInvariant("&Y:"), FString::Printf("{}", Vector->Y));
                    AddRow(FText::AsCultureInvariant("&Z:"), FString::Printf("{}", Vector->Z));
                }
                else if (const FRotator* const Rotator = std::get_if<FRotator>(&Data))
                {
                    AddRow(FARO_TEXT("Editor", "GrafoCabeceo", "&Cabeceo, en grados:"), FString::Printf("{}", Rotator->Pitch));
                    AddRow(FARO_TEXT("Editor", "GrafoGuinada", "&Guiñada, en grados:"), FString::Printf("{}", Rotator->Yaw));
                    AddRow(FARO_TEXT("Editor", "GrafoAlabeo", "&Alabeo, en grados:"), FString::Printf("{}", Rotator->Roll));
                }
                else
                {
                    const FName* const Name = std::get_if<FName>(&Data);
                    AddRow(Label, Name != nullptr && Name->IsNone() ? FString() : Value.ToString());
                }
                if (IsNumeric())
                {
                    for (int Index = 0; Index < RowCount; ++Index)
                    {
                        FRow& Row = Rows[Index];
                        Row.Spin = CreateControl(UPDOWN_CLASSW, UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, FirstSpinId + Index, FString());
                        SendMessageW(Row.Spin, UDM_SETBUDDY, reinterpret_cast<WPARAM>(Row.Field), 0);
                        SendMessageW(Row.Spin, UDM_SETRANGE32, static_cast<WPARAM>(-1000000), 1000000);
                        // Con el nombre de su campo: en un vector hay tres.
                        wchar_t LabelText[64] = {};
                        GetWindowTextW(Row.Label, LabelText, 64);
                        AccessibilityKit::SetAccessibleName(Row.Spin, FString::Printf("{}: {}", FARO_TEXT("Editor", "GrafoSubirBajar", "Subir o bajar el valor").ToString(),
                                                                                      FString::FromWide(LabelText).Replace("&", "").Replace(":", "")));
                    }
                }
                AddFooter();
            }

            // Falso si no es un número.
            static bool ReadNumber(HWND Field, double& Out)
            {
                return GetText(Field).TrimStartAndEnd().Replace(",", ".").ToDouble(Out) && std::isfinite(Out);
            }

            void OnNotify(const NMHDR& Header) override
            {
                const int Index = static_cast<int>(Header.idFrom) - FirstSpinId;
                if (Header.code != UDN_DELTAPOS || Index < 0 || Index >= RowCount)
                {
                    return;
                }
                const auto& Change = reinterpret_cast<const NMUPDOWN&>(Header);
                double Number = 0.0;
                ReadNumber(Rows[Index].Field, Number); // si no lo es, se parte de cero
                Number += Change.iDelta * (Type == EGraphType::Rotator ? 5.0 : 1.0);
                const FString Text = Type == EGraphType::Integer ? FString::Printf("{}", static_cast<int64>(Number)) : FString::Printf("{:.6g}", Number);
                SetWindowTextW(Rows[Index].Field, Text.ToWide().c_str());
                Say(Text); // el lector no siempre lee un cuadro que cambia solo
            }

            void OnCommand(int Id, int /*Code*/) override
            {
                if (Id == IDCANCEL)
                {
                    Close(false);
                }
                else if (Id == IDOK && Accept())
                {
                    Close(true);
                }
            }

            bool Accept()
            {
                const FString Text = GetText(Rows[0].Field);
                if (Type == EGraphType::Integer)
                {
                    int64 Integer = 0;
                    if (!Text.TrimStartAndEnd().ToInt64(Integer))
                    {
                        Complain(Rows[0].Field, FARO_TEXT("Editor", "GrafoNoEntero", "Escribe un número entero.").ToString());
                        return false;
                    }
                    Value = FValue(Integer);
                    return true;
                }
                double Numbers[3] = {};
                for (int Index = 0; IsNumeric() && Index < RowCount; ++Index)
                {
                    if (!ReadNumber(Rows[Index].Field, Numbers[Index]))
                    {
                        Complain(Rows[Index].Field, FARO_TEXT("Editor", "GrafoNoNumero", "Escribe un número.").ToString());
                        return false;
                    }
                }
                const auto Component = [&Numbers](int Index) { return static_cast<float>(Numbers[Index]); };
                switch (Type)
                {
                case EGraphType::Number: Value = FValue(Numbers[0]); break;
                case EGraphType::Vector: Value = FValue(FVector3(Component(0), Component(1), Component(2))); break;
                case EGraphType::Rotator: Value = FValue(FRotator(Component(0), Component(1), Component(2))); break;
                case EGraphType::Name: Value = FValue(Text.TrimStartAndEnd().IsEmpty() ? FName() : FName(Text.TrimStartAndEnd())); break;
                case EGraphType::Text: Value = FValue(FText::AsCultureInvariant(Text)); break;
                default: Value = FValue(Text); break;
                }
                return true;
            }

            EGraphType Type = EGraphType::Number;
            FGraphValue Value;
        };

        // --- Variable nueva -----------------------------------------------------------------------
        class FVariableDialog final : public FFieldsDialog
        {
        public:
            bool Open(HWND Owner, const FString& InName, const std::function<FString(FName, const FGraphType&)>& InCreate, HFONT InFont)
            {
                Name = InName;
                Create = &InCreate;
                return Run(Owner, InFont, FARO_TEXT("Editor", "GrafoVariableTitulo", "Variable nueva").ToString(),
                           FARO_TEXT("Editor", "GrafoVariableAyuda",
                                     "Una variable guarda un valor que el grafo puede leer y cambiar. Cada actor tiene la suya. El nombre propuesto vale; "
                                     "se puede cambiar por otro. Al empezar vale cero, no o vacío, según su tipo.")
                               .ToString());
            }

        private:
            void CreateControls() override
            {
                AddRow(FARO_TEXT("Editor", "GrafoVariableNombre", "&Nombre:"), Name);
                Rows[1].Label = CreateLabel(FARO_TEXT("Editor", "GrafoVariableTipo", "&Tipo:"));
                Rows[1].Field = CreateControl(L"ComboBox", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, TypeId, FString());
                RowCount = 2;
                ComboRow = 1;
                for (const FGraphType& Type : Types)
                {
                    SendMessageW(Rows[1].Field, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Type.Describe().ToWide().c_str()));
                }
                SendMessageW(Rows[1].Field, CB_SETCURSEL, 0, 0);
                AddFooter();
            }

            void OnCommand(int Id, int /*Code*/) override
            {
                if (Id == IDCANCEL)
                {
                    Close(false);
                }
                else if (Id == IDOK)
                {
                    const auto Type = static_cast<size_t>(SendMessageW(Rows[1].Field, CB_GETCURSEL, 0, 0));
                    const FString Text = GetText(Rows[0].Field).TrimStartAndEnd();
                    const FString Problem = (*Create)(Text.IsEmpty() ? FName() : FName(Text), Types[Type]);
                    if (Problem.IsEmpty())
                    {
                        Close(true);
                        return;
                    }
                    Complain(Rows[0].Field, Problem);
                }
            }

            FString Name;
            const std::function<FString(FName, const FGraphType&)>* Create = nullptr;
            const TArray<FGraphType> Types{EGraphType::Bool,   EGraphType::Integer, EGraphType::Number, EGraphType::String,          EGraphType::Name,
                                           EGraphType::Text,   EGraphType::Vector,  EGraphType::Rotator, EGraphType::Color, FGraphType::Object("AActor")};
        };
    }

    int32 RunPinSearchDialog(HWND Owner, const FString& Title, const TArray<FGraphCatalogEntry>& Pins, const FText& Accept, HFONT Font)
    {
        FNodeSearchDialog Dialog;
        return Dialog.Open(Owner, Title, Pins, Font, &Accept);
    }

    int32 RunNodeSearchDialog(HWND Owner, const FString& Title, const TArray<FGraphCatalogEntry>& Entries, HFONT Font)
    {
        FNodeSearchDialog Dialog;
        return Dialog.Open(Owner, Title, Entries, Font);
    }

    bool RunPinValueDialog(HWND Owner, const FString& Title, EGraphType Type, FGraphValue& InOutValue, HFONT Font)
    {
        FPinValueDialog Dialog;
        return Dialog.Open(Owner, Title, Type, InOutValue, Font);
    }

    bool RunVariableDialog(HWND Owner, const FString& SuggestedName, const std::function<FString(FName Name, const FGraphType& Type)>& Create, HFONT Font)
    {
        FVariableDialog Dialog;
        return Dialog.Open(Owner, SuggestedName, Create, Font);
    }
}
