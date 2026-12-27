// EditorPlay.cpp — probar el juego sin salir del editor (etapa 14B).
//
// Se juega con una copia del nivel tal como está, guardado o no. El de verdad queda en espera dentro del viewport, sin que
// ningún panel pueda tocarlo, y vuelve al terminar con su selección y su historial.
#include "EditorMainWindow.h"

#include <windows.h>

#include "Object/GarbageCollector.h"
#include "FileSystem/VirtualFileSystem.h"
#include "SaveGame/SaveGame.h"

namespace Faro::Editor
{
    void FEditorMainWindow::RegisterPlayCommands()
    {
        const auto Add = [this](FCommandInfo Info)
        {
            const FName Id = Info.Id;
            Commands.Register(std::move(Info));
            Commands.AddMenuCommand("Juego", Id);
        };
        const auto CanStart = [this] { return PlayView == nullptr && Context.World != nullptr; };
        const auto WhyNotStart = [this]
        {
            return (PlayView != nullptr ? FARO_TEXT("Juego", "YaSeJuega", "Ya hay una partida en marcha. Termínala antes con Juego, Detener.")
                                    : FARO_TEXT("Juego", "SinNivel", "No hay ningún nivel que probar.")).ToString();
        };
        const auto IsPlaying = [this] { return PlayView != nullptr; };
        const FText NotPlaying = FARO_TEXT("Juego", "SinPartida", "No hay ninguna partida en marcha.");

        Add({.Id = "Juego.Jugar",
             .Label = FARO_TEXT("Juego", "MenuJugar", "&Jugar en el Viewport"),
             .Description = FARO_TEXT("Juego", "DescJugar", "Prueba el nivel tal como está, aunque no esté guardado, en el sitio de la vista 3D. Al terminar, el nivel vuelve como estaba."),
             .DefaultChord = {'P', FKeyChord::Alt},
             .Execute = [this] { StartPlay(EPlayMode::Play, false); },
             .CanExecute = CanStart,
             .DisabledReason = WhyNotStart});
        Add({.Id = "Juego.Ventana",
             .Label = FARO_TEXT("Juego", "MenuVentana", "Jugar en una &ventana nueva"),
             .Description = FARO_TEXT("Juego", "DescVentana", "Prueba el nivel en una ventana aparte, del tamaño que dicen los ajustes del proyecto. Cerrarla termina la partida."),
             .DefaultChord = {'P', FKeyChord::Alt | FKeyChord::Shift},
             .Execute = [this] { StartPlay(EPlayMode::Play, true); },
             .CanExecute = CanStart,
             .DisabledReason = WhyNotStart});
        Add({.Id = "Juego.Simular",
             .Label = FARO_TEXT("Juego", "MenuSimular", "&Simular"),
             .Description = FARO_TEXT("Juego", "DescSimular", "Pone en marcha la física y los actores del nivel sin jugador, para mirarlos desde fuera. Al terminar, el nivel vuelve como estaba."),
             .DefaultChord = {'S', FKeyChord::Alt},
             .Execute = [this] { StartPlay(EPlayMode::Simulate, false); },
             .CanExecute = CanStart,
             .DisabledReason = WhyNotStart});
        Commands.AddMenuSeparator("Juego");
        Add({.Id = "Juego.Pausar",
             .Label = FARO_TEXT("Juego", "MenuPausar", "P&ausar"),
             .Description = FARO_TEXT("Juego", "DescPausar", "Detiene el tiempo de la partida, o lo pone otra vez en marcha."),
             .DefaultChord = {VK_F5},
             .Context = FName("Juego"),
             .Execute = [this] { PlayView->SetPaused(!PlayView->GetSession().IsPaused()); },
             .CanExecute = IsPlaying,
             .IsChecked = [this] { return PlayView != nullptr && PlayView->GetSession().IsPaused(); },
             .DisabledText = NotPlaying});
        Add({.Id = "Juego.Detener",
             .Label = FARO_TEXT("Juego", "MenuDetener", "&Detener"),
             .Description = FARO_TEXT("Juego", "DescDetener", "Termina la partida y vuelve al nivel, que está como lo dejaste."),
             .DefaultChord = {VK_ESCAPE},
             .Context = FName("Juego"),
             .Execute = [this] { RequestStopPlay(); },
             .CanExecute = IsPlaying,
             .DisabledText = NotPlaying});
        Add({.Id = "Juego.Control",
             .Label = FARO_TEXT("Juego", "MenuControl", "&Teclado para el juego o para el editor"),
             .Description = FARO_TEXT("Juego", "DescControl", "Devuelve el teclado y el ratón al editor sin parar la partida, o se los vuelve a dar al juego."),
             .DefaultChord = {VK_F1, FKeyChord::Shift},
             .Execute = [this] { TogglePlayControl(); },
             .CanExecute = IsPlaying,
             .IsChecked = [this] { return PlayView != nullptr && PlayView->GetSession().HasControl(); },
             .DisabledText = NotPlaying});
        Commands.AddMenuSeparator("Juego");
        // Sin atajo propio: con el teclado en el juego, las teclas son las del juego (G y L, dos toques, de serie).
        const auto CanSave = [this] { return PlayView != nullptr && PlayView->GetSession().GetMode() == EPlayMode::Play; };
        const FText NotSaving = FARO_TEXT("Partida", "SoloJugando", "Solo se puede mientras se juega el nivel, no al simular.");
        Add({.Id = "Juego.Guardar",
             .Label = FARO_TEXT("Partida", "MenuEditorGuardar", "&Guardar la partida"),
             .Description = FARO_TEXT("Partida", "DescGuardar", "Guarda por dónde va la partida de prueba. No cambia el nivel."),
             .Execute = [this] { PlayView->SaveGame(); },
             .CanExecute = CanSave,
             .DisabledText = NotSaving});
        Add({.Id = "Juego.Cargar",
             .Label = FARO_TEXT("Partida", "MenuEditorCargar", "Cargar la &partida"),
             .Description = FARO_TEXT("Partida", "DescCargar", "Vuelve a la última partida de prueba guardada en este proyecto."),
             .Execute = [this] { PlayView->LoadGame(); },
             .CanExecute = CanSave,
             .DisabledText = NotSaving});
        Commands.AddMenuSeparator("Juego");
        const auto Say = [this](const FString& Text)
        {
            Notify({.Text = Text,
                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                    .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                    .ActivityId = "Faro.Consulta"});
        };
        Add({.Id = "Juego.Estado",
             .Label = FARO_TEXT("Juego", "MenuEstado", "&Leer el estado"),
             .Description = FARO_TEXT("Juego", "DescEstado", "Dice cómo va la partida: dónde está el personaje y qué falta. Al simular, qué actores se han movido."),
             .DefaultChord = {VK_F7},
             .Context = FName("Juego"),
             .Execute = [this, Say] { Say(PlayView->DescribeStatus()); },
             .CanExecute = IsPlaying,
             .DisabledText = NotPlaying});
        Add({.Id = "Juego.Alrededores",
             .Label = FARO_TEXT("Juego", "MenuAlrededores", "Leer los al&rededores"),
             .Description = FARO_TEXT("Juego", "DescAlrededores", "Dice qué hay alrededor del personaje. Al simular, a qué altura está cada actor."),
             .DefaultChord = {VK_F8},
             .Context = FName("Juego"),
             .Execute = [this, Say] { Say(PlayView->DescribeSurroundings()); },
             .CanExecute = IsPlaying,
             .DisabledText = NotPlaying});
        const auto HasPlayer = [this] { return PlayView != nullptr && PlayView->GetSession().GetMode() == EPlayMode::Play; };
        const FText NoPlayer = FARO_TEXT("Juego", "SinJugador", "No hay ningún jugador: solo se puede mientras se juega.");
        Add({.Id = "Juego.CentrarVista",
             .Label = FARO_TEXT("Juego", "MenuCentrar", "&Centrar la vista"),
             .Description = FARO_TEXT("Juego", "DescCentrar", "Pone la cámara del jugador recta, mirando hacia delante."),
             .Execute = [this] { PlayView->CenterView(); },
             .CanExecute = HasPlayer,
             .DisabledText = NoPlayer});
        Add({.Id = "Juego.MirarRaton",
             .Label = FARO_TEXT("Juego", "MenuMirarRaton", "&Mirar con el ratón"),
             .Description = FARO_TEXT("Juego", "DescMirarRaton", "Elige si mover el ratón gira la vista del jugador. También se puede girar con las flechas."),
             .Execute = [this] { PlayView->ToggleMouseLook(); },
             .CanExecute = HasPlayer,
             .IsChecked = [this] { return PlayView != nullptr && PlayView->IsMouseLookEnabled(); },
             .DisabledText = NoPlayer});
        // La cámara de Simular, también con clics sueltos: no todo el mundo puede arrastrar (15B).
        Commands.AddMenu("Juego.Camara", FARO_TEXT("Juego", "MenuCamara", "Cámara al sim&ular"));
        Commands.AddSubmenu("Juego", "Juego.Camara");
        const auto IsSimulating = [this] { return PlayView != nullptr && PlayView->GetSession().GetMode() == EPlayMode::Simulate; };
        struct FSimulateCamera
        {
            const char* Id;
            FText Label;
            FText Description;
            FKeyChord Chord;
            EViewportCameraAction Action;
        };
        const FSimulateCamera Cameras[] = {
            {"Juego.CamaraGirarIzquierda", FARO_TEXT("Juego", "CamGirarIzquierda", "Girar a la &izquierda"), FARO_TEXT("Juego", "DescCamGirarIzquierda", "Mueve la cámara de Simular alrededor de la escena, hacia la izquierda."), {VK_LEFT}, EViewportCameraAction::OrbitLeft},
            {"Juego.CamaraGirarDerecha", FARO_TEXT("Juego", "CamGirarDerecha", "Girar a la &derecha"), FARO_TEXT("Juego", "DescCamGirarDerecha", "Mueve la cámara de Simular alrededor de la escena, hacia la derecha."), {VK_RIGHT}, EViewportCameraAction::OrbitRight},
            {"Juego.CamaraSubir", FARO_TEXT("Juego", "CamSubir", "Mirar desde más a&rriba"), FARO_TEXT("Juego", "DescCamSubir", "Sube la cámara de Simular alrededor de la escena."), {VK_UP}, EViewportCameraAction::OrbitUp},
            {"Juego.CamaraBajar", FARO_TEXT("Juego", "CamBajar", "Mirar desde más a&bajo"), FARO_TEXT("Juego", "DescCamBajar", "Baja la cámara de Simular alrededor de la escena."), {VK_DOWN}, EViewportCameraAction::OrbitDown},
            {"Juego.CamaraAcercar", FARO_TEXT("Juego", "CamAcercar", "&Acercar"), FARO_TEXT("Juego", "DescCamAcercar", "Acerca la cámara de Simular."), {VK_PRIOR}, EViewportCameraAction::ZoomIn},
            {"Juego.CamaraAlejar", FARO_TEXT("Juego", "CamAlejar", "A&lejar"), FARO_TEXT("Juego", "DescCamAlejar", "Aleja la cámara de Simular."), {VK_NEXT}, EViewportCameraAction::ZoomOut},
            {"Juego.CamaraDesplazarIzquierda", FARO_TEXT("Juego", "CamPanIzquierda", "Desplazar a la i&zquierda"), FARO_TEXT("Juego", "DescCamPanIzquierda", "Desplaza la vista de Simular hacia la izquierda."), {VK_LEFT, FKeyChord::Shift}, EViewportCameraAction::PanLeft},
            {"Juego.CamaraDesplazarDerecha", FARO_TEXT("Juego", "CamPanDerecha", "Desplazar a la derec&ha"), FARO_TEXT("Juego", "DescCamPanDerecha", "Desplaza la vista de Simular hacia la derecha."), {VK_RIGHT, FKeyChord::Shift}, EViewportCameraAction::PanRight},
            {"Juego.CamaraDesplazarArriba", FARO_TEXT("Juego", "CamPanArriba", "Desplazar hacia arr&iba"), FARO_TEXT("Juego", "DescCamPanArriba", "Desplaza la vista de Simular hacia arriba."), {VK_UP, FKeyChord::Shift}, EViewportCameraAction::PanUp},
            {"Juego.CamaraDesplazarAbajo", FARO_TEXT("Juego", "CamPanAbajo", "Desplazar hacia aba&jo"), FARO_TEXT("Juego", "DescCamPanAbajo", "Desplaza la vista de Simular hacia abajo."), {VK_DOWN, FKeyChord::Shift}, EViewportCameraAction::PanDown},
            {"Juego.CamaraRestablecer", FARO_TEXT("Juego", "CamRestablecer", "Volver al &principio"), FARO_TEXT("Juego", "DescCamRestablecer", "Pone la cámara de Simular donde estaba al empezar."), {VK_HOME}, EViewportCameraAction::Reset},
            {"Juego.CamaraDescribir", FARO_TEXT("Juego", "CamDescribir", "Dónde es&tá la cámara"), FARO_TEXT("Juego", "DescCamDescribir", "Dice la distancia, el rumbo y la altura de la cámara de Simular."), {'I'}, EViewportCameraAction::Describe},
        };
        for (const FSimulateCamera& Entry : Cameras)
        {
            const FName Id(Entry.Id);
            Commands.Register({.Id = Id,
                               .Label = Entry.Label,
                               .Description = Entry.Description,
                               .DefaultChord = Entry.Chord,
                               .Context = FName("Juego"),
                               .bAllowRepeat = Entry.Action != EViewportCameraAction::Reset && Entry.Action != EViewportCameraAction::Describe,
                               .Execute = [this, Action = Entry.Action] { PlayView->MoveCamera(Action); },
                               .CanExecute = IsSimulating,
                               .DisabledText = FARO_TEXT("Juego", "SoloSimular", "Solo se puede mientras se simula.")});
            Commands.AddMenuCommand("Juego.Camara", Id);
        }
    }

