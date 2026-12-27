// ContentBrowserPanel.cpp — Content Browser: carpetas y colecciones a la izquierda, su contenido a la
// derecha (etapa 08B).
//
// Qué se enseña y con qué palabras lo decide ContentModel; los cambios en disco los hace FAssetRegistry.
// Aquí solo hay controles nativos de Windows, que ya traen proveedor UIA:
//   - Lista: ListView en columnas (nombre, tipo, tamaño, estado y, al buscar, carpeta).
//   - Cuadrícula: el mismo ListView con miniaturas. El rótulo lleva nombre y tipo: la imagen solo adorna.
//
//   Teclado                          Ratón                          Qué hace
//   Intro                            doble clic                     abre la carpeta o el cue, coloca la malla o suena
//   Colocar en el nivel              arrastrar a la vista 3D        crea un actor
//   Mover a otra carpeta             arrastrar a una carpeta        mueve sin perder referencias
//   Añadir a una colección           arrastrar a una colección      la colección solo lo apunta
//   Espacio                          Escuchar o parar, en el menú   reproduce el sonido elegido
//   Retroceso                        clic en el árbol               sube a la carpeta que la contiene
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "AccessibleControls.h"
#include "AccessibleSplitter.h"
#include "Assets/AssetPayloads.h"
#include "Assets/AssetRegistry.h"
#include "SoundCue.h"
#include "Content/AssetThumbnail.h"
#include "Content/ContentModel.h"
#include "Content/ContentShell.h"
#include "Dialogs/NameDialog.h"
#include "Dialogs/TextViewerDialog.h"
#include "GameFramework/Actor.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorPreferences.h"
#include "Preferences/EditorTheme.h"
#include "Serialization/Serialization.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int IdFolderTree = 400;
        constexpr int IdAssetList = 401;
        constexpr int IdTreeSplitter = 402;
        constexpr int IdSearch = 403;
        constexpr int IdTypeFilter = 404;
        constexpr UINT_PTR CountTimerId = 1;
        constexpr UINT CountDelayMs = 600; // anunciar el resultado cuando se deja de escribir
        constexpr UINT_PTR DragTimerId = 1;
        constexpr UINT DragTimerMs = 100;
        constexpr int DragExpandTicks = 8; // 0,8 s sobre una carpeta plegada la despliega
        constexpr float ThumbnailDip = 72.0f;
        constexpr size_t MaxListedUses = 6;
        constexpr int FolderColumn = 4;
        constexpr std::string_view CollectionsPath = "/Saved/Config/ContentCollections.json";

        // Orden del filtro de tipo. Unknown = todos.
        constexpr EAssetType FilterTypes[] = {EAssetType::Unknown, EAssetType::StaticMesh, EAssetType::Material, EAssetType::Texture, EAssetType::Sound,
                                               EAssetType::SoundCue, EAssetType::Graph, EAssetType::Widget, EAssetType::AnimStateMachine, EAssetType::ParticleSystem,
                                               EAssetType::LevelSequence};

        [[nodiscard]] FText GetFilterName(EAssetType Type)
        {
            switch (Type)
            {
            case EAssetType::StaticMesh: return FARO_TEXT("Editor", "ContFiltroMallas", "Mallas");
            case EAssetType::Material: return FARO_TEXT("Editor", "ContFiltroMateriales", "Materiales");
            case EAssetType::Texture: return FARO_TEXT("Editor", "ContFiltroTexturas", "Texturas");
            case EAssetType::Sound: return FARO_TEXT("Editor", "ContFiltroSonidos", "Sonidos");
            case EAssetType::SoundCue: return FARO_TEXT("Editor", "ContFiltroCues", "Sound Cues");
            case EAssetType::Graph: return FARO_TEXT("Editor", "ContFiltroGrafos", "Grafos");
            case EAssetType::Widget: return FARO_TEXT("Editor", "ContFiltroInterfaces", "Interfaces");
            case EAssetType::AnimStateMachine: return FARO_TEXT("Editor", "ContFiltroAnimaciones", "Máquinas de estados");
            case EAssetType::ParticleSystem: return FARO_TEXT("Editor", "ContFiltroEfectos", "Efectos de partículas");
            case EAssetType::LevelSequence: return FARO_TEXT("Editor", "ContFiltroCinematicas", "Cinemáticas");
            case EAssetType::Unknown: break;
            }
            return FARO_TEXT("Editor", "ContFiltroTodos", "Todos los tipos");
        }

        [[nodiscard]] uint32 ToRgb(COLORREF Color)
        {
            return (static_cast<uint32>(GetRValue(Color)) << 16) | (static_cast<uint32>(GetGValue(Color)) << 8) | GetBValue(Color);
        }

        class FContentBrowserPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FContentBrowserPanel() override
            {
                Context.OnAssetsChanged.Remove(AssetsChangedHandle);
                Context.ContentAction = nullptr;
                Context.CanContentAction = nullptr;
                Context.IsContentGrid = nullptr;
                Context.ShowAsset = nullptr;
                // Las ventanas sobreviven a esta parte del objeto (las destruye la clase base).
                for (const HWND Control : {Tree, List})
                {
                    if (Control != nullptr && IsWindow(Control))
                    {
                        RemoveWindowSubclass(Control, ControlProc, 1);
                    }
                }
                if (Images != nullptr)
                {
                    if (List != nullptr && IsWindow(List))
                    {
                        SendMessageW(List, LVM_SETIMAGELIST, LVSIL_NORMAL, 0); // la lista no debe usarla ya
                    }
                    ImageList_Destroy(Images);
                }
            }

            DWORD Tick(double) override
            {
                // Como en el Outliner: el nombre se cambia fuera de la notificación, cuando el control ya ha
                // soltado el elemento editado.
                if (PendingRename)
                {
                    const FPendingRename Pending = std::move(*PendingRename);
                    PendingRename.reset();
                    ApplyRename(Pending);
                }
                return MakeNextThumbnail() ? 1 : INFINITE;
            }

            bool HandleEscape() override
            {
                if (bDragging)
                {
                    EndDrag(false);
                    return true;
                }
                if (GetFocus() == Search && GetWindowTextLengthW(Search) > 0)
                {
                    SetWindowTextW(Search, L""); // EN_CHANGE vuelve a mostrar la carpeta
                    return true;
                }
                return false; // Esc sigue siendo "volver al viewport"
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

            void RememberFocus(HWND Focused) override
            {
                FEditorPanel::RememberFocus(Focused);
                if (Focused == Tree || Focused == List)
                {
                    bTreeIsOperand = Focused == Tree;
                }
            }

            void ApplyFont() override
            {
                FEditorPanel::ApplyFont();
                // Se llama al cambiar de escala, fuente o colores: las miniaturas dependen de dos de ellos.
                ThumbnailCache.clear();
                ResetImages();
                for (int Column = 0; Column <= (bShowsFolders ? FolderColumn : FolderColumn - 1); ++Column)
                {
                    SendMessageW(List, LVM_SETCOLUMNWIDTH, static_cast<WPARAM>(Column), GetColumnWidth(Column));
                }
            }

        protected:
            void OnCreate() override
            {
                LoadCollections();
                const FString TreeName = FARO_TEXT("Editor", "ContentCarpetas", "Carpetas").ToString();
                TreeLabel = CreateLabel(TreeName);
                Tree = CreateChild(WC_TREEVIEWW,
                                   WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_EDITLABELS,
                                   0, IdFolderTree, TreeName);
                AccessibilityKit::SetContextHelp(
                    Tree, FARO_TEXT("Editor", "AyudaContentArbol",
                                    "Carpetas de recursos y colecciones. Flechas arriba y abajo las recorren; derecha e izquierda despliegan y "
                                    "pliegan. Lo que contiene la elegida aparece en la lista Recursos, a la que se llega con Tab. Con el ratón, "
                                    "una carpeta se arrastra a otra para moverla. Las demás órdenes están en el menú contextual.")
                              .ToString());

                AccessibilityKit::FSplitterDesc Desc;
                Desc.Parent = Hwnd;
                Desc.ControlId = IdTreeSplitter;
                Desc.Orientation = AccessibilityKit::ESplitterOrientation::Vertical;
                Desc.Name = FARO_TEXT("Editor", "ContentSeparador", "Ancho del árbol de carpetas").ToString();
                Desc.HelpText = FARO_TEXT("Editor", "AyudaSeparador",
                                          "Flechas para mover el separador; Re Pág y Av Pág en pasos grandes; Inicio y Fin a los extremos.")
                                    .ToString();
                Splitter.Create(Desc);
                Splitter.SetSteps(16.0f, 64.0f);
                Splitter.OnValueRequested = [this](float Value)
                {
                    Context.Layout->ContentTreeWidth = Value;
                    Relayout();
                };

                const FString SearchName = FARO_TEXT("Editor", "ContBuscar", "Buscar recursos").ToString();
                SearchLabel = CreateLabel(SearchName);
                Search = CreateChild(L"EDIT", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 0, IdSearch, SearchName);
                AccessibilityKit::SetContextHelp(
                    Search, FARO_TEXT("Editor", "AyudaContBuscar",
                                      "Escribe parte del nombre: se busca en la carpeta elegida y en todas las de dentro, sin importar tildes ni "
                                      "mayúsculas. Esc borra la búsqueda.")
                                .ToString());
                const FString TypeName = FARO_TEXT("Editor", "ContFiltro", "Tipo de recurso").ToString();
                TypeLabel = CreateLabel(TypeName);
                TypeFilter = CreateChild(WC_COMBOBOXW, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, IdTypeFilter, TypeName);
                for (const EAssetType Type : FilterTypes)
                {
                    SendMessageW(TypeFilter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(GetFilterName(Type).ToString().ToWide().c_str()));
                }
                SendMessageW(TypeFilter, CB_SETCURSEL, 0, 0);

                const FString ListName = FARO_TEXT("Editor", "ContentRecursos", "Recursos").ToString();
                ListLabel = CreateLabel(ListName);
                List = CreateChild(WC_LISTVIEWW, WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_EDITLABELS | LVS_AUTOARRANGE, 0,
                                   IdAssetList, ListName);
                AccessibilityKit::SetContextHelp(
                    List, FARO_TEXT("Editor", "AyudaContentLista",
                                    "Contenido de la carpeta elegida. Flechas para recorrerlo; Mayús con las flechas elige varios seguidos; Ctrl con las flechas y Ctrl+Espacio, sueltos. Intro "
                                    "abre una carpeta o coloca una malla en el nivel; Retroceso sube de carpeta. Con el ratón: doble clic, arrastrar "
                                    "una malla a la vista 3D para colocarla, o cualquier recurso a una carpeta para moverlo. Las demás órdenes "
                                    "están en el menú contextual.")
                              .ToString());
                SendMessageW(List, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
                InsertColumn(0, FARO_TEXT("Editor", "ContentColumnaNombre", "Nombre"), LVCFMT_LEFT);
                InsertColumn(1, FARO_TEXT("Editor", "ContentColumnaTipo", "Tipo"), LVCFMT_LEFT);
                InsertColumn(2, FARO_TEXT("Editor", "ContentColumnaTamano", "Tamaño"), LVCFMT_RIGHT);
                InsertColumn(3, FARO_TEXT("Editor", "ContColumnaEstado", "Estado"), LVCFMT_LEFT);
                for (const HWND Control : {Tree, List})
                {
                    SetWindowSubclass(Control, ControlProc, 1, reinterpret_cast<DWORD_PTR>(this));
                }

                Context.ContentAction = [this](EContentAction Action) { OnAction(Action); };
                Context.CanContentAction = [this](EContentAction Action) { return CanAct(Action); };
                Context.IsContentGrid = [this] { return IsGrid(); };
                Context.ShowAsset = [this](const FGuid& Asset) { ShowAsset(Asset); };
                AssetsChangedHandle = Context.OnAssetsChanged.Add(
                    [this]
                    {
                        ThumbnailCache.clear();
                        RefreshAll();
                    });
                ApplyView();
                RefreshAll();
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Gap = Px(6.0f);
                const int Width = Inner.right - Inner.left;
                const int Height = std::max(0, static_cast<int>(Inner.bottom - Inner.top) - Line);
                const int SplitterWidth = std::max(3, Px(6.0f));

                const float MaxTreeDip = std::max(120.0f, (static_cast<float>(Width - SplitterWidth) / Context.DpiScale) - 160.0f);
                const float TreeDip = std::clamp(Context.Layout->ContentTreeWidth, 120.0f, MaxTreeDip);
                const int TreeWidth = std::min(Px(TreeDip), Width);
                Splitter.SetRange(120.0f, MaxTreeDip, TreeDip);

                MoveWindow(TreeLabel, Inner.left, Inner.top, TreeWidth, Line, TRUE);
                MoveWindow(Tree, Inner.left, Inner.top + Line, TreeWidth, Height, TRUE);
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(-1), 0);
                const auto RowHeight = static_cast<int>(SendMessageW(Tree, TVM_GETITEMHEIGHT, 0, 0));
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(RowHeight + 2 * Theme::GetFocusThickness(Tree)), 0);
                MoveWindow(static_cast<HWND>(Splitter.GetHandle()), Inner.left + TreeWidth, Inner.top, SplitterWidth,
                           Inner.bottom - Inner.top, TRUE);

                // Buscar y Tipo comparten fila: cada etiqueta encima de su control. Sus controles dejan ver su
                // propio marco de foco (OnPaint) alrededor.
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Left = Inner.left + TreeWidth + SplitterWidth + Frame;
                const int Right = std::max(Left, static_cast<int>(Inner.right) - Frame);
                const int TypeWidth = std::min(Px(170.0f), (Right - Left) * 2 / 5);
                const int SearchWidth = std::max(0, Right - Left - TypeWidth - Gap - 2 * Frame);
                const int TypeLeft = Left + SearchWidth + Gap + 2 * Frame;
                MoveWindow(SearchLabel, Left, Inner.top, SearchWidth, Line, TRUE);
                MoveWindow(TypeLabel, TypeLeft, Inner.top, TypeWidth, Line, TRUE);
                int Y = Inner.top + Line + Frame;
                MoveWindow(Search, Left, Y, SearchWidth, Line, TRUE);
                SendMessageW(TypeFilter, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), Line - Px(6.0f));
                MoveWindow(TypeFilter, TypeLeft, Y, TypeWidth, Line * 8, TRUE);
                Y += Line + Frame;
                MoveWindow(ListLabel, Left, Y, Right - Left, Line, TRUE);
                Y += Line + Frame;
                MoveWindow(List, Left, Y, Right - Left, std::max(0, static_cast<int>(Inner.bottom) - Frame - Y), TRUE);
                if (IsGrid())
                {
                    SendMessageW(List, LVM_ARRANGE, LVA_DEFAULT, 0);
                }
            }

            void OnPaint(HDC Dc) override
            {
                // El punteado de Windows en un cuadro de texto o un combo apenas se ve.
                const HWND Focus = GetFocus();
                // Una lista vacía no tiene fila que enmarcar: se enmarca entera.
                if (Focus == Search || Focus == TypeFilter || (Focus == List && Items.empty()))
                {
                    RECT Rect = {};
                    GetWindowRect(Focus, &Rect);
                    MapWindowPoints(nullptr, Hwnd, reinterpret_cast<POINT*>(&Rect), 2);
                    const int Frame = Theme::GetFocusThickness(Hwnd);
                    InflateRect(&Rect, Frame, Frame);
                    Theme::DrawFocusFrame(Dc, Rect, Frame);
                }
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled) override
            {
                bHandled = false;
                if (Message == WM_COMMAND)
                {
                    const int Code = HIWORD(WParam);
                    if (LOWORD(WParam) == IdSearch)
                    {
                        if (Code == EN_CHANGE && !bSyncing)
                        {
                            RefreshList();
                            SetTimer(Hwnd, CountTimerId, CountDelayMs, nullptr);
                        }
                        RepaintFocusFrame(Code == EN_SETFOCUS || Code == EN_KILLFOCUS);
                    }
                    else if (LOWORD(WParam) == IdTypeFilter)
                    {
                        if (Code == CBN_SELCHANGE)
                        {
                            RefreshList();
                            SetTimer(Hwnd, CountTimerId, CountDelayMs, nullptr);
                        }
                        RepaintFocusFrame(Code == CBN_SETFOCUS || Code == CBN_KILLFOCUS);
                    }
                    return 0;
                }
                if (Message == WM_TIMER && WParam == CountTimerId)
                {
                    KillTimer(Hwnd, CountTimerId);
                    Context.SetStatus(DescribeList(), true);
                    bHandled = true;
                    return 0;
                }
                if (Message != WM_NOTIFY)
                {
                    return 0;
                }
                const NMHDR* const Header = reinterpret_cast<const NMHDR*>(LParam);
                bHandled = true;
                if (Header->hwndFrom == Tree)
                {
                    return OnTreeNotify(*Header, LParam, bHandled);
                }
                if (Header->hwndFrom == List)
                {
                    return OnListNotify(*Header, LParam, bHandled);
                }
                bHandled = false;
                return 0;
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "ContentDescripcion",
                                 "Explorador de recursos: carpetas y colecciones a la izquierda y su contenido a la derecha, en lista o en "
                                 "cuadrícula, con búsqueda y filtro por tipo.");
            }

        private:
            struct FPendingRename
            {
                std::optional<FContentItem> Item; // sin él, la colección Collection
                FString Collection;
                FString Name;
            };

            // Dónde caería lo que se arrastra.
            struct FDropTarget
            {
                bool bViewport = false;
                std::optional<FContentPlace> Place;
                FString Text; // qué pasará, o por qué no se puede

                [[nodiscard]] bool IsValid() const { return bViewport || Place.has_value(); }
            };

            void RepaintFocusFrame(bool bFocusChanged)
            {
                if (bFocusChanged)
                {
                    InvalidateRect(Hwnd, nullptr, FALSE);
                }
            }

            // --- Notificaciones ---------------------------------------------------------------------------
            LRESULT OnTreeNotify(const NMHDR& Header, LPARAM LParam, bool& bHandled)
            {
                switch (Header.code)
                {
                case NM_CUSTOMDRAW:
                    return OnTreeCustomDraw(*reinterpret_cast<NMTVCUSTOMDRAW*>(LParam));
                case NM_SETFOCUS:
                    bTreeIsOperand = true; // ya: el menú contextual puede abrirse antes de RememberFocus
                    [[fallthrough]];
                case NM_KILLFOCUS:
                    InvalidateRect(Tree, nullptr, FALSE);
                    bHandled = false;
                    return 0;
                case TVN_SELCHANGEDW:
                    InvalidateRect(Tree, nullptr, FALSE);
                    if (const int32 Index = NodeOf(reinterpret_cast<const NMTREEVIEWW*>(LParam)->itemNew.hItem); !bSyncing && Index != INDEX_NONE)
                    {
                        Place = Nodes[static_cast<size_t>(Index)].Place;
                        ClearSearch();
                        RefreshList();
                        Context.SetStatus(DescribeList(), false);
                    }
                    return 0;
                case TVN_BEGINLABELEDITW:
                {
                    const int32 Index = NodeOf(reinterpret_cast<const NMTVDISPINFOW*>(LParam)->item.hItem);
                    if (Index == INDEX_NONE || !IsEditable(Nodes[static_cast<size_t>(Index)].Place))
                    {
                        return TRUE; // TRUE lo impide
                    }
                    PrepareLabelEdit(reinterpret_cast<HWND>(SendMessageW(Tree, TVM_GETEDITCONTROL, 0, 0)), Nodes[static_cast<size_t>(Index)].Text);
                    return FALSE;
                }
                case TVN_ENDLABELEDITW:
                {
                    const TVITEMW& Item = reinterpret_cast<const NMTVDISPINFOW*>(LParam)->item;
                    if (const int32 Index = NodeOf(Item.hItem); Index != INDEX_NONE)
                    {
                        const FContentTreeNode& Node = Nodes[static_cast<size_t>(Index)];
                        EndLabelEdit(Item.pszText, Node.Place.Kind == EContentPlace::Folder ? std::optional(MakeFolderItem(Node.Place.Path)) : std::nullopt,
                                     Node.Text);
                    }
                    return FALSE;
                }
                case TVN_BEGINDRAGW:
                {
                    const HTREEITEM Item = reinterpret_cast<const NMTREEVIEWW*>(LParam)->itemNew.hItem;
                    const int32 Index = NodeOf(Item);
                    if (Index != INDEX_NONE && IsMovableFolder(Nodes[static_cast<size_t>(Index)].Place))
                    {
                        SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Item));
                        BeginDrag(Tree, {MakeFolderItem(Nodes[static_cast<size_t>(Index)].Place.Path)});
                    }
                    return 0;
                }
                default:
                    bHandled = false;
                    return 0;
                }
            }

            LRESULT OnListNotify(const NMHDR& Header, LPARAM LParam, bool& bHandled)
            {
                switch (Header.code)
                {
                case NM_CUSTOMDRAW:
                    return OnListCustomDraw(*reinterpret_cast<NMLVCUSTOMDRAW*>(LParam));
                case NM_SETFOCUS:
                    bTreeIsOperand = false;
                    [[fallthrough]];
                case NM_KILLFOCUS:
                    InvalidateRect(List, nullptr, FALSE);
                    RepaintFocusFrame(true);
                    bHandled = false;
                    return 0;
                case LVN_ITEMACTIVATE: // Intro o doble clic
                    if ((reinterpret_cast<const NMITEMACTIVATE*>(LParam)->uKeyFlags & (LVKF_CONTROL | LVKF_SHIFT | LVKF_ALT)) == 0)
                    {
                        PostMessageW(List, WM_APP, 0, 0); // fuera de la notificación: abrir rehace la lista
                    }
                    return 0;
                case LVN_BEGINLABELEDITW:
                {
                    const int Row = reinterpret_cast<const NMLVDISPINFOW*>(LParam)->item.iItem;
                    if (!IsRow(Row) || Items[static_cast<size_t>(Row)].Kind == EContentItem::File)
                    {
                        return TRUE;
                    }
                    PrepareLabelEdit(reinterpret_cast<HWND>(SendMessageW(List, LVM_GETEDITCONTROL, 0, 0)), Items[static_cast<size_t>(Row)].Name);
                    return FALSE;
                }
                case LVN_ENDLABELEDITW:
                {
                    const LVITEMW& Item = reinterpret_cast<const NMLVDISPINFOW*>(LParam)->item;
                    if (IsRow(Item.iItem))
                    {
                        EndLabelEdit(Item.pszText, Items[static_cast<size_t>(Item.iItem)], Items[static_cast<size_t>(Item.iItem)].Name);
                    }
                    return FALSE;
                }
                case LVN_BEGINDRAG:
                {
                    TArray<FContentItem> What = GetSelectedItems();
                    std::erase_if(What, [](const FContentItem& Item) { return Item.Kind == EContentItem::File; });
                    if (!What.empty())
                    {
                        BeginDrag(List, std::move(What));
                    }
                    return 0;
                }
                default:
                    bHandled = false;
                    return 0;
                }
            }

            // Selección con los colores del tema, también sin foco, y un marco de foco del grosor elegido (el de
            // Windows es una línea de puntos). Mismo criterio que en el World Outliner.
            LRESULT OnTreeCustomDraw(NMTVCUSTOMDRAW& Draw) const
            {
                const auto Item = reinterpret_cast<HTREEITEM>(Draw.nmcd.dwItemSpec);
                switch (Draw.nmcd.dwDrawStage)
                {
                case CDDS_PREPAINT:
                    return CDRF_NOTIFYITEMDRAW;
                case CDDS_ITEMPREPAINT:
                    if ((SendMessageW(Tree, TVM_GETITEMSTATE, Draw.nmcd.dwItemSpec, TVIS_SELECTED) & TVIS_SELECTED) != 0)
                    {
                        Draw.clrText = Theme::GetColor(EThemeColor::HighlightText);
                        Draw.clrTextBk = Theme::GetColor(EThemeColor::Highlight);
                    }
                    return CDRF_NOTIFYPOSTPAINT;
                case CDDS_ITEMPOSTPAINT:
                    if (Item == GetNext(TVGN_DROPHILITE))
                    {
                        Theme::DrawFocusFrame(Draw.nmcd.hdc, Draw.nmcd.rc, Theme::GetFocusThickness(Tree), EThemeColor::Highlight);
                    }
                    else if (GetFocus() == Tree && Item == GetNext(TVGN_CARET))
                    {
                        RECT Text = {};
                        *reinterpret_cast<HTREEITEM*>(&Text) = Item;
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

            LRESULT OnListCustomDraw(NMLVCUSTOMDRAW& Draw) const
            {
                const int Row = static_cast<int>(Draw.nmcd.dwItemSpec);
                switch (Draw.nmcd.dwDrawStage)
                {
                case CDDS_PREPAINT:
                    return CDRF_NOTIFYITEMDRAW;
                case CDDS_ITEMPREPAINT:
                    // Sin fijarlos siempre, lo que queda a la derecha de las columnas sale negro.
                    Draw.clrText = Theme::GetColor(EThemeColor::WindowText);
                    Draw.clrTextBk = Theme::GetColor(EThemeColor::Window);
                    if ((SendMessageW(List, LVM_GETITEMSTATE, static_cast<WPARAM>(Row), LVIS_SELECTED) & LVIS_SELECTED) != 0)
                    {
                        // Sin quitar el estado, Windows impone sus propios colores de selección.
                        Draw.nmcd.uItemState &= ~static_cast<UINT>(CDIS_SELECTED);
                        Draw.clrText = Theme::GetColor(EThemeColor::HighlightText);
                        Draw.clrTextBk = Theme::GetColor(EThemeColor::Highlight);
                    }
                    Draw.nmcd.uItemState &= ~static_cast<UINT>(CDIS_FOCUS);
                    return CDRF_NEWFONT | CDRF_NOTIFYPOSTPAINT;
                case CDDS_ITEMPOSTPAINT:
                    // El destino de lo que se arrastra lleva marco sin relleno: no se confunde con lo elegido.
                    if (const bool bDrop = IsDropRow(Row);
                        bDrop || (GetFocus() == List && Row == GetFocusedRow()))
                    {
                        RECT Rect = {};
                        Rect.left = LVIR_BOUNDS;
                        SendMessageW(List, LVM_GETITEMRECT, static_cast<WPARAM>(Row), reinterpret_cast<LPARAM>(&Rect));
                        Theme::DrawFocusFrame(Draw.nmcd.hdc, Rect, Theme::GetFocusThickness(List), bDrop ? EThemeColor::Highlight : EThemeColor::WindowText);
                    }
                    return CDRF_DODEFAULT;
                default:
                    return CDRF_DODEFAULT;
                }
            }

            // --- Árbol ------------------------------------------------------------------------------------
            [[nodiscard]] HTREEITEM GetNext(UINT Relation, HTREEITEM From = nullptr) const
            {
                return reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_GETNEXTITEM, Relation, reinterpret_cast<LPARAM>(From)));
            }
            [[nodiscard]] int32 NodeOf(HTREEITEM Item) const
            {
                const auto Found = std::find(NodeItems.begin(), NodeItems.end(), Item);
                return Item != nullptr && Found != NodeItems.end() ? static_cast<int32>(Found - NodeItems.begin()) : INDEX_NONE;
            }
            [[nodiscard]] int32 NodeOf(const FContentPlace& Wanted) const
            {
                const auto Found = std::find_if(Nodes.begin(), Nodes.end(),
                                                [&Wanted](const FContentTreeNode& Node)
                                                { return Node.Place.Kind == Wanted.Kind && Node.Place.Path.EqualsIgnoreCase(Wanted.Path.View()); });
                return Found != Nodes.end() ? static_cast<int32>(Found - Nodes.begin()) : INDEX_NONE;
            }
            // Los puntos de montaje no se renombran ni se mueven.
            [[nodiscard]] bool IsMovableFolder(const FContentPlace& Where) const
            {
                return Where.Kind == EContentPlace::Folder && !Where.Path.IsEmpty() && Where.Path != "/Game" && Where.Path != "/Engine";
            }
            [[nodiscard]] bool IsEditable(const FContentPlace& Where) const { return Where.Kind == EContentPlace::Collection || IsMovableFolder(Where); }

            [[nodiscard]] FString PlaceName() const
            {
                const int32 Index = NodeOf(Place);
                return Index != INDEX_NONE ? Nodes[static_cast<size_t>(Index)].Text : Place.Path;
            }

            [[nodiscard]] static FContentItem MakeFolderItem(const FString& Path)
            {
                FContentItem Item;
                Item.Kind = EContentItem::Folder;
                Item.Path = Path;
                Item.Name = GetPathName(Path.View());
                return Item;
            }

            // Si la carpeta elegida ya no existe, la más cercana que quede.
            void FixPlace()
            {
                while (NodeOf(Place) == INDEX_NONE)
                {
                    const FString Parent = Place.Kind == EContentPlace::Folder ? GetParentFolder(Place.Path.View()) : FString();
                    if (Parent.IsEmpty() || Parent == Place.Path)
                    {
                        Place = Nodes.empty() ? FContentPlace{} : Nodes.front().Place;
                        return;
                    }
                    Place.Path = Parent;
                }
            }

            void RefreshTree()
            {
                TArray<FContentTreeNode> NewNodes = Context.Assets != nullptr ? BuildContentTree(*Context.Assets, Collections) : TArray<FContentTreeNode>{};
                const bool bSame = std::equal(Nodes.begin(), Nodes.end(), NewNodes.begin(), NewNodes.end(),
                                              [](const FContentTreeNode& A, const FContentTreeNode& B)
                                              { return A.Place == B.Place && A.Depth == B.Depth && A.Text == B.Text; });
                if (bSame && !Nodes.empty())
                {
                    SyncTreeCaret(); // rehacerlo haría que el lector perdiera el sitio
                    return;
                }
                TArray<FContentPlace> Expanded;
                for (size_t Index = 0; Index < NodeItems.size(); ++Index)
                {
                    if ((SendMessageW(Tree, TVM_GETITEMSTATE, reinterpret_cast<WPARAM>(NodeItems[Index]), TVIS_EXPANDED) & TVIS_EXPANDED) != 0)
                    {
                        Expanded.push_back(Nodes[Index].Place);
                    }
                }
                bSyncing = true;
                SendMessageW(Tree, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Tree, TVM_DELETEITEM, 0, reinterpret_cast<LPARAM>(TVI_ROOT));
                Nodes = std::move(NewNodes);
                NodeItems.clear();
                TArray<HTREEITEM> Parents; // el último elemento de cada nivel de profundidad
                for (const FContentTreeNode& Node : Nodes)
                {
                    const size_t Depth = std::min(static_cast<size_t>(std::max(Node.Depth, 0)), Parents.size());
                    std::wstring Text = Node.Text.ToWide();
                    TVINSERTSTRUCTW Insert = {};
                    Insert.hParent = Depth == 0 ? TVI_ROOT : Parents[Depth - 1];
                    Insert.hInsertAfter = TVI_LAST;
                    Insert.item.mask = TVIF_TEXT;
                    Insert.item.pszText = Text.data();
                    const auto Item = reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert)));
                    NodeItems.push_back(Item);
                    Parents.resize(Depth);
                    Parents.push_back(Item);
                }
                for (size_t Index = 0; Index < Nodes.size(); ++Index)
                {
                    // La primera vez se ven desplegadas las raíces; después, lo que el usuario tuviera.
                    if (Nodes[Index].Depth == 0 || std::find(Expanded.begin(), Expanded.end(), Nodes[Index].Place) != Expanded.end())
                    {
                        SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(NodeItems[Index]));
                    }
                }
                bSyncing = false;
                FixPlace();
                SyncTreeCaret();
                SendMessageW(Tree, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Tree, nullptr, TRUE);
            }

            void SyncTreeCaret()
            {
                const int32 Index = NodeOf(Place);
                if (Index == INDEX_NONE || GetNext(TVGN_CARET) == NodeItems[static_cast<size_t>(Index)])
                {
                    return;
                }
                const LPARAM Item = reinterpret_cast<LPARAM>(NodeItems[static_cast<size_t>(Index)]);
                const bool bOld = bSyncing;
                bSyncing = true;
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, Item); // también despliega hasta él
                SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, Item);
                bSyncing = bOld;
            }

            void GoTo(const FContentPlace& Where)
            {
                Place = Where;
                ClearSearch();
                SyncTreeCaret();
                RefreshList();
            }

            // --- Lista ------------------------------------------------------------------------------------
            // En caracteres, no en píxeles: así crecen también con el tamaño de texto.
            [[nodiscard]] int GetCharWidth() const { return std::max(1, (GetLineHeight() - Px(8.0f)) * 2 / 5); }
            [[nodiscard]] int GetColumnWidth(int Column) const
            {
                constexpr std::array<int, FolderColumn + 1> Characters = {20, 9, 9, 24, 16};
                return Characters[static_cast<size_t>(Column)] * GetCharWidth();
            }
            void InsertColumn(int Index, const FText& Title, int Format)
            {
                std::wstring Text = Title.ToString().ToWide();
                LVCOLUMNW Column = {};
                Column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM | LVCF_FMT;
                Column.fmt = Format;
                Column.pszText = Text.data();
                Column.cx = GetColumnWidth(Index);
                Column.iSubItem = Index;
                SendMessageW(List, LVM_INSERTCOLUMNW, static_cast<WPARAM>(Index), reinterpret_cast<LPARAM>(&Column));
            }

            [[nodiscard]] bool IsRow(int32 Row) const { return Row >= 0 && static_cast<size_t>(Row) < Items.size(); }
            [[nodiscard]] int32 GetFocusedRow() const
            {
                return static_cast<int32>(SendMessageW(List, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_FOCUSED));
            }
            [[nodiscard]] TArray<int32> GetSelectedRows() const
            {
                TArray<int32> Rows;
                int32 Row = INDEX_NONE;
                while ((Row = static_cast<int32>(SendMessageW(List, LVM_GETNEXTITEM, static_cast<WPARAM>(Row), LVNI_SELECTED))) != INDEX_NONE)
                {
                    Rows.push_back(Row);
                }
                return Rows;
            }
            [[nodiscard]] TArray<FContentItem> GetSelectedItems() const
            {
                TArray<FContentItem> Result;
                for (const int32 Row : GetSelectedRows())
                {
                    if (IsRow(Row))
                    {
                        Result.push_back(Items[static_cast<size_t>(Row)]);
                    }
                }
                return Result;
            }
            // El que tiene el foco, si está elegido; si no, el primero de los elegidos.
            [[nodiscard]] const FContentItem* GetMainItem() const
            {
                const TArray<int32> Rows = GetSelectedRows();
                const int32 Focused = GetFocusedRow();
                const int32 Row = std::find(Rows.begin(), Rows.end(), Focused) != Rows.end() ? Focused : Rows.empty() ? INDEX_NONE : Rows.front();
                return IsRow(Row) ? &Items[static_cast<size_t>(Row)] : nullptr;
            }
            void SetRowState(int32 Row, UINT State, UINT Mask = 0) const
            {
                LVITEMW Item = {};
                Item.state = State;
                Item.stateMask = Mask != 0 ? Mask : State;
                SendMessageW(List, LVM_SETITEMSTATE, static_cast<WPARAM>(Row), reinterpret_cast<LPARAM>(&Item));
            }

            [[nodiscard]] FContentFilter GetFilter() const
            {
                const LRESULT Type = SendMessageW(TypeFilter, CB_GETCURSEL, 0, 0);
                return {Place, GetSearchText(), Type > 0 ? FilterTypes[Type] : EAssetType::Unknown};
            }
            [[nodiscard]] FString GetSearchText() const
            {
                std::wstring Text(static_cast<size_t>(GetWindowTextLengthW(Search)) + 1, L'\0');
                Text.resize(static_cast<size_t>(GetWindowTextW(Search, Text.data(), static_cast<int>(Text.size()))));
                return FString::FromWide(Text).TrimStartAndEnd();
            }
            void ClearSearch()
            {
                KillTimer(Hwnd, CountTimerId);
                if (GetWindowTextLengthW(Search) > 0)
                {
                    const bool bOld = bSyncing;
                    bSyncing = true;
                    SetWindowTextW(Search, L"");
                    bSyncing = bOld;
                }
            }

            // "Recursos de Casas: 3 elementos, solo mallas."
            [[nodiscard]] FString DescribeList() const
            {
                const FContentFilter Filter = GetFilter();
                FString Text = Items.empty()       ? FARO_TEXT("Editor", "ContVacio", "ningún elemento").ToString()
                               : Items.size() == 1 ? FARO_TEXT("Editor", "ContUnElemento", "1 elemento").ToString()
                                                   : FormatText(FARO_TEXT("Editor", "ContElementos", "{} elementos"), Items.size());
                if (Filter.Type != EAssetType::Unknown)
                {
                    Text = FormatText(FARO_TEXT("Editor", "ContSoloTipo", "{}, filtro: {}"), Text, GetFilterName(Filter.Type));
                }
                return Filter.Search.IsEmpty() ? FormatText(FARO_TEXT("Editor", "ContListaDe", "Recursos de {}: {}."), PlaceName(), Text)
                                               : FormatText(FARO_TEXT("Editor", "ContListaBusqueda", "Búsqueda de «{}» en {}: {}."), Filter.Search,
                                                            PlaceName(), Text);
            }

            // Una celda vacía sería para UIA un elemento sin nombre. La raya se ve, y los lectores no la dicen.
            [[nodiscard]] std::wstring CellText(const FContentItem& Item, int Column) const
            {
                const std::wstring Text = GetColumnText(Item, Column);
                return Text.empty() ? L"—" : Text;
            }

            [[nodiscard]] std::wstring GetColumnText(const FContentItem& Item, int Column) const
            {
                switch (Column)
                {
                case 0:
                    if (IsGrid())
                    {
                        // En la cuadrícula no hay columnas: el rótulo lo dice todo.
                        return (Item.Problem.IsEmpty()
                                    ? FString::Printf("{}, {}", Item.Name, Item.TypeText.ToLower())
                                    : FormatText(FARO_TEXT("Editor", "ContRotuloRoto", "{}, {}, con referencias rotas"), Item.Name, Item.TypeText.ToLower()))
                            .ToWide();
                    }
                    return Item.Name.ToWide();
                case 1: return Item.TypeText.ToWide();
                case 2: return Item.SizeText.ToWide();
                case 3: return Item.Problem.ToWide();
                default: return Item.FolderText.ToWide();
                }
            }

            void RefreshAll()
            {
                RefreshTree();
                RefreshList();
            }

            // Reselect: qué debe quedar elegido; vacío = lo que ya lo estaba.
            void RefreshList(const TArray<FContentItem>& Reselect = {})
            {
                const FContentFilter Filter = GetFilter();
                TArray<FContentItem> NewItems = Context.Assets != nullptr ? BuildContentItems(*Context.Assets, Collections, Filter) : TArray<FContentItem>{};
                const bool bFolders = !Filter.Search.IsEmpty() || Place.Kind != EContentPlace::Folder;
                const bool bSameShape = bFolders == bShowsFolders && ShownPlace == Place && Reselect.empty() &&
                                        std::equal(Items.begin(), Items.end(), NewItems.begin(), NewItems.end(),
                                                   [](const FContentItem& A, const FContentItem& B) { return A.IsSame(B); });
                if (bSameShape)
                {
                    for (size_t Row = 0; Row < Items.size(); ++Row)
                    {
                        if (!(Items[Row] == NewItems[Row]))
                        {
                            Items[Row] = NewItems[Row];
                            SetRowTexts(static_cast<int>(Row));
                        }
                    }
                }
                else
                {
                    RebuildList(std::move(NewItems), bFolders, Reselect);
                }
                const FString Summary = DescribeList();
                SetWindowTextW(ListLabel, Summary.ToWide().c_str());
                AccessibilityKit::SetAccessibleName(List, Summary); // una lista vacía también dice que lo está
                RepaintFocusFrame(GetFocus() == List);
                ResetImages();
            }

            void SetRowTexts(int Row) const
            {
                for (int Column = 0; Column <= (bShowsFolders ? FolderColumn : FolderColumn - 1); ++Column)
                {
                    std::wstring Text = CellText(Items[static_cast<size_t>(Row)], Column);
                    LVITEMW Item = {};
                    Item.iSubItem = Column;
                    Item.pszText = Text.data();
                    SendMessageW(List, LVM_SETITEMTEXTW, static_cast<WPARAM>(Row), reinterpret_cast<LPARAM>(&Item));
                }
            }

            void RebuildList(TArray<FContentItem> NewItems, bool bFolders, const TArray<FContentItem>& Reselect)
            {
                // Tras borrar o filtrar, el foco sigue en el mismo elemento o, si ya no está, en su sitio.
                const bool bSamePlace = ShownPlace == Place;
                const TArray<FContentItem> Wanted = !Reselect.empty() ? Reselect : bSamePlace ? GetSelectedItems() : TArray<FContentItem>{};
                const int32 OldRow = GetFocusedRow();
                std::optional<FContentItem> OldFocus;
                if (!Reselect.empty())
                {
                    OldFocus = Reselect.front();
                }
                else if (bSamePlace && IsRow(OldRow))
                {
                    OldFocus = Items[static_cast<size_t>(OldRow)];
                }

                SendMessageW(List, WM_SETREDRAW, FALSE, 0);
                SendMessageW(List, LVM_DELETEALLITEMS, 0, 0);
                if (bFolders != bShowsFolders)
                {
                    bShowsFolders = bFolders;
                    if (bFolders)
                    {
                        InsertColumn(FolderColumn, FARO_TEXT("Editor", "ContColumnaCarpeta", "Carpeta"), LVCFMT_LEFT);
                    }
                    else
                    {
                        SendMessageW(List, LVM_DELETECOLUMN, FolderColumn, 0);
                    }
                }
                Items = std::move(NewItems);
                ShownPlace = Place;
                int32 FocusRow = INDEX_NONE;
                for (size_t Index = 0; Index < Items.size(); ++Index)
                {
                    const int Row = static_cast<int>(Index);
                    LVITEMW Item = {};
                    Item.mask = LVIF_TEXT | LVIF_IMAGE;
                    Item.iItem = Row;
                    Item.pszText = const_cast<wchar_t*>(L"");
                    SendMessageW(List, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                    SetRowTexts(Row);
                    if (std::ranges::any_of(Wanted, [&](const FContentItem& Other) { return Other.IsSame(Items[Index]); }))
                    {
                        SetRowState(Row, LVIS_SELECTED);
                    }
                    if (OldFocus && OldFocus->IsSame(Items[Index]))
                    {
                        FocusRow = Row;
                    }
                }
                if (!Items.empty())
                {
                    if (FocusRow == INDEX_NONE)
                    {
                        FocusRow = bSamePlace ? std::clamp(OldRow, 0, static_cast<int32>(Items.size()) - 1) : 0;
                    }
                    // Siempre hay algo elegido: al llegar con Tab, el lector lo lee. No vale elegirlo al recibir el
                    // foco: si un lector enfoca otro elemento, quedarían elegidos los dos.
                    const bool bSelect = GetSelectedRows().empty();
                    SetRowState(FocusRow, LVIS_FOCUSED | (bSelect ? LVIS_SELECTED : 0u));
                    SendMessageW(List, LVM_SETSELECTIONMARK, 0, FocusRow); // de aquí parte Mayús+flecha
                    SendMessageW(List, LVM_ENSUREVISIBLE, static_cast<WPARAM>(FocusRow), FALSE);
                }
                SendMessageW(List, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(List, nullptr, TRUE);
            }

            void SelectOnly(const FContentItem& Wanted)
            {
                const auto Found = std::find_if(Items.begin(), Items.end(), [&Wanted](const FContentItem& Item) { return Item.IsSame(Wanted); });
                if (Found == Items.end())
                {
                    return;
                }
                const auto Row = static_cast<int32>(Found - Items.begin());
                SetRowState(INDEX_NONE, 0, LVIS_SELECTED);
                SetRowState(Row, LVIS_SELECTED | LVIS_FOCUSED);
                SendMessageW(List, LVM_SETSELECTIONMARK, 0, Row);
                SendMessageW(List, LVM_ENSUREVISIBLE, static_cast<WPARAM>(Row), FALSE);
            }

            void ShowAsset(const FGuid& Asset)
            {
                const FAssetInfo* const Info = Context.Assets != nullptr ? Context.Assets->Find(Asset) : nullptr;
                if (Info == nullptr)
                {
                    return;
                }
                FContentItem Item;
                Item.Id = Asset;
                SendMessageW(TypeFilter, CB_SETCURSEL, 0, 0);
                RefreshTree();
                GoTo({EContentPlace::Folder, GetParentFolder(Info->Path.View())});
                SelectOnly(Item);
                RememberFocus(List); // al ir al panel, el foco va al recurso y las órdenes actúan sobre él
            }

            // --- Cuadrícula y miniaturas ------------------------------------------------------------------
            [[nodiscard]] bool IsGrid() const { return Context.Preferences != nullptr && Context.Preferences->bContentGrid; }

            void ApplyView()
            {
                SendMessageW(List, LVM_SETVIEW, IsGrid() ? LV_VIEW_ICON : LV_VIEW_DETAILS, 0);
                for (size_t Row = 0; Row < Items.size(); ++Row)
                {
                    SetRowTexts(static_cast<int>(Row));
                }
                ResetImages();
                if (IsGrid())
                {
                    SendMessageW(List, LVM_ARRANGE, LVA_DEFAULT, 0);
                }
                if (const int32 Row = GetFocusedRow(); Row != INDEX_NONE)
                {
                    SendMessageW(List, LVM_ENSUREVISIBLE, static_cast<WPARAM>(Row), FALSE);
                }
            }

            // Lista de imágenes nueva para lo que se enseña: 0 carpeta, 1 archivo, 2 "aún sin dibujar". Las de los
            // assets se añaden de una en una en Tick, para que abrir una carpeta grande no bloquee la ventana.
            void ResetImages()
            {
                NextThumbnail = 0;
                if (List == nullptr || !IsGrid())
                {
                    return;
                }
                const int32 Size = std::max(16, Px(ThumbnailDip));
                HIMAGELIST Old = Images;
                Images = ImageList_Create(Size, Size, ILC_COLOR32, 16, 16);
                const uint32 Back = ToRgb(Theme::GetColor(EThemeColor::Window));
                const uint32 Fore = ToRgb(Theme::GetColor(EThemeColor::WindowText));
                AddImage(MakeFolderThumbnail(Size, Back, Fore));
                AddImage(MakeFileThumbnail(Size, Back, Fore));
                AddImage({Size, std::vector<uint32>(static_cast<size_t>(Size) * static_cast<size_t>(Size), Back | 0xFF000000u)});
                SendMessageW(List, LVM_SETIMAGELIST, LVSIL_NORMAL, reinterpret_cast<LPARAM>(Images));
                // Ancho para dos o tres palabras de rótulo; el alto lo calcula el control.
                SendMessageW(List, LVM_SETICONSPACING, 0, MAKELPARAM(std::max(Size + Px(24.0f), 22 * GetCharWidth()), Size + 3 * GetLineHeight()));
                if (Old != nullptr)
                {
                    ImageList_Destroy(Old);
                }
                for (size_t Row = 0; Row < Items.size(); ++Row)
                {
                    SetRowImage(static_cast<int>(Row), Items[Row].Kind == EContentItem::Folder ? 0 : Items[Row].Kind == EContentItem::File ? 1 : 2);
                }
                PostMessageW(Hwnd, WM_NULL, 0, 0); // que haya un Tick
            }

            int AddImage(const FThumbnail& Thumbnail) const
            {
                BITMAPINFO Info = {};
                Info.bmiHeader.biSize = sizeof(Info.bmiHeader);
                Info.bmiHeader.biWidth = Thumbnail.Size;
                Info.bmiHeader.biHeight = -Thumbnail.Size; // de arriba abajo
                Info.bmiHeader.biPlanes = 1;
                Info.bmiHeader.biBitCount = 32;
                Info.bmiHeader.biCompression = BI_RGB;
                void* Bits = nullptr;
                HBITMAP Bitmap = CreateDIBSection(nullptr, &Info, DIB_RGB_COLORS, &Bits, nullptr, 0);
                if (Bitmap == nullptr)
                {
                    return 2;
                }
                std::copy(Thumbnail.Pixels.begin(), Thumbnail.Pixels.end(), static_cast<uint32*>(Bits));
                const int Index = ImageList_Add(Images, Bitmap, nullptr);
                DeleteObject(Bitmap);
                return Index;
            }

            void SetRowImage(int Row, int Image) const
            {
                LVITEMW Item = {};
                Item.mask = LVIF_IMAGE;
                Item.iItem = Row;
                Item.iImage = Image;
                SendMessageW(List, LVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
            }

            // true si quedan por dibujar.
            bool MakeNextThumbnail()
            {
                if (!IsGrid() || Images == nullptr || Context.Assets == nullptr || !IsWindowVisible(List) || bDragging)
                {
                    return false;
                }
                while (NextThumbnail < Items.size())
                {
                    const size_t Row = NextThumbnail++;
                    if (Items[Row].Kind != EContentItem::Asset)
                    {
                        continue;
                    }
                    const std::string Key = Items[Row].Id.ToString().ToStdString();
                    auto Cached = ThumbnailCache.find(Key);
                    const bool bMade = Cached == ThumbnailCache.end();
                    if (bMade)
                    {
                        Cached = ThumbnailCache
                                     .emplace(Key, MakeAssetThumbnail(*Context.Assets, Items[Row].Id, std::max(16, Px(ThumbnailDip)),
                                                                      ToRgb(Theme::GetColor(EThemeColor::Window)),
                                                                      ToRgb(Theme::GetColor(EThemeColor::WindowText))))
                                     .first;
                    }
                    SetRowImage(static_cast<int>(Row), AddImage(Cached->second));
                    if (bMade)
                    {
                        break; // una por vuelta; las que ya estaban dibujadas, todas seguidas
                    }
                }
                return NextThumbnail < Items.size();
            }

            // --- Cambiar el nombre en el sitio ------------------------------------------------------------
            void PrepareLabelEdit(HWND Edit, const FString& Name) const
            {
                SetWindowTextW(Edit, Name.ToWide().c_str()); // en la cuadrícula el rótulo lleva también el tipo
                PostMessageW(Edit, EM_SETSEL, 0, -1);
                SetWindowSubclass(Edit, NameEditProc, 1, 0);
                AccessibilityKit::SetAccessibleName(Edit, FormatText(FARO_TEXT("Editor", "OutNombreDe", "Nombre de {}"), Name));
                AccessibilityKit::SetContextHelp(
                    Edit, FARO_TEXT("Editor", "OutNombreAyuda", "Escribe el nombre nuevo. Intro lo acepta y Esc lo deja como estaba.").ToString());
            }

            void EndLabelEdit(const wchar_t* Text, std::optional<FContentItem> Item, const FString& OldName)
            {
                if (const FString Name = Text != nullptr ? FString::FromWide(Text).TrimStartAndEnd() : OldName; Name != OldName)
                {
                    PendingRename = FPendingRename{std::move(Item), OldName, Name};
                    PostMessageW(Hwnd, WM_NULL, 0, 0); // que haya un Tick
                }
                else
                {
                    Context.SetStatus(FormatText(FARO_TEXT("Editor", "OutNombreIgual", "El nombre no cambia: {}."), OldName), true);
                }
            }

            // IsDialogMessage se quedaría Intro y Esc para los botones Aceptar y Cancelar.
            static LRESULT CALLBACK NameEditProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR)
            {
                if (Message == WM_NCDESTROY)
                {
                    RemoveWindowSubclass(Window, NameEditProc, SubclassId);
                }
                const LRESULT Result = DefSubclassProc(Window, Message, WParam, LParam);
                return Message == WM_GETDLGCODE && (WParam == VK_RETURN || WParam == VK_ESCAPE) ? Result | DLGC_WANTMESSAGE : Result;
            }

            void ApplyRename(const FPendingRename& Pending)
            {
                FString Error;
                if (!Pending.Item)
                {
                    if (!Collections.Rename(Pending.Collection.View(), Pending.Name))
                    {
                        Report(FormatText(FARO_TEXT("Editor", "ContColeccionRepetida", "Ya hay una colección llamada {}."), Pending.Name), false);
                        return;
                    }
                    SaveCollections();
                    Place = {EContentPlace::Collection, Pending.Name};
                    RefreshAll();
                    Report(FormatText(FARO_TEXT("Editor", "ContRenombrado", "{} se llama ahora {}."), Pending.Collection, Pending.Name), true);
                    return;
                }
                FContentItem Item = *Pending.Item;
                const FString NewPath = FString::Printf("{}/{}", GetParentFolder(Item.Path.View()), Pending.Name);
                if (!ValidateAssetName(Pending.Name.View(), Error) || !MoveTo(Item, NewPath, Error))
                {
                    Report(Error, false);
                    return;
                }
                AfterChange({Item});
                Report(FormatText(FARO_TEXT("Editor", "ContRenombrado", "{} se llama ahora {}."), Pending.Collection, Pending.Name), true);
            }

            // --- Cambios en disco -------------------------------------------------------------------------
            // Lleva un asset o una carpeta a otra ruta. Item queda con la nueva.
            bool MoveTo(FContentItem& Item, const FString& NewPath, FString& OutError)
            {
                const bool bMoved = Item.Kind == EContentItem::Asset ? Context.Assets->MoveAsset(Item.Id, NewPath, OutError)
                                                                     : Context.Assets->MoveFolder(Item.Path, NewPath, OutError);
                if (!bMoved)
                {
                    return false;
                }
                // La carpeta que se está viendo puede ser esa o estar dentro.
                if (Item.Kind == EContentItem::Folder && Place.Kind == EContentPlace::Folder && IsPathInside(Place.Path.View(), Item.Path.View()))
                {
                    Place.Path = FString::Printf("{}{}", NewPath, Place.Path.View().substr(Item.Path.View().size()));
                }
                Item.Path = NewPath;
                return true;
            }

            // Actores al día, vista repintada y árbol y lista rehechos. Reselect: qué queda elegido en la lista.
            void AfterChange(const TArray<FContentItem>& Reselect)
            {
                if (Context.World != nullptr)
                {
                    // Sin transacción: el actor usa la misma malla, solo cambia cómo se llega a ella. Si al deshacer
                    // otra cosa vuelve la ruta antigua, el registro la sigue (FindByReference).
                    RefreshActorMeshPaths(Context.World->GetAllActors(), *Context.Assets);
                }
                Context.OnAssetsChanged.Broadcast();
                for (const FContentItem& Item : Reselect)
                {
                    if (std::ranges::any_of(Items, [&Item](const FContentItem& Other) { return Other.IsSame(Item); }))
                    {
                        RefreshList(Reselect);
                        break;
                    }
                }
            }

            // Vacío = hecho. Si falla a medias, lo ya movido se queda movido y el mensaje lo dice.
            [[nodiscard]] FString MoveItems(TArray<FContentItem> Moving, const FString& Folder)
            {
                FString Error;
                size_t Count = 0;
                for (FContentItem& Item : Moving)
                {
                    if (GetParentFolder(Item.Path.View()).EqualsIgnoreCase(Folder.View()))
                    {
                        continue; // ya estaba ahí
                    }
                    if (!MoveTo(Item, FString::Printf("{}/{}", Folder, GetPathName(Item.Path.View())), Error))
                    {
                        break;
                    }
                    ++Count;
                }
                if (Count > 0)
                {
                    AfterChange({});
                }
                if (!Error.IsEmpty())
                {
                    return Count == 0 ? Error : FormatText(FARO_TEXT("Editor", "ContMovidosParte", "Movidos {} de {}. {}"), Count, Moving.size(), Error);
                }
                return Count > 0 ? FString() : FormatText(FARO_TEXT("Editor", "ContYaEstaba", "Ya está en {}."), Folder);
            }

            [[nodiscard]] static FString DescribeItems(const TArray<FContentItem>& Some)
            {
                return Some.size() == 1 ? Some.front().Name : FormatText(FARO_TEXT("Editor", "ContElementos", "{} elementos"), Some.size());
            }

            void AskMove(const TArray<FContentItem>& Moving)
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "ContMoverTitulo", "Mover a otra carpeta").ToString();
                Desc.Label = FormatText(FARO_TEXT("Editor", "ContMoverEtiqueta", "Carpeta a la que se lleva {}"), DescribeItems(Moving));
                Desc.Accept = FARO_TEXT("Editor", "ContMoverAceptar", "Mover").ToString();
                Desc.Help = FARO_TEXT("Editor", "ContMoverAyuda",
                                      "Elige una carpeta de la lista con las flechas, o escribe una ruta como /Game/Casas. Si no existe, se crea. "
                                      "Lo que usa estos recursos los sigue encontrando.")
                                .ToString();
                for (const FString& Folder : GetContentFolders(*Context.Assets))
                {
                    Desc.Items.push_back(Folder);
                }
                Desc.Value = GetParentFolder(Moving.front().Path.View());
                FString Target;
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    Target = Value;
                    while (Target.EndsWith("/"))
                    {
                        Target = Target.Left(Target.CharCount() - 1);
                    }
                    FString Error;
                    if (!Context.Assets->GetFileSystem().Exists(Target.View()) && !Context.Assets->CreateFolder(Target, Error))
                    {
                        return Error;
                    }
                    return MoveItems(Moving, Target);
                };
                if (RunNameDialog(GetAncestor(Hwnd, GA_ROOT), Desc, Context.Font))
                {
                    ReportLater(FormatText(FARO_TEXT("Editor", "ContMovido", "{} está ahora en {}."), DescribeItems(Moving), Target), true);
                }
            }

            void AskDelete(TArray<FContentItem> Doomed)
            {
                // Lo que va dentro de una carpeta elegida se borra con ella.
                std::erase_if(Doomed,
                              [Folders = Doomed](const FContentItem& Item)
                              {
                                  return std::ranges::any_of(Folders, [&Item](const FContentItem& Other)
                                                             { return Other.Kind == EContentItem::Folder && !Other.IsSame(Item) &&
                                                                      IsPathInside(Item.Path.View(), Other.Path.View()); });
                              });
                const std::vector<FGuid> Ids = GatherAssets(*Context.Assets, Doomed);
                const TArray<FString> Uses =
                    DescribeUsesOf(*Context.Assets, Context.World != nullptr ? Context.World->GetAllActors() : TArray<AActor*>{}, Ids);
                FConfirmDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "ContEliminarTitulo", "Eliminar recursos").ToString();
                Desc.Question = FormatText(FARO_TEXT("Editor", "ContEliminarPregunta", "¿Eliminar {}?"), DescribeItems(Doomed));
                Desc.Accept = FARO_TEXT("Editor", "ContEliminarAceptar", "Eliminar").ToString();
                Desc.bWarning = !Uses.empty();
                std::vector<FString> Lines;
                if (Doomed.size() > 1)
                {
                    for (size_t Index = 0; Index < std::min(Doomed.size(), MaxListedUses); ++Index)
                    {
                        Lines.push_back(FString::Printf("{}, {}", Doomed[Index].Name, Doomed[Index].TypeText.ToLower()));
                    }
                    if (Doomed.size() > MaxListedUses)
                    {
                        Lines.push_back(FormatText(FARO_TEXT("Editor", "ContEliminarMas", "Y {} más."), Doomed.size() - MaxListedUses));
                    }
                }
                if (std::ranges::any_of(Doomed, [](const FContentItem& Item) { return Item.Kind == EContentItem::Folder; }))
                {
                    Lines.push_back(FormatText(FARO_TEXT("Editor", "ContEliminarCarpeta",
                                                         "Las carpetas se eliminan con todo lo que contienen. Recursos en total: {}."),
                                               Ids.size()));
                }
                if (!Uses.empty())
                {
                    Lines.push_back(FormatText(FARO_TEXT("Editor", "ContEliminarUsos", "Atención: hay referencias que se romperán ({})."), Uses.size()));
                    Lines.insert(Lines.end(), Uses.begin(), Uses.begin() + static_cast<ptrdiff_t>(std::min(Uses.size(), MaxListedUses)));
                    if (Uses.size() > MaxListedUses)
                    {
                        Lines.push_back(FormatText(FARO_TEXT("Editor", "ContEliminarMas", "Y {} más."), Uses.size() - MaxListedUses));
                    }
                }
                else
                {
                    Lines.push_back(FARO_TEXT("Editor", "ContEliminarSinUsos", "Nadie lo usa: ni otros recursos ni el nivel abierto.").ToString());
                }
                Lines.push_back(FARO_TEXT("Editor", "ContEliminarPapelera",
                                          "Irá a la Papelera de reciclaje, desde donde se puede recuperar. Deshacer no lo recupera.")
                                    .ToString());
                Desc.Details = FString::Join(Lines, "\n");
                const HWND Owner = GetAncestor(Hwnd, GA_ROOT);
                if (!RunConfirmDialog(Owner, Desc))
                {
                    ReportLater(FARO_TEXT("Editor", "ContEliminarCancelado", "No se ha eliminado nada.").ToString(), true);
                    return;
                }
                const FFileRemover Remover = [Owner](const std::vector<std::filesystem::path>& Paths) { return MoveToRecycleBin(Owner, Paths); };
                FString Error;
                size_t Count = 0;
                for (const FContentItem& Item : Doomed)
                {
                    const bool bDeleted = Item.Kind == EContentItem::Asset ? Context.Assets->DeleteAsset(Item.Id, Remover, Error)
                                                                           : Context.Assets->DeleteFolder(Item.Path, Remover, Error);
                    if (!bDeleted)
                    {
                        break;
                    }
                    ++Count;
                }
                if (Count > 0)
                {
                    AfterChange({});
                }
                if (!Error.IsEmpty())
                {
                    ReportLater(Count == 0 ? Error
                                           : FormatText(FARO_TEXT("Editor", "ContEliminadosParte", "Eliminados {} de {}. {}"), Count, Doomed.size(), Error),
                                false);
                    return;
                }
                FString Text = FormatText(FARO_TEXT("Editor", "ContEliminado", "Eliminado: {}. Está en la Papelera de reciclaje."), DescribeItems(Doomed));
                if (!Uses.empty())
                {
                    Text = FString::Printf("{} {}", Text,
                                           Uses.size() == 1 ? FormatText(FARO_TEXT("Editor", "ContRotaUna", "Referencia rota: {}"), Uses.front())
                                                            : FormatText(FARO_TEXT("Editor", "ContRotas", "Referencias rotas: {}. La primera: {}"),
                                                                         Uses.size(), Uses.front()));
                }
                ReportLater(Text, true);
            }

            void CreateFolder()
            {
                const FString Name = MakeFreeFolderName(*Context.Assets, Place.Path);
                const FContentItem Folder = MakeFolderItem(FString::Printf("{}/{}", Place.Path, Name));
                FString Error;
                if (!Context.Assets->CreateFolder(Folder.Path, Error))
                {
                    Report(Error, false);
                    return;
                }
                // Con una búsqueda o un filtro puestos no se vería.
                ClearSearch();
                SendMessageW(TypeFilter, CB_SETCURSEL, 0, 0);
                RefreshTree();
                RefreshList();
                Report(FormatText(FARO_TEXT("Editor", "ContCarpetaCreada", "Creada la carpeta {}. Escribe su nombre."), Name), true);
                SetFocus(List);
                SelectOnly(Folder);
                bTreeIsOperand = false;
                StartRename();
            }

            // Con los sonidos elegidos ya dentro: lo habitual es querer variar entre ellos.
            void CreateSoundCue()
            {
                Audio::FSoundCue Cue;
                FAsset Asset;
                Asset.Header.Id = FGuid::NewGuid();
                Asset.Header.Type = EAssetType::SoundCue;
                for (const FContentItem& Item : bTreeIsOperand ? TArray<FContentItem>{} : GetSelectedItems())
                {
                    if (Item.Kind == EContentItem::Asset && Item.Type == EAssetType::Sound)
                    {
                        Cue.Root.Children.push_back({.Type = Audio::ESoundCueNode::Sound, .Sound = Item.Id});
                        Asset.Header.Dependencies.push_back({Item.Id, Item.Path});
                    }
                }
                const FString Base = FARO_TEXT("Editor", "ContCueNombre", "Cue nuevo").ToString();
                FString Name = Base;
                for (int32 Number = 2; Context.Assets->FindByPath(FString::Printf("{}/{}", Place.Path, Name).View()) != nullptr; ++Number)
                {
                    Name = FString::Printf("{} {}", Base, Number);
                }
                const FString Path = FString::Printf("{}/{}", Place.Path, Name);
                Asset.Payload = WriteSoundCuePayload(Cue);
                FString Error;
                if (!Cue.Validate(Error) || !Context.Assets->Save(Path, Asset, Error))
                {
                    Report(Error, false);
                    return;
                }
                ClearSearch();
                SendMessageW(TypeFilter, CB_SETCURSEL, 0, 0);
                Context.OnAssetsChanged.Broadcast(); // rehace también esta lista
                SetFocus(List);
                FContentItem Wanted;
                Wanted.Id = Asset.Header.Id;
                Wanted.Path = Path;
                SelectOnly(Wanted);
                bTreeIsOperand = false;
                StartRename();
                // Después: el foco que entra en el cuadro del nombre cortaría la frase.
                ReportLater(FormatText(FARO_TEXT("Editor", "ContCueCreado", "Creado {}. Sonidos dentro: {}. Escribe su nombre; después, Intro lo abre."), Name,
                                       Cue.Root.Children.size()),
                            true);
            }

            void StartRename()
            {
                if (bTreeIsOperand)
                {
                    SetFocus(Tree); // el control solo edita si tiene el foco
                    SendMessageW(Tree, TVM_EDITLABELW, 0, reinterpret_cast<LPARAM>(GetNext(TVGN_CARET)));
                    return;
                }
                if (const FContentItem* const Main = GetMainItem())
                {
                    SetFocus(List);
                    SendMessageW(List, LVM_EDITLABELW, static_cast<WPARAM>(Main - Items.data()), 0);
                }
            }

            // --- Colecciones ------------------------------------------------------------------------------
            void LoadCollections()
            {
                FVirtualFileSystem& Files = FVirtualFileSystem::Get();
                FString Text;
                FString Error;
                FContentCollections Loaded;
                if (!Files.Exists(CollectionsPath))
                {
                    return;
                }
                if (Files.ReadTextFile(CollectionsPath, Text) && FJsonSerializer::FromString(Text.View(), Loaded, &Error))
                {
                    Collections = std::move(Loaded);
                    return;
                }
                FARO_LOG(LogEditor, Warning, "No se pudieron leer las colecciones de {}: {}", CollectionsPath, Error);
            }

            void SaveCollections() const
            {
                if (!FVirtualFileSystem::Get().WriteTextFile(CollectionsPath, FJsonSerializer::ToString(Collections).View()))
                {
                    Report(FARO_TEXT("Editor", "ContColeccionNoGuardada", "No se han podido guardar las colecciones en el disco.").ToString(), false);
                }
            }

            void AskAddToCollection(const std::vector<FGuid>& Ids)
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "ContColeccionTitulo", "Añadir a una colección").ToString();
                Desc.Label = Ids.size() == 1 ? FormatText(FARO_TEXT("Editor", "ContColeccionUno", "Colección para {}"), Context.Assets->Find(Ids.front())->GetName())
                                             : FormatText(FARO_TEXT("Editor", "ContColeccionVarios", "Colección para {} recursos"), Ids.size());
                Desc.Accept = FARO_TEXT("Editor", "ContColeccionAceptar", "Añadir").ToString();
                Desc.Help = FARO_TEXT("Editor", "ContColeccionAyuda",
                                      "Una colección es una lista de recursos: no los mueve ni los copia. Elige una con las flechas o escribe un "
                                      "nombre nuevo para crearla.")
                                .ToString();
                for (const FContentCollection& Collection : Collections.Items)
                {
                    Desc.Items.push_back(Collection.Name);
                }
                Desc.Value = Desc.Items.empty() ? FString() : Desc.Items.front();
                FString Result;
                Desc.Apply = [&](const FString& Name) -> FString
                {
                    if (Name.IsEmpty())
                    {
                        return FARO_TEXT("Editor", "ContColeccionSinNombre", "Escribe el nombre de la colección.").ToString();
                    }
                    Result = AddToCollection(Name, Ids);
                    return FString();
                };
                if (RunNameDialog(GetAncestor(Hwnd, GA_ROOT), Desc, Context.Font))
                {
                    ReportLater(Result, true);
                }
            }

            FString AddToCollection(const FString& Name, const std::vector<FGuid>& Ids)
            {
                const int32 Count = Collections.Add(Name, Ids);
                SaveCollections();
                RefreshAll();
                return Count == 0 ? FormatText(FARO_TEXT("Editor", "ContColeccionYa", "Ya estaba en la colección {}."), Name)
                                  : FormatText(FARO_TEXT("Editor", "ContColeccionAnadido", "Añadidos a la colección {}: {}."), Name, Count);
            }

            void AskDeleteCollection()
            {
                const FString Name = Place.Path;
                FConfirmDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "ContColeccionEliminarTitulo", "Eliminar colección").ToString();
                Desc.Question = FormatText(FARO_TEXT("Editor", "ContColeccionEliminarPregunta", "¿Eliminar la colección {}?"), Name);
                Desc.Details = FARO_TEXT("Editor", "ContColeccionEliminarDetalle",
                                         "Los recursos no se borran: solo se pierde la lista. No se puede deshacer.")
                                   .ToString();
                Desc.Accept = FARO_TEXT("Editor", "ContEliminarAceptar", "Eliminar").ToString();
                if (RunConfirmDialog(GetAncestor(Hwnd, GA_ROOT), Desc) && Collections.Delete(Name.View()))
                {
                    SaveCollections();
                    RefreshAll();
                    ReportLater(FormatText(FARO_TEXT("Editor", "ContColeccionEliminada", "Colección {} eliminada. Sus recursos siguen en su sitio."), Name), true);
                }
            }

            // --- Arrastrar y soltar -----------------------------------------------------------------------
            void BeginDrag(HWND Source, TArray<FContentItem> What)
            {
                SetFocus(Source);
                Dragged = std::move(What);
                DragSource = Source;
                bDragging = true;
                Drop = {};
                HoverNode = INDEX_NONE;
                SetCapture(Source);
                SetTimer(Source, DragTimerId, DragTimerMs, nullptr);
                GetCursorPos(&DragPoint);
                UpdateDrag();
            }

            [[nodiscard]] FDropTarget FindDropTarget(POINT Screen) const
            {
                FDropTarget Target;
                Target.Text = FARO_TEXT("Editor", "ContSoltarFuera", "Suéltalo en la vista 3D, en una carpeta o en una colección.").ToString();
                if (Context.IsOverViewport && Context.IsOverViewport(Screen))
                {
                    const FContentItem* const Mesh = DraggedMesh();
                    Target.bViewport = Mesh != nullptr;
                    Target.Text = Mesh != nullptr ? FormatText(FARO_TEXT("Editor", "ContSoltarNivel", "Soltar para colocar {} en el nivel."), Mesh->Name)
                                                  : FARO_TEXT("Editor", "ColocarSoloMallas", "Solo las mallas se pueden colocar en el nivel.").ToString();
                    if (std::ranges::count(Dragged, EAssetType::StaticMesh, &FContentItem::Type) > 1)
                    {
                        Target.Text = FString::Printf("{} {}", Target.Text,
                                                      FARO_TEXT("Editor", "ContSoltarUna", "Las demás mallas no: se colocan de una en una."));
                    }
                    return Target;
                }
                const HWND Window = WindowFromPoint(Screen);
                FContentPlace Where;
                FString Name;
                if (Window == Tree)
                {
                    const int32 Index = NodeAt(Screen);
                    if (Index == INDEX_NONE)
                    {
                        return Target;
                    }
                    Where = Nodes[static_cast<size_t>(Index)].Place;
                    Name = Nodes[static_cast<size_t>(Index)].Text;
                }
                else if (Window == List)
                {
                    LVHITTESTINFO Hit = {};
                    Hit.pt = Screen;
                    ScreenToClient(List, &Hit.pt);
                    const auto Row = static_cast<int32>(SendMessageW(List, LVM_HITTEST, 0, reinterpret_cast<LPARAM>(&Hit)));
                    if (!IsRow(Row) || Items[static_cast<size_t>(Row)].Kind != EContentItem::Folder)
                    {
                        return Target;
                    }
                    Where = {EContentPlace::Folder, Items[static_cast<size_t>(Row)].Path};
                    Name = Items[static_cast<size_t>(Row)].Name;
                }
                else
                {
                    return Target;
                }
                if (Where.Kind == EContentPlace::CollectionsRoot)
                {
                    return Target;
                }
                if (Where.Kind == EContentPlace::Collection)
                {
                    Target.Place = Where;
                    Target.Text = FormatText(FARO_TEXT("Editor", "ContSoltarColeccion", "Soltar para añadir a la colección {}."), Name);
                    return Target;
                }
                for (const FContentItem& Item : Dragged)
                {
                    if (Item.Kind == EContentItem::Folder && IsPathInside(Where.Path.View(), Item.Path.View()))
                    {
                        Target.Text = FARO_TEXT("Editor", "ContSoltarDentro", "Una carpeta no se puede mover dentro de sí misma.").ToString();
                        return Target;
                    }
                }
                Target.Place = Where;
                Target.Text = FormatText(FARO_TEXT("Editor", "ContSoltarCarpeta", "Soltar para mover a {}."), Name);
                return Target;
            }

            [[nodiscard]] const FContentItem* DraggedMesh() const
            {
                const auto Found = std::ranges::find(Dragged, EAssetType::StaticMesh, &FContentItem::Type);
                return Found != Dragged.end() ? &*Found : nullptr;
            }

            [[nodiscard]] int32 NodeAt(POINT Screen) const
            {
                TVHITTESTINFO Hit = {};
                Hit.pt = Screen;
                ScreenToClient(Tree, &Hit.pt);
                SendMessageW(Tree, TVM_HITTEST, 0, reinterpret_cast<LPARAM>(&Hit));
                return NodeOf(Hit.hItem);
            }

            // Posición de un mensaje de ratón: donde estaba el puntero entonces, no donde esté ahora.
            void DragTo(HWND Window, LPARAM Position)
            {
                DragPoint = {GET_X_LPARAM(Position), GET_Y_LPARAM(Position)};
                ClientToScreen(Window, &DragPoint);
                UpdateDrag();
            }

            void UpdateDrag()
            {
                FDropTarget Now = FindDropTarget(DragPoint);
                if (Now.Text != Drop.Text || Now.Place != Drop.Place || Now.bViewport != Drop.bViewport)
                {
                    Drop = std::move(Now);
                    ShowDropHighlight();
                    // El destino, o el motivo de que no valga, por escrito: no solo en el cursor.
                    Context.SetStatus(Drop.Text, false);
                }
                SetCursor(LoadCursorW(nullptr, Drop.IsValid() ? IDC_HAND : IDC_NO));
            }

            void ShowDropHighlight() const
            {
                const int32 Node = Drop.Place ? NodeOf(*Drop.Place) : INDEX_NONE;
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_DROPHILITE, Node != INDEX_NONE ? reinterpret_cast<LPARAM>(NodeItems[static_cast<size_t>(Node)]) : 0);
                // Sin LVIS_DROPHILITED: Windows rellenaría la fila y parecería elegida. Lo pinta OnListCustomDraw.
                InvalidateRect(List, nullptr, FALSE);
            }

            [[nodiscard]] bool IsDropRow(int32 Row) const
            {
                return Drop.Place && Drop.Place->Kind == EContentPlace::Folder && IsRow(Row) &&
                       Items[static_cast<size_t>(Row)].Kind == EContentItem::Folder && Items[static_cast<size_t>(Row)].Path == Drop.Place->Path;
            }

            // Junto al borde del árbol desplaza; parado sobre una carpeta plegada, la despliega.
            void OnDragTimer()
            {
                const POINT Screen = DragPoint;
                if (WindowFromPoint(Screen) == Tree)
                {
                    RECT Rect = {};
                    GetWindowRect(Tree, &Rect);
                    const int Edge = GetLineHeight();
                    if (Screen.y < Rect.top + Edge || Screen.y > Rect.bottom - Edge)
                    {
                        SendMessageW(Tree, WM_VSCROLL, Screen.y < Rect.top + Edge ? SB_LINEUP : SB_LINEDOWN, 0);
                    }
                    const int32 Node = NodeAt(Screen);
                    HoverTicks = Node == HoverNode ? HoverTicks + 1 : 0;
                    HoverNode = Node;
                    if (Node != INDEX_NONE && HoverTicks == DragExpandTicks)
                    {
                        SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(NodeItems[static_cast<size_t>(Node)]));
                    }
                }
                UpdateDrag();
            }

            void EndDrag(bool bDrop)
            {
                if (!bDragging)
                {
                    return;
                }
                bDragging = false; // antes de soltar la captura: WM_CAPTURECHANGED vuelve a entrar aquí
                const FDropTarget Target = std::move(Drop);
                Drop = {};
                KillTimer(DragSource, DragTimerId);
                ReleaseCapture();
                ShowDropHighlight(); // ya sin destino: lo quita
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                if (!bDrop)
                {
                    Context.SetStatus(FARO_TEXT("Editor", "OutArrastreCancelado", "Arrastre cancelado: todo sigue en su sitio.").ToString(), true);
                    return;
                }
                if (Target.bViewport)
                {
                    Context.PlaceAsset(DraggedMesh()->Id, DragPoint);
                }
                else if (!Target.Place)
                {
                    Report(Target.Text, false);
                }
                else if (Target.Place->Kind == EContentPlace::Collection)
                {
                    Report(AddToCollection(Target.Place->Path, GatherAssets(*Context.Assets, Dragged)), true);
                }
                else
                {
                    const FString Error = MoveItems(Dragged, Target.Place->Path);
                    Report(Error.IsEmpty() ? FormatText(FARO_TEXT("Editor", "ContMovido", "{} está ahora en {}."), DescribeItems(Dragged), Target.Place->Path)
                                           : Error,
                           Error.IsEmpty());
                }
            }

            // --- Órdenes ----------------------------------------------------------------------------------
            // Aquello sobre lo que actúan: la carpeta del árbol si el foco está (o estuvo) en él; si no, lo
            // elegido en la lista. Los archivos sueltos y los puntos de montaje no se manejan desde aquí.
            [[nodiscard]] TArray<FContentItem> GetOperands() const
            {
                if (bTreeIsOperand)
                {
                    return IsMovableFolder(Place) ? TArray<FContentItem>{MakeFolderItem(Place.Path)} : TArray<FContentItem>{};
                }
                TArray<FContentItem> Result = GetSelectedItems();
                std::erase_if(Result, [](const FContentItem& Item) { return Item.Kind == EContentItem::File; });
                return Result;
            }
            [[nodiscard]] const FContentItem* GetMainAsset() const
            {
                const FContentItem* const Main = bTreeIsOperand ? nullptr : GetMainItem();
                return Main != nullptr && Main->Kind == EContentItem::Asset ? Main : nullptr;
            }

            [[nodiscard]] const FContentItem* GetMainSound() const
            {
                const FContentItem* const Main = GetMainAsset();
                return Main != nullptr && (Main->Type == EAssetType::Sound || Main->Type == EAssetType::SoundCue) ? Main : nullptr;
            }

            [[nodiscard]] const FContentItem* GetMainGraph() const
            {
                const FContentItem* const Main = GetMainAsset();
                return Main != nullptr && Main->Type == EAssetType::Graph ? Main : nullptr;
            }

            [[nodiscard]] const FContentItem* GetMainWidget() const
            {
                const FContentItem* const Main = GetMainAsset();
                return Main != nullptr && Main->Type == EAssetType::Widget ? Main : nullptr;
            }

            [[nodiscard]] const FContentItem* GetMainAnimation() const
            {
                const FContentItem* const Main = GetMainAsset();
                return Main != nullptr && Main->Type == EAssetType::AnimStateMachine ? Main : nullptr;
            }

            [[nodiscard]] const FContentItem* GetMainEffect() const
            {
                const FContentItem* const Main = GetMainAsset();
                return Main != nullptr && Main->Type == EAssetType::ParticleSystem ? Main : nullptr;
            }

            [[nodiscard]] const FContentItem* GetMainSequence() const
            {
                const FContentItem* const Main = GetMainAsset();
                return Main != nullptr && Main->Type == EAssetType::LevelSequence ? Main : nullptr;
            }

            [[nodiscard]] bool CanAct(EContentAction Action) const
            {
                if (Context.Assets == nullptr || bDragging || (Context.History != nullptr && Context.History->IsOpen()))
                {
                    return false;
                }
                // Renombrar, mover o eliminar cambia los usos del nivel, y mientras se juega está en espera (14B).
                if (Context.bPlaying && (Action == EContentAction::Place || Action == EContentAction::Rename || Action == EContentAction::Move || Action == EContentAction::Delete))
                {
                    return false;
                }
                switch (Action)
                {
                case EContentAction::Place: return GetMainAsset() != nullptr && Context.PlaceAsset;
                case EContentAction::FindReferences: return GetMainAsset() != nullptr;
                case EContentAction::Rename:
                {
                    const FContentItem* const Main = GetMainItem();
                    return bTreeIsOperand ? IsEditable(Place) : Main != nullptr && Main->Kind != EContentItem::File;
                }
                case EContentAction::Delete: return !GetOperands().empty() || (bTreeIsOperand && Place.Kind == EContentPlace::Collection);
                case EContentAction::Move: return !GetOperands().empty();
                case EContentAction::NewFolder: return Place.Kind == EContentPlace::Folder;
                case EContentAction::ParentFolder: return IsMovableFolder(Place);
                case EContentAction::AddToCollection: return !GatherAssets(*Context.Assets, GetOperands()).empty();
                case EContentAction::RemoveFromCollection: return Place.Kind == EContentPlace::Collection && !bTreeIsOperand && !GetOperands().empty();
                case EContentAction::DeleteCollection: return Place.Kind == EContentPlace::Collection;
                case EContentAction::Reimport: return GetMainAsset() != nullptr && Context.ReimportAsset;
                case EContentAction::PreviewSound: return GetMainSound() != nullptr && Context.PreviewSound;
                case EContentAction::DescribeSound: return GetMainSound() != nullptr && Context.DescribeSound;
                case EContentAction::NewSoundCue: return Place.Kind == EContentPlace::Folder;
                case EContentAction::EditSoundCue:
                    return GetMainSound() != nullptr && GetMainSound()->Type == EAssetType::SoundCue && Context.EditSoundCue;
                case EContentAction::NewGraph: return Place.Kind == EContentPlace::Folder && Context.NewGraph;
                case EContentAction::EditGraph: return GetMainGraph() != nullptr && Context.EditGraph;
                case EContentAction::NewWidget: return Place.Kind == EContentPlace::Folder && Context.NewWidget;
                case EContentAction::EditWidget: return GetMainWidget() != nullptr && Context.EditWidget;
                case EContentAction::NewAnimation: return Place.Kind == EContentPlace::Folder && Context.NewAnimation;
                case EContentAction::EditAnimation: return GetMainAnimation() != nullptr && Context.EditAnimation;
                case EContentAction::NewEffect: return Place.Kind == EContentPlace::Folder && Context.NewEffect;
                case EContentAction::EditEffect: return GetMainEffect() != nullptr && Context.EditEffect;
                case EContentAction::NewSequence: return Place.Kind == EContentPlace::Folder && Context.NewSequence;
                case EContentAction::EditSequence: return GetMainSequence() != nullptr && Context.EditSequence;
                case EContentAction::Search:
                case EContentAction::ToggleGrid: return true;
                case EContentAction::SelectAll: return !Items.empty();
                }
                return false;
            }

            void OnAction(EContentAction Action)
            {
                if (!CanAct(Action))
                {
                    return;
                }
                switch (Action)
                {
                case EContentAction::Place: Context.PlaceAsset(GetMainAsset()->Id, std::nullopt); break;
                case EContentAction::Rename: StartRename(); break;
                case EContentAction::Move: AskMove(GetOperands()); break;
                case EContentAction::Delete:
                    if (bTreeIsOperand && Place.Kind == EContentPlace::Collection)
                    {
                        AskDeleteCollection();
                    }
                    else
                    {
                        AskDelete(GetOperands());
                    }
                    break;
                case EContentAction::NewFolder: CreateFolder(); break;
                case EContentAction::PreviewSound: Context.PreviewSound(FGuid(GetMainSound()->Id)); break;
                case EContentAction::DescribeSound:
                {
                    // Pedida por la persona: se dice con cualquier verbosidad.
                    const FString Text = Context.DescribeSound(GetMainSound()->Id);
                    Context.Announce({.Text = Text,
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .ActivityId = "Faro.Content"});
                    break;
                }
                case EContentAction::NewSoundCue: CreateSoundCue(); break;
                case EContentAction::EditSoundCue: Context.EditSoundCue(FGuid(GetMainSound()->Id)); break;
                case EContentAction::NewGraph: Context.NewGraph(FString(Place.Path)); break;
                case EContentAction::EditGraph: Context.EditGraph(FGuid(GetMainGraph()->Id)); break;
                case EContentAction::NewWidget: Context.NewWidget(FString(Place.Path)); break;
                case EContentAction::EditWidget: Context.EditWidget(FGuid(GetMainWidget()->Id)); break;
                case EContentAction::NewAnimation: Context.NewAnimation(FString(Place.Path)); break;
                case EContentAction::EditAnimation: Context.EditAnimation(FGuid(GetMainAnimation()->Id)); break;
                case EContentAction::NewEffect: Context.NewEffect(FString(Place.Path)); break;
                case EContentAction::EditEffect: Context.EditEffect(FGuid(GetMainEffect()->Id)); break;
                case EContentAction::NewSequence: Context.NewSequence(FString(Place.Path)); break;
                case EContentAction::EditSequence: Context.EditSequence(FGuid(GetMainSequence()->Id)); break;
                case EContentAction::FindReferences:
                {
                    const FContentItem Asset = *GetMainAsset();
                    const HWND Focus = GetFocus();
                    ShowTextViewer(GetAncestor(Hwnd, GA_ROOT), FormatText(FARO_TEXT("Editor", "ContRefTitulo", "Referencias de {}"), Asset.Name),
                                   DescribeAssetReferences(*Context.Assets, Context.World != nullptr ? Context.World->GetAllActors() : TArray<AActor*>{},
                                                           Asset.Id),
                                   Context.Font, Context.DpiScale);
                    if (Focus != nullptr && IsWindow(Focus))
                    {
                        SetFocus(Focus);
                    }
                    break;
                }
                case EContentAction::Search:
                    SetFocus(Search);
                    SendMessageW(Search, EM_SETSEL, 0, -1);
                    break;
                case EContentAction::SelectAll:
                    SetFocus(List);
                    SetRowState(INDEX_NONE, LVIS_SELECTED); // -1 = todas las filas
                    Context.SetStatus(FormatText(FARO_TEXT("Editor", "ContTodoElegido", "Elegidos todos: {}."), Items.size()), true);
                    break;
                case EContentAction::ToggleGrid:
                    Context.Preferences->bContentGrid = !Context.Preferences->bContentGrid;
                    Context.SavePreferences();
                    ApplyView();
                    Context.SetStatus((IsGrid() ? FARO_TEXT("Editor", "ContVistaCuadricula", "Vista de cuadrícula con miniaturas.")
                                                : FARO_TEXT("Editor", "ContVistaLista", "Vista de lista con columnas."))
                                          .ToString(),
                                      true);
                    break;
                case EContentAction::ParentFolder:
                {
                    const FContentItem From = MakeFolderItem(Place.Path);
                    GoTo({EContentPlace::Folder, GetParentFolder(Place.Path.View())});
                    SelectOnly(From); // de donde se viene, para poder volver con Intro
                    Context.SetStatus(DescribeList(), true);
                    break;
                }
                case EContentAction::AddToCollection: AskAddToCollection(GatherAssets(*Context.Assets, GetOperands())); break;
                case EContentAction::RemoveFromCollection:
                {
                    const TArray<FContentItem> Removed = GetOperands();
                    Collections.Remove(Place.Path.View(), GatherAssets(*Context.Assets, Removed));
                    SaveCollections();
                    RefreshList();
                    Report(FormatText(FARO_TEXT("Editor", "ContColeccionQuitado", "Fuera de la colección {}: {}. No se ha borrado del disco."), Place.Path,
                                      DescribeItems(Removed)),
                           true);
                    break;
                }
                case EContentAction::DeleteCollection: AskDeleteCollection(); break;
                case EContentAction::Reimport:
                    for (const FContentItem& Item : GetOperands())
                    {
                        if (Item.Kind == EContentItem::Asset)
                        {
                            Context.ReimportAsset(Item.Id);
                        }
                    }
                    break;
                }
            }

            // Intro o doble clic en la lista.
            void OpenMainItem()
            {
                const FContentItem* const Main = GetMainItem();
                if (Main == nullptr)
                {
                    return;
                }
                if (Main->Kind == EContentItem::Folder)
                {
                    GoTo({EContentPlace::Folder, FString(Main->Path)});
                    Context.SetStatus(DescribeList(), true);
                }
                else if (CanAct(EContentAction::EditSoundCue))
                {
                    OnAction(EContentAction::EditSoundCue);
                }
                else if (CanAct(EContentAction::EditGraph))
                {
                    OnAction(EContentAction::EditGraph);
                }
                else if (CanAct(EContentAction::EditWidget))
                {
                    OnAction(EContentAction::EditWidget);
                }
                else if (CanAct(EContentAction::EditAnimation))
                {
                    OnAction(EContentAction::EditAnimation);
                }
                else if (CanAct(EContentAction::EditEffect))
                {
                    OnAction(EContentAction::EditEffect);
                }
                else if (CanAct(EContentAction::EditSequence))
                {
                    OnAction(EContentAction::EditSequence);
                }
                else if (CanAct(EContentAction::PreviewSound))
                {
                    OnAction(EContentAction::PreviewSound);
                }
                else if (Main->Kind == EContentItem::Asset && CanAct(EContentAction::Place))
                {
                    Context.PlaceAsset(Main->Id, std::nullopt); // si no es una malla, dice por qué no se puede
                }
                else
                {
                    Report(FARO_TEXT("Editor", "ContSoloArchivo", "Es un archivo suelto, no un recurso del motor: para usarlo, impórtalo.").ToString(), false);
                }
            }

            void Report(const FString& Text, bool bSuccess) const
            {
                Context.SetStatus(Text, false);
                Context.Announce(MakeRequest(Text, bSuccess));
            }
            // Tras un diálogo: el lector va a decir antes adónde vuelve el foco.
            void ReportLater(const FString& Text, bool bSuccess) const { Context.NotifyWhenReady(MakeRequest(Text, bSuccess)); }

            [[nodiscard]] static AccessibilityKit::FAnnounceRequest MakeRequest(const FString& Text, bool bSuccess)
            {
                return {.Text = Text,
                        .Importance = bSuccess ? AccessibilityKit::EAnnounceImportance::Normal : AccessibilityKit::EAnnounceImportance::Essential,
                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                        .Cue = bSuccess ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Error,
                        .ActivityId = "Faro.Content"};
            }

            // --- Teclas y ratón que los controles no conocen ----------------------------------------------
            static LRESULT CALLBACK ControlProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FContentBrowserPanel*>(Data);
                switch (Message)
                {
                case WM_APP:
                    if (Window == Panel->List)
                    {
                        Panel->OpenMainItem();
                        return 0;
                    }
                    break;
                case WM_GETDLGCODE:
                {
                    // Sin esto, IsDialogMessage se quedaría el Intro para el botón predeterminado.
                    const MSG* const Pending = reinterpret_cast<const MSG*>(LParam);
                    const bool bEnter = Pending != nullptr && Pending->message == WM_KEYDOWN && Pending->wParam == VK_RETURN && Window == Panel->List;
                    return DefSubclassProc(Window, Message, WParam, LParam) | (bEnter ? DLGC_WANTMESSAGE : 0);
                }
                case WM_KEYDOWN:
                    if (Panel->bDragging)
                    {
                        if (WParam == VK_ESCAPE)
                        {
                            Panel->EndDrag(false);
                        }
                        return 0;
                    }
                    if (Window == Panel->List && WParam == VK_SPACE && GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_SHIFT) >= 0 &&
                        !Panel->IsTypingName() && Panel->CanAct(EContentAction::PreviewSound))
                    {
                        Panel->bSwallowSpace = true; // su WM_CHAR iría a la búsqueda por nombre de la lista
                        if ((LParam & (1 << 30)) == 0)
                        {
                            Panel->OnAction(EContentAction::PreviewSound);
                        }
                        return 0;
                    }
                    break;
                case WM_CHAR:
                    if (Window == Panel->List)
                    {
                        if (WParam == L' ' && std::exchange(Panel->bSwallowSpace, false))
                        {
                            return 0;
                        }
                        Panel->LastTypedAt = WParam > L' ' || Panel->IsTypingName() ? GetTickCount64() : 0;
                    }
                    break;
                case WM_RBUTTONDOWN:
                    if (Window == Panel->Tree)
                    {
                        // El menú contextual actúa sobre lo pulsado. La lista ya lo hace sola.
                        SetFocus(Window);
                        POINT Screen{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                        ClientToScreen(Window, &Screen);
                        if (const int32 Index = Panel->NodeAt(Screen); Index != INDEX_NONE)
                        {
                            SendMessageW(Window, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Panel->NodeItems[static_cast<size_t>(Index)]));
                        }
                        return 0;
                    }
                    break;
                case WM_CONTEXTMENU:
                    if (LParam == -1)
                    {
                        LParam = Panel->GetMenuPosition(Window);
                    }
                    break;
                case WM_MOUSEMOVE:
                    if (Panel->bDragging)
                    {
                        Panel->DragTo(Window, LParam);
                        return 0;
                    }
                    break;
                case WM_LBUTTONUP:
                    if (Panel->bDragging)
                    {
                        Panel->DragTo(Window, LParam); // el sitio exacto donde se suelta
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
                    RemoveWindowSubclass(Window, ControlProc, SubclassId);
                    break;
                default:
                    break;
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            // Escribiendo el principio de un nombre para saltar a él, un espacio es parte del nombre.
            [[nodiscard]] bool IsTypingName() const { return LastTypedAt != 0 && GetTickCount64() - LastTypedAt < 1000; }

            // Con el teclado, el menú sale junto al elemento con el foco. -1 = donde decida la ventana.
            [[nodiscard]] LPARAM GetMenuPosition(HWND Window) const
            {
                RECT Rect = {};
                bool bFound = false;
                if (Window == Tree)
                {
                    SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, reinterpret_cast<LPARAM>(GetNext(TVGN_CARET)));
                    *reinterpret_cast<HTREEITEM*>(&Rect) = GetNext(TVGN_CARET);
                    bFound = GetNext(TVGN_CARET) != nullptr && SendMessageW(Tree, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Rect)) != 0;
                }
                else if (const int32 Row = GetFocusedRow(); Row != INDEX_NONE)
                {
                    SendMessageW(List, LVM_ENSUREVISIBLE, static_cast<WPARAM>(Row), FALSE);
                    Rect.left = LVIR_LABEL;
                    bFound = SendMessageW(List, LVM_GETITEMRECT, static_cast<WPARAM>(Row), reinterpret_cast<LPARAM>(&Rect)) != 0;
                }
                if (!bFound)
                {
                    return -1;
                }
                POINT Corner{Rect.left, Rect.bottom};
                ClientToScreen(Window, &Corner);
                return MAKELPARAM(Corner.x, Corner.y);
            }

            uint64 LastTypedAt = 0; // última letra escrita en la lista
            bool bSwallowSpace = false;
            HWND TreeLabel = nullptr;
            HWND Tree = nullptr;
            HWND SearchLabel = nullptr;
            HWND Search = nullptr;
            HWND TypeLabel = nullptr;
            HWND TypeFilter = nullptr;
            HWND ListLabel = nullptr;
            HWND List = nullptr;
            AccessibilityKit::FAccessibleSplitter Splitter;
            FDelegateHandle AssetsChangedHandle;

            FContentCollections Collections;
            FContentPlace Place{EContentPlace::Folder, "/Game"};
            FContentPlace ShownPlace; // el de las filas que hay ahora en la lista
            TArray<FContentTreeNode> Nodes;
            TArray<HTREEITEM> NodeItems; // uno por nodo
            TArray<FContentItem> Items;  // uno por fila
            bool bShowsFolders = false;  // columna Carpeta
            bool bTreeIsOperand = false;
            bool bSyncing = false; // los cambios de los controles los provoca el panel
            std::optional<FPendingRename> PendingRename;

            HIMAGELIST Images = nullptr;
            std::map<std::string, FThumbnail> ThumbnailCache; // por GUID
            size_t NextThumbnail = 0;

            bool bDragging = false;
            HWND DragSource = nullptr;
            POINT DragPoint = {}; // en pantalla
            TArray<FContentItem> Dragged;
            FDropTarget Drop;
            int32 HoverNode = INDEX_NONE;
            int HoverTicks = 0;
        };
    }

    std::unique_ptr<FEditorPanel> CreateContentBrowserPanel(FEditorContext& Context)
    {
        return std::make_unique<FContentBrowserPanel>(EEditorPanelId::ContentBrowser, Context);
    }
}
