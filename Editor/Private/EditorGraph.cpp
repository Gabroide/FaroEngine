// EditorGraph.cpp — órdenes del editor de grafos (etapa 11C), parte de la ventana principal.
//
// Aquí solo se registran: menú Grafo, atajos, paleta y menú contextual del lienzo. Las atiende el panel
// (Context.GraphAction). Todo lo que hace el ratón sobre el lienzo tiene aquí su orden.
#include "EditorMainWindow.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr uint8 Ctrl = FKeyChord::Control;
        constexpr uint8 Shift = FKeyChord::Shift;
        constexpr uint8 Alt = FKeyChord::Alt;
    }

    bool FEditorMainWindow::IsGraphActive() const
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        return GetActivePanel(Active) && Active == EEditorPanelId::Graph && Context.GraphAction && Context.CanGraphAction && Context.GetGraphStepLabel;
    }

    void FEditorMainWindow::RegisterGraphCommands()
    {
        struct FEntry
        {
            const char* Id; // vacío = separador
            FText Label;
            FText Description;
            FKeyChord Chord;
            EGraphAction Action = EGraphAction::New;
            bool bNative = false;     // la atiende el lienzo: en la lista de problemas, esas teclas son de la lista
            const char* Menu = "Grafo";
        };
        const char* const View = "Grafo.Vista";
        const char* const Walk = "Grafo.Recorrer";
        const char* const Move = "Grafo.Mover";
        const char* const Size = "Grafo.Tamano";
        const FEntry Entries[] = {
            {"Grafo.Nuevo", FARO_TEXT("Editor", "MenuGrafoNuevo", "&Nuevo grafo..."),
             FARO_TEXT("Editor", "DescGrafoNuevo", "Empieza un grafo vacío para la clase de actor que elijas."), {}, EGraphAction::New},
            {"Grafo.Guardar", FARO_TEXT("Editor", "MenuGrafoGuardar", "&Guardar el grafo"),
             FARO_TEXT("Editor", "DescGrafoGuardar", "Guarda el grafo abierto como recurso. En su panel, también con Ctrl+S."), {}, EGraphAction::Save},
            {"Grafo.Comprobar", FARO_TEXT("Editor", "MenuGrafoComprobar", "Com&probar"),
             FARO_TEXT("Editor", "DescGrafoComprobar", "Comprueba que el grafo se puede ejecutar y enseña los problemas en una lista."), {VK_F7, 0},
             EGraphAction::Compile},
            {""},
            {"Grafo.AnadirNodo", FARO_TEXT("Editor", "MenuGrafoNodo", "&Añadir nodo..."),
             FARO_TEXT("Editor", "DescGrafoNodo", "Busca un nodo y lo añade al grafo. Desde el menú contextual, donde se ha hecho clic."), {'E', Ctrl}, // Insertar no: es la tecla de los lectores
             EGraphAction::AddNode},
            {"Grafo.AnadirParaPin", FARO_TEXT("Editor", "MenuGrafoParaPin", "Añadir un nodo para el p&in..."),
             FARO_TEXT("Editor", "DescGrafoParaPin", "Busca solo entre los nodos que encajan con el pin elegido y lo deja conectado. Es lo mismo que soltar un cable en vacío."),
             {'J', Ctrl}, EGraphAction::AddNodeForPin},
            {"Grafo.Conectar", FARO_TEXT("Editor", "MenuGrafoConectar", "C&onectar el pin"),
             FARO_TEXT("Editor", "DescGrafoConectar", "Empieza un cable desde el pin elegido. Se termina en otro pin con un clic o con Intro, y Esc lo cancela."),
             {VK_RETURN, Ctrl}, EGraphAction::Connect},
            {"Grafo.Desconectar", FARO_TEXT("Editor", "MenuGrafoDesconectar", "&Desconectar"),
             FARO_TEXT("Editor", "DescGrafoDesconectar", "Quita el cable elegido o todos los del pin elegido."), {VK_DELETE, Shift}, EGraphAction::Disconnect},
            {"Grafo.EditarValor", FARO_TEXT("Editor", "MenuGrafoValor", "Cambiar el &valor o el texto..."),
             FARO_TEXT("Editor", "DescGrafoValor", "Cambia el valor del pin elegido o el texto del comentario elegido."), {VK_F2, 0}, EGraphAction::EditValue},
            {"Grafo.Eliminar", FARO_TEXT("Editor", "MenuGrafoEliminar", "&Eliminar"),
             FARO_TEXT("Editor", "DescGrafoEliminar", "Elimina los nodos, los comentarios o el cable elegidos."), {VK_DELETE, 0}, EGraphAction::Delete},
            {"Grafo.SeleccionarTodo", FARO_TEXT("Editor", "MenuGrafoTodo", "&Seleccionar todo"),
             FARO_TEXT("Editor", "DescGrafoTodo", "Elige todos los nodos y comentarios del grafo."), {'A', Ctrl}, EGraphAction::SelectAll},
            {""},
            {"Grafo.Comentario", FARO_TEXT("Editor", "MenuGrafoComentario", "&Comentario..."),
             FARO_TEXT("Editor", "DescGrafoComentario", "Rodea los nodos elegidos con un recuadro con texto. Al moverlo, se mueven con él."), {'K', Ctrl},
             EGraphAction::AddComment},
            {"Grafo.VariableNueva", FARO_TEXT("Editor", "MenuGrafoVariable", "Varia&ble nueva..."),
             FARO_TEXT("Editor", "DescGrafoVariable", "Crea una variable. Después, Añadir nodo ofrece leerla y cambiarla."), {'V', Ctrl | Shift},
             EGraphAction::AddVariable},
            {"Grafo.QuitarVariable", FARO_TEXT("Editor", "MenuGrafoQuitarVar", "&Quitar una variable..."),
             FARO_TEXT("Editor", "DescGrafoQuitarVar", "Elige una variable del grafo y la quita."), {}, EGraphAction::RemoveVariable},
            {""},
            {"Grafo.Describir", FARO_TEXT("Editor", "MenuGrafoDescribir", "Describir &lo elegido"),
             FARO_TEXT("Editor", "DescGrafoDescribir", "Dice el nodo elegido con todos sus pines y conexiones o, si no hay ninguno, un resumen del grafo."), {'I', Ctrl},
             EGraphAction::Describe},

            {"Grafo.NodoSiguiente", FARO_TEXT("Editor", "MenuGrafoNodoSig", "Nodo &siguiente"),
             FARO_TEXT("Editor", "DescGrafoNodoSig", "Elige el nodo o comentario siguiente, de izquierda a derecha."), {VK_RIGHT, 0}, EGraphAction::NextNode, true, Walk},
            {"Grafo.NodoAnterior", FARO_TEXT("Editor", "MenuGrafoNodoAnt", "Nodo &anterior"),
             FARO_TEXT("Editor", "DescGrafoNodoAnt", "Elige el nodo o comentario anterior."), {VK_LEFT, 0}, EGraphAction::PreviousNode, true, Walk},
            {"Grafo.CursorSiguiente", FARO_TEXT("Editor", "MenuGrafoCursorSig", "Siguiente sin &elegirlo"),
             FARO_TEXT("Editor", "DescGrafoCursorSig", "Va al nodo o comentario siguiente y deja la selección como está."), {VK_RIGHT, Shift},
             EGraphAction::CursorNext, true, Walk},
            {"Grafo.CursorAnterior", FARO_TEXT("Editor", "MenuGrafoCursorAnt", "Anterior sin e&legirlo"),
             FARO_TEXT("Editor", "DescGrafoCursorAnt", "Va al nodo o comentario anterior y deja la selección como está."), {VK_LEFT, Shift},
             EGraphAction::CursorPrevious, true, Walk},
            {"Grafo.AlternarSeleccion", FARO_TEXT("Editor", "MenuGrafoAlternar", "Añadir o &quitar de la selección"),
             FARO_TEXT("Editor", "DescGrafoAlternar", "Añade a la selección el nodo o comentario actual o, si ya estaba, lo quita. Es lo mismo que Ctrl y clic."),
             {VK_SPACE, Ctrl}, EGraphAction::ToggleSelection, true, Walk},
            {"Grafo.PinSiguiente", FARO_TEXT("Editor", "MenuGrafoPinSig", "&Pin siguiente"),
             FARO_TEXT("Editor", "DescGrafoPinSig", "Elige el pin siguiente del nodo: primero las entradas y luego las salidas."), {VK_DOWN, 0}, EGraphAction::NextPin,
             true, Walk},
            {"Grafo.PinAnterior", FARO_TEXT("Editor", "MenuGrafoPinAnt", "Pin an&terior"),
             FARO_TEXT("Editor", "DescGrafoPinAnt", "Elige el pin anterior del nodo."), {VK_UP, 0}, EGraphAction::PreviousPin, true, Walk},
            {"Grafo.Activar", FARO_TEXT("Editor", "MenuGrafoActivar", "A&ctuar sobre el pin"),
             FARO_TEXT("Editor", "DescGrafoActivar", "Cambia su valor o, si no tiene, empieza un cable. Con un cable a medias, lo termina en ese pin."), {VK_RETURN, 0},
             EGraphAction::Activate, true, Walk},

            {"Grafo.MoverIzquierda", FARO_TEXT("Editor", "MenuGrafoMovIzq", "A la &izquierda"),
             FARO_TEXT("Editor", "DescGrafoMover", "Mueve lo elegido un paso de la rejilla."), {VK_LEFT, Ctrl}, EGraphAction::MoveLeft, false, Move},
            {"Grafo.MoverDerecha", FARO_TEXT("Editor", "MenuGrafoMovDer", "A la &derecha"),
             FARO_TEXT("Editor", "DescGrafoMover", "Mueve lo elegido un paso de la rejilla."), {VK_RIGHT, Ctrl}, EGraphAction::MoveRight, false, Move},
            {"Grafo.MoverArriba", FARO_TEXT("Editor", "MenuGrafoMovArr", "Hacia &arriba"),
             FARO_TEXT("Editor", "DescGrafoMover", "Mueve lo elegido un paso de la rejilla."), {VK_UP, Ctrl}, EGraphAction::MoveUp, false, Move},
            {"Grafo.MoverAbajo", FARO_TEXT("Editor", "MenuGrafoMovAba", "Hacia a&bajo"),
             FARO_TEXT("Editor", "DescGrafoMover", "Mueve lo elegido un paso de la rejilla."), {VK_DOWN, Ctrl}, EGraphAction::MoveDown, false, Move},

            {"Grafo.Ensanchar", FARO_TEXT("Editor", "MenuGrafoEnsanchar", "&Ensanchar"),
             FARO_TEXT("Editor", "DescGrafoTamano", "Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha."),
             {VK_RIGHT, Alt}, EGraphAction::WidenComment, false, Size},
            {"Grafo.Estrechar", FARO_TEXT("Editor", "MenuGrafoEstrechar", "E&strechar"),
             FARO_TEXT("Editor", "DescGrafoTamano", "Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha."),
             {VK_LEFT, Alt}, EGraphAction::NarrowComment, false, Size},
            {"Grafo.Alargar", FARO_TEXT("Editor", "MenuGrafoAlargar", "&Alargar"),
             FARO_TEXT("Editor", "DescGrafoTamano", "Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha."),
             {VK_DOWN, Alt}, EGraphAction::LengthenComment, false, Size},
            {"Grafo.Acortar", FARO_TEXT("Editor", "MenuGrafoAcortar", "A&cortar"),
             FARO_TEXT("Editor", "DescGrafoTamano", "Cambia un paso el tamaño del comentario elegido. Es lo mismo que arrastrar su esquina inferior derecha."),
             {VK_UP, Alt}, EGraphAction::ShortenComment, false, Size},

            {"Grafo.Encuadrar", FARO_TEXT("Editor", "MenuGrafoEncuadrar", "&Encuadrar"),
             FARO_TEXT("Editor", "DescGrafoEncuadrar", "Ajusta la vista a lo elegido o, si no hay nada elegido, a todo el grafo."), {VK_HOME, Ctrl}, EGraphAction::Frame,
             false, View},
            {"Grafo.Acercar", FARO_TEXT("Editor", "MenuGrafoAcercar", "&Acercar"), FARO_TEXT("Editor", "DescGrafoAcercar", "Agranda lo que se ve en el lienzo."),
             {VK_OEM_PLUS, Ctrl}, EGraphAction::ZoomIn, false, View},
            {"Grafo.Alejar", FARO_TEXT("Editor", "MenuGrafoAlejar", "A&lejar"), FARO_TEXT("Editor", "DescGrafoAlejar", "Hace más pequeño lo que se ve, para que quepa más."),
             {VK_OEM_MINUS, Ctrl}, EGraphAction::ZoomOut, false, View},
            {"Grafo.TamanoReal", FARO_TEXT("Editor", "MenuGrafoReal", "Tamaño &normal"),
             FARO_TEXT("Editor", "DescGrafoReal", "Vuelve al 100 %, con la letra al tamaño elegido en Preferencias."), {'0', Ctrl}, EGraphAction::ZoomReset, false, View},
            {"Grafo.VistaIzquierda", FARO_TEXT("Editor", "MenuGrafoVistaIzq", "Desplazar a la &izquierda"),
             FARO_TEXT("Editor", "DescGrafoVista", "Desplaza la vista sin mover los nodos."), {VK_LEFT, Ctrl | Shift}, EGraphAction::PanLeft, false, View},
            {"Grafo.VistaDerecha", FARO_TEXT("Editor", "MenuGrafoVistaDer", "Desplazar a la &derecha"),
             FARO_TEXT("Editor", "DescGrafoVista", "Desplaza la vista sin mover los nodos."), {VK_RIGHT, Ctrl | Shift}, EGraphAction::PanRight, false, View},
            {"Grafo.VistaArriba", FARO_TEXT("Editor", "MenuGrafoVistaArr", "Desplazar hacia a&rriba"),
             FARO_TEXT("Editor", "DescGrafoVista", "Desplaza la vista sin mover los nodos."), {VK_UP, Ctrl | Shift}, EGraphAction::PanUp, false, View},
            {"Grafo.VistaAbajo", FARO_TEXT("Editor", "MenuGrafoVistaAba", "Desplazar hacia a&bajo"),
             FARO_TEXT("Editor", "DescGrafoVista", "Desplaza la vista sin mover los nodos."), {VK_DOWN, Ctrl | Shift}, EGraphAction::PanDown, false, View},
        };

        Commands.AddMenu("Grafo", FARO_TEXT("Editor", "MenuGrafo", "Gra&fo"));
        Commands.AddSubmenu(FName(FCommandRegistry::RootMenu), "Grafo");
        const std::pair<const char*, FText> Submenus[] = {{Walk, FARO_TEXT("Editor", "MenuGrafoRecorrer", "&Recorrer")},
                                                          {Move, FARO_TEXT("Editor", "MenuGrafoMover", "&Mover lo elegido")},
                                                          {Size, FARO_TEXT("Editor", "MenuGrafoTamano", "Aj&ustar el tamaño del comentario")},
                                                          {View, FARO_TEXT("Editor", "MenuGrafoVista", "Vis&ta")}};
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddMenu(Id, Label);
        }
        for (const FEntry& Entry : Entries)
        {
            if (*Entry.Id == '\0')
            {
                Commands.AddMenuSeparator("Grafo");
                continue;
            }
            const EGraphAction Action = Entry.Action;
            const bool bRepeats = Entry.Menu == Move || Entry.Menu == Size || Entry.Menu == View;
            Commands.Register({.Id = Entry.Id,
                               .Label = Entry.Label,
                               .Description = Entry.Description,
                               .DefaultChord = Entry.Chord,
                               .Context = FName("Graph"),
                               .bAllowRepeat = bRepeats,
                               .bNativeChord = Entry.bNative,
                               .Execute =
                                   [this, Action]
                               {
                                   // Desde el menú o la paleta, primero el foco: el resultado se ve y se lee en el lienzo.
                                   if (!IsGraphActive())
                                   {
                                       GoToPanel(EEditorPanelId::Graph);
                                   }
                                   if (Context.GraphAction)
                                   {
                                       Context.GraphAction(Action);
                                   }
                               },
                               .CanExecute = [this, Action] { return Context.CanGraphAction && Context.CanGraphAction(Action); },
                               .DisabledText = FARO_TEXT("Editor", "GrafoOrdenNo",
                                                         "Ahora no se puede: abre antes un grafo o elige en él un nodo, un pin o un cable que lo permita.")});
            Commands.AddMenuCommand(Entry.Menu, Entry.Id);
        }
        Commands.AddMenuSeparator("Grafo");
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddSubmenu("Grafo", Id);
        }
    }

    // Aparte: usa órdenes de otros menús, que tienen que estar ya registradas.
    void FEditorMainWindow::BuildGraphContextMenu()
    {
        // Menú contextual del panel: lo mismo, con lo que más se usa sobre un nodo o un pin delante.
        Commands.AddMenu("Graph", FText());
        for (const char* Id : {"Grafo.AnadirNodo", "Grafo.AnadirParaPin", "Grafo.Conectar", "Grafo.Desconectar", "Grafo.EditarValor", "Grafo.Eliminar", "",
                               "Grafo.Comentario", "Grafo.VariableNueva", "Grafo.QuitarVariable", "", "Editar.Deshacer", "Editar.Rehacer",
                               "Grafo.SeleccionarTodo", "Grafo.Describir", "", "Grafo.Comprobar", "Grafo.Guardar", "Grafo.Nuevo", ""})
        {
            *Id == '\0' ? Commands.AddMenuSeparator("Graph") : Commands.AddMenuCommand("Graph", Id);
        }
        for (const char* Id : {"Grafo.Recorrer", "Grafo.Mover", "Grafo.Tamano", "Grafo.Vista"})
        {
            Commands.AddSubmenu("Graph", Id);
        }
        Commands.AddMenuSeparator("Graph");
        Commands.AddSubmenu("Graph", "Ver.Mover");
        Commands.AddMenuCommand("Graph", "Ver.OcultarActivo");
        Commands.AddSubmenu("Graph", "Ver.Tamano");
        Commands.AddMenuSeparator("Graph");
        Commands.AddMenuCommand("Graph", "Herramientas.Paleta");
    }
}
