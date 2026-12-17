// OutlinerPanel.cpp — World Outliner (árbol de actores).
//
// Aún no muestra los actores: solo el nivel vacío. El control es nativo (TreeView), que ya trae
// proveedor UIA completo: rol, nivel, expandido/contraído, posición "1 de 3"…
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
    }

    std::unique_ptr<FEditorPanel> CreateOutlinerPanel(FEditorContext& Context)
    {
        return std::make_unique<FOutlinerPanel>(EEditorPanelId::Outliner, Context);
    }
}
