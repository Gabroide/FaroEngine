// EditorCommandSetup.cpp — comandos de la ventana principal del editor (etapa 03B).
//
// Aquí se registra cada orden del editor una sola vez, con su texto de menú, descripción,
// atajo y acción, y se definen los menús a partir de esas órdenes. Todo lo demás (barra de
// menús, menú contextual de los paneles, barra de herramientas, atajos, paleta y ayuda de
// atajos) se genera desde este registro.
#include "EditorMainWindow.h"

#include <windows.h>

#include <commctrl.h>

#include <algorithm>
#include <format>
#include <string>

#include "AccessibleControls.h"
#include "Accessibility/ProjectValidator.h"
#include "Commands/CommandPalette.h"
#include "Dialogs/SettingsDialog.h"
#include "Dialogs/TextViewerDialog.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Object/GarbageCollector.h"
#include "PlatformTime.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/Serialization.h"
#include "Settings/EditorSettings.h"
#include "SystemSettings.h"
#include "Transactions/TransactionHistory.h"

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
        constexpr const char* PanelContextNames[EditorPanelCount] = {"Viewport", "Outliner", "Details", "ContentBrowser", "OutputLog", "History", "Graph", "Widget", "Animation", "Effects", "Sequencer", "Performance"};
        constexpr const char* ZoneIdNames[DockZoneCount] = {"Izquierda", "Centro", "Derecha", "Abajo", "AbajoDerecha"};
    }

    FName FEditorMainWindow::GetActiveContext() const
    {
        if (IsPlayFocused())
        {
            return FName("Juego");
        }
        EEditorPanelId Active = EEditorPanelId::Viewport;
        if (GetActivePanel(Active))
        {
            return FName(PanelContextNames[static_cast<int>(Active)]);
        }
        return FName("Global");
    }

    void FEditorMainWindow::StepHistory(int32 Delta)
    {
        // Lo escrito en un campo y sin aplicar (los botones de la barra no quitan el foco) se aplica
        // antes: así deshacer lo deshace, en vez de dejarlo a medias.
        if (Context.CommitPendingEdits)
        {
            Context.CommitPendingEdits();
        }
        if (Context.History != nullptr && Context.GoToHistory)
        {
            Context.GoToHistory(Context.History->GetPosition() + Delta);
        }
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
                        .Description = FARO_TEXT("Editor", "TbGuardarAyuda", "Guarda el grafo, la interfaz, la máquina de estados, el efecto o la cinemática si estás en su panel; si no, el nivel actual."),
                        .DefaultChord = Chord('S', Ctrl),
                        .Execute =
                            [this]
                        {
                            if (IsGraphActive())
                            {
                                Context.GraphAction(EGraphAction::Save);
                                return;
                            }
                            if (IsWidgetActive())
                            {
                                Context.DesignAction(EDesignAction::Save);
                                return;
                            }
                            if (IsAnimationActive())
                            {
                                Context.AnimAction(EAnimAction::Save);
                                return;
                            }
                            if (IsEffectActive())
                            {
                                Context.EffectAction(EEffectAction::Save);
                                return;
                            }
                            if (IsSequencerActive())
                            {
                                Context.SequenceAction(ESequenceAction::Save);
                                return;
                            }
                            if (Context.SaveLevel)
                            {
                                Context.SaveLevel();
                                return;
                            }
                            ReportNotAvailable(Commands.GetPlainName(Commands.FindIndex("Archivo.Guardar")));
                        }});
        Commands.AddMenuSeparator("Archivo");
        Add("Archivo", {.Id = "Archivo.NuevoProyecto",
                        .Label = FARO_TEXT("Editor", "MenuNuevoProyecto", "Nue&vo proyecto..."),
                        .Description = FARO_TEXT("Editor", "DescNuevoProyecto", "Crea un juego a partir de una plantilla y lo abre. El editor se reinicia con él."),
                        .DefaultChord = Chord('N', Ctrl | Alt | Shift), // Ctrl+Alt+N es de NVDA en todo Windows: lo arranca o lo reinicia
                        .Execute = [this] { SwitchProject(true); }});
        Add("Archivo", {.Id = "Archivo.AbrirProyecto",
                        .Label = FARO_TEXT("Editor", "MenuAbrirProyecto", "Abrir &proyecto..."),
                        .Description = FARO_TEXT("Editor", "DescAbrirProyecto", "Abre otro proyecto, de los recientes o buscando su archivo. El editor se reinicia con él."),
                        .DefaultChord = Chord('O', Ctrl | Alt),
                        .Execute = [this] { SwitchProject(false); }});
        Commands.AddMenuSeparator("Archivo");
        Add("Archivo", {.Id = "Archivo.Importar",
                        .Label = FARO_TEXT("Editor", "MenuImportar", "&Importar..."),
                        .Description = FARO_TEXT("Editor", "DescImportar",
                                                 "Crea assets a partir de mallas glTF y OBJ, imágenes PNG, JPG, TGA y DDS, y sonidos WAV y OGG."),
                        .DefaultChord = Chord('O', Ctrl | Shift),
                        .Execute = [this] { ImportAssets(); }});
        const FText NoAssets = FARO_TEXT("Editor", "SinAssets", "Todavía no hay ningún asset importado.");
        Add("Archivo", {.Id = "Archivo.Reimportar",
                        .Label = FARO_TEXT("Editor", "MenuReimportar", "&Reimportar..."),
                        .Description = FARO_TEXT("Editor", "DescReimportar",
                                                 "Elige un asset y vuelve a leer su archivo de origen con las mismas opciones."),
                        .DefaultChord = Chord('U', Ctrl | Shift),
                        .Execute = [this] { ReimportAsset(); },
                        .CanExecute = [this] { return Assets.Num() > 0; },
                        .DisabledText = NoAssets});
        Add("Archivo", {.Id = "Archivo.ReimportarModificados",
                        .Label = FARO_TEXT("Editor", "MenuReimportarModificados", "Reimportar &modificados"),
                        .Description = FARO_TEXT("Editor", "DescReimportarModificados",
                                                 "Vuelve a importar todos los assets cuyo archivo de origen ha cambiado."),
                        .DefaultChord = Chord('J', Ctrl | Shift),
                        .Execute = [this] { ReimportModifiedAssets(); },
                        .CanExecute = [this] { return Assets.Num() > 0; },
                        .DisabledText = NoAssets});
        Add("Archivo", {.Id = "Archivo.ReimportarSolo",
                        .Label = FARO_TEXT("Editor", "MenuReimportarSolo", "Reimportar a&utomáticamente"),
                        .Description = FARO_TEXT("Editor", "DescReimportarSolo",
                                                 "Reimporta un asset en cuanto otro programa cambia su archivo de origen. Si está desactivado, solo avisa."),
                        .Execute =
                            [this]
                        {
                            Preferences.bAutoReimport = !Preferences.bAutoReimport;
                            SavePreferences();
                            SetStatus((Preferences.bAutoReimport
                                           ? FARO_TEXT("Editor", "ReimportarSoloSi", "Reimportación automática activada.")
                                           : FARO_TEXT("Editor", "ReimportarSoloNo", "Reimportación automática desactivada: solo se avisará."))
                                          .ToString(),
                                      true);
                        },
                        .IsChecked = [this] { return Preferences.bAutoReimport; }});
        Add("Archivo", {.Id = "Archivo.Cocinar",
                        .Label = FARO_TEXT("Editor", "MenuCocinar", "&Cocinar los assets..."),
                        .Description = FARO_TEXT("Editor", "DescCocinar",
                                                 "Prepara todos los assets para el juego terminado, en la carpeta que elijas. El Runtime los lee de ahí."),
                        .DefaultChord = Chord('E', Ctrl | Shift),
                        .Execute = [this] { CookAllAssets(); },
                        .CanExecute = [this] { return Assets.Num() > 0; },
                        .DisabledText = NoAssets});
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
                       // El grafo, la interfaz, la animación, el efecto y la cinemática tienen su propio historial: en su panel se deshace lo suyo, no lo del nivel.
                       .Execute =
                           [this]
                       {
                           IsGraphActive()    ? Context.GraphAction(EGraphAction::Undo)
                           : IsWidgetActive() ? Context.DesignAction(EDesignAction::Undo)
                           : IsAnimationActive() ? Context.AnimAction(EAnimAction::Undo)
                           : IsEffectActive() ? Context.EffectAction(EEffectAction::Undo)
                           : IsSequencerActive() ? Context.SequenceAction(ESequenceAction::Undo)
                                              : StepHistory(-1);
                       },
                       .CanExecute =
                           [this]
                       {
                           return IsGraphActive()    ? Context.CanGraphAction(EGraphAction::Undo)
                                  : IsWidgetActive() ? Context.CanDesignAction(EDesignAction::Undo)
                                  : IsAnimationActive() ? Context.CanAnimAction(EAnimAction::Undo)
                                  : IsEffectActive() ? Context.CanEffectAction(EEffectAction::Undo)
                                  : IsSequencerActive() ? Context.CanSequenceAction(ESequenceAction::Undo)
                                                     : Context.History != nullptr && Context.History->CanUndo();
                       },
                       .Subject =
                           [this]
                       {
                           return IsGraphActive()    ? Context.GetGraphStepLabel(false)
                                  : IsWidgetActive() ? Context.GetDesignStepLabel(false)
                                  : IsAnimationActive() ? Context.GetAnimStepLabel(false)
                                  : IsEffectActive() ? Context.GetEffectStepLabel(false)
                                  : IsSequencerActive() ? Context.GetSequenceStepLabel(false)
                                                  : Context.History != nullptr ? Context.History->GetUndoLabel() : FString();
                       },
                       .DisabledText = FARO_TEXT("Editor", "NadaQueDeshacer", "No hay nada que deshacer.")});
        Add("Editar", {.Id = "Editar.Rehacer",
                       .Label = FARO_TEXT("Editor", "MenuRehacer", "&Rehacer"),
                       .Description = FARO_TEXT("Editor", "TbRehacerAyuda", "Rehace el último cambio deshecho."),
                       .DefaultChord = Chord('Y', Ctrl),
                       .bTextInputPassThrough = true,
                       .Execute =
                           [this]
                       {
                           IsGraphActive()    ? Context.GraphAction(EGraphAction::Redo)
                           : IsWidgetActive() ? Context.DesignAction(EDesignAction::Redo)
                           : IsAnimationActive() ? Context.AnimAction(EAnimAction::Redo)
                           : IsEffectActive() ? Context.EffectAction(EEffectAction::Redo)
                           : IsSequencerActive() ? Context.SequenceAction(ESequenceAction::Redo)
                                              : StepHistory(1);
                       },
                       .CanExecute =
                           [this]
                       {
                           return IsGraphActive()    ? Context.CanGraphAction(EGraphAction::Redo)
                                  : IsWidgetActive() ? Context.CanDesignAction(EDesignAction::Redo)
                                  : IsAnimationActive() ? Context.CanAnimAction(EAnimAction::Redo)
                                  : IsEffectActive() ? Context.CanEffectAction(EEffectAction::Redo)
                                  : IsSequencerActive() ? Context.CanSequenceAction(ESequenceAction::Redo)
                                                     : Context.History != nullptr && Context.History->CanRedo();
                       },
                       .Subject =
                           [this]
                       {
                           return IsGraphActive()    ? Context.GetGraphStepLabel(true)
                                  : IsWidgetActive() ? Context.GetDesignStepLabel(true)
                                  : IsAnimationActive() ? Context.GetAnimStepLabel(true)
                                  : IsEffectActive() ? Context.GetEffectStepLabel(true)
                                  : IsSequencerActive() ? Context.GetSequenceStepLabel(true)
                                                  : Context.History != nullptr ? Context.History->GetRedoLabel() : FString();
                       },
                       .DisabledText = FARO_TEXT("Editor", "NadaQueRehacer", "No hay nada que rehacer.")});
        Add("Editar", {.Id = "Editar.IrAPuntoHistorial",
                       .Label = FARO_TEXT("Editor", "MenuPuntoHistorial", "Ir al punto elegido del &historial"),
                       .Description = FARO_TEXT("Editor", "DescPuntoHistorial",
                                                "Deshace o rehace de una vez hasta el cambio elegido en la lista del panel Historial."),
                       .DefaultChord = Chord(VK_RETURN),
                       .Context = FName("History"),
                       .bNativeChord = true, // la atiende la lista del panel
                       .Execute =
                           [this]
                       {
                           if (Context.GoToSelectedHistory)
                           {
                               Context.GoToSelectedHistory();
                           }
                       },
                       .CanExecute = [this] { return Context.CanGoToSelectedHistory && Context.CanGoToSelectedHistory(); },
                       .DisabledText = FARO_TEXT("Editor", "PuntoHistorialActual",
                                                 "Elige antes, en el panel Historial, un punto distinto del actual.")});
        Commands.AddMenuSeparator("Editar");

        // Edición del viewport (06A). Atajos en el contexto "Viewport", como en Unreal: W, E y R
        // eligen el gizmo, Supr elimina y Esc deselecciona (en los demás paneles Esc sigue
        // volviendo al viewport). Desde el menú, la paleta o el menú contextual funcionan
        // estén donde estén el foco o el ratón.
        const auto Edit = [this](EViewportEditAction Action) {
            return [this, Action] {
                if (Context.ViewportEdit)
                {
                    Context.ViewportEdit(Action);
                }
            };
        };
        const auto CanEdit = [this](EViewportEditAction Action) {
            return [this, Action] { return Context.CanViewportEdit && Context.CanViewportEdit(Action); };
        };
        const auto EditChecked = [this](EViewportEditAction Action) {
            return [this, Action] { return Context.IsViewportEditChecked && Context.IsViewportEditChecked(Action); };
        };
        const FName ViewportEditContext("Viewport");
        Add("Editar", {.Id = "Editar.SeleccionarTodo",
                       .Label = FARO_TEXT("Editor", "MenuSeleccionarTodo", "&Seleccionar todo"),
                       .Description = FARO_TEXT("Editor", "DescSeleccionarTodo", "Selecciona todos los actores del nivel."),
                       .DefaultChord = Chord('A', Ctrl),
                       .Context = ViewportEditContext,
                       .Execute = Edit(EViewportEditAction::SelectAll),
                       .CanExecute = CanEdit(EViewportEditAction::SelectAll)});
        Add("Editar", {.Id = "Editar.Deseleccionar",
                       .Label = FARO_TEXT("Editor", "MenuDeseleccionar", "&Quitar la selección"),
                       .Description = FARO_TEXT("Editor", "DescDeseleccionar", "Deja el nivel sin ningún actor seleccionado."),
                       .DefaultChord = Chord(VK_ESCAPE),
                       .Context = ViewportEditContext,
                       .Execute = Edit(EViewportEditAction::SelectNone),
                       .CanExecute = CanEdit(EViewportEditAction::SelectNone)});
        Add("Editar", {.Id = "Editar.SeleccionMultiple",
                       .Label = FARO_TEXT("Editor", "MenuSeleccionMultiple", "Selección &múltiple con clics"),
                       .Description = FARO_TEXT("Editor", "DescSeleccionMultiple",
                                                "Mientras está activa, cada clic en el viewport o en el World Outliner añade o quita un actor, sin Ctrl y "
                                                "sin arrastrar."),
                       .DefaultChord = Chord('S', Ctrl | Shift),
                       .Execute = Edit(EViewportEditAction::ToggleMultiSelect),
                       .CanExecute = CanEdit(EViewportEditAction::ToggleMultiSelect),
                       .IsChecked = EditChecked(EViewportEditAction::ToggleMultiSelect)});
        Add("Editar", {.Id = "Editar.ActorSiguiente",
                       .Label = FARO_TEXT("Editor", "MenuActorSiguiente", "Seleccionar actor si&guiente"),
                       .Description = FARO_TEXT("Editor", "DescActorSiguiente",
                                                "Selecciona solo el siguiente actor del nivel (después del último vuelve al primero)."),
                       .DefaultChord = Chord('N'),
                       .Context = ViewportEditContext,
                       .bAllowRepeat = true,
                       .Execute = Edit(EViewportEditAction::SelectNext),
                       .CanExecute = CanEdit(EViewportEditAction::SelectNext)});
        Add("Editar", {.Id = "Editar.ActorAnterior",
                       .Label = FARO_TEXT("Editor", "MenuActorAnterior", "Seleccionar actor a&nterior"),
                       .Description = FARO_TEXT("Editor", "DescActorAnterior", "Selecciona solo el actor anterior del nivel."),
                       .DefaultChord = Chord('N', Shift),
                       .Context = ViewportEditContext,
                       .bAllowRepeat = true,
                       .Execute = Edit(EViewportEditAction::SelectPrevious),
                       .CanExecute = CanEdit(EViewportEditAction::SelectPrevious)});
        Add("Editar", {.Id = "Editar.Eliminar",
                       .Label = FARO_TEXT("Editor", "MenuEliminar", "&Eliminar"),
                       .Description = FARO_TEXT("Editor", "DescEliminar", "Elimina del nivel los actores seleccionados."),
                       .DefaultChord = Chord(VK_DELETE),
                       .Context = ViewportEditContext,
                       .Execute = Edit(EViewportEditAction::DeleteSelection),
                       .CanExecute = CanEdit(EViewportEditAction::DeleteSelection)});
        AddMenu("Editar", "Editar.Transformar", FARO_TEXT("Editor", "MenuTransformar", "&Transformar"));
        Add("Editar.Transformar", {.Id = "Gizmo.Mover",
                                   .Label = FARO_TEXT("Editor", "MenuGizmoMover", "&Mover"),
                                   .Description = FARO_TEXT("Editor", "DescGizmoMover",
                                                            "Gizmo de mover: flechas para arrastrar la selección por un eje y un cuadrado central para moverla en el plano de la pantalla."),
                                   .DefaultChord = Chord('W'),
                                   .Context = ViewportEditContext,
                                   .Execute = Edit(EViewportEditAction::ModeTranslate),
                                   .CanExecute = CanEdit(EViewportEditAction::ModeTranslate),
                                   .IsChecked = EditChecked(EViewportEditAction::ModeTranslate)});
        Add("Editar.Transformar", {.Id = "Gizmo.Rotar",
                                   .Label = FARO_TEXT("Editor", "MenuGizmoRotar", "&Rotar"),
                                   .Description = FARO_TEXT("Editor", "DescGizmoRotar",
                                                            "Gizmo de rotar: un anillo por eje; arrastrarlo gira la selección alrededor de ese eje."),
                                   .DefaultChord = Chord('E'),
                                   .Context = ViewportEditContext,
                                   .Execute = Edit(EViewportEditAction::ModeRotate),
                                   .CanExecute = CanEdit(EViewportEditAction::ModeRotate),
                                   .IsChecked = EditChecked(EViewportEditAction::ModeRotate)});
        Add("Editar.Transformar", {.Id = "Gizmo.Escalar",
                                   .Label = FARO_TEXT("Editor", "MenuGizmoEscalar", "&Escalar"),
                                   .Description = FARO_TEXT("Editor", "DescGizmoEscalar",
                                                            "Gizmo de escalar: un cubo por eje para estirar en ese eje y un cubo central para escalar en los tres."),
                                   .DefaultChord = Chord('R'),
                                   .Context = ViewportEditContext,
                                   .Execute = Edit(EViewportEditAction::ModeScale),
                                   .CanExecute = CanEdit(EViewportEditAction::ModeScale),
                                   .IsChecked = EditChecked(EViewportEditAction::ModeScale)});
        Commands.AddMenuSeparator("Editar.Transformar");
        Add("Editar.Transformar", {.Id = "Gizmo.EspacioLocal",
                                   .Label = FARO_TEXT("Editor", "MenuEspacioLocal", "Ejes &locales del actor"),
                                   .Description = FARO_TEXT("Editor", "DescEspacioLocal",
                                                            "Alterna entre ejes del mundo y ejes del propio actor para mover y rotar (escalar usa siempre los del actor)."),
                                   .DefaultChord = Chord('L'),
                                   .Context = ViewportEditContext,
                                   .Execute = Edit(EViewportEditAction::ToggleLocalSpace),
                                   .CanExecute = CanEdit(EViewportEditAction::ToggleLocalSpace),
                                   .IsChecked = EditChecked(EViewportEditAction::ToggleLocalSpace)});
        Add("Editar.Transformar", {.Id = "Gizmo.Rejilla",
                                   .Label = FARO_TEXT("Editor", "MenuAjusteRejilla", "Ajuste a re&jilla"),
                                   .Description = FARO_TEXT("Editor", "DescAjusteRejilla",
                                                            "Alterna el ajuste: mover de 10 en 10 centímetros, rotar de 15 en 15 grados y escalar de 0,25 en 0,25."),
                                   .DefaultChord = Chord('G'),
                                   .Context = ViewportEditContext,
                                   .Execute = Edit(EViewportEditAction::ToggleSnap),
                                   .CanExecute = CanEdit(EViewportEditAction::ToggleSnap),
                                   .IsChecked = EditChecked(EViewportEditAction::ToggleSnap)});
        // Edición solo con teclado (06B). Tab/Mayús+Tab recorren los actores en el orden de las
        // preferencias y dejan salir el foco tras el último (están siempre habilitadas para que
        // Tab nunca quede atrapado en la vista). Ctrl+T abre la transformación exacta.
        Commands.AddMenuSeparator("Editar.Transformar");
        Add("Editar.Transformar", {.Id = "Editar.TransformacionExacta",
                                   .Label = FARO_TEXT("Editor", "MenuTransformacionExacta", "Transformación e&xacta..."),
                                   .Description = FARO_TEXT("Editor", "DescTransformacionExacta",
                                                            "Escribe la posición en centímetros, la rotación en grados y la escala del actor principal."),
                                   .DefaultChord = Chord('T', Ctrl),
                                   .Context = ViewportEditContext,
                                   .Execute = Edit(EViewportEditAction::ExactTransform),
                                   .CanExecute = CanEdit(EViewportEditAction::ExactTransform)});
        AddMenu("Editar.Transformar", "Editar.Transformar.Paso", FARO_TEXT("Editor", "MenuPasoTeclado", "Paso con el &teclado"));
        {
            struct FNudgeCommand
            {
                const char* Id;
                FText Label;
                FText Description;
                FKeyChord Chord;
                EViewportEditAction Action;
            };
            const FNudgeCommand NudgeCommands[] = {
                {"Paso.XMas", FARO_TEXT("Editor", "MenuPasoXMas", "Paso en X positivo (delante)"),
                 FARO_TEXT("Editor", "DescPasoXMas", "Mueve, gira o escala la selección un paso en el eje X, según el gizmo activo. Sin selección, orbita la cámara."),
                 Chord(VK_UP), EViewportEditAction::NudgeXPositive},
                {"Paso.XMenos", FARO_TEXT("Editor", "MenuPasoXMenos", "Paso en X negativo (detrás)"),
                 FARO_TEXT("Editor", "DescPasoXMenos", "Un paso en el eje X en sentido negativo."), Chord(VK_DOWN), EViewportEditAction::NudgeXNegative},
                {"Paso.YMas", FARO_TEXT("Editor", "MenuPasoYMas", "Paso en Y positivo (derecha)"),
                 FARO_TEXT("Editor", "DescPasoYMas", "Un paso en el eje Y en sentido positivo."), Chord(VK_RIGHT), EViewportEditAction::NudgeYPositive},
                {"Paso.YMenos", FARO_TEXT("Editor", "MenuPasoYMenos", "Paso en Y negativo (izquierda)"),
                 FARO_TEXT("Editor", "DescPasoYMenos", "Un paso en el eje Y en sentido negativo."), Chord(VK_LEFT), EViewportEditAction::NudgeYNegative},
                {"Paso.ZMas", FARO_TEXT("Editor", "MenuPasoZMas", "Paso en Z positivo (arriba)"),
                 FARO_TEXT("Editor", "DescPasoZMas", "Un paso en el eje Z hacia arriba. Sin selección, acerca la cámara."), Chord(VK_PRIOR),
                 EViewportEditAction::NudgeZPositive},
                {"Paso.ZMenos", FARO_TEXT("Editor", "MenuPasoZMenos", "Paso en Z negativo (abajo)"),
                 FARO_TEXT("Editor", "DescPasoZMenos", "Un paso en el eje Z hacia abajo. Sin selección, aleja la cámara."), Chord(VK_NEXT),
                 EViewportEditAction::NudgeZNegative},
                {"Paso.XMasFino", FARO_TEXT("Editor", "MenuPasoXMasFino", "Paso fino en X positivo"),
                 FARO_TEXT("Editor", "DescPasoFino", "Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara."),
                 Chord(VK_UP, Ctrl), EViewportEditAction::NudgeXPositiveFine},
                {"Paso.XMenosFino", FARO_TEXT("Editor", "MenuPasoXMenosFino", "Paso fino en X negativo"),
                 FARO_TEXT("Editor", "DescPasoFino", "Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara."),
                 Chord(VK_DOWN, Ctrl), EViewportEditAction::NudgeXNegativeFine},
                {"Paso.YMasFino", FARO_TEXT("Editor", "MenuPasoYMasFino", "Paso fino en Y positivo"),
                 FARO_TEXT("Editor", "DescPasoFino", "Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara."),
                 Chord(VK_RIGHT, Ctrl), EViewportEditAction::NudgeYPositiveFine},
                {"Paso.YMenosFino", FARO_TEXT("Editor", "MenuPasoYMenosFino", "Paso fino en Y negativo"),
                 FARO_TEXT("Editor", "DescPasoFino", "Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara."),
                 Chord(VK_LEFT, Ctrl), EViewportEditAction::NudgeYNegativeFine},
                {"Paso.ZMasFino", FARO_TEXT("Editor", "MenuPasoZMasFino", "Paso fino en Z positivo"),
                 FARO_TEXT("Editor", "DescPasoFino", "Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara."),
                 Chord(VK_PRIOR, Ctrl), EViewportEditAction::NudgeZPositiveFine},
                {"Paso.ZMenosFino", FARO_TEXT("Editor", "MenuPasoZMenosFino", "Paso fino en Z negativo"),
                 FARO_TEXT("Editor", "DescPasoFino", "Como el paso normal, pero la décima parte. Sin selección, desplaza la cámara."),
                 Chord(VK_NEXT, Ctrl), EViewportEditAction::NudgeZNegativeFine},
            };
            for (const FNudgeCommand& Entry : NudgeCommands)
            {
                if (Entry.Action == EViewportEditAction::NudgeXPositiveFine)
                {
                    Commands.AddMenuSeparator("Editar.Transformar.Paso");
                }
                Add("Editar.Transformar.Paso", {.Id = FName(Entry.Id),
                                                .Label = Entry.Label,
                                                .Description = Entry.Description,
                                                .DefaultChord = Entry.Chord,
                                                .Context = ViewportEditContext,
                                                .bAllowRepeat = true,
                                                .Execute = Edit(Entry.Action),
                                                .CanExecute = CanEdit(Entry.Action)});
            }
        }
        Commands.AddMenuSeparator("Editar");
        Add("Editar", {.Id = "Editar.RecorrerSiguiente",
                       .Label = FARO_TEXT("Editor", "MenuRecorrerSiguiente", "Recorrer actores hacia de&lante"),
                       .Description = FARO_TEXT("Editor", "DescRecorrerSiguiente",
                                                "Selecciona el siguiente actor en el orden elegido en Preferencias (distancia o nombre). "
                                                "Tras el último, el foco sale de la vista."),
                       .DefaultChord = Chord(VK_TAB),
                       .Context = ViewportEditContext,
                       .bAllowRepeat = true,
                       .Execute = Edit(EViewportEditAction::TraverseNext)});
        Add("Editar", {.Id = "Editar.RecorrerAnterior",
                       .Label = FARO_TEXT("Editor", "MenuRecorrerAnterior", "Recorrer actores hacia &atrás"),
                       .Description = FARO_TEXT("Editor", "DescRecorrerAnterior",
                                                "Selecciona el actor anterior en el orden de recorrido. Antes del primero, el foco sale de la vista."),
                       .DefaultChord = Chord(VK_TAB, Shift),
                       .Context = ViewportEditContext,
                       .bAllowRepeat = true,
                       .Execute = Edit(EViewportEditAction::TraversePrevious)});
        Add("Editar", {.Id = "Editar.BuscarActor",
                       .Label = FARO_TEXT("Editor", "MenuBuscarActor", "&Buscar actor..."),
                       .Description = FARO_TEXT("Editor", "DescBuscarActor", "Busca un actor por su nombre y lo selecciona."),
                       .DefaultChord = Chord('F', Ctrl),
                       .Context = ViewportEditContext,
                       .Execute = Edit(EViewportEditAction::FindActor),
                       .CanExecute = CanEdit(EViewportEditAction::FindActor)});

        // Panel Detalles (07A). Los atajos valen con el foco en el panel; desde el menú o la paleta
        // funcionan siempre, y primero muestran el panel y le dan el foco.
        AddMenu("Editar", "Editar.Detalles", FARO_TEXT("Editor", "MenuDetalles", "Detalles del act&or"));
        struct FDetailsCommand
        {
            const char* Id;
            FText Label;
            FText Description;
            FKeyChord DefaultChord;
            EDetailsAction Action;
            bool bAllowRepeat = false;
            bool bNativeChord = false;
        };
        const FDetailsCommand DetailsCommands[] = {
            {"Detalles.Buscar", FARO_TEXT("Editor", "MenuDetBuscar", "&Buscar propiedad"),
             FARO_TEXT("Editor", "DescDetBuscar", "Lleva al cuadro de búsqueda del panel Detalles."), Chord('F', Ctrl), EDetailsAction::Search},
            {"Detalles.SoloModificadas", FARO_TEXT("Editor", "MenuDetSoloModificadas", "Solo modi&ficadas"),
             FARO_TEXT("Editor", "DescDetSoloModificadas", "Muestra solo las propiedades con un valor distinto del de serie."), Chord('M', Ctrl),
             EDetailsAction::ToggleOnlyModified},
            {"Detalles.Restablecer", FARO_TEXT("Editor", "MenuDetRestablecer", "&Restablecer valor"),
             FARO_TEXT("Editor", "DescDetRestablecer", "Devuelve su valor de serie a la propiedad con el foco."), Chord('R', Ctrl),
             EDetailsAction::ResetValue},
            {"Detalles.CategoriaSiguiente", FARO_TEXT("Editor", "MenuDetCategoriaSiguiente", "Categoría &siguiente"),
             FARO_TEXT("Editor", "DescDetCategoriaSiguiente", "Lleva el foco a la cabecera de la categoría siguiente."), Chord(VK_NEXT, Ctrl),
             EDetailsAction::NextCategory, true},
            {"Detalles.CategoriaAnterior", FARO_TEXT("Editor", "MenuDetCategoriaAnterior", "Categoría &anterior"),
             FARO_TEXT("Editor", "DescDetCategoriaAnterior", "Lleva el foco a la cabecera de la categoría anterior."), Chord(VK_PRIOR, Ctrl),
             EDetailsAction::PreviousCategory, true},
            {"Detalles.PlegarTodo", FARO_TEXT("Editor", "MenuDetPlegar", "P&legar todas las categorías"),
             FARO_TEXT("Editor", "DescDetPlegar", "Pliega todas las categorías: solo quedan sus cabeceras."), Chord(VK_UP, Ctrl | Shift),
             EDetailsAction::CollapseAll},
            {"Detalles.DesplegarTodo", FARO_TEXT("Editor", "MenuDetDesplegar", "&Desplegar todas las categorías"),
             FARO_TEXT("Editor", "DescDetDesplegar", "Despliega todas las categorías y muestra sus propiedades."), Chord(VK_DOWN, Ctrl | Shift),
             EDetailsAction::ExpandAll},
            // Las teclas las resuelve el propio cuadro de texto.
            {"Detalles.Cortar", FARO_TEXT("Editor", "MenuDetCortar", "&Cortar"),
             FARO_TEXT("Editor", "DescDetCortar", "Corta el texto seleccionado del campo con el foco."), Chord('X', Ctrl), EDetailsAction::CutText,
             false, true},
            {"Detalles.Copiar", FARO_TEXT("Editor", "MenuDetCopiar", "Cop&iar"),
             FARO_TEXT("Editor", "DescDetCopiar", "Copia el texto seleccionado del campo con el foco."), Chord('C', Ctrl), EDetailsAction::CopyText,
             false, true},
            {"Detalles.Pegar", FARO_TEXT("Editor", "MenuDetPegar", "P&egar"),
             FARO_TEXT("Editor", "DescDetPegar", "Pega el texto del portapapeles en el campo con el foco."), Chord('V', Ctrl),
             EDetailsAction::PasteText, false, true},
        };
        for (const FDetailsCommand& Details : DetailsCommands)
        {
            const EDetailsAction Action = Details.Action;
            FCommandInfo Command{.Id = Details.Id,
                                   .Label = Details.Label,
                                   .Description = Details.Description,
                                   .DefaultChord = Details.DefaultChord,
                                   .Context = FName("Details"),
                                   .bAllowRepeat = Details.bAllowRepeat,
                                   .bNativeChord = Details.bNativeChord,
                                   .Execute =
                                       [this, Action]
                                   {
                                       if (GetActiveContext() != FName("Details"))
                                       {
                                           GoToPanel(EEditorPanelId::Details);
                                       }
                                       if (Context.DetailsAction)
                                       {
                                           Context.DetailsAction(Action);
                                       }
                                   },
                                   .CanExecute = [this, Action] { return Context.CanDetailsAction && Context.CanDetailsAction(Action); }};
            if (Action == EDetailsAction::ToggleOnlyModified)
            {
                Command.IsChecked = [this] { return Context.IsDetailsOnlyModified && Context.IsDetailsOnlyModified(); };
            }
            Add("Editar.Detalles", std::move(Command));
        }

        // World Outliner (07C). Ocultar y bloquear valen con el foco en cualquier sitio y van en el menú
        // Actores; las demás necesitan el árbol: desde el menú o la paleta primero le dan el foco.
        AddMenu("Editar", "Editar.Outliner", FARO_TEXT("Editor", "MenuOutliner", "&World Outliner"));
        const auto OutlinerCommand = [this](const char* Id, FText Label, FText Description, FKeyChord DefaultChord, EOutlinerAction Action,
                                            FText DisabledText) {
            return FCommandInfo{.Id = Id,
                                .Label = std::move(Label),
                                .Description = std::move(Description),
                                .DefaultChord = DefaultChord,
                                .Context = FName("Outliner"),
                                .bTextInputPassThrough = true, // al escribir un nombre, Supr y Ctrl+X son del texto
                                .Execute =
                                    [this, Action]
                                {
                                    if (GetActiveContext() != FName("Outliner"))
                                    {
                                        GoToPanel(EEditorPanelId::Outliner);
                                    }
                                    if (Context.OutlinerAction)
                                    {
                                        Context.OutlinerAction(Action);
                                    }
                                },
                                .CanExecute = [this, Action] { return Context.CanOutlinerAction && Context.CanOutlinerAction(Action); },
                                .DisabledText = std::move(DisabledText)};
        };
        const FText NothingChosen = FARO_TEXT("Editor", "OutNadaElegido", "Elige antes un actor o una carpeta en el World Outliner.");
        Add("Editar.Outliner", OutlinerCommand("Outliner.Renombrar", FARO_TEXT("Editor", "MenuOutRenombrar", "Cambiar el &nombre"),
                                               FARO_TEXT("Editor", "DescOutRenombrar",
                                                         "Edita en el árbol el nombre del actor o de la carpeta con el foco. Intro acepta y Esc cancela."),
                                               Chord(VK_F2), EOutlinerAction::Rename, NothingChosen));
        Add("Editar.Outliner", OutlinerCommand("Outliner.Cortar", FARO_TEXT("Editor", "MenuOutCortar", "&Cortar"),
                                               FARO_TEXT("Editor", "DescOutCortar",
                                                         "Marca los elementos seleccionados para llevarlos a otro sitio del árbol con Pegar."),
                                               Chord('X', Ctrl), EOutlinerAction::Cut, NothingChosen));
        Add("Editar.Outliner", OutlinerCommand("Outliner.Pegar", FARO_TEXT("Editor", "MenuOutPegar", "&Pegar dentro"),
                                               FARO_TEXT("Editor", "DescOutPegar",
                                                         "Lleva lo cortado dentro del elemento con el foco: de un actor pasa a colgar, en una carpeta se "
                                                         "guarda, y en el nivel queda suelto. Es lo mismo que arrastrar y soltar."),
                                               Chord('V', Ctrl), EOutlinerAction::Paste,
                                               FARO_TEXT("Editor", "OutNadaCortado", "No hay nada cortado en el World Outliner.")));
        Add("Editar.Outliner", OutlinerCommand("Outliner.SacarARaiz", FARO_TEXT("Editor", "MenuOutRaiz", "&Sacar a la raíz"),
                                               FARO_TEXT("Editor", "DescOutRaiz",
                                                         "Suelta los elementos seleccionados de su actor padre y los saca de su carpeta. No se mueven de sitio."),
                                               {}, EOutlinerAction::MoveToRoot, NothingChosen));
        Commands.AddMenuSeparator("Editar.Outliner");
        Add("Editar.Outliner", OutlinerCommand("Outliner.CarpetaNueva", FARO_TEXT("Editor", "MenuOutCarpeta", "Car&peta nueva"),
                                               FARO_TEXT("Editor", "DescOutCarpeta",
                                                         "Crea una carpeta vacía junto al elemento con el foco, o dentro si es una carpeta, y pide su nombre."),
                                               Chord('N', Ctrl | Shift), EOutlinerAction::NewFolder,
                                               FARO_TEXT("Editor", "OutNoHayNivel", "No hay ningún nivel abierto.")));
        Add("Editar.Outliner", OutlinerCommand("Outliner.Eliminar", FARO_TEXT("Editor", "MenuOutEliminar", "&Eliminar del árbol"),
                                               FARO_TEXT("Editor", "DescOutEliminar",
                                                         "Elimina los actores seleccionados. Las carpetas se deshacen y su contenido sube un nivel."),
                                               Chord(VK_DELETE), EOutlinerAction::Delete, NothingChosen));
        // Content Browser (08B). Como en el World Outliner: desde el menú o la paleta, primero le dan el foco.
        AddMenu("Editar", "Editar.Contenido", FARO_TEXT("Editor", "MenuContenido", "Content &Browser"));
        const auto ContentCommand = [this](const char* Id, FText Label, FText Description, FKeyChord DefaultChord, EContentAction Action,
                                           FText DisabledText) {
            return FCommandInfo{.Id = Id,
                                .Label = std::move(Label),
                                .Description = std::move(Description),
                                .DefaultChord = DefaultChord,
                                .Context = FName("ContentBrowser"),
                                // Al buscar o escribir un nombre, estas teclas son del texto; las demás órdenes siguen valiendo.
                                .bTextInputPassThrough = Action == EContentAction::Delete || Action == EContentAction::ParentFolder ||
                                                         Action == EContentAction::Rename || Action == EContentAction::SelectAll,
                                .Execute =
                                    [this, Action]
                                {
                                    if (GetActiveContext() != FName("ContentBrowser"))
                                    {
                                        GoToPanel(EEditorPanelId::ContentBrowser);
                                    }
                                    if (Context.ContentAction)
                                    {
                                        Context.ContentAction(Action);
                                    }
                                },
                                .CanExecute = [this, Action] { return Context.CanContentAction && Context.CanContentAction(Action); },
                                .DisabledText = std::move(DisabledText)};
        };
        const FText NoAssetChosen = FARO_TEXT("Editor", "ContNadaElegido", "Elige antes un recurso o una carpeta en el Content Browser.");
        const FText OnlyAssets = FARO_TEXT("Editor", "ContSoloAsset", "Elige antes un recurso en la lista del Content Browser.");
        Add("Editar.Contenido", ContentCommand("Contenido.Colocar", FARO_TEXT("Editor", "MenuContColocar", "&Colocar en el nivel"),
                                               FARO_TEXT("Editor", "DescContColocar",
                                                         "Crea un actor con la malla elegida, delante de la cámara y apoyado en el suelo. Es lo mismo que "
                                                         "arrastrarla a la vista 3D."),
                                               Chord(VK_RETURN, Ctrl), EContentAction::Place, OnlyAssets));
        Commands.AddMenuSeparator("Editar.Contenido");
        Add("Editar.Contenido", ContentCommand("Contenido.Renombrar", FARO_TEXT("Editor", "MenuContRenombrar", "Cambiar el &nombre"),
                                               FARO_TEXT("Editor", "DescContRenombrar",
                                                         "Edita el nombre del recurso, la carpeta o la colección con el foco. Lo que lo usa lo sigue "
                                                         "encontrando. Intro acepta y Esc cancela."),
                                               Chord(VK_F2), EContentAction::Rename, NoAssetChosen));
        Add("Editar.Contenido", ContentCommand("Contenido.Mover", FARO_TEXT("Editor", "MenuContMover", "&Mover a otra carpeta..."),
                                               FARO_TEXT("Editor", "DescContMover",
                                                         "Lleva lo elegido a otra carpeta sin romper referencias. Es lo mismo que arrastrarlo a ella."),
                                               Chord('M', Ctrl | Shift), EContentAction::Move, NoAssetChosen));
        Add("Editar.Contenido", ContentCommand("Contenido.Eliminar", FARO_TEXT("Editor", "MenuContEliminar", "&Eliminar..."),
                                               FARO_TEXT("Editor", "DescContEliminar",
                                                         "Manda lo elegido a la Papelera de reciclaje. Antes dice quién lo usa y pide confirmación."),
                                               Chord(VK_DELETE), EContentAction::Delete, NoAssetChosen));
        Add("Editar.Contenido", ContentCommand("Contenido.CarpetaNueva", FARO_TEXT("Editor", "MenuContCarpeta", "Car&peta nueva"),
                                               FARO_TEXT("Editor", "DescContCarpeta", "Crea una carpeta dentro de la que se está viendo y pide su nombre."),
                                               Chord('N', Ctrl | Shift), EContentAction::NewFolder,
                                               FARO_TEXT("Editor", "ContSinCarpeta", "En una colección no se crean carpetas: ve antes a una carpeta.")));
        Commands.AddMenuSeparator("Editar.Contenido");
        Add("Editar.Contenido", ContentCommand("Contenido.Referencias", FARO_TEXT("Editor", "MenuContReferencias", "Buscar &referencias"),
                                               FARO_TEXT("Editor", "DescContReferencias",
                                                         "Muestra quién usa el recurso elegido, contando el nivel abierto, y qué recursos usa él."),
                                               Chord('R', Alt | Shift), EContentAction::FindReferences, OnlyAssets));
        Add("Editar.Contenido", ContentCommand("Contenido.Reimportar", FARO_TEXT("Editor", "MenuContReimportar", "Reimportar lo ele&gido"),
                                               FARO_TEXT("Editor", "DescContReimportar",
                                                         "Vuelve a leer el archivo de origen de los recursos elegidos, con las mismas opciones."),
                                               {}, EContentAction::Reimport, OnlyAssets));
        Commands.AddMenuSeparator("Editar.Contenido");
        Add("Editar.Contenido", ContentCommand("Contenido.AnadirColeccion", FARO_TEXT("Editor", "MenuContAnadirCol", "&Añadir a una colección..."),
                                               FARO_TEXT("Editor", "DescContAnadirCol",
                                                         "Apunta lo elegido en una colección, nueva o ya existente. No mueve ni copia nada."),
                                               Chord('L', Ctrl | Shift), EContentAction::AddToCollection, NoAssetChosen));
        Commands.AddMenuSeparator("Editar.Contenido");
        const FText OnlySounds = FARO_TEXT("Editor", "ContSoloSonido", "Elige antes un sonido o un Sound Cue en la lista del Content Browser.");
        Add("Editar.Contenido", ContentCommand("Contenido.Escuchar", FARO_TEXT("Editor", "MenuContEscuchar", "Escuc&har o parar"),
                                               FARO_TEXT("Editor", "DescContEscuchar",
                                                         "Reproduce el sonido o el Sound Cue elegido o, si ya suena, lo para. En la lista basta con pulsar "
                                                         "Espacio."),
                                               {}, EContentAction::PreviewSound, OnlySounds));
        Add("Editar.Contenido", ContentCommand("Contenido.DescribirSonido", FARO_TEXT("Editor", "MenuContDescribirSonido", "&Describir el sonido"),
                                               FARO_TEXT("Editor", "DescContDescribirSonido",
                                                         "Dice la duración, los canales, la frecuencia y el pico del sonido, o qué toca el Sound Cue."),
                                               Chord('I', Ctrl), EContentAction::DescribeSound, OnlySounds));
        Add("Editar.Contenido", ContentCommand("Contenido.CueNuevo", FARO_TEXT("Editor", "MenuContCueNuevo", "Sound Cue n&uevo"),
                                               FARO_TEXT("Editor", "DescContCueNuevo",
                                                         "Crea un Sound Cue en la carpeta que se está viendo, con los sonidos elegidos dentro, y pide su nombre. "
                                                         "Intro sobre él lo abre."),
                                               {}, EContentAction::NewSoundCue,
                                               FARO_TEXT("Editor", "ContCueSinCarpeta", "En una colección no se crean recursos: ve antes a una carpeta.")));
        Add("Editar.Contenido", ContentCommand("Contenido.EditarCue", FARO_TEXT("Editor", "MenuContEditarCue", "Modi&ficar el Sound Cue..."),
                                               FARO_TEXT("Editor", "DescContEditarCue", "Abre el árbol de piezas del Sound Cue elegido. Es lo mismo que Intro."),
                                               {}, EContentAction::EditSoundCue,
                                               FARO_TEXT("Editor", "ContSoloCue", "Elige antes un Sound Cue en la lista del Content Browser.")));
        Add("Editar.Contenido", ContentCommand("Contenido.GrafoNuevo", FARO_TEXT("Editor", "MenuContGrafoNuevo", "Grafo nue&vo..."),
                                               FARO_TEXT("Editor", "DescContGrafoNuevo",
                                                         "Empieza un grafo que se guardará en la carpeta que se está viendo. Pide la clase de actor."),
                                               {}, EContentAction::NewGraph,
                                               FARO_TEXT("Editor", "ContCueSinCarpeta", "En una colección no se crean recursos: ve antes a una carpeta.")));
        Add("Editar.Contenido", ContentCommand("Contenido.EditarGrafo", FARO_TEXT("Editor", "MenuContEditarGrafo", "Abr&ir el grafo"),
                                               FARO_TEXT("Editor", "DescContEditarGrafo", "Abre el grafo elegido en el panel Grafo. Es lo mismo que Intro."),
                                               {}, EContentAction::EditGraph,
                                               FARO_TEXT("Editor", "ContSoloGrafo", "Elige antes un grafo en la lista del Content Browser.")));
        Add("Editar.Contenido", ContentCommand("Contenido.InterfazNueva", FARO_TEXT("Editor", "MenuContInterfazNueva", "Interfa&z nueva"),
                                               FARO_TEXT("Editor", "DescContInterfazNueva",
                                                         "Empieza una interfaz de juego que se guardará en la carpeta que se está viendo."),
                                               {}, EContentAction::NewWidget,
                                               FARO_TEXT("Editor", "ContCueSinCarpeta", "En una colección no se crean recursos: ve antes a una carpeta.")));
        Add("Editar.Contenido", ContentCommand("Contenido.EditarInterfaz", FARO_TEXT("Editor", "MenuContEditarInterfaz", "Abrir la in&terfaz"),
                                               FARO_TEXT("Editor", "DescContEditarInterfaz", "Abre la interfaz elegida en el panel Interfaz. Es lo mismo que Intro."),
                                               {}, EContentAction::EditWidget,
                                               FARO_TEXT("Editor", "ContSoloInterfaz", "Elige antes una interfaz en la lista del Content Browser.")));
        Add("Editar.Contenido", ContentCommand("Contenido.AnimacionNueva", FARO_TEXT("Editor", "MenuContAnimNueva", "Máquina de estados nuev&a"),
                                               FARO_TEXT("Editor", "DescContAnimNueva",
                                                         "Empieza una máquina de estados de animación que se guardará en la carpeta que se está viendo."),
                                               {}, EContentAction::NewAnimation,
                                               FARO_TEXT("Editor", "ContCueSinCarpeta", "En una colección no se crean recursos: ve antes a una carpeta.")));
        Add("Editar.Contenido", ContentCommand("Contenido.EditarAnimacion", FARO_TEXT("Editor", "MenuContEditarAnim", "Abrir la má&quina de estados"),
                                               FARO_TEXT("Editor", "DescContEditarAnim",
                                                         "Abre la máquina de estados elegida en el panel Animación. Es lo mismo que Intro."),
                                               {}, EContentAction::EditAnimation,
                                               FARO_TEXT("Editor", "ContSoloAnim", "Elige antes una máquina de estados en la lista del Content Browser.")));
        Add("Editar.Contenido", ContentCommand("Contenido.EfectoNuevo", FARO_TEXT("Editor", "MenuContEfectoNuevo", "Efecto de partículas nuevo"),
                                               FARO_TEXT("Editor", "DescContEfectoNuevo", "Empieza un efecto de partículas que se guardará en la carpeta que se está viendo."), {},
                                               EContentAction::NewEffect,
                                               FARO_TEXT("Editor", "ContCueSinCarpeta", "En una colección no se crean recursos: ve antes a una carpeta.")));
        Add("Editar.Contenido", ContentCommand("Contenido.EditarEfecto", FARO_TEXT("Editor", "MenuContEditarEfecto", "Abrir el efecto de partículas"),
                                               FARO_TEXT("Editor", "DescContEditarEfecto", "Abre el efecto elegido en el panel Efectos. Es lo mismo que Intro."), {},
                                               EContentAction::EditEffect,
                                               FARO_TEXT("Editor", "ContSoloEfecto", "Elige antes un efecto de partículas en la lista del Content Browser.")));
        Add("Editar.Contenido", ContentCommand("Contenido.CinematicaNueva", FARO_TEXT("Editor", "MenuContCinematicaNueva", "Cinemática nueva"),
                                               FARO_TEXT("Editor", "DescContCinematicaNueva", "Empieza una cinemática que se guardará en la carpeta que se está viendo."), {},
                                               EContentAction::NewSequence,
                                               FARO_TEXT("Editor", "ContCueSinCarpeta", "En una colección no se crean recursos: ve antes a una carpeta.")));
        Add("Editar.Contenido", ContentCommand("Contenido.EditarCinematica", FARO_TEXT("Editor", "MenuContEditarCinematica", "Abrir la cinemática"),
                                               FARO_TEXT("Editor", "DescContEditarCinematica", "Abre la cinemática elegida en el panel Secuenciador. Es lo mismo que Intro."), {},
                                               EContentAction::EditSequence,
                                               FARO_TEXT("Editor", "ContSoloCinematica", "Elige antes una cinemática en la lista del Content Browser.")));
        const FText NoCollection = FARO_TEXT("Editor", "ContSinColeccion", "Ve antes a una colección en el árbol del Content Browser.");
        Add("Editar.Contenido", ContentCommand("Contenido.QuitarColeccion", FARO_TEXT("Editor", "MenuContQuitarCol", "&Quitar de la colección"),
                                               FARO_TEXT("Editor", "DescContQuitarCol", "Saca lo elegido de la colección que se está viendo, sin borrarlo."),
                                               {}, EContentAction::RemoveFromCollection, NoCollection));
        Add("Editar.Contenido", ContentCommand("Contenido.EliminarColeccion", FARO_TEXT("Editor", "MenuContEliminarCol", "Eliminar la c&olección..."),
                                               FARO_TEXT("Editor", "DescContEliminarCol",
                                                         "Elimina la colección que se está viendo. Sus recursos siguen en su sitio."),
                                               {}, EContentAction::DeleteCollection, NoCollection));
        Commands.AddMenuSeparator("Editar.Contenido");
        Add("Editar.Contenido", ContentCommand("Contenido.Buscar", FARO_TEXT("Editor", "MenuContBuscar", "&Buscar recursos"),
                                               FARO_TEXT("Editor", "DescContBuscar", "Lleva el foco al cuadro de búsqueda del Content Browser."),
                                               Chord('F', Ctrl), EContentAction::Search, FText()));
        Add("Editar.Contenido", ContentCommand("Contenido.SeleccionarTodo", FARO_TEXT("Editor", "MenuContTodo", "Se&leccionar todo"),
                                               FARO_TEXT("Editor", "DescContTodo", "Elige todos los elementos de la lista del Content Browser."),
                                               Chord('A', Ctrl), EContentAction::SelectAll,
                                               FARO_TEXT("Editor", "ContListaVacia", "La lista del Content Browser está vacía.")));
        FCommandInfo Grid = ContentCommand("Contenido.Cuadricula", FARO_TEXT("Editor", "MenuContCuadricula", "&Vista de cuadrícula"),
                                           FARO_TEXT("Editor", "DescContCuadricula",
                                                     "Alterna entre la lista con columnas y la cuadrícula con miniaturas. En las dos se lee el nombre y el tipo."),
                                           Chord('V', Ctrl | Shift), EContentAction::ToggleGrid, FText());
        Grid.IsChecked = [this] { return Context.IsContentGrid && Context.IsContentGrid(); };
        Add("Editar.Contenido", std::move(Grid));
        Add("Editar.Contenido", ContentCommand("Contenido.Subir", FARO_TEXT("Editor", "MenuContSubir", "&Subir a la carpeta superior"),
                                               FARO_TEXT("Editor", "DescContSubir", "Muestra la carpeta que contiene a la actual."), Chord(VK_BACK),
                                               EContentAction::ParentFolder,
                                               FARO_TEXT("Editor", "ContSinSuperior", "No hay ninguna carpeta por encima.")));
        Add("Editar.Contenido", {.Id = "Contenido.Actualizar",
                                 .Label = FARO_TEXT("Editor", "MenuContActualizar", "Ac&tualizar"),
                                 .Description = FARO_TEXT("Editor", "DescContActualizar",
                                                          "Vuelve a leer del disco las carpetas y los recursos, y dice si alguno tiene referencias rotas."),
                                 .DefaultChord = Chord(VK_F5),
                                 .Context = FName("ContentBrowser"),
                                 .Execute = [this] { RefreshAssets(); }});
        Commands.AddMenuSeparator("Editar");
        Add("Editar", {.Id = "Editar.Preferencias",
                       .Label = FARO_TEXT("Editor", "MenuPreferencias", "&Preferencias del editor..."),
                       .Description = FARO_TEXT("Editor", "DescPreferencias",
                                                "Abre las preferencias del editor, con buscador: verbosidad, fuente, foco, sonidos, animaciones, colores, vista 3D y assets."),
                       .DefaultChord = Chord(VK_OEM_COMMA, Ctrl),
                       .Execute = [this] { OpenPreferences(); }});
        Add("Editar", {.Id = "Editar.AjustesProyecto",
                       .Label = FARO_TEXT("Ajustes", "MenuProyecto", "Aj&ustes del proyecto..."),
                       .Description = FARO_TEXT("Ajustes", "DescProyecto",
                                                "Abre los ajustes del juego, con buscador: nombre, descripción, versión, nivel inicial y ventana."),
                       .DefaultChord = Chord(VK_OEM_COMMA, Ctrl | Alt),
                       .Execute = [this] { OpenProjectSettings(); }});
        Add("Editar", {.Id = "Editar.Volumen",
                       .Label = FARO_TEXT("Editor", "MenuVolumen", "&Volumen..."),
                       .Description = FARO_TEXT("Editor", "DescVolumen",
                                                "Ajusta o silencia la música, los efectos, la voz, la interfaz y los avisos de accesibilidad."),
                       .DefaultChord = Chord(VK_OEM_COMMA, Ctrl | Shift),
                       .Execute = [this] { OpenVolume(Hwnd); }});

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

        // Ir a un panel: Ctrl+1..9, desde el décimo Ctrl+Mayús+1 (Ctrl+0 es «tamaño normal»), y Esc para volver al viewport desde cualquier sitio.
        AddMenu("Ver", "Ver.IrA", FARO_TEXT("Editor", "MenuIrAPanel", "&Ir a panel"));
        for (int Index = 0; Index < EditorPanelCount; ++Index)
        {
            const auto Panel = static_cast<EEditorPanelId>(Index);
            Add("Ver.IrA", {.Id = FString::Printf("Ver.IrA.{}", PanelContextNames[Index]),
                            .Label = GetPanelDisplayName(Panel),
                            .Description = FText::AsCultureInvariant(FormatText(
                                FARO_TEXT("Editor", "DescIrAPanel", "Lleva el foco al panel {}; si estaba oculto, lo muestra."),
                                GetPanelDisplayName(Panel))),
                            .DefaultChord = Index < 9 ? Chord(static_cast<uint16>('1' + Index), Ctrl) : Chord(static_cast<uint16>('1' + Index - 9), Ctrl | Shift),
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
                        PostMessageW(Target, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(Target), static_cast<LPARAM>(-1)); // como lo envía Windows; MAKELPARAM no da -1 en 64 bits
                    }});
        Commands.AddMenuSeparator("Ver");
        Add("Ver", {.Id = "Ver.PausarAnimacion",
                    .Label = FARO_TEXT("Editor", "MenuPausarAnimacion", "&Pausar animación del viewport"),
                    .Description = FARO_TEXT("Editor", "DescPausarAnimacion",
                                             "Detiene o reanuda el giro de la escena del viewport."),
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

        // Cámara del viewport (04B). Atajos en el contexto "Viewport": solo actúan con el foco en
        // la vista 3D; en los demás paneles las teclas siguen siendo de sus controles. Desde 06B
        // las flechas y Re Pág/Av Pág solas mueven la selección (y la cámara si no hay nada
        // seleccionado): orbitar y acercar pasan a Alt, desplazar a Ctrl+Mayús.
        // Desde el menú o la paleta funcionan estén donde estén el foco o el ratón.
        AddMenu("Ver", "Ver.Camara", FARO_TEXT("Editor", "MenuCamara", "Cámara del &viewport"));
        {
            const auto Camera = [this](EViewportCameraAction Action) {
                return [this, Action] {
                    if (Context.ViewportCamera)
                    {
                        Context.ViewportCamera(Action);
                    }
                };
            };
            const auto HasCamera = [this] { return Context.HasViewportCamera && Context.HasViewportCamera(); };
            const FName ViewportContext("Viewport");
            struct FCameraCommand
            {
                const char* Id;
                FText Label;
                FText Description;
                FKeyChord Chord;
                EViewportCameraAction Action;
                bool bRepeat;
            };
            const FCameraCommand CameraCommands[] = {
                {"Camara.OrbitarIzquierda", FARO_TEXT("Editor", "MenuOrbitarIzquierda", "Orbitar a la &izquierda"),
                 FARO_TEXT("Editor", "DescOrbitarIzquierda", "Gira la cámara 15 grados a la izquierda alrededor de la selección (o del punto que mira)."),
                 Chord(VK_LEFT, Alt), EViewportCameraAction::OrbitLeft, true},
                {"Camara.OrbitarDerecha", FARO_TEXT("Editor", "MenuOrbitarDerecha", "Orbitar a la &derecha"),
                 FARO_TEXT("Editor", "DescOrbitarDerecha", "Gira la cámara 15 grados a la derecha alrededor de la selección."),
                 Chord(VK_RIGHT, Alt), EViewportCameraAction::OrbitRight, true},
                {"Camara.OrbitarArriba", FARO_TEXT("Editor", "MenuOrbitarArriba", "Orbitar hacia &arriba"),
                 FARO_TEXT("Editor", "DescOrbitarArriba", "Sube la cámara 10 grados para ver la selección más desde arriba."),
                 Chord(VK_UP, Alt), EViewportCameraAction::OrbitUp, true},
                {"Camara.OrbitarAbajo", FARO_TEXT("Editor", "MenuOrbitarAbajo", "Orbitar hacia a&bajo"),
                 FARO_TEXT("Editor", "DescOrbitarAbajo", "Baja la cámara 10 grados para ver la selección más desde abajo."),
                 Chord(VK_DOWN, Alt), EViewportCameraAction::OrbitDown, true},
                {"Camara.Acercar", FARO_TEXT("Editor", "MenuAcercarCamara", "A&cercar"),
                 FARO_TEXT("Editor", "DescAcercarCamara", "Acerca la cámara al objeto (también con la rueda del ratón)."),
                 Chord(VK_PRIOR, Alt), EViewportCameraAction::ZoomIn, true},
                {"Camara.Alejar", FARO_TEXT("Editor", "MenuAlejarCamara", "A&lejar"),
                 FARO_TEXT("Editor", "DescAlejarCamara", "Aleja la cámara del objeto (también con la rueda del ratón)."),
                 Chord(VK_NEXT, Alt), EViewportCameraAction::ZoomOut, true},
                // Desplazar (Ctrl+Mayús + flecha) y mirar alrededor sin moverse (Mayús + flecha), 06A:
                // las mismas acciones que el botón central y el derecho del ratón.
                {"Camara.DesplazarIzquierda", FARO_TEXT("Editor", "MenuDesplazarIzquierda", "Desplazar a la i&zquierda"),
                 FARO_TEXT("Editor", "DescDesplazarIzquierda", "Mueve la cámara hacia su izquierda sin girarla (también con el botón central del ratón)."),
                 Chord(VK_LEFT, Ctrl | Shift), EViewportCameraAction::PanLeft, true},
                {"Camara.DesplazarDerecha", FARO_TEXT("Editor", "MenuDesplazarDerecha", "Desplazar a la derec&ha"),
                 FARO_TEXT("Editor", "DescDesplazarDerecha", "Mueve la cámara hacia su derecha sin girarla."),
                 Chord(VK_RIGHT, Ctrl | Shift), EViewportCameraAction::PanRight, true},
                {"Camara.DesplazarArriba", FARO_TEXT("Editor", "MenuDesplazarArriba", "Des&plazar hacia arriba"),
                 FARO_TEXT("Editor", "DescDesplazarArriba", "Sube la cámara sin girarla."),
                 Chord(VK_UP, Ctrl | Shift), EViewportCameraAction::PanUp, true},
                {"Camara.DesplazarAbajo", FARO_TEXT("Editor", "MenuDesplazarAbajo", "Desplazar hacia aba&jo"),
                 FARO_TEXT("Editor", "DescDesplazarAbajo", "Baja la cámara sin girarla."),
                 Chord(VK_DOWN, Ctrl | Shift), EViewportCameraAction::PanDown, true},
                {"Camara.MirarIzquierda", FARO_TEXT("Editor", "MenuMirarIzquierda", "Mirar a la izquierda"),
                 FARO_TEXT("Editor", "DescMirarIzquierda",
                           "Gira la mirada 15 grados a la izquierda sin mover la cámara (también con el botón derecho del ratón)."),
                 Chord(VK_LEFT, Shift), EViewportCameraAction::LookLeft, true},
                {"Camara.MirarDerecha", FARO_TEXT("Editor", "MenuMirarDerecha", "Mirar a la derecha"),
                 FARO_TEXT("Editor", "DescMirarDerecha", "Gira la mirada 15 grados a la derecha sin mover la cámara."),
                 Chord(VK_RIGHT, Shift), EViewportCameraAction::LookRight, true},
                {"Camara.MirarArriba", FARO_TEXT("Editor", "MenuMirarArriba", "Mirar hacia arriba"),
                 FARO_TEXT("Editor", "DescMirarArriba", "Levanta la mirada 10 grados sin mover la cámara."),
                 Chord(VK_UP, Shift), EViewportCameraAction::LookUp, true},
                {"Camara.MirarAbajo", FARO_TEXT("Editor", "MenuMirarAbajo", "Mirar hacia abajo"),
                 FARO_TEXT("Editor", "DescMirarAbajo", "Baja la mirada 10 grados sin mover la cámara."),
                 Chord(VK_DOWN, Shift), EViewportCameraAction::LookDown, true},
                {"Camara.Proyeccion", FARO_TEXT("Editor", "MenuProyeccionOrtografica", "Proyección &ortográfica"),
                 FARO_TEXT("Editor", "DescProyeccionOrtografica",
                           "Alterna entre perspectiva y proyección ortográfica (sin deformación por la distancia)."),
                 Chord('P'), EViewportCameraAction::ToggleProjection, false},
                {"Camara.Restablecer", FARO_TEXT("Editor", "MenuRestablecerCamara", "&Restablecer cámara"),
                 FARO_TEXT("Editor", "DescRestablecerCamara", "Vuelve a encuadrar el objeto entero, visto de tres cuartos."),
                 Chord(VK_HOME), EViewportCameraAction::Reset, false},
                {"Camara.Describir", FARO_TEXT("Editor", "MenuDescribirCamara", "Describir &vista"),
                 FARO_TEXT("Editor", "DescDescribirCamara", "Lee qué se ve, desde dónde y con qué proyección."),
                 Chord('I'), EViewportCameraAction::Describe, false},
                // Vistas predefinidas (04C): Alt + número, en el orden del menú.
                {"Camara.VistaPerspectiva", FARO_TEXT("Editor", "MenuVistaPerspectiva", "Vista en p&erspectiva"),
                 FARO_TEXT("Editor", "DescVistaPerspectiva", "Vista de tres cuartos en perspectiva, desde delante a la derecha."),
                 Chord('1', Alt), EViewportCameraAction::ViewPerspective, false},
                {"Camara.VistaSuperior", FARO_TEXT("Editor", "MenuVistaSuperior", "Vista &superior"),
                 FARO_TEXT("Editor", "DescVistaSuperior", "Vista ortográfica desde arriba, con el eje X hacia arriba en pantalla."),
                 Chord('2', Alt), EViewportCameraAction::ViewTop, false},
                {"Camara.VistaFrontal", FARO_TEXT("Editor", "MenuVistaFrontal", "Vista &frontal"),
                 FARO_TEXT("Editor", "DescVistaFrontal", "Vista ortográfica desde delante (desde el eje X positivo)."),
                 Chord('3', Alt), EViewportCameraAction::ViewFront, false},
                {"Camara.VistaLateral", FARO_TEXT("Editor", "MenuVistaLateral", "Vista la&teral"),
                 FARO_TEXT("Editor", "DescVistaLateral", "Vista ortográfica desde la derecha (desde el eje Y positivo)."),
                 Chord('4', Alt), EViewportCameraAction::ViewSide, false},
                // Las opuestas (06B): Alt+5..7.
                {"Camara.VistaInferior", FARO_TEXT("Editor", "MenuVistaInferior", "Vista i&nferior"),
                 FARO_TEXT("Editor", "DescVistaInferior", "Vista ortográfica desde abajo, a través del suelo."),
                 Chord('5', Alt), EViewportCameraAction::ViewBottom, false},
                {"Camara.VistaTrasera", FARO_TEXT("Editor", "MenuVistaTrasera", "Vista trasera"),
                 FARO_TEXT("Editor", "DescVistaTrasera", "Vista ortográfica desde detrás (desde el eje X negativo)."),
                 Chord('6', Alt), EViewportCameraAction::ViewBack, false},
                {"Camara.VistaIzquierda", FARO_TEXT("Editor", "MenuVistaIzquierda", "Vista lateral izq&uierda"),
                 FARO_TEXT("Editor", "DescVistaIzquierda", "Vista ortográfica desde la izquierda (desde el eje Y negativo)."),
                 Chord('7', Alt), EViewportCameraAction::ViewLeft, false},
            };
            for (const FCameraCommand& Entry : CameraCommands)
            {
                FCommandInfo Info{.Id = FName(Entry.Id),
                                  .Label = Entry.Label,
                                  .Description = Entry.Description,
                                  .DefaultChord = Entry.Chord,
                                  .Context = ViewportContext,
                                  .bAllowRepeat = Entry.bRepeat,
                                  .Execute = Camera(Entry.Action),
                                  .CanExecute = HasCamera};
                if (Entry.Action == EViewportCameraAction::ToggleProjection)
                {
                    Info.IsChecked = [this] { return Context.IsViewportOrthographic && Context.IsViewportOrthographic(); };
                }
                if ((Entry.Action >= EViewportCameraAction::ViewPerspective && Entry.Action <= EViewportCameraAction::ViewSide) ||
                    Entry.Action >= EViewportCameraAction::ViewBottom)
                {
                    if (Entry.Action == EViewportCameraAction::ViewPerspective)
                    {
                        Commands.AddMenuSeparator("Ver.Camara");
                    }
                    Info.IsChecked = [this, Action = Entry.Action] {
                        return Context.IsViewportViewActive && Context.IsViewportViewActive(Action);
                    };
                }
                Add("Ver.Camara", std::move(Info));
            }
        }

        // Modos visuales del viewport (04C). Contexto global: funcionan con el foco en cualquier
        // panel (se pueden necesitar antes de llegar a la vista, p. ej. el anti-parpadeo). Se
        // guardan en las preferencias al momento y se anuncian con la misma actividad, de modo
        // que pulsar varias veces seguidas solo deja oír el último estado.
        AddMenu("Ver", "Ver.Visual", FARO_TEXT("Editor", "MenuModosVisuales", "Mo&dos visuales del viewport"));
        AddMenu("Ver", "Ver.Sonidos", FARO_TEXT("Editor", "MenuSonidosViewport", "Sonidos del vie&wport"));
        // Descripciones habladas de la escena (06C), en el contexto del viewport como el resto
        // de la edición; desde el menú y la paleta funcionan con el foco en cualquier panel.
        Add("Ver", {.Id = "Ver.DescribirEscena",
                    .Label = FARO_TEXT("Editor", "MenuDescribirEscena", "Describir esce&na"),
                    .Description = FARO_TEXT("Editor", "DescDescribirEscena",
                                             "Dice cuántos actores hay, cuál es el más cercano y dónde está cada uno respecto a la cámara "
                                             "(por ejemplo, 3 metros a la izquierda y 1 por encima)."),
                    .DefaultChord = Chord('D', Ctrl | Shift),
                    .Context = FName("Viewport"),
                    .Execute = Edit(EViewportEditAction::DescribeScene),
                    .CanExecute = CanEdit(EViewportEditAction::DescribeScene)});
        Add("Ver", {.Id = "Ver.DescribirSeleccion",
                    .Label = FARO_TEXT("Editor", "MenuDescribirSeleccion", "Describir se&lección"),
                    .Description = FARO_TEXT("Editor", "DescDescribirSeleccion",
                                             "Dice el tipo, la posición, la rotación, la escala, el tamaño y los componentes del actor "
                                             "seleccionado, y con qué actores se solapa."),
                    .DefaultChord = Chord('I', Ctrl | Shift),
                    .Context = FName("Viewport"),
                    .Execute = Edit(EViewportEditAction::DescribeSelection),
                    .CanExecute = CanEdit(EViewportEditAction::DescribeSelection)});
        RegisterViewportVisualCommands();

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
        Add("Actores", {.Id = "Actores.CrearMalla",
                        .Label = FARO_TEXT("Editor", "MenuCrearActorMalla", "&Crear actor con malla"),
                        .Description = FARO_TEXT("Editor", "DescCrearActorMalla",
                                                 "Crea un actor con la malla de muestra en el suelo, en el centro de la vista, y lo selecciona."),
                        .DefaultChord = Chord(VK_INSERT),
                        .Context = ViewportEditContext,
                        .Execute = Edit(EViewportEditAction::CreateActor),
                        .CanExecute = CanEdit(EViewportEditAction::CreateActor)});
        Add("Actores", {.Id = "Actores.AnadirJuego",
                        .Label = FARO_TEXT("Editor", "MenuActorJuego", "Añadir actor de &juego..."),
                        .Description = FARO_TEXT("Editor", "DescActorJuego",
                                                 "Elige una clase de actor del código del juego y crea un actor en el centro de la vista."),
                        .Execute = [this] { PlaceGameActor(); },
                        .CanExecute = [this] { return !GetGameActorClasses().empty(); },
                        .DisabledText = FARO_TEXT("Editor", "SinActoresJuego",
                                                  "No hay clases de actor del juego cargadas. Usa Código, Crear módulo de juego, o Compilar y recargar.")});
        Add("Actores", {.Id = "Actores.Encuadrar",
                        .Label = FARO_TEXT("Editor", "MenuEncuadrar", "E&ncuadrar la selección"),
                        .Description = FARO_TEXT("Editor", "DescEncuadrar",
                                                 "Acerca la cámara hasta que la selección ocupa la vista; sin selección, encuadra todo el nivel."),
                        .DefaultChord = Chord('F'),
                        .Context = ViewportEditContext,
                        .Execute = Edit(EViewportEditAction::FrameSelection),
                        .CanExecute = CanEdit(EViewportEditAction::FrameSelection)});

        // Duplicar, agrupar y apoyar (06B).
        Commands.AddMenuSeparator("Actores");
        Add("Actores", {.Id = "Actores.Duplicar",
                        .Label = FARO_TEXT("Editor", "MenuDuplicar", "&Duplicar"),
                        .Description = FARO_TEXT("Editor", "DescDuplicar",
                                                 "Crea una copia de cada actor seleccionado, desplazada un paso de mover en X y en Y, y selecciona las copias."),
                        .DefaultChord = Chord('D', Ctrl),
                        .Context = ViewportEditContext,
                        .Execute = Edit(EViewportEditAction::Duplicate),
                        .CanExecute = CanEdit(EViewportEditAction::Duplicate)});
        Add("Actores", {.Id = "Actores.Agrupar",
                        .Label = FARO_TEXT("Editor", "MenuAgrupar", "A&grupar"),
                        .Description = FARO_TEXT("Editor", "DescAgrupar",
                                                 "Agrupa los actores seleccionados: a partir de ahora, elegir uno selecciona todo el grupo."),
                        .DefaultChord = Chord('G', Ctrl),
                        .Context = ViewportEditContext,
                        .Execute = Edit(EViewportEditAction::Group),
                        .CanExecute = CanEdit(EViewportEditAction::Group)});
        Add("Actores", {.Id = "Actores.Desagrupar",
                        .Label = FARO_TEXT("Editor", "MenuDesagrupar", "Desag&rupar"),
                        .Description = FARO_TEXT("Editor", "DescDesagrupar", "Deshace los grupos de los actores seleccionados."),
                        .DefaultChord = Chord('G', Ctrl | Shift),
                        .Context = ViewportEditContext,
                        .Execute = Edit(EViewportEditAction::Ungroup),
                        .CanExecute = CanEdit(EViewportEditAction::Ungroup)});
        Add("Actores", {.Id = "Actores.AlinearSuelo",
                        .Label = FARO_TEXT("Editor", "MenuAlinearSuelo", "Alinear con el &suelo"),
                        .Description = FARO_TEXT("Editor", "DescAlinearSuelo", "Baja o sube cada actor seleccionado hasta que su base toca el suelo (altura 0)."),
                        .DefaultChord = Chord(VK_END),
                        .Context = ViewportEditContext,
                        .Execute = Edit(EViewportEditAction::AlignToFloor),
                        .CanExecute = CanEdit(EViewportEditAction::AlignToFloor)});
        Add("Actores", {.Id = "Actores.AjustarSuperficie",
                        .Label = FARO_TEXT("Editor", "MenuAjustarSuperficie", "Ajustar a la su&perficie de debajo"),
                        .Description = FARO_TEXT("Editor", "DescAjustarSuperficie",
                                                 "Deja caer cada actor seleccionado hasta apoyarlo en el actor que tiene debajo o, si no hay ninguno, en el suelo."),
                        .DefaultChord = Chord(VK_END, Shift),
                        .Context = ViewportEditContext,
                        .Execute = Edit(EViewportEditAction::SnapToSurface),
                        .CanExecute = CanEdit(EViewportEditAction::SnapToSurface)});

        // Formas de colisión (09C): valen con el foco en el viewport o en el árbol.
        AddMenu("Actores", "Actores.Colision", FARO_TEXT("Editor", "MenuColision", "Co&lisión"));
        struct FCollisionEntry
        {
            const char* Id;
            FText Label;
            FText Description;
            EViewportEditAction Action;
        };
        const FCollisionEntry CollisionEntries[] = {
            {"Actores.Colision.Caja", FARO_TEXT("Editor", "MenuColisionCaja", "Añadir &caja"),
             FARO_TEXT("Editor", "DescColisionCaja", "Añade a cada actor seleccionado una caja de colisión del tamaño de su malla."),
             EViewportEditAction::AddBoxCollision},
            {"Actores.Colision.Esfera", FARO_TEXT("Editor", "MenuColisionEsfera", "Añadir &esfera"),
             FARO_TEXT("Editor", "DescColisionEsfera", "Añade a cada actor seleccionado una esfera de colisión tan ancha como el lado mayor de su malla."),
             EViewportEditAction::AddSphereCollision},
            {"Actores.Colision.Capsula", FARO_TEXT("Editor", "MenuColisionCapsula", "Añadir cá&psula"),
             FARO_TEXT("Editor", "DescColisionCapsula", "Añade a cada actor seleccionado una cápsula de colisión vertical que rodea su malla."),
             EViewportEditAction::AddCapsuleCollision},
            {"Actores.Colision.Quitar", FARO_TEXT("Editor", "MenuColisionQuitar", "&Quitar la colisión"),
             FARO_TEXT("Editor", "DescColisionQuitar", "Quita las formas de colisión de los actores seleccionados, salvo la que sea la pieza principal del actor."),
             EViewportEditAction::RemoveCollision},
        };
        for (const FCollisionEntry& Entry : CollisionEntries)
        {
            Add("Actores.Colision", {.Id = FName(Entry.Id),
                                     .Label = Entry.Label,
                                     .Description = Entry.Description,
                                     .Execute = Edit(Entry.Action),
                                     .CanExecute = CanEdit(Entry.Action),
                                     .DisabledText = Entry.Action == EViewportEditAction::RemoveCollision
                                                         ? FARO_TEXT("Editor", "ColisionNadaQueQuitar",
                                                                     "Lo seleccionado no tiene formas de colisión que se puedan quitar.")
                                                         : FARO_TEXT("Editor", "ColisionSinActor", "Selecciona antes un actor.")});
        }

        // Sonidos (10): igual que las formas de colisión.
        AddMenu("Actores", "Actores.Sonido", FARO_TEXT("Editor", "MenuSonido", "Son&ido"));
        const FCollisionEntry SoundEntries[] = {
            {"Actores.Sonido.Anadir", FARO_TEXT("Editor", "MenuSonidoAnadir", "Añadir &sonido..."),
             FARO_TEXT("Editor", "DescSonidoAnadir", "Pide un sonido o un Sound Cue y lo añade a cada actor seleccionado. Se ajusta en Detalles."),
             EViewportEditAction::AddSound},
            {"Actores.Sonido.Baliza", FARO_TEXT("Editor", "MenuSonidoBaliza", "Añadir &baliza"),
             FARO_TEXT("Editor", "DescSonidoBaliza",
                       "Añade a cada actor seleccionado una baliza: un aviso que suena cada cierto tiempo para poder ir hacia él de oído."),
             EViewportEditAction::AddBeacon},
            {"Actores.Sonido.Escuchar", FARO_TEXT("Editor", "MenuSonidoEscuchar", "&Escuchar o parar"),
             FARO_TEXT("Editor", "DescSonidoEscuchar", "Reproduce el sonido del actor principal como se oye desde la cámara o, si ya suena, lo para."),
             EViewportEditAction::ListenSound},
            {"Actores.Sonido.Quitar", FARO_TEXT("Editor", "MenuSonidoQuitar", "&Quitar los sonidos"),
             FARO_TEXT("Editor", "DescSonidoQuitar", "Quita los sonidos y las balizas de los actores seleccionados."), EViewportEditAction::RemoveSound},
        };
        for (const FCollisionEntry& Entry : SoundEntries)
        {
            Add("Actores.Sonido", {.Id = FName(Entry.Id),
                                   .Label = Entry.Label,
                                   .Description = Entry.Description,
                                   .Execute = Edit(Entry.Action),
                                   .CanExecute = CanEdit(Entry.Action),
                                   .DisabledText = Entry.Action == EViewportEditAction::AddSound || Entry.Action == EViewportEditAction::AddBeacon
                                                       ? FARO_TEXT("Editor", "SonidoSinActor", "Selecciona antes un actor.")
                                                       : FARO_TEXT("Editor", "SonidoNinguno", "Lo seleccionado no tiene sonidos.")});
        }

        // Ocultar y bloquear (07C): sobre lo seleccionado, esté el foco en el viewport o en el árbol.
        Commands.AddMenuSeparator("Actores");
        const auto OutlinerToggle = [&](const char* Id, FText Label, FText Description, FKeyChord DefaultChord, EOutlinerAction Action) {
            FCommandInfo Command = OutlinerCommand(Id, std::move(Label), std::move(Description), DefaultChord, Action,
                                                   FARO_TEXT("Editor", "OutSinActores", "Elige antes un actor o una carpeta con actores."));
            Command.Context = FName("Global");
            Command.Execute = [this, Action] {
                if (Context.OutlinerAction)
                {
                    Context.OutlinerAction(Action);
                }
            };
            Command.IsChecked = [this, Action] { return Context.IsOutlinerChecked && Context.IsOutlinerChecked(Action); };
            return Command;
        };
        Add("Actores", OutlinerToggle("Actores.Ocultar", FARO_TEXT("Editor", "MenuOcultarActor", "&Ocultar en la vista"),
                                      FARO_TEXT("Editor", "DescOcultarActor",
                                                "Oculta o vuelve a mostrar en la vista 3D lo seleccionado, con todo lo que cuelga de ello. Los ocultos siguen en el "
                                                "World Outliner."),
                                      Chord('H', Ctrl), EOutlinerAction::ToggleHidden));
        Add("Actores", OutlinerToggle("Actores.Bloquear", FARO_TEXT("Editor", "MenuBloquearActor", "&Bloquear"),
                                      FARO_TEXT("Editor", "DescBloquearActor",
                                                "Bloquea o desbloquea lo seleccionado: un actor bloqueado se puede elegir, pero no mover, editar ni eliminar."),
                                      Chord('L', Ctrl), EOutlinerAction::ToggleLocked));

        AddMenu(Root, "Construir", FARO_TEXT("Editor", "MenuConstruir", "&Construir"));
        Add("Construir", {.Id = "Construir.Todo",
                          .Label = FARO_TEXT("Editor", "MenuConstruirTodo", "&Construir todo"),
                          .Description = FARO_TEXT("Editor", "TbConstruirAyuda", "Construye iluminación, navegación y scripts."),
                          .Execute = NotYet("Construir.Todo")});
        // Probar el juego (14B).
        AddMenu(Root, "Juego", FARO_TEXT("Juego", "Menu", "&Juego"));
        RegisterPlayCommands();
        Commands.AddMenuSeparator("Juego");
        Add("Juego", {.Id = "Construir.JugarProyecto",
                          .Label = FARO_TEXT("Editor", "MenuJugarProyecto", "Jugar el &proyecto"),
                          .Description = FARO_TEXT("Editor", "DescJugarProyecto", "Abre el juego en su propia ventana, con el nivel guardado. Si hay cambios sin guardar, pregunta antes."),
                          .DefaultChord = Chord(VK_F5, Ctrl | Alt),
                          .Execute = [this] { PlayProject(); }});
        Commands.AddMenuSeparator("Juego");
        Add("Juego", {.Id = "Juego.Empaquetar",
                      .Label = FARO_TEXT("Empaquetar", "Menu", "&Empaquetar el juego..."),
                      .Description = FARO_TEXT("Empaquetar", "Desc", "Crea una carpeta con el juego terminado, que funciona en otro equipo sin instalar nada. Pide dónde dejarla y trabaja en segundo plano."),
                      .DefaultChord = Chord(VK_F5, Ctrl | Alt | Shift),
                      .Execute = [this] { PackageGame(); },
                      .CanExecute = [this] { return !PackageJob.IsRunning(); },
                      .DisabledText = FARO_TEXT("Empaquetar", "YaEmpaqueta", "Ya se está empaquetando. Se puede detener con Juego, Cancelar el empaquetado.")});
        Add("Juego", {.Id = "Juego.ProgresoEmpaquetado",
                      .Label = FARO_TEXT("Empaquetar", "MenuProgreso", "Leer el pr&ogreso del empaquetado"),
                      .Description = FARO_TEXT("Empaquetar", "DescProgreso", "Dice qué se está haciendo y qué porcentaje lleva."),
                      .DefaultChord = Chord(VK_F7, Ctrl | Alt | Shift),
                      .Execute = [this] { ReadPackageProgress(); },
                      .CanExecute = [this] { return PackageJob.IsRunning(); },
                      .DisabledText = FARO_TEXT("Empaquetar", "NoEmpaqueta", "No se está empaquetando nada.")});
        Add("Juego", {.Id = "Juego.CancelarEmpaquetado",
                      .Label = FARO_TEXT("Empaquetar", "MenuCancelar", "Ca&ncelar el empaquetado"),
                      .Description = FARO_TEXT("Empaquetar", "DescCancelar", "Detiene el empaquetado en marcha. Si había un paquete anterior, se queda como estaba."),
                      .Execute = [this] { PackageJob.Cancel(); },
                      .CanExecute = [this] { return PackageJob.IsRunning(); },
                      .DisabledText = FARO_TEXT("Empaquetar", "NoEmpaqueta", "No se está empaquetando nada.")});

        // Código C++ del juego (11A).
        AddMenu(Root, "Codigo", FARO_TEXT("Editor", "MenuCodigo", "Có&digo"));
        const FText NoGame = FARO_TEXT("Editor", "SinModulo", "Todavía no hay código del juego. Usa Código, Crear módulo de juego.");
        const FText NoErrors = FARO_TEXT("Editor", "SinErrores", "No hay errores de compilación.");
        Add("Codigo", {.Id = "Codigo.Recargar",
                       .Label = FARO_TEXT("Editor", "MenuRecargar", "&Compilar y recargar"),
                       .Description = FARO_TEXT("Editor", "DescRecargar",
                                                "Compila el código del juego y sustituye el que está en uso sin cerrar el editor. Los actores "
                                                "del nivel conservan sus valores."),
                       .DefaultChord = Chord(VK_F11, Ctrl | Alt),
                       .Execute = [this] { BuildGameCode(); },
                       .CanExecute = [this] { return !GameProject.empty() && !GameBuilder.IsRunning(); },
                       .DisabledText = FARO_TEXT("Editor", "RecargarNo",
                                                 "No se puede compilar: o no hay código del juego, que se crea en Código, Crear módulo de juego, o ya "
                                                 "se está compilando.")});
        Add("Codigo", {.Id = "Codigo.Cancelar",
                       .Label = FARO_TEXT("Editor", "MenuCancelarCompilacion", "Ca&ncelar la compilación"),
                       .Description = FARO_TEXT("Editor", "DescCancelarCompilacion", "Detiene la compilación en marcha y deja el código que ya estaba cargado."),
                       .Execute = [this] { GameBuilder.Cancel(); },
                       .CanExecute = [this] { return GameBuilder.IsRunning(); },
                       .DisabledText = FARO_TEXT("Editor", "SinCompilacion", "No se está compilando nada.")});
        Commands.AddMenuSeparator("Codigo");
        Add("Codigo", {.Id = "Codigo.ErrorSiguiente",
                       .Label = FARO_TEXT("Editor", "MenuErrorSiguiente", "Error &siguiente"),
                       .Description = FARO_TEXT("Editor", "DescErrorSiguiente",
                                                "Va en el Output Log al siguiente error de compilación y lo lee: archivo, línea y mensaje."),
                       .DefaultChord = Chord(VK_F8),
                       .Execute = [this] { GoToBuildError(1); },
                       .CanExecute = [this] { return !BuildErrors.empty(); },
                       .DisabledText = NoErrors});
        Add("Codigo", {.Id = "Codigo.ErrorAnterior",
                       .Label = FARO_TEXT("Editor", "MenuErrorAnterior", "Error &anterior"),
                       .Description = FARO_TEXT("Editor", "DescErrorAnterior",
                                                "Va en el Output Log al error de compilación anterior y lo lee: archivo, línea y mensaje."),
                       .DefaultChord = Chord(VK_F8, Shift),
                       .Execute = [this] { GoToBuildError(-1); },
                       .CanExecute = [this] { return !BuildErrors.empty(); },
                       .DisabledText = NoErrors});
        Commands.AddMenuSeparator("Codigo");
        Add("Codigo", {.Id = "Codigo.CrearModulo",
                       .Label = FARO_TEXT("Editor", "MenuCrearModulo", "Crear &módulo de juego..."),
                       .Description = FARO_TEXT("Editor", "DescCrearModulo",
                                                "Crea en la carpeta Game un proyecto de C++ para el juego, con un actor de ejemplo."),
                       .Execute = [this] { CreateGameCode(); },
                       .CanExecute = [this] { return GameProject.empty(); },
                       .DisabledText = FARO_TEXT("Editor", "YaHayModulo", "Ya hay un módulo de juego en la carpeta Game.")});
        Add("Codigo", {.Id = "Codigo.Abrir",
                       .Label = FARO_TEXT("Editor", "MenuAbrirCodigo", "Abrir en &Visual Studio"),
                       .Description = FARO_TEXT("Editor", "DescAbrirCodigo", "Abre el código del juego para editarlo."),
                       .Execute = [this] { OpenGameCode(); },
                       .CanExecute = [this] { return !GameProject.empty(); },
                       .DisabledText = NoGame});

        RegisterGraphCommands();
        RegisterWidgetCommands();
        RegisterAnimationCommands();
        RegisterEffectCommands();
        RegisterSequencerCommands();

        AddMenu(Root, "Herramientas", FARO_TEXT("Editor", "MenuHerramientas", "&Herramientas"));
        Add("Herramientas", {.Id = "Herramientas.Paleta",
                             .Label = FARO_TEXT("Editor", "MenuPaleta", "&Paleta de comandos..."),
                             .Description = FARO_TEXT("Editor", "DescPaleta", "Busca cualquier orden del editor por su nombre y la ejecuta."),
                             .DefaultChord = Chord('P', Ctrl | Shift),
                             .Execute = [this] { OpenCommandPalette(); }});
        Add("Herramientas", {.Id = "Herramientas.Validar",
                             .Label = FARO_TEXT("Editor", "MenuValidar", "Comprobar la &accesibilidad del proyecto"),
                             .Description = FARO_TEXT("Editor", "DescValidar",
                                                      "Busca en las interfaces, los controles y los niveles guardados widgets sin nombre, textos con poco contraste, "
                                                      "acciones que no se pueden cambiar de tecla, metas que no se oyen y sonidos sin subtítulo, y enseña un informe."),
                             .DefaultChord = Chord(VK_F7, Ctrl),
                             .Execute = [this] { ValidateAccessibility(); }});
        RegisterProfilerCommands();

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

        // Menú contextual del viewport (06A): clic derecho sin arrastrar, Mayús+F10 o tecla
        // Aplicación. Primero lo de editar; después, lo mismo que el de los demás paneles.
        Commands.AddMenu("Viewport", FText());
        Commands.AddMenuCommand("Viewport", "Actores.CrearMalla");
        Commands.AddMenuCommand("Viewport", "Editar.Eliminar");
        Commands.AddMenuSeparator("Viewport");
        Commands.AddMenuCommand("Viewport", "Editar.SeleccionarTodo");
        Commands.AddMenuCommand("Viewport", "Editar.Deseleccionar");
        Commands.AddMenuCommand("Viewport", "Editar.SeleccionMultiple");
        Commands.AddMenuCommand("Viewport", "Editar.ActorSiguiente");
        Commands.AddMenuCommand("Viewport", "Editar.ActorAnterior");
        Commands.AddMenuCommand("Viewport", "Actores.Encuadrar");
        Commands.AddMenuCommand("Viewport", "Actores.Ocultar");
        Commands.AddMenuCommand("Viewport", "Actores.Bloquear");
        Commands.AddSubmenu("Viewport", "Actores.Colision");
        Commands.AddSubmenu("Viewport", "Actores.Sonido");
        Commands.AddSubmenu("Viewport", "Editar.Transformar");
        Commands.AddSubmenu("Viewport", "Ver.Camara");
        Commands.AddMenuSeparator("Viewport");
        Commands.AddSubmenu("Viewport", "Ver.Mover");
        Commands.AddMenuCommand("Viewport", "Ver.OcultarActivo");
        Commands.AddSubmenu("Viewport", "Ver.Tamano");
        Commands.AddMenuSeparator("Viewport");
        Commands.AddMenuCommand("Viewport", "Herramientas.Paleta");

        // Menú contextual del World Outliner (07C): actúa sobre lo seleccionado en el árbol.
        Commands.AddMenu("Outliner", FText());
        for (const char* Id : {"Outliner.Renombrar", "Outliner.Cortar", "Outliner.Pegar", "Outliner.SacarARaiz"})
        {
            Commands.AddMenuCommand("Outliner", Id);
        }
        Commands.AddMenuSeparator("Outliner");
        Commands.AddMenuCommand("Outliner", "Editar.SeleccionMultiple");
        Commands.AddMenuCommand("Outliner", "Actores.Ocultar");
        Commands.AddMenuCommand("Outliner", "Actores.Bloquear");
        Commands.AddSubmenu("Outliner", "Actores.Colision");
        Commands.AddSubmenu("Outliner", "Actores.Sonido");
        Commands.AddMenuCommand("Outliner", "Actores.Encuadrar");
        Commands.AddMenuCommand("Outliner", "Actores.Duplicar");
        Commands.AddMenuSeparator("Outliner");
        Commands.AddMenuCommand("Outliner", "Outliner.CarpetaNueva");
        Commands.AddMenuCommand("Outliner", "Outliner.Eliminar");
        Commands.AddMenuSeparator("Outliner");
        Commands.AddSubmenu("Outliner", "Ver.Mover");
        Commands.AddMenuCommand("Outliner", "Ver.OcultarActivo");
        Commands.AddSubmenu("Outliner", "Ver.Tamano");
        Commands.AddMenuSeparator("Outliner");
        Commands.AddMenuCommand("Outliner", "Herramientas.Paleta");

        // Menú contextual del Content Browser (08B): actúa sobre lo elegido en la lista o en el árbol.
        Commands.AddMenu("ContentBrowser", FText());
        for (const char* Id : {"Contenido.Colocar", "Contenido.Referencias", "Contenido.Reimportar", "", "Contenido.Escuchar",
                               "Contenido.DescribirSonido", "Contenido.EditarCue", "Contenido.CueNuevo", "", "Contenido.EditarGrafo", "Contenido.GrafoNuevo", "Contenido.EditarInterfaz", "Contenido.InterfazNueva", "Contenido.EditarAnimacion", "Contenido.AnimacionNueva", "Contenido.EditarEfecto", "Contenido.EfectoNuevo", "Contenido.EditarCinematica", "Contenido.CinematicaNueva", "", "Contenido.Renombrar", "Contenido.Mover",
                               "Contenido.Eliminar", "Contenido.CarpetaNueva", "", "Contenido.AnadirColeccion", "Contenido.QuitarColeccion",
                               "Contenido.EliminarColeccion", "", "Contenido.Buscar", "Contenido.Cuadricula", "Contenido.Subir", "Contenido.Actualizar",
                               "Archivo.Importar", ""})
        {
            if (*Id == '\0')
            {
                Commands.AddMenuSeparator("ContentBrowser");
            }
            else
            {
                Commands.AddMenuCommand("ContentBrowser", Id);
            }
        }
        Commands.AddSubmenu("ContentBrowser", "Ver.Mover");
        Commands.AddMenuCommand("ContentBrowser", "Ver.OcultarActivo");
        Commands.AddSubmenu("ContentBrowser", "Ver.Tamano");
        Commands.AddMenuSeparator("ContentBrowser");
        Commands.AddMenuCommand("ContentBrowser", "Herramientas.Paleta");

        // Menú contextual del Historial (07B): actúa sobre el punto pulsado o elegido.
        Commands.AddMenu("History", FText());
        Commands.AddMenuCommand("History", "Editar.IrAPuntoHistorial");
        Commands.AddMenuCommand("History", "Editar.Deshacer");
        Commands.AddMenuCommand("History", "Editar.Rehacer");
        Commands.AddMenuSeparator("History");
        Commands.AddSubmenu("History", "Ver.Mover");
        Commands.AddMenuCommand("History", "Ver.OcultarActivo");
        Commands.AddSubmenu("History", "Ver.Tamano");
        Commands.AddMenuSeparator("History");
        Commands.AddMenuCommand("History", "Herramientas.Paleta");

        BuildGraphContextMenu();
        BuildWidgetContextMenu();
        BuildAnimationContextMenu();
        BuildEffectContextMenu();
        BuildSequencerContextMenu();
        BuildProfilerContextMenu();

        // Menú contextual de Detalles (07A): actúa sobre la fila pulsada o con el foco.
        Commands.AddMenu("Details", FText());
        Commands.AddMenuCommand("Details", "Detalles.Cortar");
        Commands.AddMenuCommand("Details", "Detalles.Copiar");
        Commands.AddMenuCommand("Details", "Detalles.Pegar");
        Commands.AddMenuSeparator("Details");
        Commands.AddMenuCommand("Details", "Detalles.Restablecer");
        Commands.AddMenuSeparator("Details");
        Commands.AddMenuCommand("Details", "Detalles.Buscar");
        Commands.AddMenuCommand("Details", "Detalles.SoloModificadas");
        Commands.AddMenuCommand("Details", "Detalles.PlegarTodo");
        Commands.AddMenuCommand("Details", "Detalles.DesplegarTodo");
        Commands.AddMenuSeparator("Details");
        Commands.AddSubmenu("Details", "Ver.Mover");
        Commands.AddMenuCommand("Details", "Ver.OcultarActivo");
        Commands.AddSubmenu("Details", "Ver.Tamano");
        Commands.AddMenuSeparator("Details");
        Commands.AddMenuCommand("Details", "Herramientas.Paleta");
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
                // Igual en la versión 2 con "Grafo.Conectar = Ctrl+Enter" (etapa 11D).
                std::erase_if(Settings.Bindings,
                              [&Settings](const FShortcutBinding& Binding)
                              {
                                  return (Settings.Version < 2 && Binding.Command == FString("Ayuda.Atajos") && Binding.Chord == FString("F1")) ||
                                         (Binding.Command == FString("Grafo.Conectar") && Binding.Chord == FString("Ctrl+Enter"));
                              });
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

    std::wstring FEditorMainWindow::MakeMenuText(int32 Index) const
    {
        const FCommand& Command = Commands.Get(Index);
        std::string Label(Command.Label.ToString().View());
        if (const FString Subject = Command.Subject ? Command.Subject() : FString(); !Subject.IsEmpty())
        {
            Label += ": ";
            for (const char Character : Subject.View())
            {
                Label += Character;
                if (Character == '&')
                {
                    Label += '&'; // en un menú, un & suelto sería una letra de acceso
                }
            }
        }
        if (Command.Chord.IsValid())
        {
            Label += '\t';
            Label += Command.Chord.ToDisplayString().View();
        }
        return FString(std::move(Label)).ToWide();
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
                AppendMenuW(Handle, MF_STRING, static_cast<UINT_PTR>(CommandIdBase + Item.Command), MakeMenuText(Item.Command).c_str());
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
            if (Commands.Get(Index).Subject)
            {
                std::wstring Text = MakeMenuText(Index);
                MENUITEMINFOW Info = {};
                Info.cbSize = sizeof(Info);
                Info.fMask = MIIM_STRING;
                Info.dwTypeData = Text.data();
                SetMenuItemInfoW(Menu, static_cast<UINT>(Position), TRUE, &Info);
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
            const FText Reason = Index >= 0 && Index < Commands.Num() ? Commands.Get(Index).DisabledText : FText();
            const FString Now = Index >= 0 && Index < Commands.Num() && Commands.Get(Index).DisabledReason ? Commands.Get(Index).DisabledReason() : FString();
            Notify({.Text = !Now.IsEmpty()      ? Now
                            : !Reason.IsEmpty() ? Reason.ToString()
                                              : FormatText(FARO_TEXT("Editor", "OrdenNoHabilitada", "«{}» no está disponible ahora."),
                                                           Commands.GetDisplayPath(Index)),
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

    void FEditorMainWindow::ValidateAccessibility()
    {
        const FValidationReport Report = ValidateProject(Assets, GetInputConfigFile(), Project.File.empty() ? nullptr : &Project);
        CollectGarbage(); // las interfaces leídas ya no hacen falta
        const FString Summary = Report.Summarize();
        FARO_LOG(LogEditor, Log, "{}", Summary);
        // Primero el resultado: el visor se abre encima y se recorre con las flechas.
        Notify({.Text = Summary,
                .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                .Cue = Report.GetErrorCount() > 0 ? AccessibilityKit::EAnnounceCue::Error
                       : Report.Issues.empty()    ? AccessibilityKit::EAnnounceCue::Success
                                                  : AccessibilityKit::EAnnounceCue::Warning});
        ShowTextViewer(Hwnd, FARO_TEXT("Validador", "Titulo", "Informe de accesibilidad").ToString(), Report.ToText(), Font, Context.DpiScale);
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

        // Las teclas del juego, que cambian con el nivel y con lo que haya elegido quien juega.
        if (PlayView && IsPlayFocused())
        {
            AddParagraph(PlayView->DescribeControls().View());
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
        const HWND Previous = GetFocus();
        const FEditorPreferences Before = Preferences;
        const TSettingsObject<UEditorSettings> Settings;
        Settings->Values = Preferences;
        FSettingsDialogDesc Desc;
        Desc.Title = FARO_TEXT("Ajustes", "TituloEditor", "Preferencias del editor").ToString();
        Desc.Object = Settings.Get();
        Desc.GetChoices = [Faces = EnumerateFontFaces()](const FDetailsRow& Row) { return GetEditorSettingChoices(Row.GetLeaf(), Faces); };
        Desc.Apply = [this, &Settings]
        {
            Settings->Values.Sanitize();
            Preferences = Settings->Values;
            ApplyPreferences();
        };
        Desc.GetFont = [this] { return Font; };
        Desc.ExtraLabel = FARO_TEXT("Editor", "PrefVolumen", "Vol&umen...");
        Desc.ExtraHelp = FARO_TEXT("Editor", "PrefVolumenAyuda",
                                   "Volumen de la música, los efectos, la voz, la interfaz y los avisos de accesibilidad. Se guarda "
                                   "aparte y vale también para el juego.").ToString();
        Desc.Extra = [this](HWND Owner) { OpenVolume(Owner); };
        if (!RunSettingsDialog(Hwnd, Font, Desc))
        {
            // Lo que se haya probado con Aplicar se deshace. Sin cambios no se rehace la ventana entera.
            if (FJsonSerializer::ToString(Before) != FJsonSerializer::ToString(Preferences))
            {
                Preferences = Before;
                ApplyPreferences();
            }
        }
        else
        {
            SavePreferences();
            Notify({.Text = FARO_TEXT("Editor", "PrefGuardadas", "Preferencias guardadas.").ToString(),
                    .Cue = AccessibilityKit::EAnnounceCue::Success});
        }
        if (Previous != nullptr && IsWindow(Previous) && IsWindowVisible(Previous))
        {
            SetFocus(Previous);
        }
    }

    void FEditorMainWindow::RegisterViewportVisualCommands()
    {
        // Mismo patrón que RegisterCommands: registrar y añadir al final del menú.
        const auto Add = [this](FName Menu, FCommandInfo Info)
        {
            const FName Id = Info.Id;
            Commands.Register(std::move(Info));
            Commands.AddMenuCommand(Menu, Id);
        };
        const auto ApplyVisual = [this](const FString& Text) {
            PendingPreferencesSaveAt = FPlatformTime::Seconds() + 0.4;
            if (Context.RedrawViewport)
            {
                Context.RedrawViewport();
            }
            Context.Announce({.Text = Text,
                              .Importance = AccessibilityKit::EAnnounceImportance::Normal,
                              .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                              .ActivityId = "Faro.ModoVisual"});
        };

        // Alto contraste efectivo (el propio o el de Windows): con él no hay luces, sombras, cielo
        // ni corrección de daltonismo. Las órdenes lo dicen en vez de afirmar un efecto que no se ve.
        const auto IsViewportHighContrast = [this] {
            return FSystemSettings::Get().IsHighContrast() || Preferences.ViewportContrast != EViewportContrastMode::Off;
        };
        const auto NoEffectInContrast = [IsViewportHighContrast](const FString& Text, bool bEnabled) {
            return bEnabled && IsViewportHighContrast()
                       ? FString::Printf("{} {}", Text,
                                         FARO_TEXT("Editor", "SinEfectoAltoContraste", "No se nota mientras el alto contraste esté activo.")
                                             .ToString())
                       : Text;
        };

        // --- Alto contraste del viewport -------------------------------------------------------
        const auto ContrastName = [](EViewportContrastMode Mode) {
            switch (Mode)
            {
            case EViewportContrastMode::Contours:
                return FARO_TEXT("Editor", "ContrasteContornos", "contornos").ToString();
            case EViewportContrastMode::Silhouettes:
                return FARO_TEXT("Editor", "ContrasteSiluetas", "siluetas").ToString();
            case EViewportContrastMode::Off:
            default:
                return FARO_TEXT("Editor", "ContrasteDesactivado", "desactivado").ToString();
            }
        };
        const auto SetContrast = [this, ApplyVisual, ContrastName](EViewportContrastMode Mode) {
            Preferences.ViewportContrast = Mode;
            FString Text = FormatText(FARO_TEXT("Editor", "AnuncioContraste", "Alto contraste del viewport: {}."), ContrastName(Mode));
            if (Mode == EViewportContrastMode::Off && FSystemSettings::Get().IsHighContrast())
            {
                Text = FString::Printf("{} {}", Text,
                                       FARO_TEXT("Editor", "ContrasteSistemaSigue",
                                                 "El alto contraste de Windows sigue activo y mantiene los contornos.")
                                           .ToString());
            }
            ApplyVisual(Text);
        };
        Add("Ver.Visual", {.Id = "Visual.Contraste",
                           .Label = FARO_TEXT("Editor", "MenuContrasteSiguiente", "Siguiente modo de alto &contraste"),
                           .Description = FARO_TEXT("Editor", "DescContrasteSiguiente",
                                                    "Pasa por los modos de alto contraste del viewport: desactivado, contornos y siluetas."),
                           .DefaultChord = Chord('C', Ctrl | Shift),
                           .Execute = [this, SetContrast] {
                               SetContrast(static_cast<EViewportContrastMode>((static_cast<int>(Preferences.ViewportContrast) + 1) % 3));
                           }});
        struct FContrastEntry
        {
            const char* Id;
            FText Label;
            FText Description;
            EViewportContrastMode Mode;
        };
        const FContrastEntry ContrastEntries[] = {
            {"Visual.Contraste.Desactivado", FARO_TEXT("Editor", "MenuContrasteNo", "Alto contraste &desactivado"),
             FARO_TEXT("Editor", "DescContrasteNo", "Colores normales de la escena (salvo si Windows tiene el alto contraste activo)."),
             EViewportContrastMode::Off},
            {"Visual.Contraste.Contornos", FARO_TEXT("Editor", "MenuContrasteContornos", "Alto contraste con c&ontornos"),
             FARO_TEXT("Editor", "DescContrasteContornos",
                       "Solo los colores de primer plano y fondo: cada objeto con un contorno y sus zonas claras resaltadas."),
             EViewportContrastMode::Contours},
            {"Visual.Contraste.Siluetas", FARO_TEXT("Editor", "MenuContrasteSiluetas", "Alto contraste con s&iluetas"),
             FARO_TEXT("Editor", "DescContrasteSiluetas", "Cada objeto relleno del color de primer plano sobre el fondo, sin detalles."),
             EViewportContrastMode::Silhouettes},
        };
        for (const FContrastEntry& Entry : ContrastEntries)
        {
            Add("Ver.Visual", {.Id = FName(Entry.Id),
                               .Label = Entry.Label,
                               .Description = Entry.Description,
                               .Execute = [SetContrast, Mode = Entry.Mode] { SetContrast(Mode); },
                               .IsChecked = [this, Mode = Entry.Mode] { return Preferences.ViewportContrast == Mode; }});
        }
        Commands.AddMenuSeparator("Ver.Visual");

        // --- Daltonismo ----------------------------------------------------------------------
        const auto ColorVisionName = [](EViewportColorVision Vision) {
            switch (Vision)
            {
            case EViewportColorVision::Protanopia:
                return FARO_TEXT("Editor", "DaltonismoProtanopia", "protanopía (sin rojo)").ToString();
            case EViewportColorVision::Deuteranopia:
                return FARO_TEXT("Editor", "DaltonismoDeuteranopia", "deuteranopía (sin verde)").ToString();
            case EViewportColorVision::Tritanopia:
                return FARO_TEXT("Editor", "DaltonismoTritanopia", "tritanopía (sin azul)").ToString();
            case EViewportColorVision::None:
            default:
                return FARO_TEXT("Editor", "DaltonismoNinguno", "ninguno").ToString();
            }
        };
        const auto AnnounceColorVision = [this, ApplyVisual, ColorVisionName, NoEffectInContrast] {
            if (Preferences.ViewportColorVision == EViewportColorVision::None)
            {
                ApplyVisual(FARO_TEXT("Editor", "AnuncioDaltonismoNo", "Filtro de daltonismo desactivado.").ToString());
                return;
            }
            const FString Filter = Preferences.ViewportColorFilter == EViewportColorFilter::Correct
                                       ? FARO_TEXT("Editor", "DaltonismoCorreccion", "corrección").ToString()
                                       : FARO_TEXT("Editor", "DaltonismoSimulacion", "simulación").ToString();
            // La corrección no se aplica con alto contraste (cambiaría los colores del sistema).
            ApplyVisual(NoEffectInContrast(FormatText(FARO_TEXT("Editor", "AnuncioDaltonismo", "Filtro de daltonismo: {}, {}."),
                                                      ColorVisionName(Preferences.ViewportColorVision), Filter),
                                           Preferences.ViewportColorFilter == EViewportColorFilter::Correct));
        };
        Add("Ver.Visual", {.Id = "Visual.Daltonismo",
                           .Label = FARO_TEXT("Editor", "MenuDaltonismoSiguiente", "Siguiente &filtro de daltonismo"),
                           .Description = FARO_TEXT("Editor", "DescDaltonismoSiguiente",
                                                    "Pasa por ninguno, protanopía, deuteranopía y tritanopía."),
                           // Ctrl+Mayús+D es «Describir escena» (06C): el daltonismo pasa a la K.
                           .DefaultChord = Chord('K', Ctrl | Shift),
                           .Execute = [this, AnnounceColorVision] {
                               Preferences.ViewportColorVision =
                                   static_cast<EViewportColorVision>((static_cast<int>(Preferences.ViewportColorVision) + 1) % 4);
                               AnnounceColorVision();
                           }});
        struct FVisionEntry
        {
            const char* Id;
            FText Label;
            EViewportColorVision Vision;
        };
        const FVisionEntry VisionEntries[] = {
            {"Visual.Daltonismo.Ninguno", FARO_TEXT("Editor", "MenuDaltonismoNinguno", "Daltonismo: &ninguno"), EViewportColorVision::None},
            {"Visual.Daltonismo.Protanopia", FARO_TEXT("Editor", "MenuDaltonismoProtanopia", "Daltonismo: &protanopía (rojo)"),
             EViewportColorVision::Protanopia},
            {"Visual.Daltonismo.Deuteranopia", FARO_TEXT("Editor", "MenuDaltonismoDeuteranopia", "Daltonismo: d&euteranopía (verde)"),
             EViewportColorVision::Deuteranopia},
            {"Visual.Daltonismo.Tritanopia", FARO_TEXT("Editor", "MenuDaltonismoTritanopia", "Daltonismo: &tritanopía (azul)"),
             EViewportColorVision::Tritanopia},
        };
        for (const FVisionEntry& Entry : VisionEntries)
        {
            Add("Ver.Visual", {.Id = FName(Entry.Id),
                               .Label = Entry.Label,
                               .Description = FARO_TEXT("Editor", "DescDaltonismoTipo",
                                                        "Simula o corrige ese tipo de daltonismo en la imagen del viewport."),
                               .Execute = [this, AnnounceColorVision, Vision = Entry.Vision] {
                                   Preferences.ViewportColorVision = Vision;
                                   AnnounceColorVision();
                               },
                               .IsChecked = [this, Vision = Entry.Vision] { return Preferences.ViewportColorVision == Vision; }});
        }
        Add("Ver.Visual", {.Id = "Visual.Daltonismo.Corregir",
                           .Label = FARO_TEXT("Editor", "MenuDaltonismoCorregir", "Co&rregir el daltonismo en vez de simularlo"),
                           .Description = FARO_TEXT("Editor", "DescDaltonismoCorregir",
                                                    "Simular muestra la escena como la ve una persona daltónica (para revisar un "
                                                    "diseño); corregir desplaza los colores que no distingue a otros que sí."),
                           .Execute = [this, AnnounceColorVision] {
                               Preferences.ViewportColorFilter = Preferences.ViewportColorFilter == EViewportColorFilter::Correct
                                                                     ? EViewportColorFilter::Simulate
                                                                     : EViewportColorFilter::Correct;
                               AnnounceColorVision();
                           },
                           .IsChecked = [this] { return Preferences.ViewportColorFilter == EViewportColorFilter::Correct; }});
        Commands.AddMenuSeparator("Ver.Visual");

        // --- Grosor de líneas --------------------------------------------------------------
        const auto ChangeLines = [this, ApplyVisual](int32 Delta) {
            Preferences.ViewportLinePixels = std::clamp(Preferences.ViewportLinePixels + Delta, MinViewportLinePixels, MaxViewportLinePixels);
            FString Text = FormatText(FARO_TEXT("Editor", "AnuncioGrosor", "Grosor de contornos y líneas: {} píxeles."),
                                      Preferences.ViewportLinePixels);
            if (Preferences.ViewportLinePixels == MaxViewportLinePixels || Preferences.ViewportLinePixels == MinViewportLinePixels)
            {
                Text = FString::Printf("{} {}", Text,
                                       Preferences.ViewportLinePixels == MaxViewportLinePixels
                                           ? FARO_TEXT("Editor", "GrosorMaximo", "Es el máximo.").ToString()
                                           : FARO_TEXT("Editor", "GrosorMinimo", "Es el mínimo.").ToString());
            }
            ApplyVisual(Text);
        };
        Add("Ver.Visual", {.Id = "Visual.LineasMas",
                           .Label = FARO_TEXT("Editor", "MenuLineasMas", "Líneas más &gruesas"),
                           .Description = FARO_TEXT("Editor", "DescLineasMas",
                                                    "Engrosa un píxel los contornos de alto contraste y las líneas del viewport (hasta 8)."),
                           .DefaultChord = Chord(VK_OEM_PLUS, Ctrl | Shift),
                           .bAllowRepeat = true,
                           .Execute = [ChangeLines] { ChangeLines(1); }});
        Add("Ver.Visual", {.Id = "Visual.LineasMenos",
                           .Label = FARO_TEXT("Editor", "MenuLineasMenos", "Líneas más fin&as"),
                           .Description = FARO_TEXT("Editor", "DescLineasMenos",
                                                    "Adelgaza un píxel los contornos de alto contraste y las líneas del viewport (hasta 1)."),
                           .DefaultChord = Chord(VK_OEM_MINUS, Ctrl | Shift),
                           .bAllowRepeat = true,
                           .Execute = [ChangeLines] { ChangeLines(-1); }});
        Commands.AddMenuSeparator("Ver.Visual");

        // --- Anti-parpadeo, sombras, cielo ------------------------------------------------
        Add("Ver.Visual", {.Id = "Visual.AntiParpadeo",
                           .Label = FARO_TEXT("Editor", "MenuAntiParpadeo", "Anti-parpadeo (&brillo gradual)"),
                           .Description = FARO_TEXT("Editor", "DescAntiParpadeo",
                                                    "Limita lo rápido que cambia el brillo de la imagen: ningún destello ni corte "
                                                    "brusco, a cambio de fundidos cortos al mover la cámara."),
                           .DefaultChord = Chord('B', Ctrl | Shift),
                           .Execute = [this, ApplyVisual] {
                               Preferences.bViewportAntiFlicker = !Preferences.bViewportAntiFlicker;
                               ApplyVisual(Preferences.bViewportAntiFlicker
                                               ? FARO_TEXT("Editor", "AntiParpadeoSi", "Anti-parpadeo activado: el brillo cambia de forma gradual.")
                                                     .ToString()
                                               : FARO_TEXT("Editor", "AntiParpadeoNo", "Anti-parpadeo desactivado.").ToString());
                           },
                           .IsChecked = [this] { return Preferences.bViewportAntiFlicker; }});
        Add("Ver.Visual", {.Id = "Visual.Sombras",
                           .Label = FARO_TEXT("Editor", "MenuSombras", "&Sombras"),
                           .Description = FARO_TEXT("Editor", "DescSombras", "Muestra u oculta la sombra que proyecta el sol."),
                           .Execute = [this, ApplyVisual, NoEffectInContrast] {
                               Preferences.bViewportShadows = !Preferences.bViewportShadows;
                               ApplyVisual(NoEffectInContrast(Preferences.bViewportShadows
                                                                  ? FARO_TEXT("Editor", "SombrasSi", "Sombras activadas.").ToString()
                                                                  : FARO_TEXT("Editor", "SombrasNo", "Sombras desactivadas.").ToString(),
                                                              Preferences.bViewportShadows));
                           },
                           .IsChecked = [this] { return Preferences.bViewportShadows; }});
        Add("Ver.Visual", {.Id = "Visual.CieloNiebla",
                           .Label = FARO_TEXT("Editor", "MenuCieloNiebla", "Cie&lo y niebla"),
                           .Description = FARO_TEXT("Editor", "DescCieloNiebla",
                                                    "Muestra el cielo de fondo, el suelo y la niebla de la distancia, o solo el objeto sobre un fondo liso."),
                           .Execute = [this, ApplyVisual, NoEffectInContrast] {
                               Preferences.bViewportSkyAndFog = !Preferences.bViewportSkyAndFog;
                               ApplyVisual(NoEffectInContrast(Preferences.bViewportSkyAndFog
                                                                  ? FARO_TEXT("Editor", "CieloSi", "Cielo y niebla activados.").ToString()
                                                                  : FARO_TEXT("Editor", "CieloNo", "Cielo y niebla desactivados: fondo liso.")
                                                                        .ToString(),
                                                              Preferences.bViewportSkyAndFog));
                           },
                           .IsChecked = [this] { return Preferences.bViewportSkyAndFog; }});
        Add("Ver.Visual", {.Id = "Visual.Colisiones",
                           .Label = FARO_TEXT("Editor", "MenuColisiones", "&Ver contornos de colisión"),
                           .Description = FARO_TEXT("Editor", "DescColisiones",
                                                    "Muestra u oculta las formas de colisión: con trazo continuo, las que bloquean al jugador; a rayas, las "
                                                    "que solo lo detectan; con puntos, las que no le afectan."),
                           .DefaultChord = Chord('X', Ctrl | Shift),
                           .Execute = [this, ApplyVisual] {
                               Preferences.bViewportCollision = !Preferences.bViewportCollision;
                               ApplyVisual(Preferences.bViewportCollision
                                               ? FARO_TEXT("Editor", "ColisionesSi", "Contornos de colisión visibles.").ToString()
                                               : FARO_TEXT("Editor", "ColisionesNo", "Contornos de colisión ocultos.").ToString());
                           },
                           .IsChecked = [this] { return Preferences.bViewportCollision; }});
        Commands.AddMenuSeparator("Ver.Visual");
        Add("Ver.Visual", {.Id = "Visual.Rendimiento",
                           .Label = FARO_TEXT("Editor", "MenuRendimiento", "Anunciar rendi&miento"),
                           .Description = FARO_TEXT("Editor", "DescRendimiento",
                                                    "Dice cuántos fotogramas por segundo dibuja el viewport y cuánto tarda cada uno."),
                           .DefaultChord = Chord('R', Ctrl | Shift),
                           .Execute =
                               [this]
                           {
                               if (Context.DescribeViewportPerformance)
                               {
                                   // La medida bloquea un momento (como mucho unos 2 s): se avisa antes.
                                   Context.Announce({.Text = FARO_TEXT("Editor", "RendimientoMidiendo", "Midiendo el rendimiento…").ToString(),
                                                     .ActivityId = "Faro.RendimientoInicio"});
                                   Context.Announce({.Text = Context.DescribeViewportPerformance(),
                                                     .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                                     .ActivityId = "Faro.Rendimiento"});
                               }
                           },
                           .CanExecute = [this] { return static_cast<bool>(Context.DescribeViewportPerformance); }});

        // Sonidos del viewport (06C). Solo suenan con los sonidos de interfaz activados; si están
        // apagados, la orden lo dice en vez de prometer algo que no se va a oír.
        struct FSoundEntry
        {
            const char* Id;
            FText Label;
            FText Description;
            FText On;
            FText Off;
            bool FEditorPreferences::*Flag;
        };
        const FSoundEntry Sounds[] = {
            {"Sonidos.Rejilla", FARO_TEXT("Editor", "MenuSonidoRejilla", "Tono al ajustar a la &rejilla"),
             FARO_TEXT("Editor", "DescSonidoRejilla", "Suena un tono corto cada vez que el gizmo salta al siguiente paso de la rejilla."),
             FARO_TEXT("Editor", "SonidoRejillaSi", "Tono de rejilla activado."),
             FARO_TEXT("Editor", "SonidoRejillaNo", "Tono de rejilla desactivado."), &FEditorPreferences::bViewportSnapSound},
            {"Sonidos.Solape", FARO_TEXT("Editor", "MenuSonidoSolape", "Aviso de &solape"),
             FARO_TEXT("Editor", "DescSonidoSolape", "Suena un tono grave cuando el actor movido empieza a meterse dentro de otro."),
             FARO_TEXT("Editor", "SonidoSolapeSi", "Aviso de solape activado."),
             FARO_TEXT("Editor", "SonidoSolapeNo", "Aviso de solape desactivado."), &FEditorPreferences::bViewportOverlapSound},
            {"Sonidos.Espacial", FARO_TEXT("Editor", "MenuSonidoEspacial", "Sonido &espacial de la selección"),
             FARO_TEXT("Editor", "DescSonidoEspacial",
                       "Al cambiar la selección suena un tono a la izquierda o a la derecha, más agudo si está por encima de la "
                       "cámara y más grave y bajo si está detrás o lejos."),
             FARO_TEXT("Editor", "SonidoEspacialSi", "Sonido espacial activado."),
             FARO_TEXT("Editor", "SonidoEspacialNo", "Sonido espacial desactivado."), &FEditorPreferences::bViewportSpatialSound},
        };
        for (const FSoundEntry& Entry : Sounds)
        {
            Add("Ver.Sonidos", {.Id = FName(Entry.Id),
                                .Label = Entry.Label,
                                .Description = Entry.Description,
                                .Execute =
                                    [this, ApplyVisual, Entry]
                                {
                                    bool& Flag = Preferences.*Entry.Flag;
                                    Flag = !Flag;
                                    FString Text = (Flag ? Entry.On : Entry.Off).ToString();
                                    if (Flag && !Preferences.bUiSounds)
                                    {
                                        Text = FString::Printf("{} {}", Text,
                                                               FARO_TEXT("Editor", "SonidosInterfazApagados",
                                                                         "No se oirá hasta activar Sonidos de interfaz en Preferencias.")
                                                                   .ToString());
                                    }
                                    ApplyVisual(Text);
                                },
                                .IsChecked = [this, Flag = Entry.Flag] { return Preferences.*Flag; }});
        }
    }
}
