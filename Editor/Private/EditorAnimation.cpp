// EditorAnimation.cpp — órdenes del editor de máquinas de estados (etapa 13B), parte de la ventana principal.
//
// Aquí solo se registran: menú Animación, atajos, paleta y menú contextual. Las atiende el panel
// (Context.AnimAction). Todo lo que hace el ratón sobre el lienzo o el árbol tiene aquí su orden.
#include "EditorMainWindow.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr uint8 Ctrl = FKeyChord::Control;
        constexpr uint8 Shift = FKeyChord::Shift;
        constexpr uint8 Alt = FKeyChord::Alt;
    }

    bool FEditorMainWindow::IsAnimationActive() const
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        return GetActivePanel(Active) && Active == EEditorPanelId::Animation && Context.AnimAction && Context.CanAnimAction && Context.GetAnimStepLabel;
    }

    void FEditorMainWindow::RegisterAnimationCommands()
    {
        struct FEntry
        {
            const char* Id; // vacío = separador
            FText Label;
            FText Description;
            FKeyChord Chord;
            EAnimAction Action = EAnimAction::New;
            bool bNative = false; // la atienden el lienzo o el árbol
            const char* Menu = "Animacion";
        };
        const char* const Walk = "Animacion.Recorrer";
        const char* const Test = "Animacion.Prueba";
        const char* const Move = "Animacion.Mover";
        const char* const View = "Animacion.Vista";
        const FText MoveHelp = FARO_TEXT("Animacion", "DescMover", "Mueve un paso el estado elegido en el lienzo. Es lo mismo que arrastrarlo, y no cambia lo que hace.");
        const FText PanHelp = FARO_TEXT("Animacion", "DescVista", "Desplaza la vista sin mover los estados.");
        const FEntry Entries[] = {
            {"Animacion.Nueva", FARO_TEXT("Animacion", "MenuNueva", "Nueva &máquina de estados"),
             FARO_TEXT("Animacion", "DescNueva", "Empieza una máquina de estados vacía, con los parámetros del movimiento."), {}, EAnimAction::New},
            {"Animacion.NuevaEjemplo", FARO_TEXT("Animacion", "MenuNuevaEjemplo", "Nueva a partir del ejem&plo"),
             FARO_TEXT("Animacion", "DescNuevaEjemplo", "Empieza con una máquina que ya funciona para el personaje de ejemplo: Reposo, Andar, Correr y Saltar."), {},
             EAnimAction::NewSample},
            {"Animacion.Guardar", FARO_TEXT("Animacion", "MenuGuardar", "Guar&dar la máquina de estados"),
             FARO_TEXT("Animacion", "DescGuardar", "Guarda la máquina de estados abierta como recurso. En su panel, también con Ctrl+S."), {}, EAnimAction::Save},
            {"Animacion.Comprobar", FARO_TEXT("Animacion", "MenuComprobar", "&Comprobar"),
             FARO_TEXT("Animacion", "DescComprobar", "Busca clips y parámetros que faltan y estados a los que no se llega, y los enseña en una lista."), {VK_F7, 0},
             EAnimAction::Check},
            {""},
            {"Animacion.AnadirEstado", FARO_TEXT("Animacion", "MenuAnadirEstado", "Añadir &estado..."),
             FARO_TEXT("Animacion", "DescAnadirEstado", "Crea un estado: su nombre y el clip que reproduce, o varios mezclados."), {'E', Ctrl}, EAnimAction::AddState},
            {"Animacion.AnadirTransicion", FARO_TEXT("Animacion", "MenuAnadirTransicion", "Añadir tra&nsición..."),
             FARO_TEXT("Animacion", "DescAnadirTransicion", "Crea una transición desde el estado elegido. Es lo mismo que arrastrar desde su conector a otro estado."), {'J', Ctrl},
             EAnimAction::AddTransition},
            {"Animacion.AnadirAviso", FARO_TEXT("Animacion", "MenuAnadirAviso", "Añadir a&viso..."),
             FARO_TEXT("Animacion", "DescAnadirAviso", "Crea un aviso en un momento de un clip, como un paso: suena y ejecuta el evento del grafo que se llame igual."),
             {'M', Ctrl}, EAnimAction::AddNotify},
            {"Animacion.AnadirParametro", FARO_TEXT("Animacion", "MenuAnadirParametro", "Añadir p&arámetro..."),
             FARO_TEXT("Animacion", "DescAnadirParametro", "Crea un número o un sí o no que el juego puede cambiar y las condiciones pueden mirar."), {},
             EAnimAction::AddParameter},
            {"Animacion.ElegirMalla", FARO_TEXT("Animacion", "MenuElegirMalla", "Elegir la malla con es&queleto..."),
             FARO_TEXT("Animacion", "DescElegirMalla", "Elige el modelo del que salen los clips que se ofrecen en las listas."), {}, EAnimAction::ChooseMesh},
            {""},
            {"Animacion.Editar", FARO_TEXT("Animacion", "MenuEditar", "Editar lo ele&gido..."),
             FARO_TEXT("Animacion", "DescEditar", "Abre los datos del estado, la transición, el aviso o el parámetro elegidos. Es lo mismo que un doble clic."), {VK_RETURN, 0},
             EAnimAction::Edit, true},
            {"Animacion.Eliminar", FARO_TEXT("Animacion", "MenuEliminar", "E&liminar"),
             FARO_TEXT("Animacion", "DescEliminar", "Elimina lo elegido. Un estado se lleva sus transiciones."), {VK_DELETE, 0}, EAnimAction::Delete, true},
            {"Animacion.Inicial", FARO_TEXT("Animacion", "MenuInicial", "Empe&zar por este estado"),
             FARO_TEXT("Animacion", "DescInicial", "Hace que el estado elegido sea el inicial."), {}, EAnimAction::SetEntry},
            {"Animacion.PrioridadAntes", FARO_TEXT("Animacion", "MenuPrioridadAntes", "M&irar antes esta transición"),
             FARO_TEXT("Animacion", "DescPrioridad", "Las transiciones de un estado se miran en orden y gana la primera que se cumple. Cambia un puesto la elegida."), {VK_PRIOR, Ctrl},
             EAnimAction::PriorityEarlier},
            {"Animacion.PrioridadDespues", FARO_TEXT("Animacion", "MenuPrioridadDespues", "Mirar de&spués esta transición"),
             FARO_TEXT("Animacion", "DescPrioridad", "Las transiciones de un estado se miran en orden y gana la primera que se cumple. Cambia un puesto la elegida."), {VK_NEXT, Ctrl},
             EAnimAction::PriorityLater},
            {"Animacion.Describir", FARO_TEXT("Animacion", "MenuDescribir", "Descri&bir lo elegido"),
             FARO_TEXT("Animacion", "DescDescribir", "Dice todo sobre lo elegido, con los estados a los que pasa y desde los que se llega."), {'I', Ctrl}, EAnimAction::Describe},

            {"Animacion.Probar", FARO_TEXT("Animacion", "MenuProbar", "&Probar"),
             FARO_TEXT("Animacion", "DescProbar", "Pone en marcha la máquina sin tocar el nivel. Se cambian los valores a mano, se oyen los avisos y se dice cada cambio de estado."),
             {VK_F5, 0}, EAnimAction::Test, false, Test},
            {"Animacion.Detener", FARO_TEXT("Animacion", "MenuDetener", "&Detener la prueba"), FARO_TEXT("Animacion", "DescDetener", "Termina la prueba."), {VK_F5, Shift},
             EAnimAction::TestStop, false, Test},
            {"Animacion.SubirValor", FARO_TEXT("Animacion", "MenuSubir", "&Subir el valor"),
             FARO_TEXT("Animacion", "DescSubir", "En la prueba, sube un paso el valor elegido en la lista, o lo pone en sí. En la lista, también con la flecha derecha."), {VK_UP, Alt},
             EAnimAction::ValueUp, false, Test},
            {"Animacion.BajarValor", FARO_TEXT("Animacion", "MenuBajar", "&Bajar el valor"),
             FARO_TEXT("Animacion", "DescBajar", "En la prueba, baja un paso el valor elegido en la lista, o lo pone en no. En la lista, también con la flecha izquierda."),
             {VK_DOWN, Alt}, EAnimAction::ValueDown, false, Test},
            {"Animacion.EscribirValor", FARO_TEXT("Animacion", "MenuEscribir", "&Escribir el valor..."),
             FARO_TEXT("Animacion", "DescEscribir", "En la prueba, pide el valor elegido en la lista; un sí o no lo cambia sin preguntar."), {}, EAnimAction::ValueEdit, false,
             Test},

            {"Animacion.EstadoSiguiente", FARO_TEXT("Animacion", "MenuSiguiente", "Estado &siguiente"),
             FARO_TEXT("Animacion", "DescSiguiente", "Va al estado siguiente o, en una transición, a su destino."), {VK_RIGHT, 0}, EAnimAction::NextState, true, Walk},
            {"Animacion.EstadoAnterior", FARO_TEXT("Animacion", "MenuAnterior", "Estado &anterior"),
             FARO_TEXT("Animacion", "DescAnterior", "Va al estado anterior o, en una transición, a su origen."), {VK_LEFT, 0}, EAnimAction::PreviousState, true, Walk},
            {"Animacion.TransicionSiguiente", FARO_TEXT("Animacion", "MenuTransSiguiente", "Transición si&guiente"),
             FARO_TEXT("Animacion", "DescTransSiguiente", "Va a la transición siguiente de las que salen del estado."), {VK_DOWN, 0}, EAnimAction::NextTransition, true, Walk},
            {"Animacion.TransicionAnterior", FARO_TEXT("Animacion", "MenuTransAnterior", "Transición a&nterior"),
             FARO_TEXT("Animacion", "DescTransAnterior", "Va a la transición anterior o, desde la primera, vuelve al estado."), {VK_UP, 0}, EAnimAction::PreviousTransition, true,
             Walk},
            {"Animacion.CambiarVista", FARO_TEXT("Animacion", "MenuCambiarVista", "Ca&mbiar entre árbol y lienzo"),
             FARO_TEXT("Animacion", "DescCambiarVista", "Pasa del árbol de la máquina al lienzo y al revés. Lo elegido es lo mismo en los dos."), {'T', Ctrl},
             EAnimAction::SwitchView, false, Walk},

            {"Animacion.MoverIzquierda", FARO_TEXT("Editor", "MenuGrafoMovIzq", "A la &izquierda"), MoveHelp, {VK_LEFT, Ctrl}, EAnimAction::MoveLeft, false, Move},
            {"Animacion.MoverDerecha", FARO_TEXT("Editor", "MenuGrafoMovDer", "A la &derecha"), MoveHelp, {VK_RIGHT, Ctrl}, EAnimAction::MoveRight, false, Move},
            {"Animacion.MoverArriba", FARO_TEXT("Editor", "MenuGrafoMovArr", "Hacia &arriba"), MoveHelp, {VK_UP, Ctrl}, EAnimAction::MoveUp, false, Move},
            {"Animacion.MoverAbajo", FARO_TEXT("Editor", "MenuGrafoMovAba", "Hacia a&bajo"), MoveHelp, {VK_DOWN, Ctrl}, EAnimAction::MoveDown, false, Move},

            {"Animacion.Encuadrar", FARO_TEXT("Animacion", "MenuEncuadrar", "&Ver entera"),
             FARO_TEXT("Animacion", "DescEncuadrar", "Ajusta la vista para que se vean todos los estados."), {VK_HOME, Ctrl}, EAnimAction::Frame, false, View},
            {"Animacion.Acercar", FARO_TEXT("Editor", "MenuGrafoAcercar", "&Acercar"), FARO_TEXT("Editor", "DescGrafoAcercar", "Agranda lo que se ve en el lienzo."),
             {VK_OEM_PLUS, Ctrl}, EAnimAction::ZoomIn, false, View},
            {"Animacion.Alejar", FARO_TEXT("Editor", "MenuGrafoAlejar", "A&lejar"),
             FARO_TEXT("Editor", "DescGrafoAlejar", "Hace más pequeño lo que se ve, para que quepa más."), {VK_OEM_MINUS, Ctrl}, EAnimAction::ZoomOut, false, View},
            {"Animacion.TamanoReal", FARO_TEXT("Editor", "MenuGrafoReal", "Tamaño &normal"),
             FARO_TEXT("Editor", "DescGrafoReal", "Vuelve al 100 %, con la letra al tamaño elegido en Preferencias."), {'0', Ctrl}, EAnimAction::ZoomReset, false, View},
            {"Animacion.VistaIzquierda", FARO_TEXT("Editor", "MenuGrafoVistaIzq", "Desplazar a la &izquierda"), PanHelp, {VK_LEFT, Ctrl | Shift}, EAnimAction::PanLeft, false, View},
            {"Animacion.VistaDerecha", FARO_TEXT("Editor", "MenuGrafoVistaDer", "Desplazar a la &derecha"), PanHelp, {VK_RIGHT, Ctrl | Shift}, EAnimAction::PanRight, false, View},
            {"Animacion.VistaArriba", FARO_TEXT("Editor", "MenuGrafoVistaArr", "Desplazar hacia a&rriba"), PanHelp, {VK_UP, Ctrl | Shift}, EAnimAction::PanUp, false, View},
            {"Animacion.VistaAbajo", FARO_TEXT("Editor", "MenuGrafoVistaAba", "Desplazar hacia a&bajo"), PanHelp, {VK_DOWN, Ctrl | Shift}, EAnimAction::PanDown, false, View},
        };

        Commands.AddMenu("Animacion", FARO_TEXT("Animacion", "Menu", "Ani&mación"));
        Commands.AddSubmenu(FName(FCommandRegistry::RootMenu), "Animacion");
        const std::pair<const char*, FText> Submenus[] = {{Test, FARO_TEXT("Animacion", "MenuPrueba", "Pr&ueba")},
                                                          {Walk, FARO_TEXT("Animacion", "MenuRecorrer", "&Recorrer")},
                                                          {Move, FARO_TEXT("Animacion", "MenuMover", "A&justar el sitio del estado")},
                                                          {View, FARO_TEXT("Animacion", "MenuVista", "Zoom &y vista")}};
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddMenu(Id, Label);
        }
        for (const FEntry& Entry : Entries)
        {
            if (*Entry.Id == '\0')
            {
                Commands.AddMenuSeparator("Animacion");
                continue;
            }
            const EAnimAction Action = Entry.Action;
            Commands.Register({.Id = Entry.Id,
                               .Label = Entry.Label,
                               .Description = Entry.Description,
                               .DefaultChord = Entry.Chord,
                               .Context = FName("Animation"),
                               .bAllowRepeat = Entry.Menu == Move || Entry.Menu == View || Action == EAnimAction::ValueUp || Action == EAnimAction::ValueDown,
                               .bNativeChord = Entry.bNative,
                               .Execute =
                                   [this, Action]
                               {
                                   // Desde el menú o la paleta, primero el foco: el resultado se ve y se lee en su panel.
                                   if (!IsAnimationActive())
                                   {
                                       GoToPanel(EEditorPanelId::Animation);
                                   }
                                   if (Context.AnimAction)
                                   {
                                       Context.AnimAction(Action);
                                   }
                               },
                               .CanExecute = [this, Action] { return Context.CanAnimAction && Context.CanAnimAction(Action); },
                               .DisabledText = FARO_TEXT("Animacion", "OrdenNo", "Ahora no se puede: hace falta una máquina de estados abierta."),
                               .DisabledReason = [this, Action] { return Context.DescribeAnimProblem ? Context.DescribeAnimProblem(Action) : FString(); }});
            Commands.AddMenuCommand(Entry.Menu, Entry.Id);
        }
        Commands.AddMenuSeparator("Animacion");
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddSubmenu("Animacion", Id);
        }
    }

    // Aparte: usa órdenes de otros menús, que tienen que estar ya registradas. Con lo justo para que ninguna letra
    // de acceso se repita; lo demás está en la barra de menús.
    void FEditorMainWindow::BuildAnimationContextMenu()
    {
        Commands.AddMenu("Animation", FText());
        for (const char* Id : {"Animacion.Editar", "Animacion.AnadirTransicion", "Animacion.Inicial", "Animacion.PrioridadAntes", "Animacion.PrioridadDespues",
                               "Animacion.Eliminar", "Animacion.Describir", "", "Animacion.AnadirEstado", "Animacion.AnadirAviso", "Animacion.AnadirParametro",
                               "Animacion.ElegirMalla", "", "Editar.Deshacer", "Editar.Rehacer", "", "Animacion.Comprobar", ""})
        {
            *Id == '\0' ? Commands.AddMenuSeparator("Animation") : Commands.AddMenuCommand("Animation", Id);
        }
        for (const char* Id : {"Animacion.Prueba", "Animacion.Mover", "Animacion.Vista"})
        {
            Commands.AddSubmenu("Animation", Id);
        }
        Commands.AddMenuSeparator("Animation");
        Commands.AddSubmenu("Animation", "Ver.Mover");
        Commands.AddMenuCommand("Animation", "Ver.OcultarActivo");
        Commands.AddSubmenu("Animation", "Ver.Tamano");
        Commands.AddMenuSeparator("Animation");
        Commands.AddMenuCommand("Animation", "Herramientas.Paleta");
    }
}
