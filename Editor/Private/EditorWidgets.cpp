// EditorWidgets.cpp — órdenes del diseñador de interfaces (etapa 12C), parte de la ventana principal.
//
// Aquí solo se registran: menú Interfaz, atajos, paleta y menú contextual. Las atiende el panel
// (Context.DesignAction). Todo lo que hace el ratón sobre el lienzo o el árbol tiene aquí su orden.
#include "EditorMainWindow.h"

#include "Widgets/WidgetDesigner.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr uint8 Ctrl = FKeyChord::Control;
        constexpr uint8 Shift = FKeyChord::Shift;
        constexpr uint8 Alt = FKeyChord::Alt;
    }

    bool FEditorMainWindow::IsWidgetActive() const
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        if (!GetActivePanel(Active) || !Context.DesignAction || !Context.CanDesignAction || !Context.GetDesignStepLabel)
        {
            return false;
        }
        return Active == EEditorPanelId::Widget ||
               (Active == EEditorPanelId::Details && Context.DetailsSource == EDetailsSource::Widget && Context.GetDetailsWidget && Context.GetDetailsWidget() != nullptr);
    }

    void FEditorMainWindow::RegisterWidgetCommands()
    {
        struct FEntry
        {
            const char* Id; // vacío = separador
            FText Label;
            FText Description;
            FKeyChord Chord;
            EDesignAction Action = EDesignAction::New;
            bool bNative = false; // la atienden el lienzo o el árbol: en la paleta, Supr no debe borrar lo elegido en otro sitio
            const char* Menu = "Interfaz";
        };
        const char* const Walk = "Interfaz.Recorrer";
        const char* const Order = "Interfaz.Ordenar";
        const char* const Move = "Interfaz.Mover";
        const char* const Size = "Interfaz.Tamano";
        const char* const Anchor = "Interfaz.Anclar";
        const char* const Events = "Interfaz.Eventos";
        const char* const View = "Interfaz.Vista";
        const FText MoveHelp = FARO_TEXT("Editor", "DescDisMover",
                                         "En un Canvas, mueve el widget elegido 10 unidades. En una caja, cambia su orden. Es lo mismo que arrastrarlo.");
        const FText FineHelp = FARO_TEXT("Editor", "DescDisMoverFino", "Mueve el widget elegido una unidad.");
        const FText SizeHelp = FARO_TEXT("Editor", "DescDisTamano", "Cambia 10 unidades el tamaño del widget elegido. Es lo mismo que arrastrar uno de sus tiradores.");
        const FText PanHelp = FARO_TEXT("Editor", "DescDisVista", "Con la vista ampliada, la desplaza sin mover los widgets.");
        const FText ScreenHelp = FARO_TEXT("Editor", "DescDisPantalla", "Elige la pantalla de juego que se imita, para ver cómo queda la interfaz en ella.");
        TArray<FEntry> Entries = {
            {"Interfaz.Nueva", FARO_TEXT("Editor", "MenuDisNueva", "&Nueva interfaz"),
             FARO_TEXT("Editor", "DescDisNueva", "Empieza una interfaz de juego vacía."), {}, EDesignAction::New},
            {"Interfaz.Guardar", FARO_TEXT("Editor", "MenuDisGuardar", "&Guardar la interfaz"),
             FARO_TEXT("Editor", "DescDisGuardar", "Guarda la interfaz abierta como recurso. En su panel, también con Ctrl+S."), {}, EDesignAction::Save},
            {"Interfaz.Comprobar", FARO_TEXT("Editor", "MenuDisComprobar", "Com&probar"),
             FARO_TEXT("Editor", "DescDisComprobar", "Busca widgets sin nombre para los lectores de pantalla y eventos mal enlazados, y los enseña en una lista."),
             {VK_F7, 0}, EDesignAction::Check},
            {""},
            {"Interfaz.Anadir", FARO_TEXT("Editor", "MenuDisAnadir", "&Añadir widget..."),
             FARO_TEXT("Editor", "DescDisAnadir",
                       "Elige un tipo de widget y lo añade dentro del panel elegido o, si lo elegido no es un panel, detrás de él. Es lo mismo que arrastrarlo desde la paleta."),
             {'E', Ctrl}, EDesignAction::Add},
            {"Interfaz.Duplicar", FARO_TEXT("Editor", "MenuDisDuplicar", "&Duplicar"),
             FARO_TEXT("Editor", "DescDisDuplicar", "Hace una copia del widget elegido, con lo que contenga y sus eventos."), {'D', Ctrl}, EDesignAction::Duplicate},
            {"Interfaz.Eliminar", FARO_TEXT("Editor", "MenuDisEliminar", "&Eliminar"),
             FARO_TEXT("Editor", "DescDisEliminar", "Quita el widget elegido con todo lo que contenga."), {VK_DELETE, 0}, EDesignAction::Delete, true},
            {"Interfaz.Renombrar", FARO_TEXT("Editor", "MenuDisRenombrar", "Cambiar el n&ombre..."),
             FARO_TEXT("Editor", "DescDisRenombrar", "Cambia el nombre del widget elegido en el árbol. El texto que ve el jugador se cambia en Detalles."), {VK_F2, 0},
             EDesignAction::Rename, true},
            {"Interfaz.Detalles", FARO_TEXT("Editor", "MenuDisDetalles", "Editar en De&talles"),
             FARO_TEXT("Editor", "DescDisDetalles", "Lleva el foco al panel Detalles, con las propiedades del widget elegido."), {VK_RETURN, 0},
             EDesignAction::EditDetails, true},
            {"Interfaz.Describir", FARO_TEXT("Editor", "MenuDisDescribir", "Describir &lo elegido"),
             FARO_TEXT("Editor", "DescDisDescribir", "Dice el widget elegido, dónde está, cuánto mide y qué lanza."), {'I', Ctrl}, EDesignAction::Describe},
            {""},
            {"Interfaz.Probar", FARO_TEXT("Editor", "MenuDisProbar", "P&robar"),
             FARO_TEXT("Editor", "DescDisProbar",
                       "Usa la interfaz en el mismo lienzo como lo haría el jugador, con el teclado o el ratón, y ejecuta su grafo sin tocar el nivel."),
             {VK_F5, 0}, EDesignAction::Test},
            {"Interfaz.Detener", FARO_TEXT("Editor", "MenuDisDetener", "Detener la pr&ueba"),
             FARO_TEXT("Editor", "DescDisDetener", "Termina la prueba y vuelve al diseño. También con Esc en el lienzo."), {VK_F5, Shift}, EDesignAction::TestStop},

            {"Interfaz.Enlazar", FARO_TEXT("Editor", "MenuDisEnlazar", "&Enlazar el evento..."),
             FARO_TEXT("Editor", "DescDisEnlazar", "Elige qué evento del grafo se lanza al usar el widget elegido, o crea uno nuevo."), {VK_RETURN, Ctrl},
             EDesignAction::BindEvent, false, Events},
            {"Interfaz.IrAlEvento", FARO_TEXT("Editor", "MenuDisIrEvento", "&Ir al evento en el grafo"),
             FARO_TEXT("Editor", "DescDisIrEvento", "Abre el grafo de la interfaz en el nodo del evento que lanza el widget elegido."), {'G', Ctrl},
             EDesignAction::GoToEvent, false, Events},
            {"Interfaz.ElegirGrafo", FARO_TEXT("Editor", "MenuDisElegirGrafo", "Elegir el &grafo..."),
             FARO_TEXT("Editor", "DescDisElegirGrafo", "Elige el grafo que atiende los eventos de la interfaz, o crea uno."), {}, EDesignAction::ChooseGraph, false,
             Events},

            {"Interfaz.Siguiente", FARO_TEXT("Editor", "MenuDisSiguiente", "Widget &siguiente"),
             FARO_TEXT("Editor", "DescDisSiguiente", "Elige el widget siguiente en el orden de lectura."), {VK_DOWN, 0}, EDesignAction::Next, true, Walk},
            {"Interfaz.Anterior", FARO_TEXT("Editor", "MenuDisAnterior", "Widget &anterior"),
             FARO_TEXT("Editor", "DescDisAnterior", "Elige el widget anterior en el orden de lectura."), {VK_UP, 0}, EDesignAction::Previous, true, Walk},
            {"Interfaz.Contenedor", FARO_TEXT("Editor", "MenuDisContenedor", "&Panel que lo contiene"),
             FARO_TEXT("Editor", "DescDisContenedor", "Elige el panel que contiene al widget elegido."), {VK_BACK, 0}, EDesignAction::SelectParent, true, Walk},
            {"Interfaz.CambiarVista", FARO_TEXT("Editor", "MenuDisCambiarVista", "Ca&mbiar entre árbol y lienzo"),
             FARO_TEXT("Editor", "DescDisCambiarVista", "Pasa del árbol de la interfaz al lienzo y al revés. Lo elegido es lo mismo en los dos."), {'T', Ctrl},
             EDesignAction::SwitchView, false, Walk},

            {"Interfaz.Antes", FARO_TEXT("Editor", "MenuDisAntes", "Poner &antes"),
             FARO_TEXT("Editor", "DescDisAntes", "Lo adelanta un puesto dentro de su panel. Es también el orden de lectura y el del tabulador."), {VK_PRIOR, Ctrl},
             EDesignAction::MoveEarlier, false, Order},
            {"Interfaz.Despues", FARO_TEXT("Editor", "MenuDisDespues", "Poner &después"),
             FARO_TEXT("Editor", "DescDisDespues", "Lo atrasa un puesto dentro de su panel. Es también el orden de lectura y el del tabulador."), {VK_NEXT, Ctrl},
             EDesignAction::MoveLater, false, Order},
            {"Interfaz.MeterEn", FARO_TEXT("Editor", "MenuDisMeter", "&Meter en otro panel..."),
             FARO_TEXT("Editor", "DescDisMeter", "Elige en una lista el panel que lo contendrá. Es lo mismo que arrastrarlo dentro."), {'M', Ctrl},
             EDesignAction::MoveInto, false, Order},
            {"Interfaz.Sacar", FARO_TEXT("Editor", "MenuDisSacar", "&Sacar de su panel"),
             FARO_TEXT("Editor", "DescDisSacar", "Lo pone detrás del panel que lo contiene."), {'M', Ctrl | Shift}, EDesignAction::MoveOut, false, Order},

            {"Interfaz.MoverIzquierda", FARO_TEXT("Editor", "MenuGrafoMovIzq", "A la &izquierda"), MoveHelp, {VK_LEFT, Ctrl}, EDesignAction::NudgeLeft, false, Move},
            {"Interfaz.MoverDerecha", FARO_TEXT("Editor", "MenuGrafoMovDer", "A la &derecha"), MoveHelp, {VK_RIGHT, Ctrl}, EDesignAction::NudgeRight, false, Move},
            {"Interfaz.MoverArriba", FARO_TEXT("Editor", "MenuGrafoMovArr", "Hacia &arriba"), MoveHelp, {VK_UP, Ctrl}, EDesignAction::NudgeUp, false, Move},
            {"Interfaz.MoverAbajo", FARO_TEXT("Editor", "MenuGrafoMovAba", "Hacia a&bajo"), MoveHelp, {VK_DOWN, Ctrl}, EDesignAction::NudgeDown, false, Move},
            {"Interfaz.FinoIzquierda", FARO_TEXT("Editor", "MenuDisFinoIzq", "Un poco a la i&zquierda"), FineHelp, {VK_LEFT, Shift}, EDesignAction::FineLeft, true, Move},
            {"Interfaz.FinoDerecha", FARO_TEXT("Editor", "MenuDisFinoDer", "Un poco a la de&recha"), FineHelp, {VK_RIGHT, Shift}, EDesignAction::FineRight, true, Move},
            {"Interfaz.FinoArriba", FARO_TEXT("Editor", "MenuDisFinoArr", "&Un poco hacia arriba"), FineHelp, {VK_UP, Shift}, EDesignAction::FineUp, true, Move},
            {"Interfaz.FinoAbajo", FARO_TEXT("Editor", "MenuDisFinoAba", "Un p&oco hacia abajo"), FineHelp, {VK_DOWN, Shift}, EDesignAction::FineDown, true, Move},

            {"Interfaz.Ensanchar", FARO_TEXT("Editor", "MenuGrafoEnsanchar", "&Ensanchar"), SizeHelp, {VK_RIGHT, Alt}, EDesignAction::Widen, false, Size},
            {"Interfaz.Estrechar", FARO_TEXT("Editor", "MenuGrafoEstrechar", "E&strechar"), SizeHelp, {VK_LEFT, Alt}, EDesignAction::Narrow, false, Size},
            {"Interfaz.Alargar", FARO_TEXT("Editor", "MenuGrafoAlargar", "&Alargar"), SizeHelp, {VK_DOWN, Alt}, EDesignAction::Lengthen, false, Size},
            {"Interfaz.Acortar", FARO_TEXT("Editor", "MenuGrafoAcortar", "A&cortar"), SizeHelp, {VK_UP, Alt}, EDesignAction::Shorten, false, Size},

            {"Interfaz.Acercar", FARO_TEXT("Editor", "MenuGrafoAcercar", "&Acercar"), FARO_TEXT("Editor", "DescGrafoAcercar", "Agranda lo que se ve en el lienzo."),
             {VK_OEM_PLUS, Ctrl}, EDesignAction::ZoomIn, false, View},
            {"Interfaz.Alejar", FARO_TEXT("Editor", "MenuGrafoAlejar", "A&lejar"),
             FARO_TEXT("Editor", "DescGrafoAlejar", "Hace más pequeño lo que se ve, para que quepa más."), {VK_OEM_MINUS, Ctrl}, EDesignAction::ZoomOut, false, View},
            {"Interfaz.VerEntera", FARO_TEXT("Editor", "MenuDisEntera", "Ver la pantalla &entera"),
             FARO_TEXT("Editor", "DescDisEntera", "Vuelve a enseñar la pantalla de juego completa."), {'0', Ctrl}, EDesignAction::ZoomReset, false, View},
            {"Interfaz.VistaIzquierda", FARO_TEXT("Editor", "MenuGrafoVistaIzq", "Desplazar a la &izquierda"), PanHelp, {VK_LEFT, Ctrl | Shift}, EDesignAction::PanLeft, false, View},
            {"Interfaz.VistaDerecha", FARO_TEXT("Editor", "MenuGrafoVistaDer", "Desplazar a la &derecha"), PanHelp, {VK_RIGHT, Ctrl | Shift}, EDesignAction::PanRight, false, View},
            {"Interfaz.VistaArriba", FARO_TEXT("Editor", "MenuGrafoVistaArr", "Desplazar hacia a&rriba"), PanHelp, {VK_UP, Ctrl | Shift}, EDesignAction::PanUp, false, View},
            {"Interfaz.VistaAbajo", FARO_TEXT("Editor", "MenuGrafoVistaAba", "Desplazar hacia a&bajo"), PanHelp, {VK_DOWN, Ctrl | Shift}, EDesignAction::PanDown, false, View},
            {"Interfaz.Pantalla1280", FARO_TEXT("Editor", "MenuDisPantalla1", "Pantalla de 1280 × &720"), ScreenHelp, {}, EDesignAction::Screen1280, false, View},
            {"Interfaz.Pantalla1920", FARO_TEXT("Editor", "MenuDisPantalla2", "Pantalla de 1920 × 10&80"), ScreenHelp, {}, EDesignAction::Screen1920, false, View},
            {"Interfaz.Pantalla1024", FARO_TEXT("Editor", "MenuDisPantalla3", "Pantalla de 102&4 × 768"), ScreenHelp, {}, EDesignAction::Screen1024, false, View},
        };
        const char* const AnchorIds[] = {"Interfaz.Anclar1", "Interfaz.Anclar2", "Interfaz.Anclar3", "Interfaz.Anclar4", "Interfaz.Anclar5",
                                         "Interfaz.Anclar6", "Interfaz.Anclar7", "Interfaz.Anclar8", "Interfaz.Anclar9"};
        const TArray<FText> AnchorNames = FWidgetDesigner::GetAnchorNames();
        for (size_t Index = 0; Index < AnchorNames.size(); ++Index)
        {
            Entries.push_back({AnchorIds[Index], AnchorNames[Index],
                               FARO_TEXT("Editor", "DescDisAnclar",
                                         "Pega el widget elegido a ese sitio de su Canvas. Se queda ahí aunque cambie el tamaño de la pantalla."),
                               {}, static_cast<EDesignAction>(static_cast<int>(EDesignAction::Anchor) + static_cast<int>(Index)), false, Anchor});
        }

        Commands.AddMenu("Interfaz", FARO_TEXT("Editor", "MenuInterfaz", "&Interfaz"));
        Commands.AddSubmenu(FName(FCommandRegistry::RootMenu), "Interfaz");
        const std::pair<const char*, FText> Submenus[] = {{Events, FARO_TEXT("Editor", "MenuDisEventos", "E&ventos")},
                                                          {Walk, FARO_TEXT("Editor", "MenuDisRecorrer", "Re&correr")},
                                                          {Order, FARO_TEXT("Editor", "MenuDisOrdenar", "Orden &y panel")},
                                                          {Move, FARO_TEXT("Editor", "MenuDisMover", "&Mover")},
                                                          {Size, FARO_TEXT("Editor", "MenuDisTamano", "Cam&biar el tamaño")},
                                                          {Anchor, FARO_TEXT("Editor", "MenuDisAnclar", "Pegar a un &sitio")},
                                                          {View, FARO_TEXT("Editor", "MenuDisVista", "V&ista")}};
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddMenu(Id, Label);
        }
        for (const FEntry& Entry : Entries)
        {
            if (*Entry.Id == '\0')
            {
                Commands.AddMenuSeparator("Interfaz");
                continue;
            }
            const EDesignAction Action = Entry.Action;
            const bool bScreen = Action == EDesignAction::Screen1280 || Action == EDesignAction::Screen1920 || Action == EDesignAction::Screen1024;
            Commands.Register({.Id = Entry.Id,
                               .Label = Entry.Label,
                               .Description = Entry.Description,
                               .DefaultChord = Entry.Chord,
                               .Context = FName("Widget"),
                               .bAllowRepeat = Entry.Menu == Move || Entry.Menu == Size || Entry.Menu == Order || (Entry.Menu == View && !bScreen),
                               .bNativeChord = Entry.bNative,
                               .Execute =
                                   [this, Action]
                               {
                                   // Desde el menú o la paleta, primero el foco: el resultado se ve y se lee en su panel.
                                   EEditorPanelId Active = EEditorPanelId::Viewport;
                                   if (!GetActivePanel(Active) || Active != EEditorPanelId::Widget)
                                   {
                                       GoToPanel(EEditorPanelId::Widget);
                                   }
                                   if (Context.DesignAction)
                                   {
                                       Context.DesignAction(Action);
                                   }
                               },
                               .CanExecute = [this, Action] { return Context.CanDesignAction && Context.CanDesignAction(Action); },
                               .IsChecked = bScreen ? std::function<bool()>([this, Action] { return Context.IsDesignChecked && Context.IsDesignChecked(Action); })
                                                    : std::function<bool()>(),
                               .DisabledText = FARO_TEXT("Editor", "DisOrdenNo",
                                                         "Ahora no se puede: hace falta una interfaz abierta, sin probarla, y un widget elegido que lo permita."),
                               .DisabledReason = [this, Action] { return Context.DescribeDesignProblem ? Context.DescribeDesignProblem(Action) : FString(); }});
            Commands.AddMenuCommand(Entry.Menu, Entry.Id);
        }
        Commands.AddMenuSeparator("Interfaz");
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddSubmenu("Interfaz", Id);
        }
    }

    // Aparte: usa órdenes de otros menús, que tienen que estar ya registradas.
    void FEditorMainWindow::BuildWidgetContextMenu()
    {
        Commands.AddMenu("Widget", FText());
        for (const char* Id : {"Interfaz.Anadir", "Interfaz.Detalles", "Interfaz.Enlazar", "Interfaz.IrAlEvento", "", "Interfaz.Duplicar", "Interfaz.Renombrar",
                               "Interfaz.Eliminar", "Interfaz.Describir", "", "Editar.Deshacer", "Editar.Rehacer", "", "Interfaz.Probar", "Interfaz.Detener",
                               "Interfaz.Comprobar", "Interfaz.Guardar", "Interfaz.Nueva", ""})
        {
            *Id == '\0' ? Commands.AddMenuSeparator("Widget") : Commands.AddMenuCommand("Widget", Id);
        }
        for (const char* Id : {"Interfaz.Eventos", "Interfaz.Recorrer", "Interfaz.Ordenar", "Interfaz.Mover", "Interfaz.Tamano", "Interfaz.Anclar", "Interfaz.Vista"})
        {
            Commands.AddSubmenu("Widget", Id);
        }
        Commands.AddMenuSeparator("Widget");
        Commands.AddSubmenu("Widget", "Ver.Mover");
        Commands.AddMenuCommand("Widget", "Ver.OcultarActivo");
        Commands.AddSubmenu("Widget", "Ver.Tamano");
        Commands.AddMenuSeparator("Widget");
        Commands.AddMenuCommand("Widget", "Herramientas.Paleta");
    }
}
