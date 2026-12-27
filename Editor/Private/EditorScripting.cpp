// EditorScripting.cpp — código C++ del juego: crear el módulo, compilarlo y recargarlo (etapa 11A).
//
// MSBuild trabaja en otro hilo y el editor sigue respondiendo; al terminar, el hilo despierta a la
// ventana y Tick hace el resto aquí, en el hilo de la interfaz. El cambio de DLL espera a que no haya
// ningún gesto a medias: a mitad de un arrastre los actores no pueden cambiar.
//
// Al arrancar también se compila: si no ha cambiado nada tarda un instante, y si se ha actualizado el
// motor evita cargar una DLL hecha para la versión anterior.
#include "EditorMainWindow.h"

#include <windows.h>

#include <shellapi.h>

#include <algorithm>

#include "Dialogs/NameDialog.h"
#include "GameFramework/Actor.h"
#include "GameModuleTemplate.h"
#include "Paths.h"
#include "Scripting/GameReload.h"
#include "Transactions/TransactionHistory.h"

// Aparte de LogEditor para poder filtrar por él en el Output Log.
FARO_DEFINE_LOG_CATEGORY(LogCompilador, Log);

namespace Faro::Editor
{
    namespace
    {
        // Con más, los primeros mensajes ya no cabrían en el registro. Casi siempre los demás son
        // consecuencia de los primeros.
        constexpr size_t MaxListedErrors = 100;
        constexpr DWORD BusyRetryMs = 100;

        // Un error de plantillas, o un fallo de MSBuild sin errores reconocibles, puede ocupar varias
        // pantallas: se dice el principio y el resto se lee en el registro.
        constexpr size_t MaxSpokenError = 200;
        FString ShortenError(const FString& Error)
        {
            const std::wstring Wide = Error.ToWide();
            size_t Length = std::min({Wide.size(), Wide.find_first_of(L"\r\n"), MaxSpokenError});
            if (Length == Wide.size())
            {
                return Error;
            }
            if (Length > 0 && IS_HIGH_SURROGATE(Wide[Length - 1]))
            {
                --Length; // sin partir un carácter de dos unidades
            }
            return FormatText(FARO_TEXT("Editor", "CodigoErrorLargo", "{}... El texto completo está en el Output Log."),
                              FString::FromWide(Wide.substr(0, Length)));
        }

        std::filesystem::path GetEngineRoot() { return FPaths::FindEngineContentDir().parent_path(); }
    }

    // El código es del proyecto (14A): viaja con él y cada juego tiene el suyo.
    std::filesystem::path FEditorMainWindow::GetGameFolder() const { return Project.GetRoot() / L"Game"; }

    FString FEditorMainWindow::GetGameName() const { return FString::FromWide(GameProject.stem().wstring()); }

    void FEditorMainWindow::StartScripting()
    {
        GameProject = Scripting::FindGameProject(GetGameFolder());
        if (!GameProject.empty())
        {
            bStartupBuild = true;
            BuildGameCode();
        }
    }

    void FEditorMainWindow::CreateGameCode()
    {
        FNameDialogDesc Desc;
        Desc.Title = FARO_TEXT("Editor", "CodigoCrearTitulo", "Crear módulo de juego").ToString();
        Desc.Label = FARO_TEXT("Editor", "CodigoCrearNombre", "Nombre del juego").ToString();
        Desc.Accept = FARO_TEXT("Editor", "CodigoCrearAceptar", "Crear").ToString();
        Desc.Help = FARO_TEXT("Editor", "CodigoCrearAyuda",
                              "Crea en la carpeta Game un proyecto de Visual Studio con un actor de ejemplo y lo compila. El nombre lleva "
                              "solo letras sin tilde, números y guiones bajos.")
                        .ToString();
        Desc.Value = "MiJuego";
        Desc.Apply = [this](const FString& Name) -> FString
        {
            FString Error;
            Scripting::CreateGameModule(GetGameFolder(), Name, GetEngineRoot(), &Error);
            return Error;
        };
        if (RunNameDialog(Hwnd, Desc, Context.Font))
        {
            GameProject = Scripting::FindGameProject(GetGameFolder());
            BuildGameCode();
        }
    }