    bool FEditorMainWindow::IsPlayFocused() const
    {
        return PlayView != nullptr && GetFocus() == PlayView->GetHandle();
    }

    void FEditorMainWindow::StartPlay(EPlayMode Mode, bool bOwnWindow)
    {
        if (PlayView != nullptr || !Context.HoldLevel)
        {
            return;
        }
        const HWND Focus = GetFocus();
        FocusBeforePlay = Focus != nullptr && IsChild(Hwnd, Focus) ? Focus : SavedFocus;
        EEditorPanelId Origin = EEditorPanelId::Viewport;
        PanelBeforePlay = GetActivePanel(Origin) ? std::optional(Origin) : std::nullopt;
        const auto Fail = [this](const FString& Reason)
        {
            NotifyWhenReady({.Text = FormatText(FARO_TEXT("Juego", "NoEmpieza", "No se puede empezar la partida. {}"), Reason),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .Cue = AccessibilityKit::EAnnounceCue::Error,
                             .ActivityId = "Faro.Partida"});
        };
        FEditorContext::FHeldLevel Held;
        if (!Context.HoldLevel(Held))
        {
            Fail(FARO_TEXT("Juego", "VistaOcupada", "Termina antes lo que estás haciendo en la vista 3D.").ToString());
            return;
        }
        if (!bOwnWindow)
        {
            // El panel puede estar oculto o detrás de otra pestaña.
            ApplyLayout();
            GoToPanel(EEditorPanelId::Viewport);
        }
        // Con los proyectos, y no con el editor: cada uno tiene las suyas.
        FVirtualFileSystem::Get().Mount(SaveGameFolder, Project.GetContentDir().parent_path() / L"Saved" / L"Partidas");
        FPlayViewDesc Desc;
        Desc.Mode = Mode;
        Desc.Level = std::move(Held.Level);
        Desc.ProjectName = Project.Name;
        Desc.Parent = bOwnWindow ? nullptr : GetPanel(EEditorPanelId::Viewport)->GetHandle();
        Desc.Editor = Hwnd;
        Desc.WindowSize = {Project.WindowWidth, Project.WindowHeight};
        Desc.Camera = Held.Camera;
        for (const char* const Id : {"Juego.Pausar", "Juego.Guardar", "Juego.Cargar", "Juego.Control", "Juego.Estado", "Juego.Alrededores", "Juego.CentrarVista", "Juego.MirarRaton", "Juego.Detener"})
        {
            Desc.MenuCommands.emplace_back(FName(Id), FString::FromWide(MakeMenuText(Commands.FindIndex(FName(Id)))));
        }
        Desc.RunCommand = [this](FName Command) { ExecuteCommand(Commands.FindIndex(Command)); };
        Desc.ShowMenu = [this](POINT Screen) { ShowPopupMenu("Juego", Screen); };
        Desc.OnStateChanged = [this] { OnPlayStateChanged(); };

        // Hasta que ha empezado del todo no es la partida en marcha: así ninguna orden la encuentra a medias.
        auto View = std::make_unique<FPlayView>(Context);
        FString Error;
        if (!View->Start(std::move(Desc), Error))
        {
            View.reset();
            Context.ReleaseLevel();
            Fail(Error);
            return;
        }
        PlayView = std::move(View);
        bStopPlay = false;
        bPlayHadControl = PlayView->GetSession().HasControl();
        if (bOwnWindow)
        {
            SetForegroundWindow(PlayView->GetHandle());
            SetFocus(PlayView->GetHandle());
        }
        else
        {
            Context.HostPlayView(PlayView->GetHandle());
        }
        // El lector dice al llegar el nombre de la vista y cómo se sale; esto lo completa.
        FString Text = (Mode == EPlayMode::Play ? FARO_TEXT("Juego", "Empieza", "Empieza la partida.") : FARO_TEXT("Juego", "EmpiezaSimulacion", "Empieza la simulación.")).ToString();
        if (Held.Missing > 0)
        {
            Text = FString::Printf("{} {}", Text, FormatText(FARO_TEXT("Juego", "FaltanActores", "Faltan {} actores, porque el código del juego no está compilado."), Held.Missing));
        }
        Notify({.Text = Text,
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .Cue = Held.Missing > 0 ? AccessibilityKit::EAnnounceCue::Warning : AccessibilityKit::EAnnounceCue::Info,
                .ActivityId = "Faro.Partida"});
        UpdateToolbarState();
    }

