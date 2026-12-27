// AnimDialogs.cpp — ver AnimDialogs.h.
#include "Dialogs/AnimDialogs.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "AccessibleControls.h"
#include "Dialogs/ModalDialog.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int SpinOffset = 1000; // el botón de subir y bajar de un campo: su número más esto

        // Una columna de filas: etiqueta y control. Cada diálogo las añade en el orden de Tab y no coloca nada.
        class FAnimFormDialog : public FModalDialog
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
                Row.Spin = CreateControl(UPDOWN_CLASSW, UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, Id + SpinOffset, FString());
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

            HWND AddList(int Id, const FText& Label)
            {
                FRow& Row = Rows.emplace_back();
                Row.Label = CreateLabel(Label);
                Row.Control = CreateControl(L"ListBox", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, Id, FString());
                Row.Lines = 4;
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

            void AddFooter()
            {
                Error = CreateControl(L"Static", SS_LEFT | SS_NOPREFIX, 0, -1, FString());
                OkButton = CreateButton(IDOK, FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar"), true);
                CancelButton = CreateButton(IDCANCEL, FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar"));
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

            void Complain(HWND Field, const FString& Text)
            {
                SetWindowTextW(Error, Text.ToWide().c_str());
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
                const int FieldWidth = std::max({Px(300.0f), GetLineHeight() * 15, Wide - LabelWidth - Gap});
                const int Width = LabelWidth + Gap + FieldWidth;
                const int Left = Margin + LabelWidth + Gap;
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
                        MoveWindow(Row.Label, Margin, Y, LabelWidth, Height, TRUE);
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
                MoveWindow(Error, Margin, Y, Width, GetLineHeight() * 2, TRUE);
                Y += GetLineHeight() * 2 + Gap;
                const int ButtonWidth = std::max(MeasureButton(OkButton), MeasureButton(CancelButton));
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
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
        };

        [[nodiscard]] TArray<FString> GetParameterNames(const FAnimStateMachine& Machine, bool bOnlyNumbers)
        {
            TArray<FString> Names;
            for (const FAnimParameter& One : Machine.Parameters)
            {
                if (!bOnlyNumbers || !One.bFlag)
                {
                    Names.push_back(One.Name.ToString());
                }
            }
            return Names;
        }

        void SetRowText(HWND List, int Row, const FString& Text)
        {
            const LRESULT Current = SendMessageW(List, LB_GETCURSEL, 0, 0);
            SendMessageW(List, LB_DELETESTRING, static_cast<WPARAM>(Row), 0);
            SendMessageW(List, LB_INSERTSTRING, static_cast<WPARAM>(Row), reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
            SendMessageW(List, LB_SETCURSEL, static_cast<WPARAM>(Current), 0);
        }

        // --- Estado -------------------------------------------------------------------------------------
        class FStateDialog final : public FAnimFormDialog
        {
        public:
            FStateDialog(const FAnimStateMachine& InMachine, const TArray<FString>& InClips, const FAnimState& InValue, const TAnimApply<FAnimState>& InApply)
                : Machine(InMachine), Clips(InClips), Value(InValue), Apply(InApply)
            {
            }
            bool Open(HWND Owner, HFONT InFont, const FString& Title)
            {
                return Run(Owner, InFont, Title,
                           FARO_TEXT("Animacion", "DlgEstadoAyuda",
                                     "Un estado reproduce un clip. Con varios clips los mezcla según un parámetro: cada clip lleva el valor en el que se ve solo, y entre dos "
                                     "valores se ve una mezcla de los dos. Por ejemplo, Andar en 150 y Correr en 420, según Velocidad. Elige un clip en la lista para cambiar "
                                     "su nombre o su valor en los campos de debajo.")
                               .ToString());
            }

        private:
            enum EId
            {
                IdName = 101,
                IdList,
                IdClip,
                IdPosition,
                IdAdd,
                IdRemove,
                IdParameter,
                IdRate,
                IdLoop,
                IdMatch,
                IdDecorative,
            };

            void CreateControls() override
            {
                NameField = AddEdit(IdName, FARO_TEXT("Animacion", "DlgNombre", "&Nombre:"), Value.Name);
                List = AddList(IdList, FARO_TEXT("Animacion", "DlgClips", "&Clips del estado:"));
                Clip = AddCombo(IdClip, FARO_TEXT("Animacion", "DlgClipElegido", "C&lip elegido:"), Clips, FString(), Clips.empty());
                Position = AddNumber(IdPosition, FARO_TEXT("Animacion", "DlgValorClip", "&Valor en el que se ve solo:"), 0.0f, 10.0f);
                AddButtons({{IdAdd, FARO_TEXT("Animacion", "DlgAnadirClip", "&Añadir clip")}, {IdRemove, FARO_TEXT("Animacion", "DlgQuitarClip", "&Quitar clip")}});
                TArray<FString> Names = GetParameterNames(Machine, true);
                Names.insert(Names.begin(), GetNone());
                Parameter = AddCombo(IdParameter, FARO_TEXT("Animacion", "DlgParametroMezcla", "&Parámetro que lo mueve:"), Names,
                                     Value.Parameter.IsNone() ? GetNone() : Value.Parameter.ToString());
                Rate = AddNumber(IdRate, FARO_TEXT("Animacion", "DlgVelocidad", "Velocidad de &reproducción:"), Value.PlayRate, 0.1f);
                Loop = AddCheck(IdLoop, FARO_TEXT("Animacion", "DlgBucle", "Repetir en &bucle"), Value.bLoop);
                Match = AddCheck(IdMatch, FARO_TEXT("Animacion", "DlgRitmo", "El ritmo &sigue al parámetro, para que los pies no patinen"), Value.bMatchRate);
                Decorative = AddCheck(IdDecorative, FARO_TEXT("Animacion", "DlgAdorno", "Es un a&dorno: se queda quieto con «reducir animaciones»"), Value.bDecorative);
                AddFooter();
                for (const FAnimSample& Sample : Value.Samples)
                {
                    SendMessageW(List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(DescribeSample(Sample).ToWide().c_str()));
                }
                SelectSample(0);
            }

            [[nodiscard]] static FString GetNone() { return FARO_TEXT("Editor", "DisNinguno", "(ninguno)").ToString(); }
            [[nodiscard]] static FString DescribeSample(const FAnimSample& Sample)
            {
                return FormatText(FARO_TEXT("Animacion", "Muestra", "{} en {}"),
                                  Sample.Clip.IsEmpty() ? FARO_TEXT("Animacion", "SinClip", "(sin clip)").ToString() : Sample.Clip, FormatAnimNumber(Sample.Position));
            }
            [[nodiscard]] FAnimSample* GetSample()
            {
                const LRESULT Row = SendMessageW(List, LB_GETCURSEL, 0, 0);
                return Row >= 0 && static_cast<size_t>(Row) < Value.Samples.size() ? &Value.Samples[static_cast<size_t>(Row)] : nullptr;
            }

            void SelectSample(int Row)
            {
                SendMessageW(List, LB_SETCURSEL, static_cast<WPARAM>(std::min(Row, static_cast<int>(Value.Samples.size()) - 1)), 0);
                const FAnimSample* const Sample = GetSample();
                bSyncing = true;
                FillCombo(Clip, Clips, Sample != nullptr ? Sample->Clip : FString());
                SetWindowTextW(Position, Sample != nullptr ? FormatAnimNumber(Sample->Position).ToWide().c_str() : L"");
                bSyncing = false;
                SetRowEnabled(Clip, Sample != nullptr);
                SetRowEnabled(Position, Sample != nullptr);
                SetEnabled(GetDlgItem(Window, IdRemove), Sample != nullptr, GetDlgItem(Window, IdAdd));
            }

            void OnControl(int Id, int Code) override
            {
                FAnimSample* const Sample = GetSample();
                if (Id == IdList && Code == LBN_SELCHANGE)
                {
                    SelectSample(static_cast<int>(SendMessageW(List, LB_GETCURSEL, 0, 0)));
                }
                else if (Sample != nullptr && ((Id == IdClip && (Code == CBN_SELCHANGE || Code == CBN_EDITCHANGE)) || (Id == IdPosition && Code == EN_CHANGE)))
                {
                    Sample->Clip = GetComboText(Clip);
                    ReadNumber(Position, Sample->Position); // a medio escribir se queda el de antes; Aceptar lo comprueba
                    SetRowText(List, static_cast<int>(SendMessageW(List, LB_GETCURSEL, 0, 0)), DescribeSample(*Sample));
                }
                else if (Id == IdAdd)
                {
                    // El primer clip que aún no está, un poco más allá del último valor.
                    const auto Free = std::ranges::find_if(Clips, [this](const FString& One) { return std::ranges::find(Value.Samples, One, &FAnimSample::Clip) == Value.Samples.end(); });
                    float Last = -100.0f;
                    for (const FAnimSample& One : Value.Samples)
                    {
                        Last = std::max(Last, One.Position);
                    }
                    Value.Samples.push_back({Free != Clips.end() ? *Free : Clips.empty() ? FString() : Clips.front(), Last + 100.0f});
                    const FString Text = DescribeSample(Value.Samples.back());
                    SendMessageW(List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
                    SelectSample(static_cast<int>(Value.Samples.size()) - 1);
                    SetFocus(Clip); // lo siguiente es elegir cuál
                    SayLater(FormatText(FARO_TEXT("Animacion", "DlgAnadido", "Añadido {}."), Text));
                }
                else if (Id == IdRemove && Sample != nullptr)
                {
                    const auto Row = static_cast<int>(SendMessageW(List, LB_GETCURSEL, 0, 0));
                    const FString Text = DescribeSample(*Sample);
                    Value.Samples.erase(Value.Samples.begin() + Row);
                    SendMessageW(List, LB_DELETESTRING, static_cast<WPARAM>(Row), 0);
                    SelectSample(Row);
                    SayRemoved(Text, Value.Samples.empty());
                }
            }

            bool Accept() override
            {
                float Unused = 0.0f;
                if (GetSample() != nullptr && !RequireNumber(Position, -1000000.0f, 1000000.0f, Unused))
                {
                    return false;
                }
                if (!RequireNumber(Rate, 0.0f, 10.0f, Value.PlayRate))
                {
                    return false;
                }
                Value.Name = GetText(NameField);
                const int Chosen = GetIndex(Parameter);
                Value.Parameter = Chosen > 0 ? FName(GetComboText(Parameter).View()) : FName();
                Value.bLoop = IsChecked(Loop);
                Value.bMatchRate = IsChecked(Match);
                Value.bDecorative = IsChecked(Decorative);
                const FString Problem = Apply(Value);
                if (Problem.IsEmpty())
                {
                    return true;
                }
                // Al campo que falla, en el mismo orden en que se comprueban.
                const FAnimState* const Same = Machine.FindStateByName(Value.Name.View());
                if (Value.Name.IsEmpty() || (Same != nullptr && Same->Id != Value.Id))
                {
                    Complain(NameField, Problem);
                    return false;
                }
                for (size_t Index = 1; Index < Value.Samples.size(); ++Index)
                {
                    const auto End = Value.Samples.begin() + static_cast<std::ptrdiff_t>(Index);
                    if (std::find_if(Value.Samples.begin(), End, [&](const FAnimSample& One) { return One.Position == End->Position; }) != End)
                    {
                        SelectSample(static_cast<int>(Index));
                        Complain(Position, Problem);
                        return false;
                    }
                }
                Complain(Value.Samples.size() > 1 || Value.bMatchRate ? Parameter : NameField, Problem);
                return false;
            }

            const FAnimStateMachine& Machine;
            const TArray<FString>& Clips;
            FAnimState Value;
            const TAnimApply<FAnimState>& Apply;
            HWND NameField = nullptr;
            HWND List = nullptr;
            HWND Clip = nullptr;
            HWND Position = nullptr;
            HWND Parameter = nullptr;
            HWND Rate = nullptr;
            HWND Loop = nullptr;
            HWND Match = nullptr;
            HWND Decorative = nullptr;
        };

        // --- Transición ---------------------------------------------------------------------------------
        class FTransitionDialog final : public FAnimFormDialog
        {
        public:
            FTransitionDialog(const FAnimStateMachine& InMachine, const FAnimTransition& InValue, const TAnimApply<FAnimTransition>& InApply)
                : Machine(InMachine), Value(InValue), Apply(InApply)
            {
            }
            bool Open(HWND Owner, HFONT InFont, const FString& Title)
            {
                return Run(Owner, InFont, Title,
                           FARO_TEXT("Animacion", "DlgTransicionAyuda",
                                     "Se pasa de un estado al otro cuando se cumplen todas las condiciones. Para que baste con una de varias, crea una transición por cada una. Sin "
                                     "condiciones y sin esperar al final del clip, se pasa enseguida. Elige una condición en la lista para cambiarla en los campos de debajo.")
                               .ToString());
            }

        private:
            enum EId
            {
                IdFrom = 101,
                IdTo,
                IdList,
                IdParameter,
                IdCompare,
                IdValue,
                IdAdd,
                IdRemove,
                IdFinished,
                IdDuration,
                IdKeep,
            };

            void CreateControls() override
            {
                TArray<FString> Names;
                for (const FAnimState& One : Machine.States)
                {
                    Names.push_back(One.Name);
                }
                const auto GetName = [this](int32 Id) { return Machine.FindState(Id) != nullptr ? Machine.FindState(Id)->Name : FString(); };
                From = AddCombo(IdFrom, FARO_TEXT("Animacion", "DlgDesde", "&Desde:"), Names, GetName(Value.From));
                To = AddCombo(IdTo, FARO_TEXT("Animacion", "DlgHasta", "&A:"), Names, GetName(Value.To));
                List = AddList(IdList, FARO_TEXT("Animacion", "DlgCondiciones", "&Condiciones, todas a la vez:"));
                Parameter = AddCombo(IdParameter, FARO_TEXT("Animacion", "DlgParametro", "&Parámetro:"), GetParameterNames(Machine, false), FString());
                Compare = AddCombo(IdCompare, FARO_TEXT("Animacion", "DlgComparacion", "Co&mparación:"), {}, FString());
                Number = AddNumber(IdValue, FARO_TEXT("Animacion", "DlgValor", "&Valor:"), 0.0f, 10.0f);
                AddButtons({{IdAdd, FARO_TEXT("Animacion", "DlgAnadirCondicion", "Añadir condic&ión")},
                            {IdRemove, FARO_TEXT("Animacion", "DlgQuitarCondicion", "&Quitar condición")}});
                Finished = AddCheck(IdFinished, FARO_TEXT("Animacion", "DlgAlTerminar", "&Esperar a que termine el clip"), Value.bWhenFinished);
                Duration = AddNumber(IdDuration, FARO_TEXT("Animacion", "DlgFundido", "&Fundido, en segundos:"), Value.Duration, 0.05f);
                Keep = AddCheck(IdKeep, FARO_TEXT("Animacion", "DlgConservar", "Con&servar el paso, como de andar a correr"), Value.bKeepPhase);
                AddFooter();
                for (const FAnimCondition& One : Value.Conditions)
                {
                    SendMessageW(List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(DescribeAnimCondition(One).ToWide().c_str()));
                }
                SelectCondition(0);
                SetEnabled(GetDlgItem(Window, IdAdd), !Machine.Parameters.empty(), List);
            }

            [[nodiscard]] FAnimCondition* GetCondition()
            {
                const LRESULT Row = SendMessageW(List, LB_GETCURSEL, 0, 0);
                return Row >= 0 && static_cast<size_t>(Row) < Value.Conditions.size() ? &Value.Conditions[static_cast<size_t>(Row)] : nullptr;
            }
            [[nodiscard]] static bool IsFlag(const FAnimCondition& Condition)
            {
                return Condition.Compare == EAnimCompare::IsTrue || Condition.Compare == EAnimCompare::IsFalse;
            }

            void SelectCondition(int Row)
            {
                SendMessageW(List, LB_SETCURSEL, static_cast<WPARAM>(std::min(Row, static_cast<int>(Value.Conditions.size()) - 1)), 0);
                ShowCondition();
            }
            void ShowCondition()
            {
                const FAnimCondition* const One = GetCondition();
                const bool bFlag = One != nullptr && IsFlag(*One);
                const FString First = (bFlag ? FARO_TEXT("Animacion", "DlgEsSi", "es sí") : FARO_TEXT("Animacion", "DlgMayor", "mayor que")).ToString();
                const FString Second = (bFlag ? FARO_TEXT("Animacion", "DlgEsNo", "es no") : FARO_TEXT("Animacion", "DlgMenor", "menor que")).ToString();
                bSyncing = true;
                FillCombo(Parameter, GetParameterNames(Machine, false), One != nullptr ? One->Parameter.ToString() : FString());
                FillCombo(Compare, {First, Second},
                          One == nullptr ? FString() : One->Compare == EAnimCompare::Greater || One->Compare == EAnimCompare::IsTrue ? First : Second);
                SetWindowTextW(Number, One != nullptr && !bFlag ? FormatAnimNumber(One->Value).ToWide().c_str() : L"");
                bSyncing = false;
                SetRowEnabled(Parameter, One != nullptr);
                SetRowEnabled(Compare, One != nullptr);
                SetRowEnabled(Number, One != nullptr && !bFlag);
                SetEnabled(GetDlgItem(Window, IdRemove), One != nullptr, GetDlgItem(Window, IdAdd));
            }

            void OnControl(int Id, int Code) override
            {
                FAnimCondition* const One = GetCondition();
                const auto Row = static_cast<int>(SendMessageW(List, LB_GETCURSEL, 0, 0));
                if (Id == IdList && Code == LBN_SELCHANGE)
                {
                    ShowCondition();
                }
                else if (One != nullptr && Id == IdParameter && Code == CBN_SELCHANGE)
                {
                    One->Parameter = FName(GetComboText(Parameter).View());
                    const FAnimParameter* const Found = Machine.FindParameter(One->Parameter);
                    if (Found != nullptr && Found->bFlag != IsFlag(*One))
                    {
                        One->Compare = Found->bFlag ? EAnimCompare::IsTrue : EAnimCompare::Greater; // las que tienen sentido con su tipo
                    }
                    SetRowText(List, Row, DescribeAnimCondition(*One));
                    ShowCondition();
                }
                else if (One != nullptr && ((Id == IdCompare && Code == CBN_SELCHANGE) || (Id == IdValue && Code == EN_CHANGE)))
                {
                    const bool bFirst = GetIndex(Compare) == 0;
                    One->Compare = IsFlag(*One) ? (bFirst ? EAnimCompare::IsTrue : EAnimCompare::IsFalse) : bFirst ? EAnimCompare::Greater : EAnimCompare::Less;
                    ReadNumber(Number, One->Value);
                    SetRowText(List, Row, DescribeAnimCondition(*One));
                }
                else if (Id == IdAdd && !Machine.Parameters.empty())
                {
                    const FAnimParameter& First = Machine.Parameters.front();
                    Value.Conditions.push_back({First.Name, First.bFlag ? EAnimCompare::IsTrue : EAnimCompare::Greater, 0.0f});
                    const FString Text = DescribeAnimCondition(Value.Conditions.back());
                    SendMessageW(List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
                    SelectCondition(static_cast<int>(Value.Conditions.size()) - 1);
                    SetFocus(Parameter);
                    SayLater(FormatText(FARO_TEXT("Animacion", "DlgAnadido", "Añadido {}."), Text));
                }
                else if (Id == IdRemove && One != nullptr)
                {
                    const FString Text = DescribeAnimCondition(*One);
                    Value.Conditions.erase(Value.Conditions.begin() + Row);
                    SendMessageW(List, LB_DELETESTRING, static_cast<WPARAM>(Row), 0);
                    SelectCondition(Row);
                    SayRemoved(Text, Value.Conditions.empty());
                }
            }

            bool Accept() override
            {
                float Unused = 0.0f;
                const FAnimCondition* const One = GetCondition();
                if ((One != nullptr && !IsFlag(*One) && !RequireNumber(Number, -1000000.0f, 1000000.0f, Unused)) || !RequireNumber(Duration, 0.0f, 10.0f, Value.Duration))
                {
                    return false;
                }
                const auto GetId = [this](HWND Combo)
                {
                    const int Index = GetIndex(Combo);
                    return Index >= 0 && static_cast<size_t>(Index) < Machine.States.size() ? Machine.States[static_cast<size_t>(Index)].Id : 0;
                };
                Value.From = GetId(From);
                Value.To = GetId(To);
                Value.bWhenFinished = IsChecked(Finished);
                Value.bKeepPhase = IsChecked(Keep);
                const FString Problem = Apply(Value);
                if (!Problem.IsEmpty())
                {
                    Complain(Value.From == 0 || Value.To == 0 || Value.From == Value.To ? To : List, Problem);
                }
                return Problem.IsEmpty();
            }

            const FAnimStateMachine& Machine;
            FAnimTransition Value;
            const TAnimApply<FAnimTransition>& Apply;
            HWND From = nullptr;
            HWND To = nullptr;
            HWND List = nullptr;
            HWND Parameter = nullptr;
            HWND Compare = nullptr;
            HWND Number = nullptr;
            HWND Finished = nullptr;
            HWND Duration = nullptr;
            HWND Keep = nullptr;
        };

        // --- Aviso --------------------------------------------------------------------------------------
        class FNotifyDialog final : public FAnimFormDialog
        {
        public:
            FNotifyDialog(const TArray<FString>& InClips, const TArray<FString>& InSounds, const FAnimNotify& InValue, const TAnimApply<FAnimNotify>& InApply)
                : Clips(InClips), Sounds(InSounds), Value(InValue), Apply(InApply)
            {
            }
            bool Open(HWND Owner, HFONT InFont, const FString& Title)
            {
                return Run(Owner, InFont, Title,
                           FARO_TEXT("Animacion", "DlgAvisoAyuda",
                                     "Un aviso ocurre en un momento de un clip, como al apoyar el pie. Puede sonar, y además ejecuta el evento del grafo del actor que se llame igual. "
                                     "El momento va de 0, el principio del clip, a 100, el final. El subtítulo dice con palabras lo que se oye, para quien no lo oye.")
                               .ToString());
            }

        private:
            void CreateControls() override
            {
                NameField = AddEdit(101, FARO_TEXT("Animacion", "DlgNombre", "&Nombre:"), Value.Name.ToString());
                Clip = AddCombo(102, FARO_TEXT("Animacion", "DlgClip", "&Clip:"), Clips, Value.Clip, Clips.empty());
                Moment = AddNumber(103, FARO_TEXT("Animacion", "DlgMomento", "&Momento, en % del clip:"), std::round(Value.Phase * 1000.0f) / 10.0f, 5.0f);
                TArray<FString> Items = Sounds;
                const FString None = FARO_TEXT("Editor", "DisNinguno", "(ninguno)").ToString();
                Items.insert(Items.begin(), None);
                Sound = AddCombo(104, FARO_TEXT("Animacion", "DlgSonido", "&Sonido:"), Items, Value.Sound.IsEmpty() ? None : Value.Sound);
                Volume = AddNumber(105, FARO_TEXT("Animacion", "DlgVolumen", "&Volumen, en %:"), std::round(Value.Volume * 100.0f), 10.0f);
                Subtitle = AddEdit(106, FARO_TEXT("Animacion", "DlgSubtitulo", "S&ubtítulo, si hace falta:"), Value.Subtitle);
                AddFooter();
            }

            bool Accept() override
            {
                float Percent = 0.0f;
                float Loudness = 0.0f;
                if (!RequireNumber(Moment, 0.0f, 100.0f, Percent) || !RequireNumber(Volume, 0.0f, 100.0f, Loudness))
                {
                    return false;
                }
                const FString Name = GetText(NameField);
                Value.Name = Name.IsEmpty() ? FName() : FName(Name.View());
                Value.Clip = GetComboText(Clip);
                Value.Phase = Percent / 100.0f;
                Value.Sound = GetIndex(Sound) > 0 ? GetComboText(Sound) : FString();
                Value.Volume = Loudness / 100.0f;
                Value.Subtitle = GetText(Subtitle);
                const FString Problem = Apply(Value);
                if (!Problem.IsEmpty())
                {
                    Complain(Name.IsEmpty() ? NameField : Clip, Problem);
                }
                return Problem.IsEmpty();
            }

            const TArray<FString>& Clips;
            const TArray<FString>& Sounds;
            FAnimNotify Value;
            const TAnimApply<FAnimNotify>& Apply;
            HWND NameField = nullptr;
            HWND Clip = nullptr;
            HWND Moment = nullptr;
            HWND Sound = nullptr;
            HWND Volume = nullptr;
            HWND Subtitle = nullptr;
        };

        // --- Parámetro ----------------------------------------------------------------------------------
        class FParameterDialog final : public FAnimFormDialog
        {
        public:
            FParameterDialog(const FAnimParameter& InValue, const TAnimApply<FAnimParameter>& InApply) : Value(InValue), Apply(InApply) {}
            bool Open(HWND Owner, HFONT InFont, const FString& Title)
            {
                return Run(Owner, InFont, Title,
                           FARO_TEXT("Animacion", "DlgParametroAyuda",
                                     "Un parámetro es lo que el juego le cuenta a la máquina. Velocidad, VelocidadVertical, EnElAire y Agachado se rellenan solos con el movimiento "
                                     "del personaje. Los demás los pone el juego, desde C++ o desde un grafo.")
                               .ToString());
            }

        private:
            void CreateControls() override
            {
                NameField = AddEdit(101, FARO_TEXT("Animacion", "DlgNombre", "&Nombre:"), Value.Name.ToString());
                const FString Number = FARO_TEXT("Animacion", "DlgTipoNumero", "número").ToString();
                const FString Flag = FARO_TEXT("Animacion", "DlgTipoSiNo", "sí o no").ToString();
                Type = AddCombo(102, FARO_TEXT("Animacion", "DlgTipo", "&Tipo:"), {Number, Flag}, Value.bFlag ? Flag : Number);
                Default = AddNumber(103, FARO_TEXT("Animacion", "DlgInicial", "&Valor inicial:"), Value.bFlag ? 0.0f : Value.Default, 1.0f);
                Yes = AddCheck(104, FARO_TEXT("Animacion", "DlgEmpiezaSi", "&Empieza en sí"), Value.bFlag && Value.Default != 0.0f);
                AddFooter();
                Update();
            }
            void Update()
            {
                SetRowEnabled(Default, GetIndex(Type) == 0);
                SetRowEnabled(Yes, GetIndex(Type) == 1);
            }
            void OnControl(int Id, int Code) override
            {
                if (Id == 102 && Code == CBN_SELCHANGE)
                {
                    Update();
                }
            }

            bool Accept() override
            {
                const bool bTypeChanged = !OldName.IsNone() && (GetIndex(Type) == 1) != bOldFlag;
                Value.bFlag = GetIndex(Type) == 1;
                if (!Value.bFlag && !RequireNumber(Default, -1000000.0f, 1000000.0f, Value.Default))
                {
                    return false;
                }
                if (Value.bFlag)
                {
                    Value.Default = IsChecked(Yes) ? 1.0f : 0.0f;
                }
                const FString Name = GetText(NameField);
                Value.Name = Name.IsEmpty() ? FName() : FName(Name.View());
                const FString Problem = Apply(Value);
                if (!Problem.IsEmpty())
                {
                    Complain(bTypeChanged && Value.Name == OldName ? Type : NameField, Problem);
                }
                return Problem.IsEmpty();
            }

            FAnimParameter Value;
            const FName OldName = Value.Name;
            const bool bOldFlag = Value.bFlag;
            const TAnimApply<FAnimParameter>& Apply;
            HWND NameField = nullptr;
            HWND Type = nullptr;
            HWND Default = nullptr;
            HWND Yes = nullptr;
        };
    }

    bool RunAnimStateDialog(HWND Owner, HFONT Font, const FString& Title, const FAnimStateMachine& Machine, const TArray<FString>& Clips, const FAnimState& Value,
                            const TAnimApply<FAnimState>& Apply)
    {
        return FStateDialog(Machine, Clips, Value, Apply).Open(Owner, Font, Title);
    }
    bool RunAnimTransitionDialog(HWND Owner, HFONT Font, const FString& Title, const FAnimStateMachine& Machine, const FAnimTransition& Value,
                                 const TAnimApply<FAnimTransition>& Apply)
    {
        return FTransitionDialog(Machine, Value, Apply).Open(Owner, Font, Title);
    }
    bool RunAnimNotifyDialog(HWND Owner, HFONT Font, const FString& Title, const TArray<FString>& Clips, const TArray<FString>& Sounds, const FAnimNotify& Value,
                             const TAnimApply<FAnimNotify>& Apply)
    {
        return FNotifyDialog(Clips, Sounds, Value, Apply).Open(Owner, Font, Title);
    }
    bool RunAnimParameterDialog(HWND Owner, HFONT Font, const FString& Title, const FAnimParameter& Value, const TAnimApply<FAnimParameter>& Apply)
    {
        return FParameterDialog(Value, Apply).Open(Owner, Font, Title);
    }
}
