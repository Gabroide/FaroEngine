// OutlinerPanel.cpp — World Outliner: el árbol de actores y carpetas del nivel (etapa 07C).
//
// Qué hay en el árbol y qué se puede hacer con ello lo decide FOutlinerModel. Aquí solo se enseña en un
// TreeView nativo, que ya trae proveedor UIA: rol, nivel, expandido o contraído, posición "1 de 3".
//
// El TreeView de Windows solo sabe tener UN elemento seleccionado. La selección múltiple se añade aquí:
// `Selected` es la lista buena y el estado TVIS_SELECTED de cada elemento se pone según ella (la
// accesibilidad lee ese mismo estado). El elemento con el foco sigue siendo el del control.
//
//   Teclado                          Ratón                 Qué hace
//   Flechas, Inicio, Fin             clic                  elige solo ese
//   Mayús + flechas, Inicio, Fin     Mayús + clic          amplía desde el último elegido solo
//   Ctrl + flechas, Inicio, Fin      (nada)                mueve el foco sin cambiar la selección
//   Ctrl + Espacio                   Ctrl + clic           añade o quita
//   Cortar y Pegar                   arrastrar y soltar    cambia de carpeta o de padre
//
// La selección es la misma que la del viewport: cambiarla en un sitio la cambia en el otro.
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <optional>
#include <string>

