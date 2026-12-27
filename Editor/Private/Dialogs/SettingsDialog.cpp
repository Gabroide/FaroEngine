// SettingsDialog.cpp — ver SettingsDialog.h.
#include "Dialogs/SettingsDialog.h"

#include <commctrl.h>
#include <uxtheme.h>

#include <algorithm>

#include "AccessibleControls.h"
#include "Dialogs/ModalDialog.h"

#pragma comment(lib, "uxtheme.lib")

namespace Faro::Editor
{
    namespace
    {
        enum : int
        {
            IdSearch = 100,
            IdCategory,
            IdOnlyModified,
            IdResetOne,
            IdResetAll,
            IdApply,
            IdExtra,
            IdFirstRow = 1000,
            IdFirstSpin = 3000,
        };

        FString GetControlText(HWND Control)
        {
            std::wstring Text(static_cast<size_t>(GetWindowTextLengthW(Control)) + 1, L'\0');
            const int Length = GetWindowTextW(Control, Text.data(), static_cast<int>(Text.size()));
            Text.resize(static_cast<size_t>(Length));
            return FString::FromWide(Text);
        }

        class FSettingsDialog final : public FModalDialog
        {
        public:
            explicit FSettingsDialog(const FSettingsDialogDesc& InDesc) : Desc(InDesc) { Model.SetObject(Desc.Object); }

            bool Open(HWND Owner, HFONT InFont)
            {
                return Run(Owner, InFont, Desc.Title,
                           FARO_TEXT("Ajustes", "Ayuda",
                                     "Escribe en Buscar una o varias palabras y quedan solo los ajustes que las tienen en su nombre, su categoría o su explicación; Esc borra lo "
                                     "escrito y Ctrl+F vuelve al buscador. Tab y Mayús+Tab recorren los ajustes y F1 explica el que tiene el foco. Restablecer el ajuste le devuelve "
                                     "su valor de serie. Aceptar guarda y Cancelar o Esc lo deja todo como estaba.")
                               .ToString());
            }

        protected:
            void CreateControls() override
            {
                SearchLabel = CreateLabel(FARO_TEXT("Ajustes", "Buscar", "&Buscar:"));
                Search = CreateControl(L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, IdSearch, FString());
                CategoryLabel = CreateLabel(FARO_TEXT("Ajustes", "Categoria", "Ca&tegoría:"));
                Category = CreateControl(L"ComboBox", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, IdCategory, FString());
                AddItem(Category, FARO_TEXT("Ajustes", "TodasCategorias", "Todas").ToString());
                for (const FDetailsCategory& Item : Model.GetCategories())
                {
                    // La que envuelve a todas no tiene filas propias.
                    const int32 Index = static_cast<int32>(&Item - Model.GetCategories().data());
                    if (std::ranges::any_of(Model.GetRows(), [Index](const FDetailsRow& Row) { return Row.Category == Index; }))
                    {
                        AddItem(Category, Item.Title);
                        Shown.push_back(Index);
                    }
                }
                SendMessageW(Category, CB_SETCURSEL, 0, 0);
                OnlyModified = CreateControl(L"Button", WS_TABSTOP | BS_AUTOCHECKBOX, 0, IdOnlyModified, FARO_TEXT("Ajustes", "SoloCambiados", "&Solo los cambiados").ToString());
                Count = CreateControl(L"Static", SS_LEFT | SS_NOPREFIX, 0, -1, FString());

                Fields.resize(Model.GetRows().size());
                for (const int32 Index : Shown)
                {
                    // El marco del grupo va antes que sus controles: así los lectores dicen la categoría al entrar en él.
                    HWND Group = CreateControl(L"Button", BS_GROUPBOX, WS_EX_TRANSPARENT, -1, Model.GetCategories()[static_cast<size_t>(Index)].Title);
                    Groups.push_back(Group);
                    for (size_t Row = 0; Row < Fields.size(); ++Row)
                    {
                        if (Model.GetRows()[Row].Category == Index)
                        {
                            CreateField(static_cast<int32>(Row));
                        }
                    }
                }
                ResetOne = CreateButton(IdResetOne, FText());
                ResetAll = CreateButton(IdResetAll, FARO_TEXT("Ajustes", "RestablecerTodo", "Restablecer to&do"));
                AccessibilityKit::SetContextHelp(ResetOne, FARO_TEXT("Ajustes", "RestablecerUnoAyuda", "Devuelve su valor de serie al último ajuste en el que has estado.").ToString());
                AccessibilityKit::SetContextHelp(ResetAll, FARO_TEXT("Ajustes", "RestablecerTodoAyuda", "Devuelve todos los ajustes a su valor de serie, también los que no se ven ahora. Con Cancelar se deshace.").ToString());
                if (Desc.Extra)
                {
                    Extra = CreateButton(IdExtra, Desc.ExtraLabel);
                    AccessibilityKit::SetContextHelp(Extra, Desc.ExtraHelp);
                }
                Ok = CreateButton(IDOK, FARO_TEXT("Editor", "PrefAceptar", "Aceptar"), true);
                Cancel = CreateButton(IDCANCEL, FARO_TEXT("Editor", "PrefCancelar", "Cancelar"));
                if (Desc.Apply)
                {
                    Apply = CreateButton(IdApply, FARO_TEXT("Editor", "PrefAplicar", "A&plicar"));
                    AccessibilityKit::SetContextHelp(Apply, FARO_TEXT("Editor", "PrefAplicarAyuda", "Aplica los cambios sin cerrar, para probarlos.").ToString());
                }
                SetCurrent(0);
                RefreshValues();
                Filter(false);
            }

