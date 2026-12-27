// EditorEffects.cpp — órdenes del editor de efectos de partículas (etapa 13C), parte de la ventana principal.
//
// Aquí solo se registran: menú Efectos, atajos, paleta y menú contextual. Las atiende el panel (Context.EffectAction).
// Todo lo que hace el ratón sobre la vista o el árbol tiene aquí su orden.
#include "EditorMainWindow.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr uint8 Ctrl = FKeyChord::Control;
        constexpr uint8 Shift = FKeyChord::Shift;
        constexpr uint8 Alt = FKeyChord::Alt;
    }

    bool FEditorMainWindow::IsEffectActive() const
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        if (!GetActivePanel(Active) || !Context.EffectAction || !Context.CanEffectAction || !Context.GetEffectStepLabel)
        {
            return false;
        }
        return Active == EEditorPanelId::Effects || (Active == EEditorPanelId::Details && Context.DetailsSource == EDetailsSource::Effect && Context.GetDetailsEffect &&
                                                     Context.GetDetailsEffect() != nullptr);
    }

    void FEditorMainWindow::RegisterEffectCommands()
    {
        struct FEntry
        {
            const char* Id; // vacío = separador
            FText Label;
            FText Description;
            FKeyChord Chord;
            EEffectAction Action = EEffectAction::New;
            bool bNative = false; // la atiende el árbol: en la paleta, Supr no debe borrar lo elegido en otro sitio
            const char* Menu = "Efectos";
        };
        const char* const Play = "Efectos.Reproduccion";
        const char* const Camera = "Efectos.Camara";
        const FText OrbitHelp = FARO_TEXT("Particulas", "DescOrbitar", "Gira la cámara alrededor del efecto. En la vista, también con las flechas o arrastrando.");
        const FEntry Entries[] = {
            {"Efectos.Nuevo", FARO_TEXT("Particulas", "MenuNuevo", "Nuevo efec&to"), FARO_TEXT("Particulas", "DescNuevo", "Empieza un efecto con un emisor sencillo."), {},
             EEffectAction::New},
            {"Efectos.NuevoFuego", FARO_TEXT("Particulas", "MenuFuego", "Nuevo a partir del &fuego"),
             FARO_TEXT("Particulas", "DescFuego", "Empieza con el fuego de ejemplo: llamas y humo."), {}, EEffectAction::NewFire},
            {"Efectos.NuevasChispas", FARO_TEXT("Particulas", "MenuChispas", "Nuevo a partir de las chis&pas"),
             FARO_TEXT("Particulas", "DescChispas", "Empieza con las chispas de ejemplo: ráfagas que caen con su estela."), {}, EEffectAction::NewSparks},
            {"Efectos.Guardar", FARO_TEXT("Particulas", "MenuGuardar", "&Guardar el efecto"),
             FARO_TEXT("Particulas", "DescGuardar", "Guarda el efecto abierto como recurso. En su panel, también con Ctrl+S."), {}, EEffectAction::Save},
            {"Efectos.Comprobar", FARO_TEXT("Particulas", "MenuComprobar", "&Comprobar"),
             FARO_TEXT("Particulas", "DescComprobar", "Dice qué hará que el efecto no se vea o no sea como se ha escrito. También está en su descripción."), {VK_F7, 0},
             EEffectAction::Check},
            {""},
            {"Efectos.AnadirEmisor", FARO_TEXT("Particulas", "MenuEmisor", "&Añadir emisor"),
             FARO_TEXT("Particulas", "DescEmisor", "Añade otra fuente de partículas, detrás del emisor elegido."), {'E', Ctrl}, EEffectAction::AddEmitter},
            {"Efectos.Duplicar", FARO_TEXT("Particulas", "MenuDuplicar", "D&uplicar el emisor"), FARO_TEXT("Particulas", "DescDuplicar", "Hace una copia del emisor elegido."),
             {'D', Ctrl}, EEffectAction::Duplicate},
            {"Efectos.Eliminar", FARO_TEXT("Particulas", "MenuEliminar", "&Eliminar el emisor"), FARO_TEXT("Particulas", "DescEliminar", "Elimina el emisor elegido."),
             {VK_DELETE, 0}, EEffectAction::Delete, true},
            {"Efectos.Activar", FARO_TEXT("Particulas", "MenuActivar", "Acti&var o desactivar el emisor"),
             FARO_TEXT("Particulas", "DescActivar", "Un emisor desactivado no suelta partículas, pero no se pierde."), {'H', Ctrl}, EEffectAction::ToggleEnabled},
            {"Efectos.MoverAntes", FARO_TEXT("Particulas", "MenuAntes", "Mover el emi&sor hacia arriba"),
             FARO_TEXT("Particulas", "DescMover", "Cambia el orden de los emisores en la lista."), {VK_PRIOR, Ctrl}, EEffectAction::MoveEarlier},
            {"Efectos.MoverDespues", FARO_TEXT("Particulas", "MenuDespues", "Mover el emisor hacia a&bajo"),
             FARO_TEXT("Particulas", "DescMover", "Cambia el orden de los emisores en la lista."), {VK_NEXT, Ctrl}, EEffectAction::MoveLater},
            {""},
            {"Efectos.Editar", FARO_TEXT("Particulas", "MenuEditar", "Editar &las propiedades"),
             FARO_TEXT("Particulas", "DescEditar", "Lleva al panel Detalles, con las propiedades del emisor o del módulo elegido. Es lo mismo que un doble clic."), {VK_RETURN, 0},
             EEffectAction::EditDetails, true},
            {"Efectos.Describir", FARO_TEXT("Particulas", "MenuDescribir", "Descr&ibir lo elegido"),
             FARO_TEXT("Particulas", "DescDescribir", "Cuenta con palabras el efecto, el emisor o el módulo elegido."), {'I', Ctrl}, EEffectAction::Describe},
            {"Efectos.DescribirVista", FARO_TEXT("Particulas", "MenuDescribirVista", "Decir &qué se ve"),
             FARO_TEXT("Particulas", "DescDescribirVista", "Dice cuántas partículas hay ahora en la vista, cuánto ocupan y si está en marcha."), {'I', Ctrl | Shift},
             EEffectAction::DescribePreview},
            {"Efectos.CambiarVista", FARO_TEXT("Particulas", "MenuCambiarVista", "Ca&mbiar entre árbol y vista"),
             FARO_TEXT("Particulas", "DescCambiarVista", "Pasa del árbol de emisores a la vista del efecto y al revés."), {'T', Ctrl}, EEffectAction::SwitchView},

            {"Efectos.Reproducir", FARO_TEXT("Particulas", "MenuReproducir", "&Reproducir"),
             FARO_TEXT("Particulas", "DescReproducir", "Pone en marcha la vista, o la para. En la vista, también con Espacio."), {VK_F5, 0}, EEffectAction::Play, false, Play},
            {"Efectos.Reiniciar", FARO_TEXT("Particulas", "MenuReiniciar", "Rei&niciar"), FARO_TEXT("Particulas", "DescReiniciar", "Vuelve al principio del efecto."),
             {VK_F5, Shift}, EEffectAction::Restart, false, Play},
            {"Efectos.Paso", FARO_TEXT("Particulas", "MenuPaso", "Avanzar un &paso"),
             FARO_TEXT("Particulas", "DescPaso", "Para la vista, la adelanta una décima de segundo y dice qué se ve."), {VK_RIGHT, Alt}, EEffectAction::StepForward, false, Play},
            {"Efectos.MasRapido", FARO_TEXT("Particulas", "MenuRapido", "&Más rápido"),
             FARO_TEXT("Particulas", "DescVelocidad", "Cambia la velocidad de la vista: 10, 25, 50 o 100 %. El efecto no cambia."), {VK_UP, Alt}, EEffectAction::SpeedUp, false, Play},
            {"Efectos.MasLento", FARO_TEXT("Particulas", "MenuLento", "Más &lento"),
             FARO_TEXT("Particulas", "DescVelocidad", "Cambia la velocidad de la vista: 10, 25, 50 o 100 %. El efecto no cambia."), {VK_DOWN, Alt}, EEffectAction::SpeedDown, false,
             Play},
            {"Efectos.VerReducidas", FARO_TEXT("Particulas", "MenuReducidas", "&Ver con animaciones reducidas"),
             FARO_TEXT("Particulas", "DescReducidas", "Enseña el efecto como lo verá quien juegue con las animaciones reducidas."), {}, EEffectAction::ShowReduced, false, Play},

            {"Efectos.Encuadrar", FARO_TEXT("Particulas", "MenuEncuadrar", "&Ver entero"),
             FARO_TEXT("Particulas", "DescEncuadrar", "Coloca la cámara de frente, a la distancia justa para ver todo el efecto."), {VK_HOME, Ctrl}, EEffectAction::Frame, false, Camera},
            {"Efectos.Acercar", FARO_TEXT("Particulas", "MenuAcercar", "&Acercar"),
             FARO_TEXT("Particulas", "DescZoom", "Acerca o aleja la cámara. En la vista, también con más, menos o la rueda."), {VK_OEM_PLUS, Ctrl}, EEffectAction::ZoomIn, false, Camera},
            {"Efectos.Alejar", FARO_TEXT("Particulas", "MenuAlejar", "A&lejar"),
             FARO_TEXT("Particulas", "DescZoom", "Acerca o aleja la cámara. En la vista, también con más, menos o la rueda."), {VK_OEM_MINUS, Ctrl}, EEffectAction::ZoomOut, false, Camera},
            {"Efectos.GirarIzquierda", FARO_TEXT("Particulas", "MenuGirarIzq", "Girar a la &izquierda"), OrbitHelp, {VK_LEFT, Ctrl | Shift}, EEffectAction::OrbitLeft, false, Camera},
            {"Efectos.GirarDerecha", FARO_TEXT("Particulas", "MenuGirarDer", "Girar a la &derecha"), OrbitHelp, {VK_RIGHT, Ctrl | Shift}, EEffectAction::OrbitRight, false, Camera},
            {"Efectos.GirarArriba", FARO_TEXT("Particulas", "MenuGirarArr", "S&ubir la cámara"), OrbitHelp, {VK_UP, Ctrl | Shift}, EEffectAction::OrbitUp, false, Camera},
            {"Efectos.GirarAbajo", FARO_TEXT("Particulas", "MenuGirarAba", "&Bajar la cámara"), OrbitHelp, {VK_DOWN, Ctrl | Shift}, EEffectAction::OrbitDown, false, Camera},
        };

        Commands.AddMenu("Efectos", FARO_TEXT("Particulas", "Menu", "E&fectos"));
        Commands.AddSubmenu(FName(FCommandRegistry::RootMenu), "Efectos");
        const std::pair<const char*, FText> Submenus[] = {{Play, FARO_TEXT("Particulas", "MenuReproduccion", "Reproducció&n")}, {Camera, FARO_TEXT("Particulas", "MenuCamara", "Vista &y cámara")}};
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddMenu(Id, Label);
        }
        for (const FEntry& Entry : Entries)
        {
            if (*Entry.Id == '\0')
            {
                Commands.AddMenuSeparator("Efectos");
                continue;
            }
            const EEffectAction Action = Entry.Action;
            FCommandInfo Desc{.Id = Entry.Id,
                              .Label = Entry.Label,
                              .Description = Entry.Description,
                              .DefaultChord = Entry.Chord,
                              .Context = FName("Effects"),
                              .bAllowRepeat = Entry.Menu == Camera,
                              // En la descripción, seleccionar por palabras e ir al principio son del texto.
                              .bTextInputPassThrough = Entry.Menu == Camera,
                              .bNativeChord = Entry.bNative,
                              .Execute =
                                  [this, Action]
                              {
                                  // Desde el menú o la paleta, primero el foco: el resultado se ve y se lee en su panel.
                                  if (!IsEffectActive())
                                  {
                                      GoToPanel(EEditorPanelId::Effects);
                                  }
                                  if (Context.EffectAction)
                                  {
                                      Context.EffectAction(Action);
                                  }
                              },
                              .CanExecute = [this, Action] { return Context.CanEffectAction && Context.CanEffectAction(Action); },
                              .DisabledText = FARO_TEXT("Particulas", "OrdenNo", "Ahora no se puede: hace falta un efecto abierto."),
                              .DisabledReason = [this, Action] { return Context.DescribeEffectProblem ? Context.DescribeEffectProblem(Action) : FString(); }};
            if (Action == EEffectAction::Play || Action == EEffectAction::ShowReduced)
            {
                Desc.IsChecked = [this, Action] { return Context.IsEffectChecked && Context.IsEffectChecked(Action); };
            }
            Commands.Register(std::move(Desc));
            Commands.AddMenuCommand(Entry.Menu, Entry.Id);
        }
        Commands.AddMenuSeparator("Efectos");
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddSubmenu("Efectos", Id);
        }
    }

    // Aparte: usa órdenes de otros menús, que tienen que estar ya registradas.
    void FEditorMainWindow::BuildEffectContextMenu()
    {
        Commands.AddMenu("Effects", FText());
        for (const char* Id : {"Efectos.Editar", "Efectos.AnadirEmisor", "Efectos.Duplicar", "Efectos.Activar", "Efectos.Eliminar", "Efectos.MoverAntes", "Efectos.MoverDespues", "",
                               "Efectos.Describir", "Efectos.DescribirVista", "Efectos.Comprobar", ""})
        {
            *Id == '\0' ? Commands.AddMenuSeparator("Effects") : Commands.AddMenuCommand("Effects", Id);
        }
        Commands.AddSubmenu("Effects", "Efectos.Reproduccion");
        Commands.AddSubmenu("Effects", "Efectos.Camara");
        Commands.AddMenuSeparator("Effects");
        for (const char* Id : {"Editar.Deshacer", "Editar.Rehacer", ""})
        {
            *Id == '\0' ? Commands.AddMenuSeparator("Effects") : Commands.AddMenuCommand("Effects", Id);
        }
        Commands.AddSubmenu("Effects", "Ver.Mover");
        Commands.AddMenuCommand("Effects", "Ver.OcultarActivo");
        Commands.AddSubmenu("Effects", "Ver.Tamano");
        Commands.AddMenuSeparator("Effects");
        Commands.AddMenuCommand("Effects", "Herramientas.Paleta");
    }
}
