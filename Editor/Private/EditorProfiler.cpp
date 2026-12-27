// EditorProfiler.cpp — órdenes del panel Rendimiento (etapa 15A), parte de la ventana principal.
//
// Aquí solo se registran: Herramientas > Rendimiento, atajos, paleta y menú contextual. Las atiende el panel
// (Context.ProfilerAction). Todo lo que hacen sus botones y la cabecera de la tabla tiene aquí su orden.
#include "EditorMainWindow.h"

namespace Faro::Editor
{
    void FEditorMainWindow::RegisterProfilerCommands()
    {
        struct FEntry
        {
            const char* Id; // vacío = separador
            FText Label;
            FText Description;
            FKeyChord Chord;
            EProfilerAction Action = EProfilerAction::Refresh;
            bool bCheck = false;
        };
        const FEntry Entries[] = {
            {"Rendimiento.Actualizar", FARO_TEXT("Rendimiento", "MenuActualizar", "&Actualizar las medidas"),
             FARO_TEXT("Rendimiento", "DescActualizar", "Pone al día la tabla, la gráfica y el resumen, y lee el resumen."), {VK_F5, 0}, EProfilerAction::Refresh},
            {"Rendimiento.Resumen", FARO_TEXT("Rendimiento", "MenuResumen", "&Leer el resumen"),
             FARO_TEXT("Rendimiento", "DescResumen", "Dice si se llega a 60 fotogramas por segundo y qué ocupa más, con las medidas que se están viendo."), {'I', FKeyChord::Control},
             EProfilerAction::Describe},
            {"Rendimiento.Pausar", FARO_TEXT("Rendimiento", "MenuPausar", "&Pausar las medidas"),
             FARO_TEXT("Rendimiento", "DescPausar", "Deja de medir, para mirar con calma lo último, o vuelve a medir."), {'E', FKeyChord::Control}, EProfilerAction::Pause, true},
            {"Rendimiento.Reiniciar", FARO_TEXT("Rendimiento", "MenuReiniciar", "&Empezar de cero"), FARO_TEXT("Rendimiento", "DescReiniciar", "Olvida lo medido hasta ahora."),
             {VK_F5, FKeyChord::Shift}, EProfilerAction::Reset},
            {"Rendimiento.Copiar", FARO_TEXT("Rendimiento", "MenuCopiar", "&Copiar el informe"),
             FARO_TEXT("Rendimiento", "DescCopiar", "Copia el resumen y la tabla al portapapeles, como texto."), {'I', FKeyChord::Control | FKeyChord::Shift}, EProfilerAction::Copy},
            {""},
            {"Rendimiento.OrdenSistema", FARO_TEXT("Rendimiento", "MenuOrdenSistema", "Tabla por &sistema"),
             FARO_TEXT("Rendimiento", "DescOrdenSistema", "Las filas, en el orden del fotograma: primero la CPU y luego la GPU."), {}, EProfilerAction::SortSystem, true},
            {"Rendimiento.OrdenMedia", FARO_TEXT("Rendimiento", "MenuOrdenMedia", "Tabla por &media"),
             FARO_TEXT("Rendimiento", "DescOrdenMedia", "Las filas, de la que más tarda de media a la que menos."), {}, EProfilerAction::SortAverage, true},
            {"Rendimiento.OrdenMaximo", FARO_TEXT("Rendimiento", "MenuOrdenMaximo", "Tabla por má&ximo"),
             FARO_TEXT("Rendimiento", "DescOrdenMaximo", "Las filas, de la que más ha llegado a tardar a la que menos: así se buscan los tirones."), {}, EProfilerAction::SortMaximum, true},
        };

        Commands.AddMenu("Rendimiento", FARO_TEXT("Rendimiento", "Menu", "&Rendimiento"));
        Commands.AddMenuSeparator("Herramientas");
        Commands.AddSubmenu("Herramientas", "Rendimiento");
        for (const FEntry& Entry : Entries)
        {
            if (*Entry.Id == '\0')
            {
                Commands.AddMenuSeparator("Rendimiento");
                continue;
            }
            const EProfilerAction Action = Entry.Action;
            FCommandInfo Desc{.Id = Entry.Id,
                              .Label = Entry.Label,
                              .Description = Entry.Description,
                              .DefaultChord = Entry.Chord,
                              .Context = FName("Performance"),
                              .Execute =
                                  [this, Action]
                              {
                                  // Desde el menú o la paleta, primero el foco: el resultado se ve y se lee en su panel.
                                  if (EEditorPanelId Active = EEditorPanelId::Viewport; !GetActivePanel(Active) || Active != EEditorPanelId::Performance)
                                  {
                                      GoToPanel(EEditorPanelId::Performance);
                                  }
                                  if (Context.ProfilerAction)
                                  {
                                      Context.ProfilerAction(Action);
                                  }
                              }};
            if (Entry.bCheck)
            {
                Desc.IsChecked = [this, Action] { return Context.IsProfilerChecked && Context.IsProfilerChecked(Action); };
            }
            Commands.Register(std::move(Desc));
            Commands.AddMenuCommand("Rendimiento", Entry.Id);
        }
    }

    // Aparte: usa órdenes de otros menús, que tienen que estar ya registradas.
    void FEditorMainWindow::BuildProfilerContextMenu()
    {
        Commands.AddMenu("Performance", FText());
        for (const char* Id : {"Rendimiento.Actualizar", "Rendimiento.Resumen", "Rendimiento.Pausar", "Rendimiento.Reiniciar", "Rendimiento.Copiar", "", "Rendimiento.OrdenSistema",
                               "Rendimiento.OrdenMedia", "Rendimiento.OrdenMaximo", ""})
        {
            *Id == '\0' ? Commands.AddMenuSeparator("Performance") : Commands.AddMenuCommand("Performance", Id);
        }
        Commands.AddSubmenu("Performance", "Ver.Mover");
        Commands.AddMenuCommand("Performance", "Ver.OcultarActivo");
        Commands.AddSubmenu("Performance", "Ver.Tamano");
        Commands.AddMenuSeparator("Performance");
        Commands.AddMenuCommand("Performance", "Herramientas.Paleta");
    }
}