            SIZE LayoutControls() override
            {
                // El tema de Windows no deja elegir el color de los títulos de grupo, y con el esquema oscuro no se leerían.
                for (const HWND Group : Groups)
                {
                    SetWindowTheme(Group, L"", L"");
                }
                const int Margin = GetMargin();
                const int Gap = GetGap();
                const int RowHeight = GetRowHeight();
                int LabelWidth = std::max(MeasureText(SearchLabel), MeasureText(CategoryLabel));
                int CheckWidth = MeasureText(OnlyModified) + Px(28.0f);
                for (const FField& Field : Fields)
                {
                    if (Field.Label != nullptr)
                    {
                        LabelWidth = std::max(LabelWidth, MeasureText(Field.Label));
                    }
                    else
                    {
                        CheckWidth = std::max(CheckWidth, MeasureText(Field.Control) + Px(28.0f));
                    }
                }
                const int ControlWidth = Px(300.0f);
                const int Inner = std::min(std::max(LabelWidth + Gap + ControlWidth, CheckWidth), GetMaxClientWidth() - 4 * Margin);
                const int Left = 2 * Margin;
                const int ControlLeft = Left + std::min(LabelWidth + Gap, std::max(Inner - Px(200.0f), Inner / 2));
                const int Right = Left + Inner;
                const auto PlaceRow = [&](HWND Label, HWND Control, HWND Spin, int Top)
                {
                    if (Label == nullptr)
                    {
                        MoveWindow(Control, Left, Top, Inner, RowHeight, FALSE);
                        return;
                    }
                    const int SpinWidth = Spin != nullptr ? Px(20.0f) : 0;
                    MoveWindow(Label, Left, Top, ControlLeft - Gap - Left, RowHeight, FALSE);
                    MoveWindow(Control, ControlLeft, Top, Right - ControlLeft - SpinWidth, IsCombo(Control) ? RowHeight * 10 : RowHeight, FALSE);
                    if (Spin != nullptr)
                    {
                        MoveWindow(Spin, Right - SpinWidth, Top, SpinWidth, RowHeight, FALSE);
                    }
                };
                int Top = Margin;
                PlaceRow(SearchLabel, Search, nullptr, Top);
                Top += RowHeight + Gap;
                PlaceRow(CategoryLabel, Category, nullptr, Top);
                Top += RowHeight + Gap;
                PlaceRow(nullptr, OnlyModified, nullptr, Top);
                Top += RowHeight + Gap;
                // También enseña los errores, que son frases: dos líneas por lo menos, para que al salir uno no se mueva nada.
                const int CountHeight = std::max(2 * GetLineHeight(), MeasureWrapped(Count, Inner));
                MoveWindow(Count, Left, Top, Inner, CountHeight, FALSE);
                Top += CountHeight + Gap;
                for (size_t Group = 0; Group < Groups.size(); ++Group)
                {
                    const int GroupTop = Top;
                    bool bAny = false;
                    Top += GetLineHeight() + Gap;
                    for (size_t Row = 0; Row < Fields.size(); ++Row)
                    {
                        const FField& Field = Fields[Row];
                        if (Model.GetRows()[Row].Category != Shown[Group])
                        {
                            continue;
                        }
                        for (const HWND Part : {Field.Label, Field.Control, Field.Spin})
                        {
                            if (Part != nullptr)
                            {
                                ShowWindow(Part, Field.bVisible ? SW_SHOWNA : SW_HIDE);
                            }
                        }
                        if (Field.bVisible)
                        {
                            PlaceRow(Field.Label, Field.Control, Field.Spin, Top);
                            Top += RowHeight + Gap;
                            bAny = true;
                        }
                    }
                    ShowWindow(Groups[Group], bAny ? SW_SHOWNA : SW_HIDE);
                    if (!bAny)
                    {
                        Top = GroupTop;
                        continue;
                    }
                    MoveWindow(Groups[Group], Margin, GroupTop, Right, Top - GroupTop, FALSE);
                    Top += Gap;
                }
                // El ajuste que se restablece va escrito en el botón, así que ocupa su propia fila.
                MoveWindow(ResetOne, Left, Top, Inner, RowHeight + Px(4.0f), FALSE);
                Top += RowHeight + Px(4.0f) + Gap;
                int X = Left;
                for (const HWND Button : {ResetAll, Extra, Ok, Cancel, Apply})
                {
                    if (Button == nullptr)
                    {
                        continue;
                    }
                    const int Width = MeasureButton(Button);
                    if (X > Left && X + Width > Right)
                    {
                        X = Left;
                        Top += RowHeight + Px(4.0f) + Gap;
                    }
                    MoveWindow(Button, X, Top, Width, RowHeight + Px(4.0f), FALSE);
                    X += Width + Gap;
                }
                Top += RowHeight + Px(4.0f) + Margin;
                // El alto con todo a la vista se conserva: al buscar, la ventana no debe saltar de sitio a cada letra.
                FullHeight = std::max(FullHeight, std::min(Top, GetMaxClientHeight()));
                return {Right + 2 * Margin, std::max(Top, FullHeight)};
            }

