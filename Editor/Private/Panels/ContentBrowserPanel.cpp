// ContentBrowserPanel.cpp — Content Browser: árbol de carpetas + lista de recursos.
//
// Por ahora muestra el contenido del motor (/Engine) tal como está en disco; cuando existan
// los proyectos (/Game) y los recursos importados, el origen cambiará pero la interfaz no.
// Entre árbol y lista hay un separador accesible (FAccessibleSplitter): el ancho del árbol se
// guarda con la distribución.
#include <windows.h>

#include <commctrl.h>

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <vector>

#include "AccessibleControls.h"
#include "AccessibleSplitter.h"
#include "Panels/EditorPanel.h"
#include "Paths.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int IdFolderTree = 400;
        constexpr int IdAssetList = 401;
        constexpr int IdTreeSplitter = 402;
        constexpr int MaxFolderDepth = 8;

        class FContentBrowserPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

        protected:
            void OnCreate() override
            {
                const FString TreeName = FARO_TEXT("Editor", "ContentCarpetas", "Carpetas").ToString();
                TreeLabel = CreateLabel(TreeName);
                Tree = CreateChild(WC_TREEVIEWW,
                                   WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT |
                                       TVS_SHOWSELALWAYS,
                                   0, IdFolderTree, TreeName);
                AccessibilityKit::SetContextHelp(Tree, FARO_TEXT("Editor", "AyudaContentArbol",
                                                           "Carpetas de recursos: flechas para recorrerlas; su contenido aparece en la "
                                                           "lista Recursos, a la que se llega con Tab.")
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

                const FString ListName = FARO_TEXT("Editor", "ContentRecursos", "Recursos").ToString();
                ListLabel = CreateLabel(ListName);
                List = CreateChild(WC_LISTVIEWW, WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                                   0, IdAssetList, ListName);
                AccessibilityKit::SetContextHelp(List, FARO_TEXT("Editor", "AyudaContentLista",
                                                           "Recursos de la carpeta elegida, con nombre, tipo y tamaño: flechas para recorrerlos.")
                                                     .ToString());
                SendMessageW(List, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
                const FString Columns[3] = {
                    FARO_TEXT("Editor", "ContentColumnaNombre", "Nombre").ToString(),
                    FARO_TEXT("Editor", "ContentColumnaTipo", "Tipo").ToString(),
                    FARO_TEXT("Editor", "ContentColumnaTamano", "Tamaño").ToString(),
                };
                for (int Index = 0; Index < 3; ++Index)
                {
                    std::wstring Text = Columns[Index].ToWide();
                    LVCOLUMNW Column = {};
                    Column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM | LVCF_FMT;
                    Column.fmt = Index == 2 ? LVCFMT_RIGHT : LVCFMT_LEFT;
                    Column.pszText = Text.data();
                    Column.cx = Px(Index == 0 ? 220.0f : 100.0f);
                    Column.iSubItem = Index;
                    SendMessageW(List, LVM_INSERTCOLUMNW, Index, reinterpret_cast<LPARAM>(&Column));
                }

                PopulateFolders();
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Width = Inner.right - Inner.left;
                const int Height = std::max(0, static_cast<int>(Inner.bottom - Inner.top) - Line);
                const int SplitterWidth = std::max(3, Px(6.0f));

                const float MaxTreeDip = std::max(120.0f, (static_cast<float>(Width - SplitterWidth) / Context.DpiScale) - 160.0f);
                const float TreeDip = std::clamp(Context.Layout->ContentTreeWidth, 120.0f, MaxTreeDip);
                const int TreeWidth = std::min(Px(TreeDip), Width);
                Splitter.SetRange(120.0f, MaxTreeDip, TreeDip);

                MoveWindow(TreeLabel, Inner.left, Inner.top, TreeWidth, Line, TRUE);
                MoveWindow(Tree, Inner.left, Inner.top + Line, TreeWidth, Height, TRUE);
                MoveWindow(static_cast<HWND>(Splitter.GetHandle()), Inner.left + TreeWidth, Inner.top, SplitterWidth,
                           Inner.bottom - Inner.top, TRUE);
                const int ListLeft = Inner.left + TreeWidth + SplitterWidth;
                const int ListWidth = std::max(0, static_cast<int>(Inner.right) - ListLeft);
                MoveWindow(ListLabel, ListLeft, Inner.top, ListWidth, Line, TRUE);
                MoveWindow(List, ListLeft, Inner.top + Line, ListWidth, Height, TRUE);
            }

            LRESULT OnMessage(UINT Message, WPARAM, LPARAM LParam, bool& bHandled) override
            {
                bHandled = false;
                if (Message == WM_NOTIFY)
                {
                    const NMHDR* Header = reinterpret_cast<const NMHDR*>(LParam);
                    if (Header->idFrom == IdFolderTree && Header->code == TVN_SELCHANGEDW)
                    {
                        const NMTREEVIEWW* Change = reinterpret_cast<const NMTREEVIEWW*>(LParam);
                        ShowFolder(static_cast<size_t>(Change->itemNew.lParam));
                        bHandled = true;
                    }
                }
                return 0;
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "ContentDescripcion",
                                 "Explorador de recursos: carpetas a la izquierda y su contenido a la derecha.");
            }

        private:
            HTREEITEM AddFolder(HTREEITEM Parent, const std::wstring& Label, const std::filesystem::path& Path)
            {
                Folders.push_back(Path);
                TVINSERTSTRUCTW Insert = {};
                Insert.hParent = Parent;
                Insert.hInsertAfter = TVI_LAST;
                Insert.item.mask = TVIF_TEXT | TVIF_PARAM;
                Insert.item.pszText = const_cast<wchar_t*>(Label.c_str());
                Insert.item.lParam = static_cast<LPARAM>(Folders.size() - 1);
                return reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert)));
            }

            void AddSubfolders(HTREEITEM Parent, const std::filesystem::path& Path, int Depth)
            {
                if (Depth >= MaxFolderDepth)
                {
                    return;
                }
                std::error_code Error;
                std::vector<std::filesystem::path> Children;
                for (const auto& Entry : std::filesystem::directory_iterator(Path, Error))
                {
                    if (Entry.is_directory(Error))
                    {
                        Children.push_back(Entry.path());
                    }
                }
                std::sort(Children.begin(), Children.end());
                for (const std::filesystem::path& Child : Children)
                {
                    const HTREEITEM Item = AddFolder(Parent, Child.filename().wstring(), Child);
                    AddSubfolders(Item, Child, Depth + 1);
                }
            }

            void PopulateFolders()
            {
                const std::filesystem::path ContentDir = FPaths::FindEngineContentDir();
                const std::wstring RootLabel = FARO_TEXT("Editor", "ContentRaizMotor", "Motor (/Engine)").ToString().ToWide();
                const HTREEITEM Root = AddFolder(TVI_ROOT, RootLabel, ContentDir);
                AddSubfolders(Root, ContentDir, 0);
                SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(Root));
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Root));
            }

            void InsertRow(int Row, const std::wstring& Name, const std::wstring& Type, const std::wstring& Size)
            {
                LVITEMW Item = {};
                Item.mask = LVIF_TEXT;
                Item.iItem = Row;
                Item.pszText = const_cast<wchar_t*>(Name.c_str());
                const int Index = static_cast<int>(SendMessageW(List, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Item)));
                LVITEMW Sub = {};
                Sub.iSubItem = 1;
                Sub.pszText = const_cast<wchar_t*>(Type.c_str());
                SendMessageW(List, LVM_SETITEMTEXTW, Index, reinterpret_cast<LPARAM>(&Sub));
                Sub.iSubItem = 2;
                Sub.pszText = const_cast<wchar_t*>(Size.c_str());
                SendMessageW(List, LVM_SETITEMTEXTW, Index, reinterpret_cast<LPARAM>(&Sub));
            }

            void ShowFolder(size_t FolderIndex)
            {
                SendMessageW(List, LVM_DELETEALLITEMS, 0, 0);
                if (FolderIndex >= Folders.size())
                {
                    return;
                }
                std::error_code Error;
                std::vector<std::filesystem::directory_entry> Entries;
                for (const auto& Entry : std::filesystem::directory_iterator(Folders[FolderIndex], Error))
                {
                    Entries.push_back(Entry);
                }
                // Carpetas primero y luego archivos, cada grupo por nombre: orden predecible.
                std::sort(Entries.begin(), Entries.end(),
                          [](const auto& A, const auto& B)
                          {
                              std::error_code E;
                              const bool bDirA = A.is_directory(E);
                              const bool bDirB = B.is_directory(E);
                              if (bDirA != bDirB)
                              {
                                  return bDirA;
                              }
                              return A.path().filename() < B.path().filename();
                          });

                const std::wstring FolderType = FARO_TEXT("Editor", "ContentTipoCarpeta", "Carpeta").ToString().ToWide();
                int Row = 0;
                for (const auto& Entry : Entries)
                {
                    const std::wstring Name = Entry.path().filename().wstring();
                    if (Entry.is_directory(Error))
                    {
                        InsertRow(Row++, Name, FolderType, L"");
                        continue;
                    }
                    std::wstring Extension = Entry.path().extension().wstring();
                    if (!Extension.empty() && Extension[0] == L'.')
                    {
                        Extension.erase(0, 1);
                    }
                    const uintmax_t Bytes = Entry.file_size(Error);
                    // Tamaño en KB con la palabra completa: "3 KB" se lee bien en voz alta.
                    const std::wstring Size = std::to_wstring((Bytes + 1023) / 1024) + L" KB";
                    InsertRow(Row++, Name, Extension, Size);
                }
                Context.SetStatus(FormatText(FARO_TEXT("Editor", "ContentElementos", "{} elementos en la carpeta."), Row), false);
            }

            HWND TreeLabel = nullptr;
            HWND Tree = nullptr;
            HWND ListLabel = nullptr;
            HWND List = nullptr;
            AccessibilityKit::FAccessibleSplitter Splitter;
            std::vector<std::filesystem::path> Folders;
        };
    }

    std::unique_ptr<FEditorPanel> CreateContentBrowserPanel(FEditorContext& Context)
    {
        return std::make_unique<FContentBrowserPanel>(EEditorPanelId::ContentBrowser, Context);
    }
}
