// EditorAssets.cpp — importar y reimportar assets desde la ventana principal (etapa 08A).
//
// Tres órdenes del menú Archivo y una vigilancia de los archivos de origen: al guardar una textura en
// otro programa, el editor la reimporta solo (o solo avisa, si se desactiva) y dice qué ha cambiado.
#include "EditorMainWindow.h"

#include <windows.h>

#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <string>

#include "Assets/AssetCooker.h"
#include "Assets/AssetImporter.h"
#include "Content/ContentShell.h"
#include "Dialogs/AssetPickerDialog.h"
#include "Dialogs/ImportDialog.h"
#include "FileSystem/VirtualFileSystem.h"
#include "PlatformTime.h"

namespace Faro::Editor
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        // Un cambio se reimporta entre una y dos consultas después de terminar de guardarse.
        constexpr double SourcePollSeconds = 1.5;
        constexpr double NoticeDelaySeconds = 0.4;
        // A partir de aquí la importación se nota: se avisa antes de empezar.
        constexpr size_t LongImportFiles = 4;
        constexpr uint64 LongImportBytes = 4 * 1024 * 1024;

        // Cursor de espera mientras dura el bloque.
        struct FScopedWaitCursor
        {
            FScopedWaitCursor() : Old(SetCursor(LoadCursorW(nullptr, IDC_WAIT))) {}
            ~FScopedWaitCursor() { SetCursor(Old); }
            FScopedWaitCursor(const FScopedWaitCursor&) = delete;
            FScopedWaitCursor& operator=(const FScopedWaitCursor&) = delete;
            HCURSOR Old;
        };

        // Diálogo de Windows: ya es accesible y recuerda la última carpeta. Vacío = cancelado.
        TArray<std::filesystem::path> AskForSourceFiles(HWND Owner)
        {
            TArray<std::filesystem::path> Files;
            ComPtr<IFileOpenDialog> Dialog;
            if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Dialog))))
            {
                return Files;
            }
            const std::wstring Title = FARO_TEXT("Editor", "ImportarElegir", "Elegir los archivos que se importan").ToString().ToWide();
            const std::wstring AllName = FARO_TEXT("Editor", "ImportarFiltroTodos", "Mallas, imágenes y sonidos").ToString().ToWide();
            const std::wstring MeshName = FARO_TEXT("Editor", "ImportarFiltroMallas", "Mallas").ToString().ToWide();
            const std::wstring ImageName = FARO_TEXT("Editor", "ImportarFiltroImagenes", "Imágenes").ToString().ToWide();
            const std::wstring SoundName = FARO_TEXT("Editor", "ImportarFiltroSonidos", "Sonidos").ToString().ToWide();
            const COMDLG_FILTERSPEC Filters[] = {
                {AllName.c_str(), L"*.gltf;*.glb;*.obj;*.png;*.jpg;*.jpeg;*.tga;*.dds;*.wav;*.ogg"},
                {MeshName.c_str(), L"*.gltf;*.glb;*.obj"},
                {ImageName.c_str(), L"*.png;*.jpg;*.jpeg;*.tga;*.dds"},
                {SoundName.c_str(), L"*.wav;*.ogg"},
            };
            FILEOPENDIALOGOPTIONS Options = 0;
            Dialog->GetOptions(&Options);
            Dialog->SetOptions(Options | FOS_FORCEFILESYSTEM | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST);
            Dialog->SetFileTypes(ARRAYSIZE(Filters), Filters);
            Dialog->SetTitle(Title.c_str());
            ComPtr<IShellItemArray> Items;
            DWORD Count = 0;
            if (FAILED(Dialog->Show(Owner)) || FAILED(Dialog->GetResults(&Items)) || FAILED(Items->GetCount(&Count)))
            {
                return Files;
            }
            for (DWORD Index = 0; Index < Count; ++Index)
            {
                ComPtr<IShellItem> Item;
                PWSTR Path = nullptr;
                if (SUCCEEDED(Items->GetItemAt(Index, &Item)) && SUCCEEDED(Item->GetDisplayName(SIGDN_FILESYSPATH, &Path)))
                {
                    Files.push_back(std::filesystem::path(Path));
                    CoTaskMemFree(Path);
                }
            }
            return Files;
        }
    }

    // Carpeta elegida con el diálogo de Windows. Vacía = cancelado.
    std::filesystem::path AskForFolder(HWND Owner, const FString& Title)
    {
        Microsoft::WRL::ComPtr<IFileOpenDialog> Dialog;
        Microsoft::WRL::ComPtr<IShellItem> Item;
        FILEOPENDIALOGOPTIONS Options = 0;
        PWSTR Path = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Dialog))) ||
            FAILED(Dialog->GetOptions(&Options)) || FAILED(Dialog->SetOptions(Options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM)) ||
            FAILED(Dialog->SetTitle(Title.ToWide().c_str())) || FAILED(Dialog->Show(Owner)) || FAILED(Dialog->GetResult(&Item)) ||
            FAILED(Item->GetDisplayName(SIGDN_FILESYSPATH, &Path)))
        {
            return {};
        }
        std::filesystem::path Result(Path);
        CoTaskMemFree(Path);
        return Result;
    }

    void FEditorMainWindow::RefreshAssets()
    {
        if (ScanAssets())
        {
            NotifyWhenReady({.Text = FormatText(FARO_TEXT("Editor", "AssetsActualizados", "Assets actualizados: {}, sin referencias rotas."), Assets.Num()),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .Cue = AccessibilityKit::EAnnounceCue::Success,
                             .ActivityId = "Faro.Assets"});
        }
    }

    void FEditorMainWindow::CookAllAssets()
    {
        const std::filesystem::path Folder = AskForFolder(Hwnd, FARO_TEXT("Editor", "CocinarElegir", "Carpeta para los assets cocinados").ToString());
        if (Folder.empty())
        {
            return;
        }
        // La ventana queda bloqueada hasta el final: hay que decirlo antes, como al importar.
        Notify({.Text = FormatText(FARO_TEXT("Editor", "CocinarEspera", "Cocinando {} assets. La ventana no responderá hasta que termine."), Assets.Num()),
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .ActivityId = "Faro.Assets"});
        UpdateWindow(StatusBar);
        const FScopedWaitCursor WaitCursor;
        FCookResult Result;
        const bool bCooked = CookAssets(Assets, Folder, Result);
        for (const FString& Warning : Result.Warnings)
        {
            FARO_LOG(LogEditor, Warning, "{}", Warning);
        }
        FString Text = bCooked ? FormatText(FARO_TEXT("Editor", "Cocinado", "Cocinados {} assets en {}."), Result.AssetCount, FString::FromWide(Folder.wstring()))
                               : FormatText(FARO_TEXT("Editor", "CocinarFallo", "No se ha podido cocinar. {}"), Result.Error);
        if (bCooked && !Result.Warnings.empty())
        {
            Text = FString::Printf("{} {}", Text,
                                   FormatText(FARO_TEXT("Editor", "CocinarAvisos", "Avisos: {}; están en el registro. El primero: {}"), Result.Warnings.size(),
                                              Result.Warnings.front()));
        }
        NotifyWhenReady({.Text = Text,
                         .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = !bCooked                    ? AccessibilityKit::EAnnounceCue::Error
                                : !Result.Warnings.empty() ? AccessibilityKit::EAnnounceCue::Warning
                                                           : AccessibilityKit::EAnnounceCue::Success,
                         .ActivityId = "Faro.Assets"});
    }

    bool FEditorMainWindow::ScanAssets()
    {
        const std::vector<FString> Problems = Assets.Scan();
        const std::vector<FBrokenDependency> Broken = Assets.FindBrokenDependencies();
        FString First = Problems.empty() ? FString() : Problems.front();
        for (const FBrokenDependency& Dependency : Broken)
        {
            const FString Text = DescribeBrokenDependency(Assets, Dependency);
            FARO_LOG(LogEditor, Warning, "{}", Text);
            First = First.IsEmpty() ? Text : First;
        }
        FARO_LOG(LogEditor, Log, "{} assets registrados.", Assets.Num());
        Context.OnAssetsChanged.Broadcast();
        const size_t Count = Problems.size() + Broken.size();
        if (Count > 0)
        {
            const FString Text =
                Count == 1 ? FormatText(FARO_TEXT("Editor", "AssetUnProblema", "Hay un problema con un asset. {}"), First)
                           : FormatText(FARO_TEXT("Editor", "AssetVariosProblemas", "Hay {} problemas con los assets; están en el registro. El primero: {}"),
                                        Count, First);
            Notify({.Text = Text,
                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                    .Cue = AccessibilityKit::EAnnounceCue::Warning});
        }
        return Count == 0;
    }

    void FEditorMainWindow::ReportImport(const TArray<FAssetImportResult>& Results, const FText& One, const FText& Many, bool bRequested)
    {
        TArray<FString> Notes;
        size_t Failures = 0;
        const FAssetImportResult* LastGood = nullptr;
        size_t GoodCount = 0;
        for (const FAssetImportResult& Result : Results)
        {
            if (!Result.Error.IsEmpty())
            {
                FARO_LOG(LogEditor, Error, "{}", Result.Error);
                Notes.insert(Notes.begin() + static_cast<ptrdiff_t>(Failures), Result.Error); // los errores, antes que los avisos
                ++Failures;
                continue;
            }
            for (const FString& Warning : Result.Warnings)
            {
                FARO_LOG(LogEditor, Warning, "{}", Warning);
                Notes.push_back(Warning);
            }
            for (const FImportedAsset& Asset : Result.Assets)
            {
                FARO_LOG(LogEditor, Log, "{} {}.", Asset.bCreated ? "Creado" : "Actualizado", Asset.Path);
            }
            LastGood = &Result;
            ++GoodCount;
        }

        FString Text;
        if (GoodCount == 1)
        {
            Text = FormatText(One, LastGood->Assets.back().Path);
            if (const size_t Extra = LastGood->Assets.size() - 1; Extra > 0)
            {
                Text = FString::Printf("{} {}", Text,
                                       FormatText(FARO_TEXT("Editor", "ImportarAdemas", "Materiales y texturas incluidos: {}."), Extra));
            }
        }
        else if (GoodCount > 1)
        {
            Text = FormatText(Many, GoodCount);
        }
        if (!Notes.empty())
        {
            const FString Note =
                Notes.size() == 1
                    ? Notes.front()
                    : FormatText(FARO_TEXT("Editor", "ImportarProblemas", "Errores: {}. Avisos: {}. Están en el registro; el primero: {}"), Failures,
                                 Notes.size() - Failures, Notes.front());
            Text = Text.IsEmpty() ? Note : FString::Printf("{} {}", Text, Note);
        }
        NotifyWhenReady({.Text = Text,
                .Importance = Notes.empty() && !bRequested ? AccessibilityKit::EAnnounceImportance::Normal
                                                           : AccessibilityKit::EAnnounceImportance::Essential,
                .Cue = Failures > 0       ? AccessibilityKit::EAnnounceCue::Error
                       : !Notes.empty() ? AccessibilityKit::EAnnounceCue::Warning
                                        : AccessibilityKit::EAnnounceCue::Success,
                .ActivityId = "Faro.Assets"});
    }

    void FEditorMainWindow::ReimportAll(const std::vector<FGuid>& Ids, const FText& One, const FText& Many, bool bRequested)
    {
        TArray<std::filesystem::path> Sources;
        for (const FGuid& Id : Ids)
        {
            const FAssetInfo* const Info = Assets.Find(Id);
            for (const FAssetSourceFile& Source : Info != nullptr ? Info->Header.Sources : std::vector<FAssetSourceFile>())
            {
                Sources.push_back(FAssetImporter::ResolveSource(Assets.GetFileSystem(), Source.Path).value_or(std::filesystem::path()));
            }
        }
        const FScopedWaitCursor WaitCursor;
        AnnounceLongImport(Sources);
        TArray<FAssetImportResult> Results;
        for (const FGuid& Id : Ids)
        {
            FAssetImporter(Assets).Reimport(Id, Results.emplace_back());
        }
        Context.OnAssetsChanged.Broadcast();
        ReportImport(Results, One, Many, bRequested);
    }

    void FEditorMainWindow::AnnounceLongImport(const TArray<std::filesystem::path>& Sources)
    {
        uint64 Bytes = 0;
        for (const std::filesystem::path& Source : Sources)
        {
            std::error_code Error;
            const uint64 Size = std::filesystem::file_size(Source, Error);
            Bytes += Error ? 0 : Size;
        }
        if (Sources.size() < LongImportFiles && Bytes < LongImportBytes)
        {
            return;
        }
        // Aquí no se puede esperar: la ventana queda bloqueada en cuanto se empieza.
        Notify({.Text = FARO_TEXT("Editor", "ImportarEspera", "Importando. La ventana no responderá hasta que termine.").ToString(),
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .ActivityId = "Faro.Assets"});
        UpdateWindow(StatusBar);
    }

    void FEditorMainWindow::NotifyWhenReady(const AccessibilityKit::FAnnounceRequest& Request)
    {
        FARO_LOG(LogEditor, Log, "{}", Request.Text);
        SetStatus(Request.Text, false);
        if (Request.ActivityId == FString("Faro.Codigo") || Request.ActivityId == FString("Faro.Empaquetar"))
        {
            // Del código del juego y del empaquetado interesa cómo ha quedado: al volver de otro programa, "Compilando" ya no
            // es verdad. Los de assets hablan de cosas distintas y se acumulan.
            std::erase_if(PendingNotices, [&](const AccessibilityKit::FAnnounceRequest& Notice) { return Notice.ActivityId == Request.ActivityId; });
        }
        PendingNotices.push_back(Request);
        PendingNoticesAt = 0.0;
    }

    DWORD FEditorMainWindow::FlushPendingNotices(double Now)
    {
        if (PendingNotices.empty())
        {
            return INFINITE;
        }
        if (GetForegroundWindow() != Hwnd || IsIconic(Hwnd))
        {
            PendingNoticesAt = 0.0;
            return INFINITE; // al activarse la ventana llegan mensajes y se vuelve a pasar por aquí
        }
        if (PendingNoticesAt <= 0.0)
        {
            PendingNoticesAt = Now + NoticeDelaySeconds;
        }
        if (Now < PendingNoticesAt)
        {
            return static_cast<DWORD>((PendingNoticesAt - Now) * 1000.0) + 1;
        }

        // Lo acumulado mientras se estaba en otro programa se dice de una vez; si es mucho, solo el final.
        constexpr size_t MaxSpoken = 3;
        AccessibilityKit::FAnnounceRequest Merged = PendingNotices.back();
        if (const size_t Count = PendingNotices.size(); Count > 1)
        {
            FString Text = Count > MaxSpoken
                               ? FormatText(FARO_TEXT("Editor", "AvisosAcumulados", "{} avisos, todos en el registro. Los últimos:"), Count)
                               : FString();
            for (size_t Index = Count > MaxSpoken ? Count - MaxSpoken : 0; Index < Count; ++Index)
            {
                Text = Text.IsEmpty() ? PendingNotices[Index].Text : FString::Printf("{} {}", Text, PendingNotices[Index].Text);
            }
            Merged.Text = Text;
            for (const AccessibilityKit::FAnnounceRequest& Notice : PendingNotices)
            {
                // Los valores van de menor a mayor: gana la señal más grave y la importancia más alta.
                Merged.Cue = std::max(Merged.Cue, Notice.Cue);
                if (Notice.Importance == AccessibilityKit::EAnnounceImportance::Essential)
                {
                    Merged.Importance = Notice.Importance;
                }
            }
        }
        PendingNotices.clear();
        AccessibilityKit::Announce(Merged);
        return INFINITE;
    }

    void FEditorMainWindow::ImportAssets()
    {
        const TArray<std::filesystem::path> Files = AskForSourceFiles(Hwnd);
        if (Files.empty())
        {
            return;
        }
        FImportDialogValues Values;
        Values.Folder = LastImportFolder;
        Values.Settings = LastImportSettings;
        const FString FirstName = FString::FromWide(Files.front().filename().wstring());
        const size_t Others = Files.size() - 1;
        Values.Subject = Others == 0   ? FirstName
                         : Others == 1 ? FormatText(FARO_TEXT("Editor", "ImportarYOtro", "{} y otro archivo"), FirstName)
                                       : FormatText(FARO_TEXT("Editor", "ImportarYOtros", "{} y otros {} archivos"), FirstName, Others);
        bool bAnySupported = false;
        for (const std::filesystem::path& File : Files)
        {
            const EAssetType Type = FAssetImporter::GetImportType(File);
            Values.bHasMeshes |= Type == EAssetType::StaticMesh;
            Values.bHasTextures |= Type == EAssetType::Texture;
            Values.bHasSounds |= Type == EAssetType::Sound;
            bAnySupported |= Type != EAssetType::Unknown;
        }
        // Con el diálogo de Windows se puede escribir cualquier nombre: si nada se puede importar, no
        // tiene sentido preguntar opciones; el importador explica el motivo.
        if (bAnySupported && !RunImportDialog(Hwnd, Values, Context.Font))
        {
            return;
        }
        LastImportFolder = Values.Folder;
        LastImportSettings = Values.Settings;

        const FScopedWaitCursor WaitCursor;
        AnnounceLongImport(Files);
        TArray<FAssetImportResult> Results;
        for (const std::filesystem::path& File : Files)
        {
            FAssetImporter(Assets).Import(File, Values.Folder, Values.Settings, Results.emplace_back());
        }
        Context.OnAssetsChanged.Broadcast();
        // Lo importado queda a la vista y elegido en el Content Browser, listo para colocarlo.
        for (auto Result = Results.rbegin(); Result != Results.rend() && Context.ShowAsset; ++Result)
        {
            if (Result->Error.IsEmpty() && !Result->Assets.empty())
            {
                Context.ShowAsset(Result->Assets.back().Id);
                break;
            }
        }
        ReportImport(Results, FARO_TEXT("Editor", "ImportadoUno", "Importado {}."), FARO_TEXT("Editor", "ImportadoVarios", "{} archivos importados."),
                     true);
    }

    void FEditorMainWindow::ReimportAsset()
    {
        FString Path;
        if (!RunAssetPickerDialog(Hwnd, FARO_TEXT("Editor", "ReimportarCual", "Asset que se reimporta").ToString(), "fasset", Path, Context.Font,
                                  Context.DpiScale, false) ||
            Path.IsEmpty())
        {
            return;
        }
        const std::string_view BasePath = Path.View().substr(0, Path.View().size() - AssetExtension.size());
        const FAssetInfo* const Info = Assets.FindByPath(BasePath);
        ReimportAll({Info != nullptr ? Info->Header.Id : FGuid{}}, FARO_TEXT("Editor", "ReimportadoUno", "Reimportado {}."),
                    FARO_TEXT("Editor", "ReimportadoVarios", "{} assets reimportados."), true);
    }

    void FEditorMainWindow::ReimportModifiedAssets()
    {
        const std::vector<FGuid> Modified = FAssetSourceMonitor::FindModified(Assets);
        if (Modified.empty())
        {
            NotifyWhenReady({.Text = FARO_TEXT("Editor", "ReimportarNada", "Todos los assets están al día con sus archivos de origen.").ToString(),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .ActivityId = "Faro.Assets"});
            return;
        }
        ReimportAll(Modified, FARO_TEXT("Editor", "ReimportadoUno", "Reimportado {}."),
                    FARO_TEXT("Editor", "ReimportadoVarios", "{} assets reimportados."), true);
    }

    DWORD FEditorMainWindow::TickAssets(double Now)
    {
        if (Assets.Num() == 0)
        {
            return INFINITE; // nada que vigilar: el editor puede dormir
        }
        // Durante un arrastre o un vuelo no se reimporta: un tirón o un anuncio a medias molestan.
        const bool bBusy = Context.IsViewportCapturingInput && Context.IsViewportCapturingInput();
        if (Now >= NextSourcePoll && !bBusy)
        {
            const std::vector<FGuid> Modified = SourceMonitor.Poll(Assets);
            if (!Modified.empty() && Preferences.bAutoReimport)
            {
                ReimportAll(Modified, FARO_TEXT("Editor", "AutoReimportadoUno", "Ha cambiado un archivo de origen: reimportado {}."),
                            FARO_TEXT("Editor", "AutoReimportadoVarios", "Han cambiado archivos de origen: {} assets reimportados."), false);
            }
            else if (!Modified.empty())
            {
                const FAssetInfo* const Info = Assets.Find(Modified.front());
                const FString Path = Info != nullptr ? Info->Path : FString();
                NotifyWhenReady({.Text = Modified.size() == 1
                                    ? FormatText(FARO_TEXT("Editor", "OrigenCambiadoUno", "Ha cambiado el archivo de origen de {}. Usa Reimportar modificados."),
                                                 Path)
                                    : FormatText(FARO_TEXT("Editor", "OrigenCambiadoVarios", "Han cambiado los archivos de origen de {} assets. Usa Reimportar modificados."),
                                                 Modified.size()),
                        .Cue = AccessibilityKit::EAnnounceCue::Info,
                        .ActivityId = "Faro.Assets"});
            }
            NextSourcePoll = FPlatformTime::Seconds() + SourcePollSeconds;
        }
        return bBusy ? static_cast<DWORD>(SourcePollSeconds * 1000.0)
                     : static_cast<DWORD>(std::max(NextSourcePoll - Now, 0.0) * 1000.0) + 1;
    }
}