            void OnCommand(int Id, int Code) override
            {
                if (Id >= IdFirstRow && Id < IdFirstRow + static_cast<int>(Fields.size()))
                {
                    OnField(Id - IdFirstRow, Code);
                    return;
                }
                switch (Id)
                {
                case IdSearch:
                    if (Code == EN_CHANGE)
                    {
                        Filter(true);
                    }
                    break;
                case IdCategory:
                    if (Code == CBN_SELCHANGE)
                    {
                        Filter(true);
                    }
                    break;
                case IdOnlyModified:
                    if (Code == BN_CLICKED)
                    {
                        Filter(true);
                    }
                    break;
                case IdResetOne:
                    if (Code == BN_CLICKED)
                    {
                        const FDetailsEditResult Result = Model.ResetToDefault(Model.GetRows()[static_cast<size_t>(Current)]);
                        RefreshValues();
                        Say(Result.Message);
                    }
                    break;
                case IdResetAll:
                    if (Code == BN_CLICKED)
                    {
                        for (const FDetailsRow& Row : Model.GetRows())
                        {
                            if (!Row.bReadOnly && Model.IsModified(Row))
                            {
                                Model.ResetToDefault(Row);
                            }
                        }
                        RefreshValues();
                        Say(FARO_TEXT("Ajustes", "TodoRestablecido", "Todos los ajustes tienen su valor de serie. Acepta para guardarlo.").ToString());
                    }
                    break;
                case IdApply:
                    if (Code == BN_CLICKED && CommitAll() && !ShowAdjustments())
                    {
                        Desc.Apply();
                        if (Desc.GetFont)
                        {
                            FullHeight = 0;
                            ChangeFont(Desc.GetFont()); // lo primero: la anterior ya no existe
                        }
                        RefreshValues();
                        Say(FARO_TEXT("Editor", "PrefAplicadas", "Preferencias aplicadas.").ToString(), AccessibilityKit::EAnnounceCue::Success);
                    }
                    break;
                case IdExtra:
                    if (Code == BN_CLICKED)
                    {
                        Desc.Extra(Window);
                        SetFocus(Extra);
                    }
                    break;
                case IDOK:
                    if (CommitAll() && !ShowAdjustments())
                    {
                        if (Desc.Accept)
                        {
                            FName Property;
                            if (const FString Problem = Desc.Accept(Property); !Problem.IsEmpty())
                            {
                                const auto Row = std::ranges::find_if(Model.GetRows(), [Property](const FDetailsRow& Other) { return Other.GetLeaf().GetName() == Property; });
                                ShowProblem(Row != Model.GetRows().end() ? static_cast<int32>(Row - Model.GetRows().begin()) : INDEX_NONE, Problem);
                                break;
                            }
                        }
                        if (Desc.Apply)
                        {
                            Desc.Apply();
                        }
                        Close(true);
                    }
                    break;
                case IDCANCEL: Close(false); break;
                default: break;
                }
            }

