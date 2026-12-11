// OutlinerPanel.cpp — World Outliner (árbol de actores) y Details (propiedades del seleccionado).
//
// Aún no hay mundo ni actores (llegan con el Engine): el árbol muestra solo el nivel vacío y
// Details explica que no hay selección. Los controles son nativos (TreeView y ListView), que
// ya traen proveedor UIA completo: rol, nivel, expandido/contraído, posición "1 de 3"…
#include <windows.h>

#include <commctrl.h>

#include <algorithm>

#include "AccessibleControls.h"
#include "Panels/EditorPanel.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int IdOutlinerTree = 200;
        constexpr int IdDetailsList = 300;

        class FOutlinerPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

        protected:
            void OnCreate() override
            {
                const FString TreeName = FARO_TEXT("Editor", "OutlinerArbol", "Actores del nivel").ToString();
                Label = CreateLabel(TreeName);
                Tree = CreateChild(WC_TREEVIEWW,
                                   WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT |
                                       TVS_SHOWSELALWAYS,
                                   0, IdOutlinerTree, TreeName);
                AccessibilityKit::SetContextHelp(Tree, FARO_TEXT("Editor", "AyudaOutlinerArbol",
                                                           "Árbol de actores del nivel: flechas arriba y abajo para recorrerlo; "
                                                           "derecha e izquierda despliegan y pliegan. Estará vacío hasta que existan los mundos.")
                                                     .ToString());

                const std::wstring LevelName = FARO_TEXT("Editor", "OutlinerNivelVacio", "Nivel sin título (sin actores)")
                                                   .ToString()
                                                   .ToWide();
                TVINSERTSTRUCTW Insert = {};
                Insert.hParent = TVI_ROOT;
                Insert.hInsertAfter = TVI_LAST;
                Insert.item.mask = TVIF_TEXT;
                Insert.item.pszText = const_cast<wchar_t*>(LevelName.c_str());
                const HTREEITEM Root = reinterpret_cast<HTREEITEM>(
                    SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert)));
                // Seleccionado desde el principio: al llegar con Tab el lector lee un elemento,
                // no "árbol vacío".
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Root));
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Width = Inner.right - Inner.left;
                MoveWindow(Label, Inner.left, Inner.top, Width, Line, TRUE);
                MoveWindow(Tree, Inner.left, Inner.top + Line, Width, std::max(0, static_cast<int>(Inner.bottom - Inner.top) - Line),
                           TRUE);
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "OutlinerDescripcion", "Lista jerárquica de los actores del nivel abierto.");
            }

        private:
            HWND Label = nullptr;
            HWND Tree = nullptr;
        };

        class FDetailsPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

        protected:
            void OnCreate() override
            {
                Hint = CreateLabel(FARO_TEXT("Editor", "DetailsSinSeleccion", "No hay ningún actor seleccionado.").ToString());
                const FString ListName = FARO_TEXT("Editor", "DetailsLista", "Propiedades").ToString();
                Label = CreateLabel(ListName);
                List = CreateChild(WC_LISTVIEWW, WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                                   0, IdDetailsList, ListName);
                AccessibilityKit::SetContextHelp(List, FARO_TEXT("Editor", "AyudaDetailsLista",
                                                           "Tabla de propiedades del actor seleccionado: flechas para recorrerla. "
                                                           "Vacía mientras no haya ningún actor seleccionado.")
                                                     .ToString());
                SendMessageW(List, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);

                // Cabeceras: los lectores las leen al cambiar de columna en modo tabla.
                const FString Columns[2] = {
                    FARO_TEXT("Editor", "DetailsColumnaPropiedad", "Propiedad").ToString(),
                    FARO_TEXT("Editor", "DetailsColumnaValor", "Valor").ToString(),
                };
                for (int Index = 0; Index < 2; ++Index)
                {
                    std::wstring Text = Columns[Index].ToWide();
                    LVCOLUMNW Column = {};
                    Column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
                    Column.pszText = Text.data();
                    Column.cx = Px(140.0f);
                    Column.iSubItem = Index;
                    SendMessageW(List, LVM_INSERTCOLUMNW, Index, reinterpret_cast<LPARAM>(&Column));
                }
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Width = Inner.right - Inner.left;
                MoveWindow(Hint, Inner.left, Inner.top, Width, Line, TRUE);
                MoveWindow(Label, Inner.left, Inner.top + Line, Width, Line, TRUE);
                const int ListTop = Inner.top + 2 * Line;
                MoveWindow(List, Inner.left, ListTop, Width, std::max(0, static_cast<int>(Inner.bottom) - ListTop), TRUE);
                SendMessageW(List, LVM_SETCOLUMNWIDTH, 0, Width / 2);
                SendMessageW(List, LVM_SETCOLUMNWIDTH, 1, LVSCW_AUTOSIZE_USEHEADER);
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "DetailsDescripcion", "Propiedades editables del actor seleccionado.");
            }

        private:
            HWND Hint = nullptr;
            HWND Label = nullptr;
            HWND List = nullptr;
        };
    }

    std::unique_ptr<FEditorPanel> CreateOutlinerPanel(FEditorContext& Context)
    {
        return std::make_unique<FOutlinerPanel>(EEditorPanelId::Outliner, Context);
    }

    std::unique_ptr<FEditorPanel> CreateDetailsPanel(FEditorContext& Context)
    {
        return std::make_unique<FDetailsPanel>(EEditorPanelId::Details, Context);
    }
}
