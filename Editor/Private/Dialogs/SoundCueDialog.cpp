// SoundCueDialog.cpp — ver SoundCueDialog.h.
#include "Dialogs/SoundCueDialog.h"

#include <commctrl.h>

#include <cmath>

#include "AccessibleControls.h"
#include "Dialogs/ModalDialog.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    using namespace Faro::Audio;

    namespace
    {
        enum EControlId : int
        {
            IdTree = 101,
            IdAddSound,
            IdAddGroup,
            IdRemove,
            IdUp,
            IdDown,
            IdType,
            IdChangeSound,
            IdMin,
            IdMax,
            IdVolume,
            IdDescription,
            IdListen,
        };

        // Lo que puede ser un grupo, en el orden de su lista.
        constexpr ESoundCueNode GroupTypes[] = {ESoundCueNode::Random, ESoundCueNode::Pitch, ESoundCueNode::Concatenate};

        class FSoundCueDialog final : public FModalDialog
        {
        public:
            bool Open(HWND Owner, const FSoundCueDialogDesc& InDesc, FSoundCue& InOutCue, HFONT InFont)
            {
                Desc = &InDesc;
                Cue = InOutCue;
                const bool bConfirmed =
                    Run(Owner, InFont, FormatText(FARO_TEXT("Editor", "CueTitulo", "Sound Cue {}"), InDesc.Name),
                        FARO_TEXT("Editor", "CueAyuda",
                                  "Un Sound Cue combina sonidos para que no suene siempre igual. El árbol tiene grupos y sonidos. Un grupo puede elegir "
                                  "uno al azar, tocarlos seguidos o cambiar el tono de lo que contiene.\n\n"
                                  "En el árbol: las flechas recorren las piezas, Supr quita la elegida, Alt+Arriba y Alt+Abajo la cambian de orden y "
                                  "Espacio escucha el cue o lo para. Cada cosa tiene también su botón.\n\n"
                                  "Lo que se añade entra en el grupo elegido o, si es un sonido, detrás de él.")
                            .ToString());
                if (!bConfirmed || Cue == InOutCue)
                {
                    return false;
                }
                InOutCue = Cue;
                return true;
            }

        private:
            void CreateControls() override
            {
                TreeLabel = CreateLabel(FARO_TEXT("Editor", "CuePiezas", "&Piezas:"));
                Tree = CreateControl(WC_TREEVIEWW, WS_TABSTOP | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS, WS_EX_CLIENTEDGE, IdTree,
                                     FString());
                AccessibilityKit::SetAccessibleName(Tree, FARO_TEXT("Editor", "CuePiezasNombre", "Piezas").ToString());
                AddSound = CreateButton(IdAddSound, FARO_TEXT("Editor", "CueAnadirSonido", "Añadir &sonido..."));
                AddGroup = CreateButton(IdAddGroup, FARO_TEXT("Editor", "CueAnadirGrupo", "Añadir &grupo"));
                Remove = CreateButton(IdRemove, FARO_TEXT("Editor", "CueQuitar", "&Quitar"));
                Up = CreateButton(IdUp, FARO_TEXT("Editor", "CueSubir", "Más a&rriba"));
                Down = CreateButton(IdDown, FARO_TEXT("Editor", "CueBajar", "Más a&bajo"));

                TypeLabel = CreateLabel(FARO_TEXT("Editor", "CueTipo", "&Tipo de grupo:"));
                Type = CreateCombo(IdType, FARO_TEXT("Editor", "CueTipoNombre", "Tipo de grupo"),
                                   FARO_TEXT("Editor", "CueTipoAyuda", "Aleatorio elige una de sus piezas cada vez, sin repetir la anterior. Tono cambia lo "
                                                                       "agudo de su única pieza. Concatenar toca todas en orden."));
                for (const ESoundCueNode Value : GroupTypes)
                {
                    AddItem(Type, GetSoundCueNodeDisplayName(Value).ToString());
                }
                ChangeSound = CreateButton(IdChangeSound, FARO_TEXT("Editor", "CueCambiarSonido", "&Cambiar el sonido..."));
                MinLabel = CreateLabel(FARO_TEXT("Editor", "CueMinimo", "To&no mínimo, en semitonos:"));
                Min = CreateCombo(IdMin, FARO_TEXT("Editor", "CueMinimoNombre", "Tono mínimo, en semitonos"),
                                  FARO_TEXT("Editor", "CueTonoAyuda", "Doce semitonos son una octava. Los negativos son más graves."));
                MaxLabel = CreateLabel(FARO_TEXT("Editor", "CueMaximo", "Tono má&ximo, en semitonos:"));
                Max = CreateCombo(IdMax, FARO_TEXT("Editor", "CueMaximoNombre", "Tono máximo, en semitonos"),
                                  FARO_TEXT("Editor", "CueTonoAyuda", "Doce semitonos son una octava. Los negativos son más graves."));
                VolumeLabel = CreateLabel(FARO_TEXT("Editor", "CueVolumen", "&Volumen, por ciento:"));
                Volume = CreateCombo(IdVolume, FARO_TEXT("Editor", "CueVolumenNombre", "Volumen, por ciento"),
                                     FARO_TEXT("Editor", "CueVolumenAyuda", "De la pieza elegida y de todo lo que contiene."));

                // Un cuadro de solo lectura, no una etiqueta: se llega con Tab, se relee por partes y se desplaza.
                Description = CreateReadOnlyText(IdDescription, FARO_TEXT("Editor", "CueDescripcionNombre", "Descripción del cue"));
                // Lo que se anuncia y no se deduce mirando: por qué no se ha podido, o por qué no suena.
                Status = CreateControl(L"Static", SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 0, -1, FString());
                Listen = CreateButton(IdListen, FARO_TEXT("Editor", "CueEscuchar", "&Escuchar o parar"));
                OkButton = CreateButton(IDOK, FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar"), true);
                CancelButton = CreateButton(IDCANCEL, FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar"));
                Rebuild({});
            }

            HWND CreateCombo(int Id, const FText& Name, const FText& Help) const
            {
                HWND Combo = CreateControl(WC_COMBOBOXW, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, Id, FString());
                AccessibilityKit::SetAccessibleName(Combo, Name.ToString());
                AccessibilityKit::SetContextHelp(Combo, Help.ToString());
                return Combo;
            }

            static void AddItem(HWND Combo, const FString& Text) { SendMessageW(Combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.ToWide().c_str())); }

            SIZE LayoutControls() override
            {
                const int Margin = GetMargin();
                const int Gap = GetGap();
                const int Line = GetLineHeight();
                const int RowHeight = GetRowHeight();
                int LabelWidth = 0;
                for (const HWND Label : {TypeLabel, MinLabel, MaxLabel, VolumeLabel})
                {
                    LabelWidth = std::max(LabelWidth, MeasureText(Label));
                }
                int SideWidth = 0;
                for (const HWND Button : {AddSound, AddGroup, Remove, Up, Down})
                {
                    SideWidth = std::max(SideWidth, MeasureButton(Button));
                }
                const int ButtonWidth = std::max(MeasureButton(OkButton), MeasureButton(CancelButton));
                const int TreeWidth = std::max(Px(380.0f), LabelWidth + Gap + std::max(Px(180.0f), Line * 6));
                // Si la pantalla no da para más, cede el árbol: se desplaza de lado y los botones quedan enteros.
                const int Width = std::min(std::max(TreeWidth + Gap + SideWidth, MeasureButton(Listen) + ButtonWidth * 2 + Gap * 2), GetMaxClientWidth() - Margin * 2);

                int Y = Margin;
                MoveWindow(TreeLabel, Margin, Y, Width, Line, TRUE);
                Y += Line + Gap / 2;
                const int TreeHeight = std::max(Px(200.0f), RowHeight * 5 + Gap * 4);
                MoveWindow(Tree, Margin, Y, Width - Gap - SideWidth, TreeHeight, TRUE);
                int SideY = Y;
                for (const HWND Button : {AddSound, AddGroup, Remove, Up, Down})
                {
                    MoveWindow(Button, Margin + Width - SideWidth, SideY, SideWidth, RowHeight, TRUE);
                    SideY += RowHeight + Gap;
                }
                Y += TreeHeight + Gap;
                const int FieldX = Margin + LabelWidth + Gap;
                const int FieldWidth = std::min(std::max(Px(180.0f), Line * 6), Width - LabelWidth - Gap); // que «Concatenar» quepa con texto grande
                const auto PlaceRow = [&](HWND Label, HWND Combo)
                {
                    MoveWindow(Label, Margin, Y, LabelWidth, RowHeight, TRUE);
                    MoveWindow(Combo, FieldX, Y, FieldWidth, RowHeight * 9, TRUE);
                    Y += RowHeight + Gap;
                };
                PlaceRow(TypeLabel, Type);
                MoveWindow(ChangeSound, FieldX, Y, std::max(FieldWidth, MeasureButton(ChangeSound)), RowHeight, TRUE);
                Y += RowHeight + Gap;
                PlaceRow(MinLabel, Min);
                PlaceRow(MaxLabel, Max);
                PlaceRow(VolumeLabel, Volume);
                MoveWindow(Description, Margin, Y, Width, Line * 3 + Px(8.0f), TRUE);
                Y += Line * 3 + Px(8.0f) + Gap;
                MoveWindow(Status, Margin, Y, Width, Line * 2, TRUE);
                Y += Line * 2 + Gap;
                MoveWindow(Listen, Margin, Y, MeasureButton(Listen), RowHeight, TRUE);
                if (MeasureButton(Listen) + ButtonWidth * 2 + Gap * 2 > Width)
                {
                    Y += RowHeight + Gap; // a su propia fila
                }
                MoveWindow(OkButton, Margin + Width - ButtonWidth * 2 - Gap, Y, ButtonWidth, RowHeight, TRUE);
                MoveWindow(CancelButton, Margin + Width - ButtonWidth, Y, ButtonWidth, RowHeight, TRUE);
                return {Width + Margin * 2, Y + RowHeight + Margin};
            }

            // --- Árbol ------------------------------------------------------------------------------
            [[nodiscard]] FSoundCueNode& Current() { return *FindCueNode(Cue, Selected); }

            void InsertNode(const FSoundCueNode& Node, const FCuePath& Path, HTREEITEM Parent, const FCuePath& Wanted, HTREEITEM& OutWanted)
            {
                std::wstring Text = DescribeCueNode(Node, Desc->GetSoundName).ToWide();
                TVINSERTSTRUCTW Insert = {};
                Insert.hParent = Parent;
                Insert.hInsertAfter = TVI_LAST;
                Insert.item.mask = TVIF_TEXT | TVIF_PARAM;
                Insert.item.pszText = Text.data();
                Insert.item.lParam = static_cast<LPARAM>(Paths.size());
                Paths.push_back(Path);
                const auto Item = reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert)));
                if (Path == Wanted)
                {
                    OutWanted = Item;
                }
                for (size_t Index = 0; Index < Node.Children.size(); ++Index)
                {
                    FCuePath ChildPath = Path;
                    ChildPath.push_back(static_cast<int32>(Index));
                    InsertNode(Node.Children[Index], ChildPath, Item, Wanted, OutWanted);
                }
                SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(Item));
            }

            // Rehace el árbol tras un cambio de estructura y deja elegida la pieza Wanted.
            void Rebuild(const FCuePath& Wanted)
            {
                bUpdating = true;
                SendMessageW(Tree, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Tree, TVM_DELETEITEM, 0, reinterpret_cast<LPARAM>(TVI_ROOT));
                Paths.clear();
                HTREEITEM Item = nullptr;
                InsertNode(Cue.Root, {}, TVI_ROOT, Wanted, Item);
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Item));
                SendMessageW(Tree, WM_SETREDRAW, TRUE, 0);
                bUpdating = false;
                Selected = Wanted;
                SetWindowTextW(Status, L"");
                ShowSelected();
            }

            // Un valor de la pieza elegida ha cambiado: su texto y la descripción.
            void RefreshText()
            {
                std::wstring Text = DescribeCueNode(Current(), Desc->GetSoundName).ToWide();
                TVITEMW Item = {};
                Item.mask = TVIF_TEXT | TVIF_HANDLE;
                Item.hItem = reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_GETNEXTITEM, TVGN_CARET, 0));
                Item.pszText = Text.data();
                SendMessageW(Tree, TVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                SetWindowTextW(Description, DescribeCue(Cue, Desc->GetSoundName).ToWide().c_str());
            }

            // --- Valores ------------------------------------------------------------------------------
            // Enteros de First a Last y, si no está entre ellos, también el valor que traía el archivo.
            static void FillNumbers(HWND Combo, TArray<float>& Values, float First, float Last, float Step, float Value)
            {
                Values.clear();
                for (float Number = First; Number <= Last + 0.001f; Number += Step)
                {
                    Values.push_back(Number);
                }
                auto Found = std::find_if(Values.begin(), Values.end(), [Value](float Number) { return std::abs(Number - Value) < 0.001f; });
                if (Found == Values.end())
                {
                    Found = Values.insert(std::lower_bound(Values.begin(), Values.end(), Value), Value);
                }
                const auto Index = Found - Values.begin();
                SendMessageW(Combo, CB_RESETCONTENT, 0, 0);
                for (const float Number : Values)
                {
                    AddItem(Combo, FormatSemitones(Number));
                }
                SendMessageW(Combo, CB_SETCURSEL, static_cast<WPARAM>(Index), 0);
            }

            [[nodiscard]] static float GetNumber(HWND Combo, const TArray<float>& Values)
            {
                const auto Index = SendMessageW(Combo, CB_GETCURSEL, 0, 0);
                return Index >= 0 && static_cast<size_t>(Index) < Values.size() ? Values[static_cast<size_t>(Index)] : 0.0f;
            }

            void ShowSelected()
            {
                const FSoundCueNode& Node = Current();
                const bool bSound = Node.Type == ESoundCueNode::Sound;
                const bool bPitch = Node.Type == ESoundCueNode::Pitch;
                const auto Position = std::find(std::begin(GroupTypes), std::end(GroupTypes), Node.Type) - std::begin(GroupTypes);
                SendMessageW(Type, CB_SETCURSEL, bSound ? static_cast<WPARAM>(-1) : static_cast<WPARAM>(Position), 0);
                FillNumbers(Min, Semitones[0], -FSoundCue::MaxSemitones, FSoundCue::MaxSemitones, 1.0f, bPitch ? Node.MinSemitones : 0.0f);
                FillNumbers(Max, Semitones[1], -FSoundCue::MaxSemitones, FSoundCue::MaxSemitones, 1.0f, bPitch ? Node.MaxSemitones : 0.0f);
                FillNumbers(Volume, Volumes, 0.0f, 100.0f, 5.0f, static_cast<float>(Node.VolumePercent));

                const size_t Siblings = Selected.empty() ? 1 : FindCueNode(Cue, FCuePath(Selected.begin(), Selected.end() - 1))->Children.size();
                for (const auto& [Control, bEnabled] : std::initializer_list<std::pair<HWND, bool>>{
                         {TypeLabel, !bSound},
                         {Type, !bSound},
                         {ChangeSound, bSound},
                         {MinLabel, bPitch},
                         {Min, bPitch},
                         {MaxLabel, bPitch},
                         {Max, bPitch},
                         {Remove, !Selected.empty()},
                         {Up, !Selected.empty() && Selected.back() > 0},
                         {Down, !Selected.empty() && static_cast<size_t>(Selected.back()) + 1 < Siblings},
                     })
                {
                    SetEnabled(Control, bEnabled, Tree);
                }
                SetWindowTextW(Description, DescribeCue(Cue, Desc->GetSoundName).ToWide().c_str());
            }

            // A la vista y dicho.
            void Report(const FString& Text, bool bError, bool bLater = false)
            {
                SetWindowTextW(Status, Text.ToWide().c_str());
                const auto Sign = bError ? AccessibilityKit::EAnnounceCue::Error : AccessibilityKit::EAnnounceCue::None;
                bLater ? SayLater(Text, Sign) : Say(Text, Sign);
            }

            // --- Órdenes ------------------------------------------------------------------------------
            // bLater: se viene de otro diálogo.
            void Add(FSoundCueNode Node, bool bLater = false)
            {
                const FString Name = DescribeCueNode(Node, Desc->GetSoundName);
                FString Error;
                const std::optional<FCuePath> Path = AddCueNode(Cue, Selected, std::move(Node), &Error);
                if (!Path.has_value())
                {
                    const FString Text =
                        Error.IsEmpty() ? FARO_TEXT("Editor", "CueNoCabe",
                                                    "Aquí no cabe otra pieza. Un grupo de tono solo admite una: elige otro grupo o cámbiale el tipo.")
                                              .ToString()
                                        : FormatText(FARO_TEXT("Editor", "CueNoAnadida", "No se ha añadido: {}"), Error);
                    Report(Text, true, bLater);
                    return;
                }
                Rebuild(*Path);
                const FCuePath Parent(Path->begin(), Path->end() - 1);
                const FString Text = FormatText(FARO_TEXT("Editor", "CueAnadida", "Añadido {} dentro de {}."), Name,
                                                GetSoundCueNodeDisplayName(FindCueNode(Cue, Parent)->Type));
                bLater ? SayLater(Text) : Say(Text);
            }

            void RemoveSelected()
            {
                const FString Name = DescribeCueNode(Current(), Desc->GetSoundName);
                if (!RemoveCueNode(Cue, Selected))
                {
                    Report(FARO_TEXT("Editor", "CueRaiz", "El primer grupo no se puede quitar: contiene todo lo demás.").ToString(), true);
                    return;
                }
                // La que ocupa su sitio, la anterior o el grupo.
                FCuePath Next = Selected;
                if (FindCueNode(Cue, Next) == nullptr && --Next.back() < 0)
                {
                    Next.pop_back();
                }
                Rebuild(Next);
                Say(FormatText(FARO_TEXT("Editor", "CueQuitada", "Quitado {}."), Name));
            }

            void Move(int32 Delta)
            {
                FCuePath Path = Selected;
                if (!MoveCueNode(Cue, Path, Delta))
                {
                    Report(FARO_TEXT("Editor", "CueNoMueve", "No se puede mover más en esa dirección.").ToString(), false);
                    return;
                }
                Rebuild(Path);
                const size_t Count = FindCueNode(Cue, FCuePath(Path.begin(), Path.end() - 1))->Children.size();
                Say(FormatText(FARO_TEXT("Editor", "CueMovida", "Ahora es la {} de {}."), Path.back() + 1, Count));
            }

            void ChangeType()
            {
                const auto Index = SendMessageW(Type, CB_GETCURSEL, 0, 0);
                if (Index < 0 || GroupTypes[Index] == Current().Type)
                {
                    return;
                }
                if (!ChangeCueNodeType(Cue, Selected, GroupTypes[Index]))
                {
                    ShowSelected();
                    Report(FARO_TEXT("Editor", "CueTonoUnaPieza", "Un grupo de tono solo admite una pieza, y este tiene varias.").ToString(), true);
                    return;
                }
                RefreshText();
                ShowSelected();
            }

            void PlayOrStop()
            {
                if (const FString Text = Desc->Listen(Cue); !Text.IsEmpty())
                {
                    Report(Text, false);
                }
            }

            void OnCommand(int Id, int Code) override
            {
                const bool bChosen = Code == CBN_SELCHANGE;
                if (bChosen || Id == IdAddSound || Id == IdAddGroup || Id == IdRemove || Id == IdUp || Id == IdDown || Id == IdChangeSound || Id == IdListen)
                {
                    SetWindowTextW(Status, L""); // era de lo anterior
                }
                switch (Id)
                {
                case IDOK:
                case IDCANCEL: Close(Id == IDOK); break;
                case IdAddSound:
                    if (const std::optional<FGuid> Sound = PickSound())
                    {
                        Add({.Type = ESoundCueNode::Sound, .Sound = *Sound}, true);
                    }
                    break;
                case IdAddGroup: Add({.Type = ESoundCueNode::Random}); break;
                case IdRemove: RemoveSelected(); break;
                case IdUp: Move(-1); break;
                case IdDown: Move(1); break;
                case IdChangeSound:
                    if (const std::optional<FGuid> Sound = PickSound())
                    {
                        Current().Sound = *Sound;
                        RefreshText();
                        SayLater(FormatText(FARO_TEXT("Editor", "CueSonidoCambiado", "Sonido cambiado a {}."), DescribeCueNode(Current(), Desc->GetSoundName)));
                    }
                    break;
                case IdType:
                    if (bChosen)
                    {
                        ChangeType();
                    }
                    break;
                case IdMin:
                case IdMax:
                    if (bChosen)
                    {
                        // Si se cruzan, el otro límite acompaña.
                        FSoundCueNode& Node = Current();
                        (Id == IdMin ? Node.MinSemitones : Node.MaxSemitones) = GetNumber(Id == IdMin ? Min : Max, Semitones[Id == IdMin ? 0 : 1]);
                        if (Node.MinSemitones > Node.MaxSemitones)
                        {
                            (Id == IdMin ? Node.MaxSemitones : Node.MinSemitones) = Id == IdMin ? Node.MinSemitones : Node.MaxSemitones;
                            FillNumbers(Id == IdMin ? Max : Min, Semitones[Id == IdMin ? 1 : 0], -FSoundCue::MaxSemitones, FSoundCue::MaxSemitones, 1.0f,
                                        Id == IdMin ? Node.MaxSemitones : Node.MinSemitones);
                            SayLater(Id == IdMin
                                         ? FormatText(FARO_TEXT("Editor", "CueMaximoAcompana", "El máximo pasa a {} semitonos."), FormatSemitones(Node.MaxSemitones))
                                         : FormatText(FARO_TEXT("Editor", "CueMinimoAcompana", "El mínimo pasa a {} semitonos."), FormatSemitones(Node.MinSemitones)));
                        }
                        RefreshText();
                    }
                    break;
                case IdVolume:
                    if (bChosen)
                    {
                        Current().VolumePercent = static_cast<int32>(GetNumber(Volume, Volumes));
                        RefreshText();
                    }
                    break;
                case IdListen: PlayOrStop(); break;
                default: break;
                }
            }

            [[nodiscard]] std::optional<FGuid> PickSound() const
            {
                const HWND Focus = GetFocus();
                std::optional<FGuid> Result = Desc->PickSound(Window);
                SetFocus(Focus);
                return Result;
            }

            void OnNotify(const NMHDR& Header) override
            {
                if (Header.hwndFrom == Tree && Header.code == TVN_SELCHANGEDW && !bUpdating)
                {
                    const auto& Change = reinterpret_cast<const NMTREEVIEWW&>(Header);
                    if (const auto Index = static_cast<size_t>(Change.itemNew.lParam); Change.itemNew.hItem != nullptr && Index < Paths.size())
                    {
                        Selected = Paths[Index];
                        ShowSelected();
                    }
                }
            }

            bool OnKey(HWND Control, UINT Key, bool bAlt, bool bRepeat) override
            {
                if (Control != Tree)
                {
                    return false;
                }
                if (bAlt)
                {
                    if (Key != VK_UP && Key != VK_DOWN)
                    {
                        return false;
                    }
                    Move(Key == VK_UP ? -1 : 1);
                    return true;
                }
                if (Key != VK_DELETE && Key != VK_SPACE)
                {
                    return false;
                }
                if (!bRepeat)
                {
                    if (Key == VK_DELETE)
                    {
                        RemoveSelected();
                    }
                    else
                    {
                        PlayOrStop();
                    }
                }
                return true;
            }

            const FSoundCueDialogDesc* Desc = nullptr;
            FSoundCue Cue;
            FCuePath Selected;
            TArray<FCuePath> Paths; // lParam de cada elemento del árbol
            TArray<float> Semitones[2];
            TArray<float> Volumes;
            bool bUpdating = false;
            HWND TreeLabel = nullptr;
            HWND Tree = nullptr;
            HWND AddSound = nullptr;
            HWND AddGroup = nullptr;
            HWND Remove = nullptr;
            HWND Up = nullptr;
            HWND Down = nullptr;
            HWND TypeLabel = nullptr;
            HWND Type = nullptr;
            HWND ChangeSound = nullptr;
            HWND MinLabel = nullptr;
            HWND Min = nullptr;
            HWND MaxLabel = nullptr;
            HWND Max = nullptr;
            HWND VolumeLabel = nullptr;
            HWND Volume = nullptr;
            HWND Description = nullptr;
            HWND Status = nullptr;
            HWND Listen = nullptr;
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
        };
    }

    bool RunSoundCueDialog(HWND Owner, const FSoundCueDialogDesc& Desc, FSoundCue& InOutCue, HFONT Font)
    {
        FSoundCueDialog Dialog;
        return Dialog.Open(Owner, Desc, InOutCue, Font);
    }
}