            void OnNotify(const NMHDR& Header) override
            {
                const int Row = static_cast<int>(Header.idFrom) - IdFirstSpin;
                if (Header.code == UDN_DELTAPOS && Row >= 0 && Row < static_cast<int>(Fields.size()))
                {
                    Step(Row, reinterpret_cast<const NMUPDOWN&>(Header).iDelta); // con este rango, la flecha de arriba da +1
                }
            }

            bool OnKey(HWND Control, UINT Key, bool bAlt, bool /*bRepeat*/) override
            {
                if (Key == 'F' && !bAlt && GetKeyState(VK_CONTROL) < 0)
                {
                    SetFocus(Search);
                    SendMessageW(Search, EM_SETSEL, 0, -1);
                    return true;
                }
                if (Key == VK_ESCAPE && Control == Search && GetWindowTextLengthW(Search) > 0)
                {
                    SetWindowTextW(Search, L""); // llega EN_CHANGE
                    return true;
                }
                const int Row = GetDlgCtrlID(Control) - IdFirstRow;
                if ((Key == VK_UP || Key == VK_DOWN) && !bAlt && Row >= 0 && Row < static_cast<int>(Fields.size()) && Fields[static_cast<size_t>(Row)].Spin != nullptr)
                {
                    Step(Row, Key == VK_UP ? 1 : -1);
                    return true;
                }
                return false;
            }

        private:
            struct FField
            {
                HWND Label = nullptr; // nulo en las casillas, que llevan el nombre dentro
                HWND Control = nullptr;
                HWND Spin = nullptr;
                TArray<FSettingChoice> Choices;
                FString Written; // lo que puso el diálogo en el cuadro: si es otra cosa, lo ha cambiado la persona
                bool bVisible = true;
            };

            [[nodiscard]] bool IsCombo(HWND Control) const
            {
                wchar_t Name[32] = {};
                GetClassNameW(Control, Name, 32);
                return lstrcmpiW(Name, WC_COMBOBOXW) == 0;
            }
            static void AddItem(HWND Combo, const FString& Text) { SendMessageW(Combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.ToWide().c_str())); }

            void CreateField(int32 Index)
            {
                const FDetailsRow& Row = Model.GetRows()[static_cast<size_t>(Index)];
                FField& Field = Fields[static_cast<size_t>(Index)];
                const int Id = IdFirstRow + Index;
                if (Row.Editor == EDetailsEditor::Checkbox)
                {
                    Field.Control = CreateControl(L"Button", WS_TABSTOP | BS_AUTOCHECKBOX | BS_NOTIFY, 0, Id, Row.Name);
                    return;
                }
                const FString Unit = Row.Unit.ToString();
                const FString Label = Unit.IsEmpty() ? FString::Printf("{}:", Row.Name) : FString::Printf("{} ({}):", Row.Name, Unit);
                Field.Label = CreateControl(L"Static", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, -1, Label);
                if (Row.Editor == EDetailsEditor::Choice && !Row.bReadOnly)
                {
                    for (const FString& Name : Model.GetChoiceNames(Row))
                    {
                        Field.Choices.push_back({Name, Name});
                    }
                }
                else if (Desc.GetChoices)
                {
                    Field.Choices = Desc.GetChoices(Row);
                }
                if (!Field.Choices.empty())
                {
                    Field.Control = CreateControl(L"ComboBox", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, Id, FString());
                    for (const FSettingChoice& Choice : Field.Choices)
                    {
                        AddItem(Field.Control, Choice.Label);
                    }
                    return;
                }
                // De solo lectura y no desactivado: se puede llegar a él y leerlo.
                Field.Control = CreateControl(L"Edit", WS_TABSTOP | ES_AUTOHSCROLL | (Row.bReadOnly ? ES_READONLY : 0), WS_EX_CLIENTEDGE, Id, FString());
                if (Row.Editor == EDetailsEditor::Number && !Row.bReadOnly)
                {
                    Field.Spin = CreateControl(UPDOWN_CLASSW, 0, 0, IdFirstSpin + Index, FString());
                    SendMessageW(Field.Spin, UDM_SETRANGE32, static_cast<WPARAM>(-1000000), 1000000);
                    AccessibilityKit::SetAccessibleName(Field.Spin, FString::Printf("{}: {}", FARO_TEXT("Editor", "GrafoSubirBajar", "Subir o bajar el valor").ToString(), Row.Name));
                }
            }

