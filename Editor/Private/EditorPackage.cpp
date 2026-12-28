// EditorPackage.cpp — orden Empaquetar el juego (etapa 14C).
//
// Se puede seguir trabajando mientras tanto: el trabajo va en otros hilos (PackageJob.h) y aquí solo se cuenta por dónde va.
// Se empaqueta lo que hay en el disco, por eso antes se pregunta por lo que esté sin guardar.
#include "EditorMainWindow.h"

#include <windows.h>

#include "Content/ContentShell.h"
#include "Paths.h"

FARO_DEFINE_LOG_CATEGORY(LogEmpaquetar, Log);

namespace Faro::Editor
{
    namespace
    {
        constexpr DWORD PackagePollMs = 200;
    }

    void FEditorMainWindow::PackageGame()
    {
        if (!ConfirmCloseAll())
        {
            return;
        }
        const std::filesystem::path Folder = AskForFolder(Hwnd, FARO_TEXT("Empaquetar", "Elegir", "Carpeta donde dejar el juego empaquetado").ToString());
        if (Folder.empty() || PackageJob.IsRunning())
        {
            return;
        }
        // Antes de compilar: así se puede cancelar y arreglarlo sin esperar. Al terminar se repite, con los demás avisos.
        const TArray<FString> Accessibility = FindPackageAccessibilityErrors(Project);
        if (!PackageJob.Start(Project, Folder, FPaths::FindEngineContentDir().parent_path(), Accessibility))
        {
            return;
        }
        PackageProgress = {};
        LastPackageStatus = FString();
        FString Text = FormatText(FARO_TEXT("Empaquetar", "Empieza", "Empaquetando {}. Puedes seguir trabajando. La primera vez puede tardar varios minutos."), Project.Name);
        if (!GameProject.empty())
        {
            Text = FString::Printf("{} {}", Text,
                                   FARO_TEXT("Empaquetar", "SinCodigo", "Aviso: el código C++ del juego no se incluye, porque el juego empaquetado todavía no lo carga.").ToString());
        }
        if (!Accessibility.empty())
        {
            Text = FString::Printf("{} {}", Text, Accessibility.front());
        }
        NotifyWhenReady({.Text = Text,
                         .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = GameProject.empty() && Accessibility.empty() ? AccessibilityKit::EAnnounceCue::None : AccessibilityKit::EAnnounceCue::Warning,
                         .ActivityId = "Faro.Empaquetar"});
    }

    DWORD FEditorMainWindow::TickPackage()
    {
        if (!PackageJob.IsRunning())
        {
            return INFINITE;
        }
        if (const std::optional<FPackageJobResult> Result = PackageJob.Poll())
        {
            OnPackaged(*Result);
            return INFINITE;
        }
        const FPackageState State = PackageJob.GetState();
        // La barra de estado sigue cada punto; la voz, solo los hitos.
        const FString Status = FormatText(FARO_TEXT("Empaquetar", "Estado", "Empaquetando: {}, {} %"), GetPackagePhaseName(State.Phase), State.Percent);
        if (Status != LastPackageStatus)
        {
            LastPackageStatus = Status;
            SetStatus(Status, false);
        }
        // El aviso de que empieza espera a que vuelva el foco: antes de él, el primer porcentaje no se entendería.
        if (!PendingNotices.empty())
        {
            return PackagePollMs;
        }
        if (GetForegroundWindow() != Hwnd)
        {
            return PackagePollMs; // en otro programa, el progreso estorba; al volver se dice por dónde va
        }
        if (const FString Spoken = PackageProgress.Update(State); !Spoken.IsEmpty())
        {
            // MostRecent: si el lector va con retraso, interesa el último porcentaje y no la cola. No pasa por Notify, que
            // cambiaría la barra de estado. Con verbosidad mínima calla: para eso está la orden Leer el progreso.
            AccessibilityKit::Announce({.Text = Spoken,
                                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                        .ActivityId = "Faro.Empaquetar.Progreso",
                                        .bRecord = false});
        }
        return PackagePollMs;
    }

    void FEditorMainWindow::ReadPackageProgress()
    {
        const FPackageState State = PackageJob.GetState();
        Notify({.Text = FormatText(FARO_TEXT("Empaquetar", "Estado", "Empaquetando: {}, {} %"), GetPackagePhaseName(State.Phase), State.Percent),
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                .ActivityId = "Faro.Empaquetar.Progreso"});
    }

    void FEditorMainWindow::OnPackaged(const FPackageJobResult& Result)
    {
        UpdateToolbarState();
        if (Result.bCancelled)
        {
            NotifyWhenReady({.Text = FARO_TEXT("Empaquetar", "Cancelado", "Empaquetado cancelado. No ha quedado nada a medias.").ToString(),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .ActivityId = "Faro.Empaquetar"});
            return;
        }
        if (!Result.bSuccess)
        {
            if (!Result.BuildErrors.empty())
            {
                SetBuildErrors(Result.BuildErrors); // F8 los recorre, como los del código del juego
            }
            FARO_LOG(LogEmpaquetar, Error, "{}", Result.Error);
            NotifyWhenReady({.Text = FormatText(FARO_TEXT("Empaquetar", "Fallo", "No se ha podido empaquetar. {}"), Result.Error),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .Cue = AccessibilityKit::EAnnounceCue::Error,
                             .ActivityId = "Faro.Empaquetar"});
            return;
        }
        const FPackageResult& Package = Result.Package;
        for (const FString& Warning : Package.Warnings)
        {
            FARO_LOG(LogEmpaquetar, Warning, "{}", Warning);
        }
        constexpr uint64 Megabyte = 1024 * 1024;
        FString Text = FormatText(FARO_TEXT("Empaquetar", "Listo", "Juego empaquetado en {}. Ocupa {} MB. Para repartirlo, copia la carpeta entera."),
                                  FString::FromWide(Package.Folder.wstring()), (Package.Bytes + Megabyte - 1) / Megabyte);
        if (!Package.Warnings.empty())
        {
            Text = FString::Printf("{} {}", Text,
                                   FormatText(FARO_TEXT("Editor", "CocinarAvisos", "Avisos: {}; están en el registro. El primero: {}"), Package.Warnings.size(),
                                              Package.Warnings.front()));
        }
        FARO_LOG(LogEmpaquetar, Log, "{}", Text);
        NotifyWhenReady({.Text = Text,
                         .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = Package.Warnings.empty() ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Warning,
                         .ActivityId = "Faro.Empaquetar"});
    }
}