    void FEditorMainWindow::OpenGameCode()
    {
        std::filesystem::path Solution = GameProject;
        Solution.replace_extension(L".sln");
        std::error_code Ignored;
        const std::filesystem::path& Target = std::filesystem::exists(Solution, Ignored) ? Solution : GameProject;
        // Devuelve más de 32 si ha ido bien (así lo define Windows).
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(Hwnd, L"open", Target.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        {
            Notify({.Text = FormatText(FARO_TEXT("Editor", "CodigoNoAbre", "No se ha podido abrir {}."), FString::FromWide(Target.wstring())),
                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                    .Cue = AccessibilityKit::EAnnounceCue::Error,
                    .ActivityId = "Faro.Codigo"});
        }
    }

    void FEditorMainWindow::BuildGameCode()
    {
        // OnFinished corre en el hilo de MSBuild: solo despierta al bucle de mensajes.
        const HWND Window = Hwnd;
        if (!GameBuilder.Start({.Project = GameProject}, [Window] { PostMessageW(Window, WM_NULL, 0, 0); }))
        {
            return;
        }
        BuildErrors.clear();
        CurrentBuildError = INDEX_NONE;
        PendingModule.clear();
        NotifyWhenReady({.Text = FormatText(FARO_TEXT("Editor", "CodigoCompilando", "Compilando {}. Puedes seguir trabajando."), GetGameName()),
                         .Importance = bStartupBuild ? AccessibilityKit::EAnnounceImportance::Normal
                                                     : AccessibilityKit::EAnnounceImportance::Essential,
                         .ActivityId = "Faro.Codigo"});
    }

    DWORD FEditorMainWindow::TickScripting()
    {
        if (GameBuilder.IsRunning())
        {
            if (const std::optional<Scripting::FGameBuildResult> Result = GameBuilder.Poll())
            {
                OnGameCodeBuilt(*Result);
            }
        }
        if (PendingModule.empty())
        {
            return INFINITE; // al terminar de compilar llega un mensaje
        }
        if (PlayView != nullptr || (Context.IsViewportCapturingInput && Context.IsViewportCapturingInput()) || (Context.History != nullptr && Context.History->IsOpen()))
        {
            return BusyRetryMs;
        }
        ReloadGameCode();
        return INFINITE;
    }

    void FEditorMainWindow::OnGameCodeBuilt(const Scripting::FGameBuildResult& Result)
    {
        if (Result.bSuccess)
        {
            PendingModule = Result.Module;
            BuildSeconds = Result.Seconds;
            return;
        }
        bStartupBuild = false;
        if (Result.bCancelled)
        {
            NotifyWhenReady({.Text = FARO_TEXT("Editor", "CodigoCancelado", "Compilación cancelada.").ToString(),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .ActivityId = "Faro.Codigo"});
            return;
        }
        SetBuildErrors(Result.Errors);
        const FString First = ShortenError(Scripting::DescribeBuildError(BuildErrors.front()));
        NotifyWhenReady({.Text = Result.Errors.size() == 1
                                     ? FormatText(FARO_TEXT("Editor", "CodigoFalloUno", "No se ha compilado, hay un error: {}"), First)
                                     : FormatText(FARO_TEXT("Editor", "CodigoFalloVarios", "No se ha compilado, hay {} errores. El primero: {}"),
                                                  Result.Errors.size(), First),
                         .Detail = FARO_TEXT("Editor", "CodigoFalloDetalle", "F8 y Mayús+F8 los recorren en el Output Log.").ToString(),
                         .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = AccessibilityKit::EAnnounceCue::Error,
                         .ActivityId = "Faro.Codigo"});
    }

    void FEditorMainWindow::SetBuildErrors(const TArray<Scripting::FBuildDiagnostic>& Errors)
    {
        CurrentBuildError = INDEX_NONE;
        BuildErrors.assign(Errors.begin(), Errors.begin() + static_cast<ptrdiff_t>(std::min(Errors.size(), MaxListedErrors)));
        for (const Scripting::FBuildDiagnostic& Error : BuildErrors)
        {
            FARO_LOG(LogCompilador, Error, "{}", Scripting::DescribeBuildError(Error));
        }
    }

    void FEditorMainWindow::ReloadGameCode()
    {
        const std::filesystem::path Dll = std::move(PendingModule);
        PendingModule.clear();
        const bool bStartup = bStartupBuild;
        bStartupBuild = false;
        // Lo que se esté escribiendo en Detalles no se aplica: el panel lo guarda y lo devuelve al campo.
        Context.OnGameCodeUnloading.Broadcast();
        const FGameReloadResult Result = ReloadGameModule(GameModule, Dll, Context.World, Context.History);
        Context.OnGameCodeReloaded.Broadcast();

        FString Text;
        if (Result.bSuccess)
        {
            const size_t ClassCount = GameModule.GetClasses().size();
            // Si ha sido un instante, el tiempo no interesa.
            const int32 Seconds = static_cast<int32>(BuildSeconds + 0.5);
            Text = Seconds < 2 ? FormatText(FARO_TEXT("Editor", "CodigoCargado", "Código de {} cargado. Clases: {}."), GetGameName(), ClassCount)
                               : FormatText(FARO_TEXT("Editor", "CodigoRecargado", "Código de {} cargado en {} segundos. Clases: {}."),
                                            GetGameName(), Seconds, ClassCount);
            if (Result.ActorCount > 0)
            {
                Text = FString::Printf("{} {}", Text,
                                       FormatText(FARO_TEXT("Editor", "CodigoActores", "Actores del nivel actualizados: {}."), Result.ActorCount));
            }
        }
        else
        {
            Text = FormatText(FARO_TEXT("Editor", "CodigoNoRecargado", "Se ha compilado, pero no se ha podido recargar. {}"), Result.Error);
        }
        if (Result.LostActors > 0)
        {
            Text = FString::Printf("{} {}", Text,
                                   FormatText(FARO_TEXT("Editor", "CodigoPerdidos", "Actores perdidos porque su clase ya no existe: {}."), Result.LostActors));
        }
        if (Result.bHistoryCleared)
        {
            Text = FString::Printf("{} {}", Text,
                                   FARO_TEXT("Editor", "CodigoHistorial", "El historial de deshacer se ha vaciado: usaba clases que ya no existen.").ToString());
        }
        const bool bClean = Result.bSuccess && !Result.bHistoryCleared;
        NotifyWhenReady({.Text = Text,
                         .Importance = bStartup && bClean ? AccessibilityKit::EAnnounceImportance::Normal : AccessibilityKit::EAnnounceImportance::Essential,
                         .Cue = !Result.bSuccess ? AccessibilityKit::EAnnounceCue::Error
                                : bClean         ? AccessibilityKit::EAnnounceCue::Success
                                                 : AccessibilityKit::EAnnounceCue::Warning,
                         .ActivityId = "Faro.Codigo"});
    }

    void FEditorMainWindow::GoToBuildError(int32 Direction)
    {
        const int32 Count = static_cast<int32>(BuildErrors.size());
        if (Count == 0)
        {
            return;
        }
        const int32 Wanted = CurrentBuildError == INDEX_NONE ? (Direction > 0 ? 0 : Count - 1) : CurrentBuildError + Direction;
        CurrentBuildError = (Wanted + Count) % Count;
        const FString Error = Scripting::DescribeBuildError(BuildErrors[static_cast<size_t>(CurrentBuildError)]);

        // Si se pulsa deprisa puede quedar por decir el anterior, que ya no es el elegido.
        std::erase_if(PendingNotices, [](const AccessibilityKit::FAnnounceRequest& Notice) { return Notice.ActivityId == FString("Faro.Codigo.Error"); });

        // Primero se elige la línea y después va el foco: el lector lee la buena a la primera. Si se ha
        // limpiado el registro no hay línea que elegir, pero el error se dice igual.
        const HWND OldFocus = GetFocus();
        bool bFilterCleared = false;
        if (Context.ShowLogMessage && Context.ShowLogMessage(LogCompilador.GetName(), Error, bFilterCleared))
        {
            const FPanelPlacement* Placement = Layout.Find(EEditorPanelId::OutputLog);
            if (Placement == nullptr || !Placement->bVisible)
            {
                // Sin el aviso de "visible" de SetPanelVisible: el lector ya dice a qué panel se llega.
                Layout.SetPanelVisible(EEditorPanelId::OutputLog, true);
                ApplyLayout(EEditorPanelId::OutputLog);
            }
            else
            {
                FocusPanel(EEditorPanelId::OutputLog);
            }
        }
        FString Position = FormatText(FARO_TEXT("Editor", "CodigoErrorPosicion", "Error {} de {}."), CurrentBuildError + 1, Count);
        if (Wanted != CurrentBuildError && Count > 1)
        {
            const FText Wrapped = Wanted < 0 ? FARO_TEXT("Editor", "CodigoErrorAlFinal", "Desde el final.")
                                             : FARO_TEXT("Editor", "CodigoErrorAlPrincipio", "Desde el principio.");
            Position = FString::Printf("{} {}", Wrapped, Position);
        }
        if (bFilterCleared)
        {
            Position = FString::Printf("{} {}", FARO_TEXT("Editor", "CodigoFiltroQuitado", "Filtro del registro quitado.").ToString(), Position);
        }
        const FString Text = FString::Printf("{} {}", Position, ShortenError(Error));
        // Al llegar el foco al registro, el lector lee la línea elegida: basta con decir cuál es. Si el
        // foco no se mueve nadie garantiza que la lea, y se dice entera.
        const bool bFocusMoved = GetFocus() != OldFocus;
        const AccessibilityKit::FAnnounceRequest Request = {.Text = bFocusMoved ? Position : Text,
                                                            .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                                            .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                                            .ActivityId = "Faro.Codigo.Error"};
        if (!bFocusMoved)
        {
            Notify(Request);
            return;
        }
        // Al cambiar de panel el lector dice dónde está: el error, cuando termine. No va por
        // NotifyWhenReady porque lo apuntaría en el mismo registro que se está recorriendo.
        SetStatus(Text, false);
        PendingNotices.push_back(Request);
        PendingNoticesAt = 0.0;
    }

    TArray<const UClass*> FEditorMainWindow::GetGameActorClasses() const
    {
        TArray<const UClass*> Classes = GameModule.GetClasses();
        std::erase_if(Classes, [](const UClass* Class) { return !Class->CanConstruct() || !Class->IsChildOf(AActor::StaticClass()); });
        return Classes;
    }

    void FEditorMainWindow::PlaceGameActor()
    {
        const TArray<const UClass*> Classes = GetGameActorClasses();
        if (Classes.empty() || !Context.PlaceActorOfClass)
        {
            return;
        }
        FNameDialogDesc Desc;
        Desc.Title = FARO_TEXT("Editor", "ActorJuegoTitulo", "Añadir actor de juego").ToString();
        Desc.Label = FARO_TEXT("Editor", "ActorJuegoClase", "Clase del actor").ToString();
        Desc.Accept = FARO_TEXT("Editor", "ActorJuegoAceptar", "Añadir").ToString();
        Desc.Help = FARO_TEXT("Editor", "ActorJuegoAyuda", "Elige con las flechas una de las clases de actor escritas en el código del juego.").ToString();
        for (const UClass* Class : Classes)
        {
            // Con el nombre del código: dos clases pueden tener el mismo nombre legible.
            Desc.Items.push_back(FString::Printf("{} ({})", Class->GetDisplayName(), Class->GetName()));
        }
        Desc.Value = Desc.Items.front();
        const UClass* Chosen = nullptr;
        Desc.Apply = [&](const FString& Value) -> FString
        {
            for (size_t Index = 0; Index < Classes.size(); ++Index)
            {
                if (Value == Desc.Items[Index] || Value == Classes[Index]->GetName().ToString())
                {
                    Chosen = Classes[Index];
                    return FString();
                }
            }
            return FARO_TEXT("Editor", "ActorJuegoNoExiste", "No hay ninguna clase con ese nombre. Elige una de la lista.").ToString();
        };
        if (RunNameDialog(Hwnd, Desc, Context.Font) && Chosen != nullptr)
        {
            Context.PlaceActorOfClass(*Chosen);
        }
    }
}