            // Lo que hay en el objeto, al control. La ayuda también: dice si está cambiado y su valor de serie.
            void RefreshValue(size_t Index)
            {
                const FDetailsRow& Row = Model.GetRows()[Index];
                const FField& Field = Fields[Index];
                bRefreshing = true;
                if (Row.Editor == EDetailsEditor::Checkbox)
                {
                    SendMessageW(Field.Control, BM_SETCHECK, Model.GetBool(Row) ? BST_CHECKED : BST_UNCHECKED, 0);
                }
                else if (Row.Editor == EDetailsEditor::Choice && !Row.bReadOnly)
                {
                    SendMessageW(Field.Control, CB_SETCURSEL, static_cast<WPARAM>(Model.GetChoice(Row)), 0);
                }
                else if (!Field.Choices.empty())
                {
                    const FString Value = GetPlainValue(Row);
                    const auto Found = std::ranges::find_if(Field.Choices, [&Value](const FSettingChoice& Choice) { return Choice.Value.EqualsIgnoreCase(Value.View()); });
                    // Un valor que ya no está en la lista (una letra desinstalada) la deja sin elegir: no se cambia por otro.
                    SendMessageW(Field.Control, CB_SETCURSEL, Found != Field.Choices.end() ? static_cast<WPARAM>(Found - Field.Choices.begin()) : static_cast<WPARAM>(-1), 0);
                }
                else
                {
                    SetWindowTextW(Field.Control, GetPlainValue(Row).ToWide().c_str());
                    Fields[Index].Written = GetControlText(Field.Control);
                }
                AccessibilityKit::SetContextHelp(Field.Control, Model.GetHelp(Row));
                bRefreshing = false;
            }
            void RefreshValues()
            {
                for (size_t Index = 0; Index < Fields.size(); ++Index)
                {
                    RefreshValue(Index);
                }
            }

            // Sin la unidad, que está en la etiqueta.
            [[nodiscard]] FString GetPlainValue(const FDetailsRow& Row) const
            {
                FDetailsRow Plain = Row;
                Plain.Unit = FText();
                return Model.GetValueText(Plain);
            }

            void SetCurrent(int32 Index)
            {
                Current = Index;
                const FString Text = FormatText(FARO_TEXT("Ajustes", "RestablecerUno", "&Restablecer «{}»"), Model.GetRows()[static_cast<size_t>(Index)].Name);
                SetWindowTextW(ResetOne, Text.ToWide().c_str());
            }