#include "AccessibleControls.h"
#include "GameFramework/Actor.h"
#include "Outliner/OutlinerModel.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int IdOutlinerTree = 200;
        constexpr UINT_PTR DragTimerId = 1;
        constexpr UINT DragTimerMs = 100;
        constexpr int DragExpandTicks = 8; // 0,8 s sobre una rama plegada la despliega

        class FOutlinerPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FOutlinerPanel() override
            {
                Context.OutlinerAction = nullptr;
                Context.CanOutlinerAction = nullptr;
                Context.IsOutlinerChecked = nullptr;
                // La ventana sobrevive a esta parte del objeto (la destruye la clase base).
                if (Tree != nullptr && IsWindow(Tree))
                {
                    RemoveWindowSubclass(Tree, TreeProc, 1);
                }
            }

            DWORD Tick(double) override
            {
                // El cambio de nombre se aplica aquí y no en la notificación del control: reordena el
                // árbol, y en ese momento el control aún está usando el elemento editado.
                if (PendingRename)
                {
                    const FPendingRename Pending = std::move(*PendingRename);
                    PendingRename.reset();
                    if (Context.World != nullptr)
                    {
                        Report(GetModel().Rename(Pending.Ref, Pending.Name));
                    }
                }
                Sync();
                return INFINITE;
            }

            // Arrastrando, el teclado solo cancela: con Tab o F6 el foco se iría y Esc ya no llegaría aquí.
            bool HandleDragKey(UINT Key) override
            {
                if (!bDragging)
                {
                    return false;
                }
                if (Key == VK_ESCAPE)
                {
                    EndDrag(false);
                }
                return true;
            }

            bool HandleEscape() override
            {
                if (bDragging)
                {
                    EndDrag(false);
                    return true;
                }
                if (!Cut.empty())
                {
                    Cut.clear();
                    RefreshTree();
                    Context.SetStatus(FARO_TEXT("Editor", "OutCorteCancelado", "Corte cancelado: todo sigue en su sitio.").ToString(), true);
                    return true;
                }
                return false; // Esc sigue siendo "volver al viewport"
            }

        protected:
            void OnCreate() override
            {
                const FString TreeName = FARO_TEXT("Editor", "OutlinerArbol", "Actores del nivel").ToString();
                Label = CreateLabel(TreeName);
                Tree = CreateChild(WC_TREEVIEWW,
                                   WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_EDITLABELS,
                                   0, IdOutlinerTree, TreeName);
                SetWindowSubclass(Tree, TreeProc, 1, reinterpret_cast<DWORD_PTR>(this));
                AccessibilityKit::SetContextHelp(
                    Tree, FARO_TEXT("Editor", "AyudaOutlinerArbol",
                                    "Árbol de actores y carpetas del nivel. Flechas arriba y abajo lo recorren y seleccionan; derecha e izquierda "
                                    "despliegan y pliegan. Mayús con las flechas amplía la selección; Ctrl con las flechas mueve el foco sin "
                                    "cambiarla, y Ctrl+Espacio añade o quita el elemento. Con el ratón: Ctrl+clic, Mayús+clic, y arrastrar para "
                                    "cambiar de carpeta o de padre. Las demás órdenes están en el menú contextual.")
                              .ToString());
                Context.OutlinerAction = [this](EOutlinerAction Action) { OnAction(Action); };
                Context.CanOutlinerAction = [this](EOutlinerAction Action) { return CanAct(Action); };
                Context.IsOutlinerChecked = [this](EOutlinerAction Action) { return IsActionChecked(Action); };
                RefreshTree();
                // Con un elemento elegido desde el principio, al llegar con Tab el lector lee algo.
                if (!Nodes.empty())
                {
                    Selected = {RefAt(0)};
                    Anchor = RefAt(0);
                    MoveCaret(0);
                }
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Width = Inner.right - Inner.left;
                MoveWindow(Label, Inner.left, Inner.top, Width, Line, TRUE);
                MoveWindow(Tree, Inner.left, Inner.top + Line, Width, std::max(0, static_cast<int>(Inner.bottom - Inner.top) - Line),
                           TRUE);
                // Filas más altas que el texto: el marco de foco cabe en la fila sin tapar letras.
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(-1), 0); // la altura de serie para la fuente actual
                const auto Height = static_cast<int>(SendMessageW(Tree, TVM_GETITEMHEIGHT, 0, 0));
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(Height + 2 * Theme::GetFocusThickness(Tree)), 0);
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "OutlinerDescripcion",
                                 "Árbol de los actores del nivel, con sus carpetas y lo que cuelga de cada uno. La selección es la misma que en el "
                                 "viewport.");
            }

            LRESULT OnMessage(UINT Message, WPARAM, LPARAM LParam, bool& bHandled) override
            {
                const NMHDR* const Header = Message == WM_NOTIFY ? reinterpret_cast<const NMHDR*>(LParam) : nullptr;
                bHandled = Header != nullptr && Header->hwndFrom == Tree;
                if (!bHandled)
                {
                    return 0;
                }
                switch (Header->code)
                {
                case NM_CUSTOMDRAW:
                    return OnCustomDraw(*reinterpret_cast<NMTVCUSTOMDRAW*>(LParam));
                case NM_SETFOCUS:
                case NM_KILLFOCUS:
                    InvalidateRect(Tree, nullptr, FALSE); // el marco ocupa toda la fila, no solo el texto
                    bHandled = false;
                    return 0;
                case TVN_SELCHANGEDW:
                    InvalidateRect(Tree, nullptr, FALSE);
                    if (!bSyncing)
                    {
                        SelectOnly(IndexOf(reinterpret_cast<const NMTREEVIEWW*>(LParam)->itemNew.hItem));
                    }
                    return 0;
                case NM_CLICK:
                {
                    // Clic sin teclas en el que ya tenía el foco: el control no avisa de ningún cambio, pero
                    // si había varios elegidos debe quedar solo este.
                    const int32 Index = HitTest(CursorInTree());
                    if (Index != INDEX_NONE && Index == GetCaret() && (Selected.size() != 1 || Selected.front() != RefAt(Index)))
                    {
                        SelectOnly(Index);
                    }
                    return 0;
                }
                case TVN_BEGINLABELEDITW:
                    return BeginLabelEdit(reinterpret_cast<const NMTVDISPINFOW*>(LParam)->item.hItem) ? FALSE : TRUE; // TRUE lo impide
                case TVN_ENDLABELEDITW:
                {
                    const TVITEMW& Item = reinterpret_cast<const NMTVDISPINFOW*>(LParam)->item;
                    const int32 Index = IndexOf(Item.hItem);
                    if (Item.pszText != nullptr && Index != INDEX_NONE)
                    {
                        PendingRename = FPendingRename{RefAt(Index), FString::FromWide(Item.pszText)};
                        PostMessageW(Hwnd, WM_NULL, 0, 0); // que haya un Tick
                    }
                    else if (Index != INDEX_NONE)
                    {
                        Context.SetStatus(FormatText(FARO_TEXT("Editor", "OutNombreIgual", "El nombre no cambia: {}."), Nodes[Index].Label), true);
                    }
                    return FALSE; // el texto del árbol lo pone RefreshTree
                }
                case TVN_BEGINDRAGW:
                    BeginDrag(IndexOf(reinterpret_cast<const NMTREEVIEWW*>(LParam)->itemNew.hItem));
                    return 0;
                default:
                    bHandled = false;
                    return 0;
                }
            }

        private:
            struct FPendingRename
            {
                FOutlinerRef Ref;
                FString Name;
            };

            // El árbol de Windows solo pinta resaltado el elemento con el foco, y su marco de foco es una línea
            // de puntos de 1 px. Aquí: todos los elegidos con el color de selección del tema (también sin foco,
            // donde Windows usaría un gris tenue) y un marco del grosor de las preferencias en la fila con el
            // foco. El marco usa el color del texto: contrasta con el fondo y con el resaltado.
            LRESULT OnCustomDraw(NMTVCUSTOMDRAW& Draw)
            {
                switch (Draw.nmcd.dwDrawStage)
                {
                case CDDS_PREPAINT:
                    return CDRF_NOTIFYITEMDRAW;
                case CDDS_ITEMPREPAINT:
                    if ((Draw.nmcd.uItemState & CDIS_SELECTED) != 0 ||
                        (SendMessageW(Tree, TVM_GETITEMSTATE, Draw.nmcd.dwItemSpec, TVIS_SELECTED) & TVIS_SELECTED) != 0)
                    {
                        Draw.clrText = Theme::GetColor(EThemeColor::HighlightText);
                        Draw.clrTextBk = Theme::GetColor(EThemeColor::Highlight);
                    }
                    return CDRF_NOTIFYPOSTPAINT;
                case CDDS_ITEMPOSTPAINT:
                    if (GetFocus() == Tree && reinterpret_cast<HTREEITEM>(Draw.nmcd.dwItemSpec) == GetNext(TVGN_CARET))
                    {
                        RECT Text = {};
                        *reinterpret_cast<HTREEITEM*>(&Text) = reinterpret_cast<HTREEITEM>(Draw.nmcd.dwItemSpec);
                        SendMessageW(Tree, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Text));
                        RECT Row = Draw.nmcd.rc;
                        Row.left = std::max(Row.left, Text.left - Theme::GetFocusThickness(Tree) - 2);
                        Theme::DrawFocusFrame(Draw.nmcd.hdc, Row, Theme::GetFocusThickness(Tree), EThemeColor::WindowText);
                    }
                    return CDRF_DODEFAULT;
                default:
                    return CDRF_DODEFAULT;
                }
            }

            [[nodiscard]] FOutlinerModel GetModel() const { return FOutlinerModel(*Context.World, Context.History); }

            // --- Elementos del control -----------------------------------------------------------------
            // Cada elemento lleva en lParam su posición en Nodes (y en Items).
            [[nodiscard]] int32 IndexOf(HTREEITEM Item) const
            {
                const auto Found = std::find(Items.begin(), Items.end(), Item);
                return Item != nullptr && Found != Items.end() ? static_cast<int32>(Found - Items.begin()) : INDEX_NONE;
            }
            [[nodiscard]] int32 IndexOf(const FOutlinerRef& Ref) const
            {
                const auto Found = std::find_if(Nodes.begin(), Nodes.end(), [&Ref](const FOutlinerNode& Node) { return Node.Ref == Ref; });
                return Found != Nodes.end() ? static_cast<int32>(Found - Nodes.begin()) : INDEX_NONE;
            }
            [[nodiscard]] const FOutlinerRef& RefAt(int32 Index) const { return Nodes[static_cast<size_t>(Index)].Ref; }
            [[nodiscard]] HTREEITEM GetNext(UINT Relation, HTREEITEM From = nullptr) const
            {
                return reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_GETNEXTITEM, Relation, reinterpret_cast<LPARAM>(From)));
            }
            [[nodiscard]] int32 GetCaret() const { return IndexOf(GetNext(TVGN_CARET)); }
            [[nodiscard]] FOutlinerRef GetCaretRef() const
            {
                const int32 Caret = GetCaret();
                return Caret != INDEX_NONE ? RefAt(Caret) : FOutlinerRef{};
            }
            [[nodiscard]] bool IsSelected(const FOutlinerRef& Ref) const { return std::find(Selected.begin(), Selected.end(), Ref) != Selected.end(); }

            [[nodiscard]] POINT CursorInTree() const
            {
                POINT Point = {};
                GetCursorPos(&Point);
                ScreenToClient(Tree, &Point);
                return Point;
            }
            // El elemento bajo el punto (en su texto, no en el botón de desplegar).
            [[nodiscard]] int32 HitTest(POINT Point, UINT Where = TVHT_ONITEM) const
            {
                TVHITTESTINFO Hit = {};
                Hit.pt = Point;
                SendMessageW(Tree, TVM_HITTEST, 0, reinterpret_cast<LPARAM>(&Hit));
                return (Hit.flags & Where) != 0 ? IndexOf(Hit.hItem) : INDEX_NONE;
            }

            // Elementos que se ven al recorrer el árbol: los de dentro de una rama plegada, no.
            [[nodiscard]] TArray<int32> GetReachable() const
            {
                TArray<int32> Result;
                for (HTREEITEM Item = GetNext(TVGN_ROOT); Item != nullptr; Item = GetNext(TVGN_NEXTVISIBLE, Item))
                {
                    Result.push_back(IndexOf(Item));
                }
                return Result;
            }

            // Pone el foco del árbol en un elemento sin tocar Selected.
            void MoveCaret(int32 Index)
            {
                if (Index < 0 || static_cast<size_t>(Index) >= Items.size())
                {
                    return;
                }
                const LPARAM Item = reinterpret_cast<LPARAM>(Items[static_cast<size_t>(Index)]);
                const bool bOld = bSyncing;
                bSyncing = true;
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, Item);
                SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, Item);
                bSyncing = bOld;
                ShowSelection();
            }

            // Lleva Selected y Cut al aspecto (y a la accesibilidad) de cada elemento.
            void ShowSelection()
            {
                for (size_t Index = 0; Index < Items.size(); ++Index)
                {
                    const FOutlinerRef& Ref = Nodes[Index].Ref;
                    const bool bCut = std::find(Cut.begin(), Cut.end(), Ref) != Cut.end();
                    const UINT Wanted = (IsSelected(Ref) ? TVIS_SELECTED : 0u) | (bCut ? TVIS_CUT : 0u);
                    constexpr UINT Mask = TVIS_SELECTED | TVIS_CUT;
                    const auto Now = static_cast<UINT>(SendMessageW(Tree, TVM_GETITEMSTATE, reinterpret_cast<WPARAM>(Items[Index]), Mask)) & Mask;
                    if (Now != Wanted)
                    {
                        TVITEMW Item = {};
                        Item.mask = TVIF_STATE;
                        Item.hItem = Items[Index];
                        Item.state = Wanted;
                        Item.stateMask = Mask;
                        SendMessageW(Tree, TVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                    }
                }
            }

            // --- Selección ---------------------------------------------------------------------------------
            void SelectOnly(int32 Index)
            {
                if (Index == INDEX_NONE)
                {
                    return;
                }
                Anchor = RefAt(Index);
                Selected = {Anchor};
                MoveCaret(Index);
                PublishSelection();
            }

            void SelectRange(int32 To)
            {
                const TArray<int32> Reachable = GetReachable();
                const auto End = std::find(Reachable.begin(), Reachable.end(), To);
                auto Start = std::find(Reachable.begin(), Reachable.end(), IndexOf(Anchor));
                if (End == Reachable.end())
                {
                    return;
                }
                if (Start == Reachable.end())
                {
                    Start = End;
                    Anchor = RefAt(To);
                }
                Selected.clear();
                for (auto It = std::min(Start, End); It <= std::max(Start, End); ++It)
                {
                    // El nivel no es un actor: no entra en una selección de varios.
                    if (RefAt(*It).Kind != EOutlinerItem::Level)
                    {
                        Selected.push_back(RefAt(*It));
                    }
                }
                MoveCaret(To);
                PublishSelection();
                AnnounceSelectionCount(FText());
            }

            void Toggle(int32 Index)
            {
                if (Index == INDEX_NONE || RefAt(Index).Kind == EOutlinerItem::Level)
                {
                    return;
                }
                const FOutlinerRef Ref = RefAt(Index);
                const bool bRemove = IsSelected(Ref);
                std::erase_if(Selected, [](const FOutlinerRef& Other) { return Other.Kind == EOutlinerItem::Level; });
                if (bRemove)
                {
                    std::erase(Selected, Ref);
                }
                else
                {
                    Selected.push_back(Ref);
                }
                Anchor = Ref;
                MoveCaret(Index);
                PublishSelection();
                AnnounceSelectionCount(bRemove ? FARO_TEXT("Editor", "OutQuitado", "{} quitado de la selección.")
                                               : FARO_TEXT("Editor", "OutAnadido", "{} añadido a la selección."));
            }

            void AnnounceSelectionCount(const FText& Change)
            {
                FString Text = Selected.size() == 1 ? FARO_TEXT("Editor", "OutUnSeleccionado", "1 seleccionado.").ToString()
                                                    : FormatText(FARO_TEXT("Editor", "OutSeleccionados", "{} seleccionados."), Selected.size());
                if (!Change.IsEmpty() && GetCaret() != INDEX_NONE)
                {
                    Text = FString::Printf("{} {}", FormatText(Change, Nodes[static_cast<size_t>(GetCaret())].Label), Text);
                }
                // Un solo anuncio que el siguiente sustituye: con Mayús+flecha mantenida no se acumulan.
                Context.SetStatus(Text, false);
                Context.Announce({.Text = Text,
                                  .Importance = AccessibilityKit::EAnnounceImportance::Normal,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .ActivityId = "Faro.Outliner.Seleccion"});
            }

            // Lleva la selección del árbol al viewport. El principal es el que tiene el foco.
            void PublishSelection()
            {
                TArray<AActor*> Actors;
                if (Context.World != nullptr)
                {
                    const FOutlinerModel Model = GetModel();
                    const FOutlinerRef Caret = GetCaretRef();
                    for (const FOutlinerRef& Ref : Selected)
                    {
                        if (AActor* Actor = Model.FindActor(Ref); Actor != nullptr && Ref != Caret)
                        {
                            Actors.push_back(Actor);
                        }
                    }
                    if (AActor* Actor = Model.FindActor(Caret); Actor != nullptr && IsSelected(Caret))
                    {
                        Actors.push_back(Actor);
                    }
                }
                ShownActors = Actors;
                if (Context.SelectActors)
                {
                    Context.SelectActors(Actors);
                }
            }

            // --- Del nivel al árbol ------------------------------------------------------------------------
            // Todo lo que el árbol enseña pasa por el historial, así que basta con mirar su revisión.
            void Sync()
            {
                const uint64 Revision = Context.History != nullptr ? Context.History->GetRevision() : 0;
                if (Revision != ShownRevision || Context.World != ShownWorld)
                {
                    ShownRevision = Revision;
                    ShownWorld = Context.World;
                    RefreshTree();
                }
                const TArray<AActor*> Actors = Context.GetSelectedActors ? Context.GetSelectedActors() : TArray<AActor*>{};
                if (Actors == ShownActors)
                {
                    return;
                }
                ShownActors = Actors;
                Selected.clear();
                for (const AActor* Actor : Actors)
                {
                    Selected.push_back(FOutlinerRef::ForActor(*Actor));
                }
                if (Selected.empty())
                {
                    ShowSelection();
                    return;
                }
                Anchor = Selected.back();
                MoveCaret(IndexOf(Anchor));
            }

            void RefreshTree()
            {
                TArray<FOutlinerNode> NewNodes;
                if (Context.World != nullptr)
                {
                    const FOutlinerModel Model = GetModel();
                    const auto Gone = [&Model](const FOutlinerRef& Ref) { return !Model.Exists(Ref); };
                    std::erase_if(Cut, Gone);
                    std::erase_if(Selected, Gone);
                    NewNodes = Model.Build(Cut);
                }
                else
                {
                    Cut.clear();
                    Selected.clear();
                    NewNodes.push_back({{}, 0, FString(), (Context.bPlaying ? FARO_TEXT("Juego", "ArbolEnEspera", "El nivel está en espera mientras se prueba el juego.") : FARO_TEXT("Editor", "OutNoHayNivel", "No hay ningún nivel abierto.")).ToString()});
                }
                const bool bSameShape = std::equal(Nodes.begin(), Nodes.end(), NewNodes.begin(), NewNodes.end(),
                                                   [](const FOutlinerNode& A, const FOutlinerNode& B) { return A.Ref == B.Ref && A.Depth == B.Depth; });
                if (bSameShape)
                {
                    // Solo los textos que cambian: rehacer el árbol haría que el lector perdiera el sitio.
                    for (size_t Index = 0; Index < Nodes.size(); ++Index)
                    {
                        if (Nodes[Index].Text != NewNodes[Index].Text)
                        {
                            std::wstring Text = NewNodes[Index].Text.ToWide();
                            TVITEMW Item = {};
                            Item.mask = TVIF_TEXT;
                            Item.hItem = Items[Index];
                            Item.pszText = Text.data();
                            SendMessageW(Tree, TVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                        }
                    }
                    Nodes = std::move(NewNodes);
                    ShowSelection();
                    return;
                }
                Rebuild(std::move(NewNodes));
            }

            void Rebuild(TArray<FOutlinerNode> NewNodes)
            {
                // Lo que estaba plegado sigue plegado, y el foco, en el mismo elemento o en su sitio.
                TArray<FOutlinerRef> Collapsed;
                for (size_t Index = 0; Index < Items.size(); ++Index)
                {
                    const auto State = SendMessageW(Tree, TVM_GETITEMSTATE, reinterpret_cast<WPARAM>(Items[Index]), TVIS_EXPANDED);
                    if (GetNext(TVGN_CHILD, Items[Index]) != nullptr && (State & TVIS_EXPANDED) == 0)
                    {
                        Collapsed.push_back(Nodes[Index].Ref);
                    }
                }
                const int32 OldCaret = std::max(GetCaret(), 0);
                const FOutlinerRef CaretRef = GetCaretRef();

                bSyncing = true;
                SendMessageW(Tree, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Tree, TVM_DELETEITEM, 0, reinterpret_cast<LPARAM>(TVI_ROOT));
                Nodes = std::move(NewNodes);
                Items.clear();
                TArray<HTREEITEM> Parents; // el último elemento de cada nivel de profundidad
                for (const FOutlinerNode& Node : Nodes)
                {
                    const size_t Depth = static_cast<size_t>(Node.Depth);
                    std::wstring Text = Node.Text.ToWide();
                    TVINSERTSTRUCTW Insert = {};
                    Insert.hParent = Depth == 0 ? TVI_ROOT : Parents[Depth - 1];
                    Insert.hInsertAfter = TVI_LAST;
                    Insert.item.mask = TVIF_TEXT;
                    Insert.item.pszText = Text.data();
                    const auto Item = reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert)));
                    Items.push_back(Item);
                    Parents.resize(Depth);
                    Parents.push_back(Item);
                }
                for (size_t Index = 0; Index < Items.size(); ++Index)
                {
                    if (std::find(Collapsed.begin(), Collapsed.end(), Nodes[Index].Ref) == Collapsed.end())
                    {
                        SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(Items[Index]));
                    }
                }
                bSyncing = false;
                const int32 Same = IndexOf(CaretRef);
                MoveCaret(Same != INDEX_NONE ? Same : std::min(OldCaret, static_cast<int32>(Nodes.size()) - 1));
                SendMessageW(Tree, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Tree, nullptr, TRUE);
            }

            // --- Cambiar el nombre en el sitio -----------------------------------------------------------
            bool BeginLabelEdit(HTREEITEM Item)
            {
                const int32 Index = IndexOf(Item);
                if (Index == INDEX_NONE || RefAt(Index).Kind == EOutlinerItem::Level)
                {
                    return false;
                }
                // El elemento enseña "Faro_1 (oculto)", pero se edita solo el nombre.
                auto* const Edit = reinterpret_cast<HWND>(SendMessageW(Tree, TVM_GETEDITCONTROL, 0, 0));
                const FString& Name = Nodes[static_cast<size_t>(Index)].Label;
                SetWindowTextW(Edit, Name.ToWide().c_str());
                PostMessageW(Edit, EM_SETSEL, 0, -1);
                SetWindowSubclass(Edit, NameEditProc, 1, 0);
                AccessibilityKit::SetAccessibleName(Edit, FormatText(FARO_TEXT("Editor", "OutNombreDe", "Nombre de {}"), Name));
                AccessibilityKit::SetContextHelp(
                    Edit, FARO_TEXT("Editor", "OutNombreAyuda", "Escribe el nombre nuevo. Intro lo acepta y Esc lo deja como estaba.").ToString());
                return true;
            }

            // El bucle del editor trata la ventana como un diálogo, y IsDialogMessage se quedaría Intro y Esc
            // para los botones Aceptar y Cancelar. El cuadro pide esas dos; Tab sigue siendo Tab.
            static LRESULT CALLBACK NameEditProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR)
            {
                if (Message == WM_NCDESTROY)
                {
                    RemoveWindowSubclass(Window, NameEditProc, SubclassId);
                }
                const LRESULT Result = DefSubclassProc(Window, Message, WParam, LParam);
                return Message == WM_GETDLGCODE && (WParam == VK_RETURN || WParam == VK_ESCAPE) ? Result | DLGC_WANTMESSAGE : Result;
            }

            void StartRename(const FOutlinerRef& Ref)
            {
                const int32 Index = IndexOf(Ref);
                if (Index != INDEX_NONE)
                {
                    SetFocus(Tree); // el control solo edita si tiene el foco
                    SendMessageW(Tree, TVM_EDITLABELW, 0, reinterpret_cast<LPARAM>(Items[static_cast<size_t>(Index)]));
                }
            }

            // --- Arrastrar y soltar ------------------------------------------------------------------------
            void BeginDrag(int32 Index)
            {
                if (Index == INDEX_NONE || RefAt(Index).Kind == EOutlinerItem::Level)
                {
                    return;
                }
                if (!IsSelected(RefAt(Index)))
                {
                    SelectOnly(Index);
                }
                SetFocus(Tree);
                bDragging = true;
                DropTarget.reset();
                DropIndex = INDEX_NONE;
                SetCapture(Tree);
                SetTimer(Tree, DragTimerId, DragTimerMs, nullptr);
                UpdateDrag(CursorInTree());
            }

            void UpdateDrag(POINT Point)
            {
                RECT Client = {};
                GetClientRect(Tree, &Client);
                const bool bInside = PtInRect(&Client, Point) != FALSE;
                // Debajo del último elemento también se puede soltar: es la raíz.
                int32 Index = bInside ? HitTest(Point, TVHT_ONITEM | TVHT_ONITEMINDENT | TVHT_ONITEMBUTTON | TVHT_ONITEMRIGHT) : INDEX_NONE;
                if (bInside && Index == INDEX_NONE)
                {
                    Index = 0;
                }
                if (Index != DropIndex || !DropReason)
                {
                    DropIndex = Index;
                    HoverTicks = 0;
                    DropTarget.reset();
                    DropReason = FARO_TEXT("Editor", "OutSoltarFuera", "Suéltalo sobre un actor, una carpeta o el nivel.").ToString();
                    if (Index != INDEX_NONE)
                    {
                        DropReason = GetModel().WhyCannotMove(Selected, RefAt(Index));
                        if (DropReason->IsEmpty())
                        {
                            DropTarget = RefAt(Index);
                        }
                    }
                    SendMessageW(Tree, TVM_SELECTITEM, TVGN_DROPHILITE, DropTarget ? reinterpret_cast<LPARAM>(Items[static_cast<size_t>(Index)]) : 0);
                    // El destino o el motivo de que no valga, por escrito: no solo en el cursor.
                    Context.SetStatus(DropTarget ? FormatText(FARO_TEXT("Editor", "OutSoltarEn", "Soltar en {}."), Nodes[static_cast<size_t>(Index)].Label)
                                                 : *DropReason,
                                      false);
                }
                SetCursor(LoadCursorW(nullptr, DropTarget ? IDC_HAND : IDC_NO));
            }

            // Junto al borde desplaza; parado sobre una rama plegada, la despliega.
            void OnDragTimer()
            {
                const POINT Point = CursorInTree();
                RECT Client = {};
                GetClientRect(Tree, &Client);
                const int Edge = GetLineHeight();
                if (Point.y < Client.top + Edge)
                {
                    SendMessageW(Tree, WM_VSCROLL, SB_LINEUP, 0);
                }
                else if (Point.y > Client.bottom - Edge)
                {
                    SendMessageW(Tree, WM_VSCROLL, SB_LINEDOWN, 0);
                }
                UpdateDrag(Point);
                if (DropIndex != INDEX_NONE && ++HoverTicks == DragExpandTicks)
                {
                    SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(Items[static_cast<size_t>(DropIndex)]));
                }
            }

            void EndDrag(bool bDrop)
            {
                if (!bDragging)
                {
                    return;
                }
                bDragging = false; // antes de soltar la captura: WM_CAPTURECHANGED vuelve a entrar aquí
                const std::optional<FOutlinerRef> Target = DropTarget;
                const FString Reason = DropReason.value_or(FString());
                DropTarget.reset();
                DropReason.reset();
                DropIndex = INDEX_NONE;
                KillTimer(Tree, DragTimerId);
                ReleaseCapture();
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_DROPHILITE, 0);
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                if (!bDrop)
                {
                    Context.SetStatus(FARO_TEXT("Editor", "OutArrastreCancelado", "Arrastre cancelado: todo sigue en su sitio.").ToString(), true);
                }
                else if (!Target)
                {
                    Report({false, Reason, {}});
                }
                else
                {
                    MoveTo(Selected, *Target);
                }
            }

            // --- Órdenes ------------------------------------------------------------------------------------
            [[nodiscard]] TArray<FOutlinerRef> GetOperands() const
            {
                TArray<FOutlinerRef> Refs = Selected;
                std::erase_if(Refs, [](const FOutlinerRef& Ref) { return Ref.Kind == EOutlinerItem::Level; });
                return Refs;
            }

            [[nodiscard]] bool CanAct(EOutlinerAction Action)
            {
                if (Context.World == nullptr || bDragging || (Context.History != nullptr && Context.History->IsOpen()))
                {
                    return false;
                }
                Sync();
                const TArray<FOutlinerRef> Refs = GetOperands();
                switch (Action)
                {
                case EOutlinerAction::Paste:
                    return !Cut.empty();
                case EOutlinerAction::NewFolder:
                    return true;
                case EOutlinerAction::ToggleHidden:
                case EOutlinerAction::ToggleLocked:
                    return !GetModel().GetActors(Refs).empty();
                default:
                    return !Refs.empty();
                }
            }

            [[nodiscard]] bool IsActionChecked(EOutlinerAction Action) const
            {
                if (Context.World == nullptr)
                {
                    return false;
                }
                const FOutlinerModel Model = GetModel();
                return Action == EOutlinerAction::ToggleHidden ? Model.AreHidden(GetOperands())
                                                               : Action == EOutlinerAction::ToggleLocked && Model.AreLocked(GetOperands());
            }

            void OnAction(EOutlinerAction Action)
            {
                if (!CanAct(Action))
                {
                    return;
                }
                const TArray<FOutlinerRef> Refs = GetOperands();
                FOutlinerModel Model = GetModel();
                switch (Action)
                {
                case EOutlinerAction::Rename:
                    StartRename(IsSelected(GetCaretRef()) ? GetCaretRef() : Refs.back());
                    break;
                case EOutlinerAction::Cut:
                {
                    if (FString Locked = FOutlinerModel::WhyLocked(CutActors(Refs)); !Locked.IsEmpty())
                    {
                        Report({false, std::move(Locked), {}});
                        break;
                    }
                    Cut = Refs;
                    RefreshTree();
                    Context.SetStatus(
                        FormatText(Refs.size() == 1 ? FARO_TEXT("Editor", "OutCortadoUno", "Cortado {}. Ve al destino y usa Pegar; Esc lo cancela.")
                                                    : FARO_TEXT("Editor", "OutCortadoVarios", "Cortados {} elementos. Ve al destino y usa Pegar; Esc lo cancela."),
                                   Refs.size() == 1 ? Model.GetLabel(Refs.front()) : FString::Printf("{}", Refs.size())),
                        true);
                    break;
                }
                case EOutlinerAction::Paste:
                {
                    const TArray<FOutlinerRef> Moved = Cut;
                    MoveTo(Moved, GetCaretRef());
                    break;
                }
                case EOutlinerAction::MoveToRoot:
                    MoveTo(Refs, FOutlinerRef{});
                    break;
                case EOutlinerAction::ToggleHidden:
                    Report(Model.SetHidden(Refs, !Model.AreHidden(Refs)));
                    break;
                case EOutlinerAction::ToggleLocked:
                    Report(Model.SetLocked(Refs, !Model.AreLocked(Refs)));
                    break;
                case EOutlinerAction::NewFolder:
                {
                    const FOutlinerResult Result = Model.CreateFolder(GetCaretRef());
                    Report(Result);
                    if (Result.bSuccess)
                    {
                        SelectOnly(IndexOf(Result.Created));
                        StartRename(Result.Created); // lo primero que se hace con una carpeta es darle nombre
                    }
                    break;
                }
                case EOutlinerAction::Delete:
                    Report(Model.Delete(Refs));
                    break;
                }
            }

            // Los actores elegidos uno a uno (los de dentro de una carpeta se mueven con ella).
            [[nodiscard]] TArray<AActor*> CutActors(const TArray<FOutlinerRef>& Refs) const
            {
                TArray<AActor*> Actors;
                for (const FOutlinerRef& Ref : Refs)
                {
                    if (AActor* Actor = GetModel().FindActor(Ref))
                    {
                        Actors.push_back(Actor);
                    }
                }
                return Actors;
            }

            void MoveTo(const TArray<FOutlinerRef>& Refs, const FOutlinerRef& Target)
            {
                const FOutlinerResult Result = GetModel().Move(Refs, Target);
                if (Result.bSuccess)
                {
                    Cut.clear();
                }
                Report(Result);
                if (const int32 Index = IndexOf(Target); Result.bSuccess && Index != INDEX_NONE)
                {
                    SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(Items[static_cast<size_t>(Index)]));
                }
            }

            // Repinta la vista y el árbol, y dice qué ha pasado.
            void Report(const FOutlinerResult& Result)
            {
                if (Result.bSuccess)
                {
                    // Una carpeta cambia de ruta al renombrarla o moverla: el foco y la selección van con ella.
                    const FOutlinerRef Old = GetCaretRef();
                    const bool bFollow = Result.Created.Kind == EOutlinerItem::Folder && Old.Kind == EOutlinerItem::Folder &&
                                         Context.World != nullptr && !GetModel().Exists(Old);
                    if (bFollow)
                    {
                        Selected = {Result.Created};
                        Anchor = Result.Created;
                    }
                    if (Context.OnActorEdited)
                    {
                        Context.OnActorEdited();
                    }
                    Sync();
                    if (bFollow)
                    {
                        MoveCaret(IndexOf(Result.Created));
                    }
                }
                Context.SetStatus(Result.Message, false);
                Context.Announce({.Text = Result.Message,
                                  .Importance = Result.bSuccess ? AccessibilityKit::EAnnounceImportance::Normal
                                                                : AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .Cue = Result.bSuccess ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Error,
                                  .ActivityId = "Faro.Outliner"});
            }

            // --- Teclas y ratón que el control no conoce ----------------------------------------------------
            bool OnKeyDown(WPARAM Key)
            {
                const bool bControl = GetKeyState(VK_CONTROL) < 0;
                const bool bShift = GetKeyState(VK_SHIFT) < 0;
                if (!bControl && !bShift)
                {
                    return false;
                }
                if (Key == VK_SPACE && bControl)
                {
                    Toggle(GetCaret());
                    return true;
                }
                if (Key != VK_UP && Key != VK_DOWN && Key != VK_HOME && Key != VK_END)
                {
                    return false;
                }
                const TArray<int32> Reachable = GetReachable();
                const auto Found = std::find(Reachable.begin(), Reachable.end(), GetCaret());
                if (Found == Reachable.end())
                {
                    return true;
                }
                auto Next = Found;
                if (Key == VK_UP)
                {
                    Next = Found == Reachable.begin() ? Found : Found - 1;
                }
                else if (Key == VK_DOWN)
                {
                    Next = Found + 1 == Reachable.end() ? Found : Found + 1;
                }
                else
                {
                    Next = Key == VK_HOME ? Reachable.begin() : Reachable.end() - 1;
                }
                if (bShift)
                {
                    SelectRange(*Next);
                }
                else
                {
                    MoveCaret(*Next);
                }
                return true;
            }

            static LRESULT CALLBACK TreeProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* Panel = reinterpret_cast<FOutlinerPanel*>(Data);
                const POINT Point{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                switch (Message)
                {
                case WM_KEYDOWN:
                    if (Panel->bDragging && WParam == VK_ESCAPE)
                    {
                        Panel->EndDrag(false); // por si Esc no pasa por el bucle del editor
                        return 0;
                    }
                    if (Panel->bDragging || Panel->OnKeyDown(WParam))
                    {
                        return 0;
                    }
                    break;
                case WM_CHAR:
                    if (WParam == VK_SPACE && GetKeyState(VK_CONTROL) < 0)
                    {
                        return 0; // ya lo atendió WM_KEYDOWN; aquí sería buscar por nombre
                    }
                    break;
                case WM_LBUTTONDOWN:
                    if ((WParam & (MK_CONTROL | MK_SHIFT)) != 0 || Panel->Context.bMultiSelectClicks)
                    {
                        // En el modo de clics, el botón de desplegar sigue desplegando.
                        const UINT Where = (WParam & (MK_CONTROL | MK_SHIFT)) != 0 ? TVHT_ONITEM : TVHT_ONITEMLABEL | TVHT_ONITEMICON;
                        if (const int32 Index = Panel->HitTest(Point, Where); Index != INDEX_NONE)
                        {
                            SetFocus(Window);
                            if ((WParam & MK_SHIFT) != 0)
                            {
                                Panel->SelectRange(Index);
                            }
                            else
                            {
                                Panel->Toggle(Index);
                            }
                            return 0;
                        }
                    }
                    break;
                case WM_RBUTTONDOWN:
                    // El menú contextual actúa sobre lo pulsado, o sobre toda la selección si está en ella.
                    SetFocus(Window);
                    if (const int32 Index = Panel->HitTest(Point); Index != INDEX_NONE)
                    {
                        if (Panel->IsSelected(Panel->RefAt(Index)))
                        {
                            Panel->MoveCaret(Index);
                        }
                        else
                        {
                            Panel->SelectOnly(Index);
                        }
                    }
                    return 0;
                case WM_CONTEXTMENU:
                    if (LParam == -1 && Panel->GetCaret() != INDEX_NONE)
                    {
                        // Con el teclado, junto al elemento con el foco y no en la esquina del árbol.
                        RECT Rect = {};
                        *reinterpret_cast<HTREEITEM*>(&Rect) = Panel->Items[static_cast<size_t>(Panel->GetCaret())];
                        if (SendMessageW(Window, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Rect)) != 0)
                        {
                            POINT Corner{Rect.left, Rect.bottom};
                            ClientToScreen(Window, &Corner);
                            LParam = MAKELPARAM(Corner.x, Corner.y);
                        }
                    }
                    break;
                case WM_MOUSEMOVE:
                    if (Panel->bDragging)
                    {
                        Panel->UpdateDrag(Point);
                        return 0;
                    }
                    break;
                case WM_LBUTTONUP:
                    if (Panel->bDragging)
                    {
                        Panel->EndDrag(true);
                        return 0;
                    }
                    break;
                case WM_CAPTURECHANGED:
                    Panel->EndDrag(false);
                    break;
                case WM_TIMER:
                    if (WParam == DragTimerId && Panel->bDragging)
                    {
                        Panel->OnDragTimer();
                        return 0;
                    }
                    break;
                case WM_NCDESTROY:
                    RemoveWindowSubclass(Window, TreeProc, SubclassId);
                    break;
                default:
                    break;
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            HWND Label = nullptr;
            HWND Tree = nullptr;
            TArray<FOutlinerNode> Nodes;
            TArray<HTREEITEM> Items; // uno por nodo
            TArray<FOutlinerRef> Selected;
            TArray<FOutlinerRef> Cut;
            FOutlinerRef Anchor; // de aquí parte la ampliación con Mayús
            std::optional<FPendingRename> PendingRename;
            bool bSyncing = false; // los cambios del control los provoca el panel

            // Lo último que se enseñó, para saber si hay que repintar.
            const FEditorWorld* ShownWorld = nullptr;
            uint64 ShownRevision = 0;
            TArray<AActor*> ShownActors; // solo se comparan direcciones

            bool bDragging = false;
            int32 DropIndex = INDEX_NONE;
            int HoverTicks = 0;
            std::optional<FOutlinerRef> DropTarget; // con valor = se puede soltar ahí
            std::optional<FString> DropReason;      // sin valor = aún no se ha mirado
        };
    }

    std::unique_ptr<FEditorPanel> CreateOutlinerPanel(FEditorContext& Context)
    {
        return std::make_unique<FOutlinerPanel>(EEditorPanelId::Outliner, Context);
    }
}
