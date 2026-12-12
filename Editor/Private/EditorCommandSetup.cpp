// EditorCommandSetup.cpp — comandos de la ventana principal del editor (etapa 03B).
//
// Aquí se registra cada orden del editor una sola vez, con su texto de menú, descripción,
// atajo y acción, y se definen los menús a partir de esas órdenes. Todo lo demás (barra de
// menús, menú contextual de los paneles, barra de herramientas, atajos, paleta y ayuda de
// atajos) se genera desde este registro.
#include "EditorMainWindow.h"

#include <windows.h>

#include <commctrl.h>

#include <format>
#include <string>

#include "AccessibleControls.h"
#include "Commands/CommandPalette.h"
#include "Dialogs/PreferencesDialog.h"
#include "Dialogs/TextViewerDialog.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Serialization/Serialization.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr std::string_view ShortcutsPath = "/Saved/Config/EditorShortcuts.json";
        constexpr float ResizeStepDip = 16.0f;
        constexpr uint8 Ctrl = FKeyChord::Control;
        constexpr uint8 Shift = FKeyChord::Shift;
        constexpr uint8 Alt = FKeyChord::Alt;

        constexpr FKeyChord Chord(uint16 Key, uint8 Modifiers = 0) { return FKeyChord{Key, Modifiers}; }

        // Nombre de contexto de cada panel (para atajos que solo valen en un panel).
        constexpr const char* PanelContextNames[EditorPanelCount] = {"Viewport", "Outliner", "Details", "ContentBrowser", "OutputLog"};
        constexpr const char* ZoneIdNames[DockZoneCount] = {"Izquierda", "Centro", "Derecha", "Abajo", "AbajoDerecha"};
    }

    FName FEditorMainWindow::GetActiveContext() const
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        if (GetActivePanel(Active))
        {
            return FName(PanelContextNames[static_cast<int>(Active)]);
        }
        return FName("Global");
    }

    void FEditorMainWindow::RegisterCommands()
    {
        const FName Root(FCommandRegistry::RootMenu);
        // Registra la orden y la añade al final del menú indicado.
        auto Add = [this](FName Menu, FCommandInfo Info)
        {
            const FName Id = Info.Id;
            Commands.Register(std::move(Info));
            Commands.AddMenuCommand(Menu, Id);
        };
        auto AddMenu = [this](FName Parent, FName Id, FText Label)
        {
            Commands.AddMenu(Id, std::move(Label));
            Commands.AddSubmenu(Parent, Id);
        };
        // Órdenes de etapas futuras: responden "no disponible" con su propio nombre.
        auto NotYet = [this](FName Id) { return [this, Id] { ReportNotAvailable(Commands.GetPlainName(Commands.FindIndex(Id))); }; };

        // --- Archivo -------------------------------------------------------------------
        AddMenu(Root, "Archivo", FARO_TEXT("Editor", "MenuArchivo", "&Archivo"));
        Add("Archivo", {.Id = "Archivo.NuevoNivel",
                        .Label = FARO_TEXT("Editor", "MenuNuevoNivel", "&Nuevo nivel"),
                        .Description = FARO_TEXT("Editor", "DescNuevoNivel", "Crea un nivel vacío."),
                        .DefaultChord = Chord('N', Ctrl),
                        .Execute = NotYet("Archivo.NuevoNivel")});
        Add("Archivo", {.Id = "Archivo.AbrirNivel",
                        .Label = FARO_TEXT("Editor", "MenuAbrirNivel", "&Abrir nivel..."),
                        .Description = FARO_TEXT("Editor", "DescAbrirNivel", "Abre un nivel guardado."),
                        .DefaultChord = Chord('O', Ctrl),
                        .Execute = NotYet("Archivo.AbrirNivel")});
        Add("Archivo", {.Id = "Archivo.Guardar",
                        .Label = FARO_TEXT("Editor", "MenuGuardar", "&Guardar"),
                        .Description = FARO_TEXT("Editor", "TbGuardarAyuda", "Guarda el nivel actual."),
                        .DefaultChord = Chord('S', Ctrl),
                        .Execute = NotYet("Archivo.Guardar")});
        Commands.AddMenuSeparator("Archivo");
        Add("Archivo", {.Id = "Archivo.Salir",
                        .Label = FARO_TEXT("Editor", "MenuSalir", "&Salir"),
                        .Description = FARO_TEXT("Editor", "DescSalir", "Cierra el editor; la distribución de paneles se guarda."),
                        .DefaultChord = Chord(VK_F4, Alt),
                        .bNativeChord = true,
                        .Execute = [this] { PostMessageW(Hwnd, WM_CLOSE, 0, 0); }});

        // --- Editar --------------------------------------------------------------------
        AddMenu(Root, "Editar", FARO_TEXT("Editor", "MenuEditar", "&Editar"));
        Add("Editar", {.Id = "Editar.Deshacer",
                       .Label = FARO_TEXT("Editor", "MenuDeshacer", "&Deshacer"),
                       .Description = FARO_TEXT("Editor", "TbDeshacerAyuda", "Deshace el último cambio."),
                       .DefaultChord = Chord('Z', Ctrl),
                       .bTextInputPassThrough = true,
                       .Execute = NotYet("Editar.Deshacer")});
        Add("Editar", {.Id = "Editar.Rehacer",
                       .Label = FARO_TEXT("Editor", "MenuRehacer", "&Rehacer"),
                       .Description = FARO_TEXT("Editor", "TbRehacerAyuda", "Rehace el último cambio deshecho."),
                       .DefaultChord = Chord('Y', Ctrl),
                       .bTextInputPassThrough = true,
                       .Execute = NotYet("Editar.Rehacer")});
        Commands.AddMenuSeparator("Editar");
        Add("Editar", {.Id = "Editar.Preferencias",
                       .Label = FARO_TEXT("Editor", "MenuPreferencias", "&Preferencias..."),
                       .Description = FARO_TEXT("Editor", "DescPreferencias",
                                                "Abre las preferencias de accesibilidad: verbosidad, fuente, foco, sonidos, animaciones y colores."),
                       .DefaultChord = Chord(VK_OEM_COMMA, Ctrl),
                       .Execute = [this] { OpenPreferences(); }});

        // --- Ver -----------------------------------------------------------------------
        AddMenu(Root, "Ver", FARO_TEXT("Editor", "MenuVer", "&Ver"));
        // Mostrar u ocultar cada panel (marcado = visible).
        for (int Index = 0; Index < EditorPanelCount; ++Index)
        {
            const auto Panel = static_cast<EEditorPanelId>(Index);
            const FString Id = FString::Printf("Ver.Panel.{}", PanelContextNames[Index]);
            Add("Ver", {.Id = Id,
                        .Label = GetPanelDisplayName(Panel),
                        .Description = FText::AsCultureInvariant(
                            FormatText(FARO_TEXT("Editor", "DescMostrarPanel", "Muestra u oculta el panel {}."), GetPanelDisplayName(Panel))),
                        .Execute =
                            [this, Panel]
                        {
                            const FPanelPlacement* Placement = Layout.Find(Panel);
                            SetPanelVisible(Panel, Placement == nullptr || !Placement->bVisible);
                        },
                        .IsChecked =
                            [this, Panel]
                        {
                            const FPanelPlacement* Placement = Layout.Find(Panel);
                            return Placement != nullptr && Placement->bVisible;
                        }});
        }
        Commands.AddMenuSeparator("Ver");

        // Ir a un panel: Ctrl+1..5, y Esc para volver al viewport desde cualquier sitio.
        AddMenu("Ver", "Ver.IrA", FARO_TEXT("Editor", "MenuIrAPanel", "&Ir a panel"));
        for (int Index = 0; Index < EditorPanelCount; ++Index)
        {
            const auto Panel = static_cast<EEditorPanelId>(Index);
            Add("Ver.IrA", {.Id = FString::Printf("Ver.IrA.{}", PanelContextNames[Index]),
                            .Label = GetPanelDisplayName(Panel),
                            .Description = FText::AsCultureInvariant(FormatText(
                                FARO_TEXT("Editor", "DescIrAPanel", "Lleva el foco al panel {}; si estaba oculto, lo muestra."),
                                GetPanelDisplayName(Panel))),
                            .DefaultChord = Chord(static_cast<uint16>('1' + Index), Ctrl),
                            .Execute = [this, Panel] { GoToPanel(Panel); }});
        }
        Commands.AddMenuSeparator("Ver.IrA");
        Add("Ver.IrA", {.Id = "Ver.VolverViewport",
                        .Label = FARO_TEXT("Editor", "MenuVolverViewport", "&Volver al viewport"),
                        .Description = FARO_TEXT("Editor", "DescVolverViewport", "Devuelve el foco al viewport desde cualquier panel."),
                        .DefaultChord = Chord(VK_ESCAPE),
                        .Execute = [this] { GoToPanel(EEditorPanelId::Viewport); }});

        // Mover el panel activo: la zona en la que ya está sale marcada y desactivada.
        AddMenu("Ver", "Ver.Mover", FARO_TEXT("Editor", "MenuMoverPanel", "&Mover panel activo a"));
        for (int Index = 0; Index < DockZoneCount; ++Index)
        {
            const auto Zone = static_cast<EDockZone>(Index);
            Add("Ver.Mover", {.Id = FString::Printf("Ver.Mover.{}", ZoneIdNames[Index]),
                              .Label = GetZoneDisplayName(Zone),
                              .Description = FText::AsCultureInvariant(FormatText(
                                  FARO_TEXT("Editor", "DescMoverPanel", "Mueve el panel activo a la zona {}."), GetZoneDisplayName(Zone))),
                              .Execute = [this, Zone] { MoveActivePanel(Zone); },
                              .CanExecute =
                                  [this, Zone]
                              {
                                  EEditorPanelId Active = EEditorPanelId::Viewport;
                                  return GetActivePanel(Active) && ActiveZone != Zone;
                              },
                              .IsChecked = [this, Zone] { return ActiveZone == Zone; }});
        }
        Add("Ver", {.Id = "Ver.OcultarActivo",
                    .Label = FARO_TEXT("Editor", "MenuOcultarPanel", "&Ocultar panel activo"),
                    .Description = FARO_TEXT("Editor", "DescOcultarPanel", "Oculta el panel activo; se vuelve a mostrar desde el menú Ver."),
                    .Execute = [this] { HideActivePanel(); },
                    .CanExecute =
                        [this]
                    {
                        EEditorPanelId Active = EEditorPanelId::Viewport;
                        return GetActivePanel(Active);
                    }});

        AddMenu("Ver", "Ver.Tamano", FARO_TEXT("Editor", "MenuTamanoPanel", "&Tamaño del panel activo"));
        struct FResizeCommand
        {
            const char* Id;
            FText Label;
            FText Description;
            uint16 Key;
            bool bHorizontal;
            float Delta;
        };
        const FResizeCommand ResizeCommands[] = {
            {"Ver.Tamano.Ensanchar", FARO_TEXT("Editor", "MenuEnsanchar", "&Ensanchar"),
             FARO_TEXT("Editor", "DescEnsanchar", "Hace más ancho el panel activo."), VK_RIGHT, true, ResizeStepDip},
            {"Ver.Tamano.Estrechar", FARO_TEXT("Editor", "MenuEstrechar", "E&strechar"),
             FARO_TEXT("Editor", "DescEstrechar", "Hace más estrecho el panel activo."), VK_LEFT, true, -ResizeStepDip},
            {"Ver.Tamano.Alargar", FARO_TEXT("Editor", "MenuAlargar", "&Alargar"),
             FARO_TEXT("Editor", "DescAlargar", "Hace más alto el panel activo."), VK_UP, false, ResizeStepDip},
            {"Ver.Tamano.Acortar", FARO_TEXT("Editor", "MenuAcortar", "A&cortar"),
             FARO_TEXT("Editor", "DescAcortar", "Hace más bajo el panel activo."), VK_DOWN, false, -ResizeStepDip},
        };
        for (const FResizeCommand& Resize : ResizeCommands)
        {
            const bool bHorizontal = Resize.bHorizontal;
            const float Delta = Resize.Delta;
            Add("Ver.Tamano", {.Id = Resize.Id,
                               .Label = Resize.Label,
                               .Description = Resize.Description,
                               .DefaultChord = Chord(Resize.Key, Alt | Shift),
                               .bAllowRepeat = true,
                               .Execute = [this, bHorizontal, Delta] { ResizeActivePanel(bHorizontal, Delta); }});
        }
        Commands.AddMenuSeparator("Ver");

        Add("Ver", {.Id = "Ver.PanelSiguiente",
                    .Label = FARO_TEXT("Editor", "MenuPanelSiguiente", "Panel &siguiente"),
                    .Description = FARO_TEXT("Editor", "DescPanelSiguiente", "Lleva el foco al panel siguiente, barra de herramientas incluida."),
                    .DefaultChord = Chord(VK_F6),
                    .bAllowRepeat = true,
                    .Execute = [this] { CyclePanels(true); }});
        Add("Ver", {.Id = "Ver.PanelAnterior",
                    .Label = FARO_TEXT("Editor", "MenuPanelAnterior", "Panel &anterior"),
                    .Description = FARO_TEXT("Editor", "DescPanelAnterior", "Lleva el foco al panel anterior."),
                    .DefaultChord = Chord(VK_F6, Shift),
                    .bAllowRepeat = true,
                    .Execute = [this] { CyclePanels(false); }});
        Add("Ver", {.Id = "Ver.PestanaSiguiente",
                    .Label = FARO_TEXT("Editor", "MenuPestanaSiguiente", "&Pestaña siguiente"),
                    .Description = FARO_TEXT("Editor", "DescPestanaSiguiente", "Muestra la pestaña siguiente de la zona activa."),
                    .DefaultChord = Chord(VK_TAB, Ctrl),
                    .bAllowRepeat = true,
                    .Execute = [this] { CycleTabs(true); }});
        Add("Ver", {.Id = "Ver.PestanaAnterior",
                    .Label = FARO_TEXT("Editor", "MenuPestanaAnterior", "Pestaña ant&erior"),
                    .Description = FARO_TEXT("Editor", "DescPestanaAnterior", "Muestra la pestaña anterior de la zona activa."),
                    .DefaultChord = Chord(VK_TAB, Ctrl | Shift),
                    .bAllowRepeat = true,
                    .Execute = [this] { CycleTabs(false); }});
        Add("Ver", {.Id = "Ver.MenuContextual",
                    .Label = FARO_TEXT("Editor", "MenuContextual", "Menú &contextual"),
                    .Description = FARO_TEXT("Editor", "DescMenuContextual",
                                             "Abre el menú contextual del elemento con el foco (también con la tecla Aplicación)."),
                    .DefaultChord = Chord(VK_F10, Shift),
                    .bNativeChord = true,
                    .Execute =
                        [this]
                    {
                        // Se envía al control con el foco como si se hubiera pulsado Mayús+F10:
                        // si no tiene menú propio, el mensaje sube hasta el panel.
                        HWND Focus = GetFocus();
                        HWND Target = (Focus != nullptr && IsChild(Hwnd, Focus)) ? Focus : Hwnd;
                        PostMessageW(Target, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(Target), MAKELPARAM(0xFFFF, 0xFFFF));
                    }});
        Commands.AddMenuSeparator("Ver");
        Add("Ver", {.Id = "Ver.PausarAnimacion",
                    .Label = FARO_TEXT("Editor", "MenuPausarAnimacion", "&Pausar animación del viewport"),
                    .Description = FARO_TEXT("Editor", "DescPausarAnimacion",
                                             "Detiene o reanuda el giro de la escena de demostración del viewport."),
                    .DefaultChord = Chord('A', Ctrl | Shift),
                    .Execute =
                        [this]
                    {
                        Context.bViewportAnimationPaused = !Context.bViewportAnimationPaused;
                        Context.Announce({.Text = Context.bViewportAnimationPaused
                                                      ? FARO_TEXT("Editor", "AnimacionViewportEnPausa", "Animación del viewport en pausa.")
                                                            .ToString()
                                                      : FARO_TEXT("Editor", "AnimacionViewportReanudada", "Animación del viewport reanudada.")
                                                            .ToString(),
                                          .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                          .ActivityId = "Faro.AnimacionViewport"});
                    },
                    .IsChecked = [this] { return Context.bViewportAnimationPaused; }});
        Add("Ver", {.Id = "Ver.Restablecer",
                    .Label = FARO_TEXT("Editor", "MenuRestablecer", "&Restablecer distribución"),
                    .Description = FARO_TEXT("Editor", "TbRestablecerAyuda", "Vuelve a colocar los paneles como al instalar el editor."),
                    .Execute = [this] { ResetLayout(); }});

        // --- Actores, Construir, Herramientas, Ayuda -------------------------------------
        AddMenu(Root, "Actores", FARO_TEXT("Editor", "MenuActores", "Ac&tores"));
        Add("Actores", {.Id = "Actores.AnadirVacio",
                        .Label = FARO_TEXT("Editor", "MenuAnadirActor", "&Añadir actor vacío"),
                        .Description = FARO_TEXT("Editor", "DescAnadirActor", "Añade al nivel un actor sin componentes."),
                        .Execute = NotYet("Actores.AnadirVacio")});

        AddMenu(Root, "Construir", FARO_TEXT("Editor", "MenuConstruir", "&Construir"));
        Add("Construir", {.Id = "Construir.Todo",
                          .Label = FARO_TEXT("Editor", "MenuConstruirTodo", "&Construir todo"),
                          .Description = FARO_TEXT("Editor", "TbConstruirAyuda", "Construye iluminación, navegación y scripts."),
                          .Execute = NotYet("Construir.Todo")});
        Add("Construir", {.Id = "Construir.Reproducir",
                          .Label = FARO_TEXT("Editor", "MenuReproducir", "&Reproducir en el editor"),
                          .Description = FARO_TEXT("Editor", "TbReproducirAyuda", "Prueba el nivel dentro del editor."),
                          .Execute = NotYet("Construir.Reproducir")});

        AddMenu(Root, "Herramientas", FARO_TEXT("Editor", "MenuHerramientas", "&Herramientas"));
        Add("Herramientas", {.Id = "Herramientas.Paleta",
                             .Label = FARO_TEXT("Editor", "MenuPaleta", "&Paleta de comandos..."),
                             .Description = FARO_TEXT("Editor", "DescPaleta", "Busca cualquier orden del editor por su nombre y la ejecuta."),
                             .DefaultChord = Chord('P', Ctrl | Shift),
                             .Execute = [this] { OpenCommandPalette(); }});

        AddMenu(Root, "Ayuda", FARO_TEXT("Editor", "MenuAyuda", "A&yuda"));
        Add("Ayuda", {.Id = "Ayuda.Contextual",
                      .Label = FARO_TEXT("Editor", "MenuAyudaContextual", "Ayuda del &elemento con el foco"),
                      .Description = FARO_TEXT("Editor", "DescAyudaContextual",
                                               "Explica el control o panel con el foco y los atajos que sirven ahí."),
                      .DefaultChord = Chord(VK_F1),
                      .Execute = [this] { ShowContextHelp(); }});
        Add("Ayuda", {.Id = "Ayuda.Atajos",
                      .Label = FARO_TEXT("Editor", "MenuAtajos", "&Atajos de teclado"),
                      .Description = FARO_TEXT("Editor", "DescAtajos", "Muestra todos los atajos de teclado y los avisos del archivo de atajos."),
                      .DefaultChord = Chord(VK_F1, Ctrl),
                      .Execute = [this] { ShowShortcutsHelp(); }});
        Add("Ayuda", {.Id = "Ayuda.Historial",
                      .Label = FARO_TEXT("Editor", "MenuHistorial", "&Historial de anuncios"),
                      .Description = FARO_TEXT("Editor", "DescHistorial",
                                               "Muestra los últimos anuncios del editor, también los que la verbosidad calló."),
                      .DefaultChord = Chord('H', Ctrl | Shift),
                      .Execute = [this] { ShowAnnouncementHistory(); }});
        Commands.AddMenuSeparator("Ayuda");
        Add("Ayuda", {.Id = "Ayuda.AcercaDe",
                      .Label = FARO_TEXT("Editor", "MenuAcercaDe", "A&cerca de Faro Editor"),
                      .Description = FARO_TEXT("Editor", "DescAcercaDe", "Muestra la versión y el propósito del editor."),
                      .Execute =
                          [this]
                      {
                          const FString Text = FARO_TEXT("Editor", "TextoAcercaDe", "Faro Editor: editor accesible del motor Faro.").ToString();
                          const FString Title = FARO_TEXT("Editor", "MenuAcercaDeTitulo", "Acerca de Faro Editor").ToString();
                          MessageBoxW(Hwnd, Text.ToWide().c_str(), Title.ToWide().c_str(), MB_OK | MB_ICONINFORMATION);
                      }});

        // --- Menú contextual de los paneles (clic derecho, Mayús+F10, tecla Aplicación) ----
        // Reutiliza las mismas órdenes: no hay nada en él que no esté también en la barra.
        Commands.AddMenu("Panel", FText());
        Commands.AddSubmenu("Panel", "Ver.Mover");
        Commands.AddMenuCommand("Panel", "Ver.OcultarActivo");
        Commands.AddMenuSeparator("Panel");
        Commands.AddSubmenu("Panel", "Ver.Tamano");
        Commands.AddMenuSeparator("Panel");
        Commands.AddMenuCommand("Panel", "Herramientas.Paleta");
    }

    void FEditorMainWindow::LoadShortcuts()
    {
        ShortcutProblems.clear();
        FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        if (!FileSystem.Exists(ShortcutsPath))
        {
            // Primera vez: se escribe la lista completa para que se pueda editar a mano.
            const FString Json = FJsonSerializer::ToString(Commands.MakeSettings());
            if (!FileSystem.WriteTextFile(ShortcutsPath, Json.View()))
            {
                FARO_LOG(LogEditor, Warning, "No se pudo crear el archivo de atajos {}.", ShortcutsPath);
            }
            return;
        }
        FString Text;
        FShortcutSettings Settings;
        FString Error;
        if (!FileSystem.ReadTextFile(ShortcutsPath, Text) || !FJsonSerializer::FromString(Text.View(), Settings, &Error))
        {
            ShortcutProblems.push_back(FormatText(
                FARO_TEXT("Editor", "AtajosIlegibles", "No se pudo leer el archivo de atajos ({}); se usan los predeterminados."), Error));
        }
        else
        {
            // Migración de la versión 1 (etapa 03B): el archivo guarda la lista completa, así que
            // "Ayuda.Atajos = F1" parecería un cambio del usuario y le quitaría F1 a la nueva ayuda
            // contextual. Se descarta esa entrada y se reescribe el archivo con el formato nuevo.
            const bool bMigrate = Settings.Version < FShortcutSettings().Version;
            if (bMigrate)
            {
                std::erase_if(Settings.Bindings, [](const FShortcutBinding& Binding)
                              { return Binding.Command == FString("Ayuda.Atajos") && Binding.Chord == FString("F1"); });
            }
            const FShortcutReport Report = Commands.ApplySettings(Settings);
            // Si el archivo traía conflictos o entradas inválidas no se reescribe: se perderían
            // los cambios del usuario y el aviso solo se vería una vez. Se migra en memoria en
            // cada arranque hasta que el usuario corrija el archivo.
            if (bMigrate && Report.Problems.empty())
            {
                const FString Json = FJsonSerializer::ToString(Commands.MakeSettings());
                if (FileSystem.WriteTextFile(ShortcutsPath, Json.View()))
                {
                    FARO_LOG(LogEditor, Log, "Archivo de atajos actualizado a la versión {}.", FShortcutSettings().Version);
                }
            }
            ShortcutProblems = Report.Problems;
            FARO_LOG(LogEditor, Log, "Atajos cargados de {}: {} cambiados, {} conflictos.", ShortcutsPath, Report.Applied,
                     Report.Conflicts.size());
        }
        for (const FString& Problem : ShortcutProblems)
        {
            FARO_LOG(LogEditor, Warning, "{}", Problem);
        }
    }

    HMENU FEditorMainWindow::BuildMenu(FName Menu, bool bPopup) const
    {
        HMENU Handle = bPopup ? CreatePopupMenu() : CreateMenu();
        const FMenuDefinition* Definition = Commands.FindMenu(Menu);
        if (Definition == nullptr)
        {
            return Handle;
        }
        for (const FMenuItem& Item : Definition->Items)
        {
            switch (Item.Kind)
            {
            case FMenuItem::EKind::Separator:
                AppendMenuW(Handle, MF_SEPARATOR, 0, nullptr);
                break;
            case FMenuItem::EKind::Submenu:
            {
                const FMenuDefinition* Child = Commands.FindMenu(Item.Submenu);
                const std::wstring Label = Child != nullptr ? Child->Label.ToString().ToWide() : std::wstring();
                AppendMenuW(Handle, MF_POPUP, reinterpret_cast<UINT_PTR>(BuildMenu(Item.Submenu, true)), Label.c_str());
                break;
            }
            case FMenuItem::EKind::Command:
            {
                // El atajo tras un tabulador: Windows lo alinea a la derecha y los lectores lo
                // leen como atajo del elemento. Es el atajo vigente, no uno escrito a mano.
                const FCommand& Command = Commands.Get(Item.Command);
                std::string Label(Command.Label.ToString().View());
                if (Command.Chord.IsValid())
                {
                    Label += '\t';
                    Label += Command.Chord.ToDisplayString().View();
                }
                AppendMenuW(Handle, MF_STRING, static_cast<UINT_PTR>(CommandIdBase + Item.Command), FString(Label).ToWide().c_str());
                break;
            }
            }
        }
        return Handle;
    }

    void FEditorMainWindow::OnInitMenuPopup(HMENU Menu)
    {
        // Estado al abrir cada menú: desactivado si la orden no se puede ejecutar ahora (los
        // lectores dicen "no disponible") y marcado si es una opción activa.
        const int Count = GetMenuItemCount(Menu);
        for (int Position = 0; Position < Count; ++Position)
        {
            const UINT Id = GetMenuItemID(Menu, Position);
            const int32 Index = static_cast<int32>(Id) - CommandIdBase;
            if (Id == static_cast<UINT>(-1) || Index < 0 || Index >= Commands.Num())
            {
                continue;
            }
            EnableMenuItem(Menu, static_cast<UINT>(Position), MF_BYPOSITION | (Commands.IsEnabled(Index) ? MF_ENABLED : MF_GRAYED));
            CheckMenuItem(Menu, static_cast<UINT>(Position), MF_BYPOSITION | (Commands.IsChecked(Index) ? MF_CHECKED : MF_UNCHECKED));
        }
    }

    void FEditorMainWindow::ShowPopupMenu(FName Menu, POINT Screen)
    {
        HMENU Handle = BuildMenu(Menu, true);
        const int Chosen = TrackPopupMenu(Handle, TPM_RETURNCMD | TPM_RIGHTBUTTON, Screen.x, Screen.y, 0, Hwnd, nullptr);
        DestroyMenu(Handle); // destruye también los submenús
        if (Chosen != 0)
        {
            OnCommand(Chosen);
        }
    }

    void FEditorMainWindow::ExecuteCommand(int32 Index)
    {
        if (!Commands.Execute(Index))
        {
            // Lo pidió el usuario: se dice siempre (esencial), con la señal de aviso.
            Notify({.Text = FormatText(FARO_TEXT("Editor", "OrdenNoHabilitada", "«{}» no está disponible ahora."), Commands.GetDisplayPath(Index)),
                    .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                    .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                    .Cue = AccessibilityKit::EAnnounceCue::Warning,
                    .ActivityId = "Faro.Editor.Estado"});
        }
        UpdateToolbarState();
    }

    void FEditorMainWindow::OpenCommandPalette()
    {
        HWND Previous = GetFocus();
        const int32 Chosen = RunCommandPalette(Hwnd, Commands, Font, Context.DpiScale);
        // El foco vuelve a donde estaba antes de ejecutar: la orden actúa sobre ese panel.
        if (Previous != nullptr && IsWindow(Previous) && IsWindowVisible(Previous))
        {
            SetFocus(Previous);
        }
        if (Chosen != INDEX_NONE)
        {
            ExecuteCommand(Chosen);
        }
    }

    void FEditorMainWindow::GoToPanel(EEditorPanelId Panel)
    {
        const FPanelPlacement* Placement = Layout.Find(Panel);
        if (Placement == nullptr || !Placement->bVisible)
        {
            SetPanelVisible(Panel, true); // lo muestra, lo enfoca y lo anuncia
            return;
        }
        FocusPanel(Panel);
    }

    void FEditorMainWindow::HideActivePanel()
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        if (GetActivePanel(Active))
        {
            SetPanelVisible(Active, false);
        }
    }

    void FEditorMainWindow::ShowShortcutsHelp()
    {
        // Generada desde el registro: siempre coincide con los atajos vigentes (también los
        // cambiados en el archivo) y con las órdenes que existen.
        std::string Text(FARO_TEXT("Editor", "AtajosNavegacion",
                                   "Tab / Mayús+Tab: control siguiente / anterior.\n"
                                   "Sobre un separador: flechas, Re Pág, Av Pág, Inicio y Fin para moverlo.\n"
                                   "Alt o F10: barra de menús.\n"
                                   "Los atajos se cambian en Saved\\Config\\EditorShortcuts.json, junto al editor.")
                             .ToString()
                             .View());
        Text += "\n\n";
        Text += Commands.DescribeShortcuts(EShortcutListFormat::PlainText).View();
        if (!ShortcutProblems.empty())
        {
            Text += "\n";
            Text += FARO_TEXT("Editor", "AtajosAvisos", "Avisos del archivo de atajos:").ToString().View();
            Text += "\n";
            for (const FString& Problem : ShortcutProblems)
            {
                Text += Problem.View();
                Text += "\n";
            }
        }
        const FString Title = FARO_TEXT("Editor", "TituloAtajos", "Atajos de teclado").ToString();
        ShowTextViewer(Hwnd, Title, FString(std::move(Text)), Font, Context.DpiScale);
    }

    FString FEditorMainWindow::DescribeFocusedElement() const
    {
        // Del control concreto al panel: primero lo más específico.
        HWND Focus = GetFocus();
        std::string Text;
        auto AddParagraph = [&Text](std::string_view Paragraph)
        {
            if (!Paragraph.empty())
            {
                Text += Paragraph;
                Text += "\n\n";
            }
        };
        auto ChordOf = [this](std::string_view Id)
        {
            const int32 Index = Commands.FindIndex(FName(Id));
            return (Index != INDEX_NONE && Commands.Get(Index).Chord.IsValid()) ? Commands.Get(Index).Chord.ToDisplayString()
                                                                               : FARO_TEXT("Editor", "SinAtajo", "sin atajo").ToString();
        };

        if (Focus != nullptr && Focus == Toolbar)
        {
            // Barra de herramientas: la ayuda es la de la orden del botón activo.
            const LRESULT Hot = SendMessageW(Toolbar, TB_GETHOTITEM, 0, 0);
            TBBUTTON Button = {};
            if (Hot >= 0 && SendMessageW(Toolbar, TB_GETBUTTON, static_cast<WPARAM>(Hot), reinterpret_cast<LPARAM>(&Button)))
            {
                const int32 Index = Button.idCommand - CommandIdBase;
                if (Index >= 0 && Index < Commands.Num())
                {
                    AddParagraph(FormatText(FARO_TEXT("Editor", "AyudaBotonBarra", "Botón {}: {}"), Commands.GetPlainName(Index),
                                            Commands.GetTooltip(Index))
                                     .View());
                }
            }
            AddParagraph(FARO_TEXT("Editor", "AyudaBarra",
                                   "Barra de herramientas: flechas izquierda y derecha para elegir botón; Intro o Espacio lo pulsa.")
                             .ToString()
                             .View());
        }
        for (int Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            if (Focus != nullptr && Focus == ZoneTabs[Zone])
            {
                AddParagraph(FormatText(FARO_TEXT("Editor", "AyudaPestanas",
                                                  "Pestañas de la zona {}: flechas izquierda y derecha cambian de panel; "
                                                  "Tab entra en el panel. {} y {} cambian de pestaña desde cualquier sitio."),
                                        GetZoneDisplayName(static_cast<EDockZone>(Zone)), ChordOf("Ver.PestanaSiguiente"),
                                        ChordOf("Ver.PestanaAnterior"))
                                 .View());
            }
        }

        // Ayuda del control (o del primer antecesor que la tenga, sin salir del panel).
        for (HWND Window = Focus; Window != nullptr && Window != Hwnd; Window = GetParent(Window))
        {
            const FString Help = AccessibilityKit::GetContextHelp(Window);
            if (!Help.IsEmpty())
            {
                AddParagraph(Help.View());
                break;
            }
        }

        // Panel que lo contiene: nombre y para qué sirve.
        for (const auto& Panel : Panels)
        {
            if (Panel && Focus != nullptr && Panel->Contains(Focus))
            {
                AddParagraph(FormatText(FARO_TEXT("Editor", "AyudaPanel", "Panel {}: {}"), Panel->GetDisplayName(),
                                        Panel->GetHelpDescription())
                                 .View());
            }
        }

        // Atajos que sirven en cualquier panel, con su tecla vigente (pudo cambiarse en el archivo).
        AddParagraph(FormatText(FARO_TEXT("Editor", "AyudaNavegacionGeneral",
                                          "En cualquier panel: {} panel siguiente; {} menú contextual; {} volver al viewport; "
                                          "{} paleta de comandos; {} todos los atajos; {} historial de anuncios; {} preferencias."),
                                ChordOf("Ver.PanelSiguiente"), ChordOf("Ver.MenuContextual"), ChordOf("Ver.VolverViewport"),
                                ChordOf("Herramientas.Paleta"), ChordOf("Ayuda.Atajos"), ChordOf("Ayuda.Historial"),
                                ChordOf("Editar.Preferencias"))
                         .View());
        while (!Text.empty() && Text.back() == '\n')
        {
            Text.pop_back();
        }
        return FString(std::move(Text));
    }

    void FEditorMainWindow::ShowContextHelp()
    {
        const FString Title = FARO_TEXT("Editor", "TituloAyudaContextual", "Ayuda del elemento con el foco").ToString();
        ShowTextViewer(Hwnd, Title, DescribeFocusedElement(), Font, Context.DpiScale);
    }

    void FEditorMainWindow::ShowAnnouncementHistory()
    {
        // Del más reciente al más antiguo: lo que se acaba de perder es lo primero que se lee.
        const TArray<AccessibilityKit::FAnnouncementRecord> History = AccessibilityKit::FAnnouncer::Get().GetHistory();
        std::string Text;
        if (History.empty())
        {
            Text = FARO_TEXT("Editor", "HistorialVacio", "Todavía no hay anuncios.").ToString().View();
        }
        else
        {
            Text = FormatText(FARO_TEXT("Editor", "HistorialCabecera",
                                        "{} anuncios, del más reciente al más antiguo. Los marcados «no dicho» los calló la verbosidad."),
                              History.size())
                       .View();
            Text += "\n\n";
            const FString NotSpoken = FARO_TEXT("Editor", "HistorialNoDicho", "(no dicho)").ToString();
            const FString CueNames[] = {
                FString(),
                FARO_TEXT("Editor", "SenalInfo", "Información").ToString(),
                FARO_TEXT("Editor", "SenalExito", "Hecho").ToString(),
                FARO_TEXT("Editor", "SenalAviso", "Aviso").ToString(),
                FARO_TEXT("Editor", "SenalError", "Error").ToString(),
            };
            for (auto Record = History.rbegin(); Record != History.rend(); ++Record)
            {
                // "14:02:31. Error: 3 errores nuevos en el Output Log. (no dicho)"
                Text += std::format("{:02}:{:02}:{:02}. ", Record->Hour, Record->Minute, Record->Second);
                const FString& Cue = CueNames[static_cast<size_t>(Record->Cue)];
                if (!Cue.IsEmpty())
                {
                    Text += Cue.View();
                    Text += ": ";
                }
                Text += Record->Text.View();
                if (!Record->bSpoken)
                {
                    Text += " ";
                    Text += NotSpoken.View();
                }
                Text += "\n";
            }
        }
        const FString Title = FARO_TEXT("Editor", "TituloHistorial", "Historial de anuncios").ToString();
        ShowTextViewer(Hwnd, Title, FString(std::move(Text)), Font, Context.DpiScale);
    }

    FString FEditorMainWindow::ExportShortcutsMarkdown()
    {
        // Sin ventana: solo hace falta el registro (las acciones no se ejecutan).
        if (Commands.Num() == 0)
        {
            RegisterCommands();
        }
        return Commands.DescribeShortcuts(EShortcutListFormat::Markdown);
    }

    void FEditorMainWindow::OpenPreferences()
    {
        HWND Previous = GetFocus();
        FPreferencesDialogCallbacks Callbacks;
        Callbacks.Apply = [this](const FEditorPreferences& Chosen)
        {
            Preferences = Chosen;
            ApplyPreferences();
        };
        Callbacks.GetFont = [this] { return Font; };
        Callbacks.GetDpiScale = [this] { return Context.DpiScale; };
        FEditorPreferences Edited = Preferences;
        if (RunPreferencesDialog(Hwnd, Edited, Callbacks))
        {
            Preferences = Edited;
            SavePreferences();
            Notify({.Text = FARO_TEXT("Editor", "PrefGuardadas", "Preferencias guardadas.").ToString(),
                    .Cue = AccessibilityKit::EAnnounceCue::Success});
        }
        if (Previous != nullptr && IsWindow(Previous) && IsWindowVisible(Previous))
        {
            SetFocus(Previous);
        }
    }
}