            void OnField(int Index, int Code)
            {
                if (bRefreshing)
                {
                    return;
                }
                const FDetailsRow& Row = Model.GetRows()[static_cast<size_t>(Index)];
                const FField& Field = Fields[static_cast<size_t>(Index)];
                const bool bCheck = Row.Editor == EDetailsEditor::Checkbox;
                const bool bCombo = !Field.Choices.empty();
                if (bCheck ? Code == BN_SETFOCUS : bCombo ? Code == CBN_SETFOCUS : Code == EN_SETFOCUS)
                {
                    SetCurrent(Index);
                    return;
                }
                if (bCheck && Code == BN_CLICKED)
                {
                    Model.SetBool(Row, SendMessageW(Field.Control, BM_GETCHECK, 0, 0) == BST_CHECKED);
                }
                else if (bCombo && Code == CBN_SELCHANGE)
                {
                    const LRESULT Chosen = SendMessageW(Field.Control, CB_GETCURSEL, 0, 0);
                    if (Chosen < 0)
                    {
                        return;
                    }
                    Row.Editor == EDetailsEditor::Choice ? Model.SetChoice(Row, static_cast<int32>(Chosen))
                                                         : Model.SetFromText(Row, Field.Choices[static_cast<size_t>(Chosen)].Value);
                }
                else if (!bCheck && !bCombo && Code == EN_KILLFOCUS)
                {
                    // Un error se dice, pero no se retiene el foco: sería una trampa. Al aceptar se vuelve a él.
                    if (GetTickCount64() - AdjustedAt > HeardMs)
                    {
                        Adjustments = FString(); // los de antes ya se han oído
                    }
                    if (const FString Problem = Commit(static_cast<size_t>(Index)); !Problem.IsEmpty())
                    {
                        SetWindowTextW(Count, Problem.ToWide().c_str());
                        SayLater(Problem, AccessibilityKit::EAnnounceCue::Error);
                    }
                    else if (!Adjustments.IsEmpty())
                    {
                        SetWindowTextW(Count, Adjustments.ToWide().c_str());
                        SayLater(Adjustments, AccessibilityKit::EAnnounceCue::Warning);
                    }
                    else
                    {
                        SetWindowTextW(Count, CountText.ToWide().c_str()); // el error que hubiera, arreglado
                    }
                    return;
                }
                else
                {
                    return;
                }
                AccessibilityKit::SetContextHelp(Field.Control, Model.GetHelp(Row));
            }

            // Lo escrito en un cuadro, al objeto. Vacío si vale; si no, por qué no.
            // Se compara el texto y no EM_GETMODIFY, que no se entera de lo que escribe otro programa por UIA (el dictado).
            FString Commit(size_t Index)
            {
                const FField& Field = Fields[Index];
                const FDetailsRow& Row = Model.GetRows()[Index];
                if (Row.bReadOnly || Row.Editor == EDetailsEditor::Checkbox || !Field.Choices.empty() || GetControlText(Field.Control) == Field.Written)
                {
                    return FString();
                }
                const FDetailsEditResult Result = Model.SetFromText(Row, GetControlText(Field.Control));
                if (!Result.bSuccess)
                {
                    return Result.Message;
                }
                RefreshValue(Index);
                if (Result.bAdjusted)
                {
                    // Se ha guardado el límite, no lo escrito: quien llama lo dice.
                    Adjustments = Adjustments.IsEmpty() ? Result.Message : FString::Printf("{} {}", Adjustments, Result.Message);
                    AdjustedRow = static_cast<int32>(Index);
                    AdjustedAt = GetTickCount64();
                }
                return FString();
            }

            bool CommitAll()
            {
                for (size_t Index = 0; Index < Fields.size(); ++Index)
                {
                    const FString Problem = Commit(Index);
                    if (Problem.IsEmpty())
                    {
                        continue;
                    }
                    ShowProblem(static_cast<int32>(Index), Problem);
                    return false;
                }
                return true;
            }

            // Un valor llevado a su límite justo al aceptar no se habría oído: se enseña, y se acepta a la siguiente.
            bool ShowAdjustments()
            {
                const FString Text = Adjustments;
                Adjustments = FString();
                if (Text.IsEmpty() || GetTickCount64() - AdjustedAt > HeardMs)
                {
                    return false;
                }
                ShowProblem(AdjustedRow, Text);
                return true;
            }

            // Por qué no se acepta: escrito, dicho y con el foco en el ajuste, si es de uno.
            void ShowProblem(int32 Index, const FString& Problem)
            {
                if (Index != INDEX_NONE)
                {
                    if (!Fields[static_cast<size_t>(Index)].bVisible)
                    {
                        // Lo tapaba el filtro: hay que verlo para corregirlo.
                        SetWindowTextW(Search, L"");
                        SendMessageW(Category, CB_SETCURSEL, 0, 0);
                        SendMessageW(OnlyModified, BM_SETCHECK, BST_UNCHECKED, 0);
                        Filter(false);
                    }
                }
                SetWindowTextW(Count, Problem.ToWide().c_str());
                Relayout(); // puede necesitar más líneas
                if (Index != INDEX_NONE)
                {
                    const HWND Control = Fields[static_cast<size_t>(Index)].Control;
                    SetFocus(Control);
                    SendMessageW(Control, EM_SETSEL, 0, -1);
                }
                SayLater(Problem, AccessibilityKit::EAnnounceCue::Error);
            }