    void FEditorMainWindow::StopPlay(bool bAnnounce)
    {
        bStopPlay = false;
        if (PlayView == nullptr)
        {
            return;
        }
        const bool bSimulated = PlayView->GetSession().GetMode() == EPlayMode::Simulate;
        const HWND Active = GetForegroundWindow();
        const bool bRestoreFocus = IsPlayFocused() || (PlayView->IsOwnWindow() && Active == PlayView->GetHandle());
        const bool bWasOwn = PlayView->IsOwnWindow();
        // Primero vuelve la vista de edición y recibe el foco: si se destruyera antes la que lo tiene, quedaría en nada.
        Context.ReleaseLevel();
        if (bRestoreFocus)
        {
            if (bWasOwn)
            {
                if (IsIconic(Hwnd))
                {
                    ShowWindow(Hwnd, SW_RESTORE);
                }
                SetForegroundWindow(Hwnd);
            }
            if (PanelBeforePlay && IsWindow(FocusBeforePlay) && !IsWindowVisible(FocusBeforePlay))
            {
                GoToPanel(*PanelBeforePlay); // se empezó desde otra pestaña de la misma zona
            }
            if (FocusBeforePlay != nullptr && IsWindow(FocusBeforePlay) && IsWindowVisible(FocusBeforePlay))
            {
                SetFocus(FocusBeforePlay);
            }
            else
            {
                // Antes se destruye la vista de juego: si no, el panel le daría el foco a ella.
                PlayView.reset();
                FocusPanel(EEditorPanelId::Viewport);
            }
        }
        PlayView.reset();
        FocusBeforePlay = nullptr;
        FGarbageCollector::Collect();
        if (bAnnounce)
        {
            NotifyWhenReady({.Text = (bSimulated ? FARO_TEXT("Juego", "TerminaSimulacion", "Simulación terminada. El nivel está como lo dejaste.")
                                                 : FARO_TEXT("Juego", "Termina", "Partida terminada. El nivel está como lo dejaste.")).ToString(),
                             .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                             .Cue = AccessibilityKit::EAnnounceCue::Info,
                             .ActivityId = "Faro.Partida"});
        }
        UpdateToolbarState();
    }

