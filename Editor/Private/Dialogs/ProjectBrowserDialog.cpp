// ProjectBrowserDialog.cpp — ver ProjectBrowserDialog.h.
#include "Dialogs/ProjectBrowserDialog.h"

#include <shlobj_core.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include "AccessibleControls.h"
#include "Content/ContentShell.h"
#include "Dialogs/FormDialog.h"

#pragma comment(lib, "shell32.lib")

namespace Faro::Editor
{
    namespace
    {
        constexpr int RecentId = 100;
        constexpr int OpenId = 101;
        constexpr int ForgetId = 102;
        constexpr int OtherId = 103;
        constexpr int LocationId = 104;
        constexpr int TemplateId = 110;
        constexpr int DescriptionId = 111;
        constexpr int NameId = 112;
        constexpr int FolderId = 113;
        constexpr int BrowseId = 114;

        std::filesystem::path GetDefaultFolder()
        {
            PWSTR Path = nullptr;
            std::filesystem::path Folder;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &Path)))
            {
                Folder = std::filesystem::path(Path) / L"Faro Projects";
            }
            CoTaskMemFree(Path);
            return Folder;
        }

        std::filesystem::path AskForProject(HWND Owner)
        {
            Microsoft::WRL::ComPtr<IFileOpenDialog> Dialog;
            Microsoft::WRL::ComPtr<IShellItem> Item;
            PWSTR Path = nullptr;
            const std::wstring Title = FARO_TEXT("Proyecto", "ElegirProyecto", "Abrir un proyecto").ToString().ToWide();
            const std::wstring Name = FARO_TEXT("Proyecto", "FiltroProyecto", "Proyectos de Faro").ToString().ToWide();
            const COMDLG_FILTERSPEC Filter = {Name.c_str(), L"*.faroproject"};
            if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Dialog))) || FAILED(Dialog->SetFileTypes(1, &Filter)) ||
                FAILED(Dialog->SetTitle(Title.c_str())) || FAILED(Dialog->Show(Owner)) || FAILED(Dialog->GetResult(&Item)) ||
                FAILED(Item->GetDisplayName(SIGDN_FILESYSPATH, &Path)))
            {
                return {};
            }
            std::filesystem::path Result(Path);
            CoTaskMemFree(Path);
            return Result;
        }

        class FProjectBrowser final : public FFormDialog
        {
        public:
            FProjectBrowser(bool bInCreate, const FString& InNotice) : Notice(InNotice), bCreate(bInCreate) {}

            bool Show(HWND Owner, HFONT InFont, FProjectFile& Out)
            {
                const FString Help = FARO_TEXT("Proyecto", "NavegadorAyuda",
                                               "Para abrir un proyecto, elígelo en la lista de recientes y pulsa Intro, o usa Buscar otro proyecto. Supr lo quita de la lista, sin borrarlo del disco.\n\n"
                                               "Para crear uno, elige una plantilla, escribe el nombre y pulsa Crear proyecto. Se crea una carpeta con ese nombre dentro de la carpeta indicada.\n\n"
                                               "Esc cierra esta ventana.").ToString();
                if (!Run(Owner, InFont, FARO_TEXT("Proyecto", "NavegadorTitulo", "Proyectos de Faro").ToString(), Help))
                {
                    return false;
                }
                Out = Chosen;
                return true;
            }

        private:
            void CreateControls() override
            {
                Recent = LoadRecentProjects();
                // El foco empieza en el primer control, así que va delante lo que se ha venido a hacer.
                const bool bRecentFirst = !bCreate && !Recent.Files.empty();
                if (bRecentFirst)
                {
                    CreateOpenSection();
                }
                TemplateList = AddList(TemplateId, FARO_TEXT("Proyecto", "CampoPlantilla", "&Plantilla para crear:"), ProjectTemplateCount);
                for (int32 Index = 0; Index < ProjectTemplateCount; ++Index)
                {
                    const std::wstring Item = GetProjectTemplateName(static_cast<EProjectTemplate>(Index)).ToString().ToWide();
                    SendMessageW(TemplateList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Item.c_str()));
                }
                SendMessageW(TemplateList, LB_SETCURSEL, 0, 0);
                Description = AddReadOnly(DescriptionId, FARO_TEXT("Proyecto", "CampoDescripcion", "Qué trae:"), 3);
                Name = AddEdit(NameId, FARO_TEXT("Proyecto", "CampoNombre", "&Nombre:"), FARO_TEXT("Proyecto", "NombreInicial", "Mi juego").ToString());
                Folder = AddEdit(FolderId, FARO_TEXT("Proyecto", "CampoCarpeta", "&Carpeta:"), FString::FromWide(GetDefaultFolder().wstring()));
                AddButtons({{BrowseId, FARO_TEXT("Proyecto", "Examinar", "E&xaminar...")}});
                if (!bRecentFirst)
                {
                    CreateOpenSection();
                }
                AddFooter(FARO_TEXT("Proyecto", "Crear", "Crear pro&yecto"), FARO_TEXT("Proyecto", "Cerrar", "Cerrar"));
                UpdateDescription();
                if (!Notice.IsEmpty())
                {
                    ShowProblem(Notice);
                    SayLater(Notice);
                }
            }

            void CreateOpenSection()
            {
                if (!Recent.Files.empty())
                {
                    RecentList = AddList(RecentId, FARO_TEXT("Proyecto", "CampoRecientes", "Proyectos &recientes:"));
                    AccessibilityKit::SetContextHelp(
                        RecentList, FARO_TEXT("Proyecto", "RecientesAyuda", "Intro abre el proyecto. Supr lo quita de la lista, sin borrarlo del disco.").ToString());
                    // En la lista, una ruta larga se corta; aquí se ve y se recorre entera.
                    Location = AddReadOnly(LocationId, FARO_TEXT("Proyecto", "CampoUbicacion", "Dónde está:"), 2);
                    FillRecent(0);
                    AddButtons({{OpenId, FARO_TEXT("Proyecto", "Abrir", "&Abrir")},
                                {ForgetId, FARO_TEXT("Proyecto", "Quitar", "&Quitar de la lista")},
                                {OtherId, FARO_TEXT("Proyecto", "BuscarOtro", "&Buscar otro proyecto...")}});
                }
                else
                {
                    AddButtons({{OtherId, FARO_TEXT("Proyecto", "BuscarOtro", "&Buscar otro proyecto...")}});
                }
            }

            void FillRecent(int Selected)
            {
                SendMessageW(RecentList, LB_RESETCONTENT, 0, 0);
                for (const FString& File : Recent.Files)
                {
                    const std::filesystem::path Path = File.ToWide();
                    std::error_code Ignored;
                    // El nombre primero, que es lo que se busca; la carpeta distingue a dos que se llamen igual.
                    const FString Text = std::filesystem::exists(Path, Ignored)
                                             ? FormatText(FARO_TEXT("Proyecto", "Reciente", "{}, en {}"), FString::FromWide(Path.stem().wstring()),
                                                          FString::FromWide(Path.parent_path().parent_path().wstring()))
                                             : FormatText(FARO_TEXT("Proyecto", "RecienteFalta", "{}, no se encuentra en {}"), FString::FromWide(Path.stem().wstring()),
                                                          FString::FromWide(Path.parent_path().parent_path().wstring()));
                    SendMessageW(RecentList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
                }
                SendMessageW(RecentList, LB_SETCURSEL, static_cast<WPARAM>(std::min(Selected, static_cast<int>(Recent.Files.size()) - 1)), 0);
                UpdateLocation();
            }

            void UpdateLocation()
            {
                const LRESULT Index = SendMessageW(RecentList, LB_GETCURSEL, 0, 0);
                const bool bValid = Index >= 0 && Index < static_cast<LRESULT>(Recent.Files.size());
                SetWindowTextW(Location, bValid ? Recent.Files[static_cast<size_t>(Index)].ToWide().c_str() : L"");
            }

            [[nodiscard]] EProjectTemplate GetTemplate() const
            {
                return static_cast<EProjectTemplate>(std::clamp<LRESULT>(SendMessageW(TemplateList, LB_GETCURSEL, 0, 0), 0, ProjectTemplateCount - 1));
            }

            void UpdateDescription() { SetWindowTextW(Description, GetProjectTemplateDescription(GetTemplate()).ToString().ToWide().c_str()); }

            // El foco se queda en Control, que es desde donde se ha pedido.
            bool Open(const std::filesystem::path& File, HWND Control)
            {
                FString Problem;
                if (!LoadProject(File, Chosen, Problem))
                {
                    Complain(Control, Problem);
                    return false;
                }
                Close(true);
                return true;
            }

            void OpenSelected()
            {
                const LRESULT Index = SendMessageW(RecentList, LB_GETCURSEL, 0, 0);
                if (Index >= 0 && Index < static_cast<LRESULT>(Recent.Files.size()))
                {
                    Open(Recent.Files[static_cast<size_t>(Index)].ToWide(), RecentList);
                }
            }

            void ForgetSelected()
            {
                const LRESULT Index = SendMessageW(RecentList, LB_GETCURSEL, 0, 0);
                if (Index < 0 || Index >= static_cast<LRESULT>(Recent.Files.size()))
                {
                    return;
                }
                const std::filesystem::path File = Recent.Files[static_cast<size_t>(Index)].ToWide();
                ShowProblem({});
                Recent.Remove(File);
                SaveRecentProjects(Recent);
                FillRecent(static_cast<int>(Index));
                const bool bEmpty = Recent.Files.empty();
                for (HWND Control : {RecentList, Location, GetDlgItem(Window, OpenId), GetDlgItem(Window, ForgetId)})
                {
                    SetEnabled(Control, !bEmpty, TemplateList);
                }
                SayRemoved(FString::FromWide(File.stem().wstring()), bEmpty);
            }

            bool OnKey(HWND Control, UINT Key, bool bAlt, bool bRepeat) override
            {
                if ((Control != RecentList && Control != Location) || Control == nullptr || bAlt || bRepeat)
                {
                    return false;
                }
                if (Key == VK_RETURN) // sin esto crearía un proyecto, que es el botón predeterminado
                {
                    OpenSelected();
                    return true;
                }
                if (Key == VK_DELETE && Control == RecentList)
                {
                    ForgetSelected();
                    return true;
                }
                return false;
            }

            void OnControl(int Id, int Code) override
            {
                if (Id == TemplateId && Code == LBN_SELCHANGE)
                {
                    UpdateDescription();
                    SayLater(GetProjectTemplateDescription(GetTemplate()).ToString()); // tras el nombre, que ya dice el lector
                }
                else if (Id == RecentId && Code == LBN_SELCHANGE)
                {
                    UpdateLocation();
                }
                else if (Id == OpenId || (Id == RecentId && Code == LBN_DBLCLK))
                {
                    OpenSelected();
                }
                else if (Id == ForgetId)
                {
                    ForgetSelected();
                }
                else if (Id == OtherId)
                {
                    const HWND Button = GetDlgItem(Window, OtherId);
                    const std::filesystem::path File = AskForProject(Window);
                    SetFocus(Button);
                    if (!File.empty())
                    {
                        Open(File, Button);
                    }
                }
                else if (Id == BrowseId)
                {
                    const std::filesystem::path Picked = AskForFolder(Window, FARO_TEXT("Proyecto", "ElegirCarpeta", "Carpeta donde crear el proyecto").ToString());
                    SetFocus(GetDlgItem(Window, BrowseId));
                    if (!Picked.empty())
                    {
                        SetWindowTextW(Folder, Picked.c_str());
                        SayLater(FormatText(FARO_TEXT("Proyecto", "CarpetaElegida", "Carpeta: {}."), FString::FromWide(Picked.wstring())));
                    }
                }
            }

            bool Accept() override
            {
                const FString NewName = GetText(Name);
                FString Problem = CheckProjectName(NewName);
                if (!Problem.IsEmpty())
                {
                    Complain(Name, Problem);
                    return false;
                }
                const std::filesystem::path Parent = GetText(Folder).ToWide();
                if (!CreateProject({NewName, Parent, GetTemplate()}, Chosen, Problem))
                {
                    // Lo más corriente es que ya haya uno con ese nombre; lo demás es de la carpeta.
                    std::error_code Ignored;
                    Complain(std::filesystem::exists(Parent / NewName.ToWide(), Ignored) ? Name : Folder, Problem);
                    return false;
                }
                return true;
            }

            FString Notice;
            bool bCreate = false;
            FRecentProjects Recent;
            FProjectFile Chosen;
            HWND RecentList = nullptr;
            HWND Location = nullptr;
            HWND TemplateList = nullptr;
            HWND Description = nullptr;
            HWND Name = nullptr;
            HWND Folder = nullptr;
        };
    }

    bool RunProjectBrowser(HWND Owner, HFONT Font, bool bCreate, const FString& Notice, FProjectFile& Out)
    {
        return FProjectBrowser(bCreate, Notice).Show(Owner, Font, Out);
    }
}