            void Step(int Index, int Steps)
            {
                const FString Problem = Commit(static_cast<size_t>(Index));
                if (!Problem.IsEmpty())
                {
                    SetWindowTextW(Count, Problem.ToWide().c_str());
                    Say(Problem, AccessibilityKit::EAnnounceCue::Error);
                    return;
                }
                const FDetailsRow& Row = Model.GetRows()[static_cast<size_t>(Index)];
                Model.StepNumber(Row, Steps);
                RefreshValue(static_cast<size_t>(Index));
                const HWND Control = Fields[static_cast<size_t>(Index)].Control;
                SetFocus(Control);
                SendMessageW(Control, EM_SETSEL, 0, -1);
                Say(Model.GetValueText(Row));
            }

            void Filter(bool bSay)
            {
                const TArray<int32> Matches = Model.Filter(GetControlText(Search), SendMessageW(OnlyModified, BM_GETCHECK, 0, 0) == BST_CHECKED);
                const LRESULT Chosen = SendMessageW(Category, CB_GETCURSEL, 0, 0);
                size_t Visible = 0;
                for (size_t Index = 0; Index < Fields.size(); ++Index)
                {
                    const bool bCategory = Chosen <= 0 || Model.GetRows()[Index].Category == Shown[static_cast<size_t>(Chosen - 1)];
                    Fields[Index].bVisible = bCategory && std::ranges::find(Matches, static_cast<int32>(Index)) != Matches.end();
                    Visible += Fields[Index].bVisible ? 1 : 0;
                }
                const FString Text = Visible == 0   ? FARO_TEXT("Ajustes", "Ninguno", "Ningún ajuste coincide.").ToString()
                                     : Visible == 1 ? FARO_TEXT("Ajustes", "Uno", "1 ajuste").ToString()
                                                    : FormatText(FARO_TEXT("Ajustes", "Varios", "{} ajustes"), Visible);
                SetWindowTextW(Count, Text.ToWide().c_str());
                // El botón Restablecer nunca habla de un ajuste que no se ve.
                if (!Fields[static_cast<size_t>(Current)].bVisible && Visible > 0)
                {
                    SetCurrent(static_cast<int32>(std::ranges::find_if(Fields, &FField::bVisible) - Fields.begin()));
                }
                EnableWindow(ResetOne, Visible > 0);
                if (Visible == 0)
                {
                    SetWindowTextW(ResetOne, FARO_TEXT("Ajustes", "RestablecerNinguno", "Ningún ajuste que restablecer").ToString().ToWide().c_str());
                }
                else
                {
                    SetCurrent(Current);
                }
                const bool bChanged = Text != CountText;
                CountText = Text;
                if (bSay)
                {
                    Relayout();
                    if (bChanged)
                    {
                        SayLater(Text); // al dejar de escribir, no en cada letra
                    }
                }
            }

            const FSettingsDialogDesc& Desc;
            FDetailsModel Model;
            std::vector<FField> Fields; // una por fila del modelo
            std::vector<int32> Shown;   // las categorías que tienen filas
            std::vector<HWND> Groups;   // el marco de cada una
            int32 Current = 0;          // el último ajuste con el foco
            int FullHeight = 0;
            // Lo que tarda en oírse un aviso: aceptar antes de eso lo taparía.
            static constexpr ULONGLONG HeardMs = 1500;
            FString CountText;   // cuántos ajustes quedan; el mismo sitio enseña los errores
            FString Adjustments; // valores llevados a su límite y aún sin oír
            int32 AdjustedRow = 0;
            ULONGLONG AdjustedAt = 0;
            bool bRefreshing = false;
            HWND SearchLabel = nullptr;
            HWND Search = nullptr;
            HWND CategoryLabel = nullptr;
            HWND Category = nullptr;
            HWND OnlyModified = nullptr;
            HWND Count = nullptr;
            HWND ResetOne = nullptr;
            HWND ResetAll = nullptr;
            HWND Extra = nullptr;
            HWND Ok = nullptr;
            HWND Cancel = nullptr;
            HWND Apply = nullptr;
        };
    }

    bool RunSettingsDialog(HWND Owner, HFONT Font, const FSettingsDialogDesc& Desc)
    {
        FSettingsDialog Dialog(Desc);
        return Dialog.Open(Owner, Font);
    }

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
}