    void FEditorMainWindow::TogglePlayControl()
    {
        const FPlaySession& Session = PlayView->GetSession();
        if (IsPlayFocused() && Session.HasControl())
        {
            PlayView->SetControl(false);
            if (PlayView->IsOwnWindow())
            {
                // El editor es otra ventana: devolverle el teclado es ir a ella.
                SetForegroundWindow(Hwnd);
                SetFocus(FocusBeforePlay != nullptr && IsWindow(FocusBeforePlay) ? FocusBeforePlay : Hwnd);
            }
            return;
        }
        if (PlayView->IsOwnWindow())
        {
            if (IsIconic(PlayView->GetHandle()))
            {
                ShowWindow(PlayView->GetHandle(), SW_RESTORE);
            }
            SetForegroundWindow(PlayView->GetHandle());
        }
        else if (!IsWindowVisible(PlayView->GetHandle()))
        {
            GoToPanel(EEditorPanelId::Viewport);
        }
        SetFocus(PlayView->GetHandle());
        if (Session.GetMode() == EPlayMode::Simulate || Session.HasControl())
        {
            Notify({.Text = Session.DescribeState(), .Importance = AccessibilityKit::EAnnounceImportance::Essential, .ActivityId = "Faro.Partida"});
        }
        PlayView->SetControl(true);
    }

    void FEditorMainWindow::OnPlayStateChanged()
    {
        if (PlayView == nullptr)
        {
            return;
        }
        if (const bool bControl = PlayView->GetSession().HasControl(); bControl != bPlayHadControl)
        {
            bPlayHadControl = bControl;
            Notify({.Text = (bControl ? FARO_TEXT("Juego", "ControlJuego", "El teclado es del juego.")
                                      : FARO_TEXT("Juego", "ControlEditorSigue", "El teclado es del editor. La partida sigue.")).ToString(),
                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                    .ActivityId = "Faro.Partida"});
        }
        UpdateToolbarState();
    }

    DWORD FEditorMainWindow::TickPlay(double DeltaSeconds)
    {
        if (PlayView == nullptr)
        {
            return INFINITE;
        }
        if (bStopPlay || PlayView->WantsToClose())
        {
            StopPlay(true);
            return 0;
        }
        return PlayView->Tick(DeltaSeconds);
    }
}
