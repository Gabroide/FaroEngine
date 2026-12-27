// EditorSequencer.cpp — órdenes del Secuenciador (etapa 13D), parte de la ventana principal.
//
// Aquí solo se registran: menú Cinemática, atajos, paleta y menú contextual. Las atiende el panel (Context.SequenceAction).
// Todo lo que hace el ratón sobre la línea de tiempo tiene aquí su orden.
#include "EditorMainWindow.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr uint8 Ctrl = FKeyChord::Control;
        constexpr uint8 Shift = FKeyChord::Shift;
        constexpr uint8 Alt = FKeyChord::Alt;
    }

    bool FEditorMainWindow::IsSequencerActive() const
    {
        EEditorPanelId Active = EEditorPanelId::Viewport;
        return GetActivePanel(Active) && Active == EEditorPanelId::Sequencer && Context.SequenceAction && Context.CanSequenceAction && Context.GetSequenceStepLabel;
    }

    void FEditorMainWindow::RegisterSequencerCommands()
    {
        struct FEntry
        {
            const char* Id; // vacío = separador
            FText Label;
            FText Description;
            FKeyChord Chord;
            ESequenceAction Action = ESequenceAction::New;
            const char* Menu = "Cinematica";
            bool bNative = false; // la atiende la línea de tiempo: en la paleta, Supr no debe borrar lo elegido en otro sitio
            bool bRepeat = false;
        };
        const char* const Keys = "Cinematica.Claves";
        const char* const Tracks = "Cinematica.Pistas";
        const char* const Go = "Cinematica.Ir";
        const char* const View = "Cinematica.Ver";
        const FText MoveKeyHelp = FARO_TEXT("Cinematica", "DescMoverClave", "Cambia de momento la clave del cursor. Si el sitio está ocupado, pasa por encima. Es lo mismo que arrastrarla.");
        const FText CursorHelp = FARO_TEXT("Cinematica", "DescCursor", "Mueve el cursor de tiempo, haya o no una clave. Es lo mismo que arrastrarlo en la regla.");
        const FEntry Entries[] = {
            {"Cinematica.Nueva", FARO_TEXT("Cinematica", "MenuNueva", "&Nueva cinemática"), FARO_TEXT("Cinematica", "DescNueva", "Empieza una cinemática vacía de cinco segundos."), {},
             ESequenceAction::New},
            {"Cinematica.Guardar", FARO_TEXT("Cinematica", "MenuGuardar", "&Guardar la cinemática"),
             FARO_TEXT("Cinematica", "DescGuardar", "Guarda la cinemática abierta como recurso. En su panel, también con Ctrl+S."), {}, ESequenceAction::Save},
            {"Cinematica.Comprobar", FARO_TEXT("Cinematica", "MenuComprobar", "&Comprobar"),
             FARO_TEXT("Cinematica", "DescComprobar",
                       "Busca actores que faltan, cortes demasiado seguidos, que parpadean, y lo que solo se ve o solo se oye."), {VK_F7, 0}, ESequenceAction::Check},
            {"Cinematica.Duracion", FARO_TEXT("Cinematica", "MenuDuracion", "&Duración..."), FARO_TEXT("Cinematica", "DescDuracion", "Cambia lo que dura la cinemática."), {},
             ESequenceAction::SetDuration},
            {"Cinematica.CrearCamara", FARO_TEXT("Cinematica", "MenuCrearCamara", "Crear cá&mara en la vista actual"),
             FARO_TEXT("Cinematica", "DescCrearCamara", "Pone en el nivel una cámara que ve lo mismo que ahora el Viewport, para usarla en los cortes."), {}, ESequenceAction::AddCamera},
            {""},

            {"Cinematica.AnadirPista", FARO_TEXT("Cinematica", "MenuAnadirPista", "&Añadir pista..."),
             FARO_TEXT("Cinematica", "DescAnadirPista", "Añade una pista de transformación, cámara, sonido o eventos."), {'E', Ctrl}, ESequenceAction::AddTrack, Tracks},
            {"Cinematica.EditarPista", FARO_TEXT("Cinematica", "MenuEditarPista", "&Cambiar el actor..."),
             FARO_TEXT("Cinematica", "DescEditarPista", "Elige otro actor para la pista elegida. Es lo mismo que un doble clic en su nombre."), {VK_F2, 0}, ESequenceAction::EditTrack, Tracks},
            {"Cinematica.EliminarPista", FARO_TEXT("Cinematica", "MenuEliminarPista", "&Eliminar la pista"),
             FARO_TEXT("Cinematica", "DescEliminarPista", "Elimina la pista elegida con todas sus claves."), {VK_DELETE, Ctrl}, ESequenceAction::DeleteTrack, Tracks},
            {"Cinematica.ActivarPista", FARO_TEXT("Cinematica", "MenuActivarPista", "Pista acti&vada"),
             FARO_TEXT("Cinematica", "DescActivarPista", "Una pista desactivada no hace nada, pero no se pierde."), {'M', Ctrl}, ESequenceAction::ToggleTrack, Tracks},
            {"Cinematica.PistaAntes", FARO_TEXT("Cinematica", "MenuPistaAntes", "Mover hacia a&rriba"), FARO_TEXT("Cinematica", "DescMoverPista", "Cambia el orden de las pistas en la lista."),
             {VK_PRIOR, Ctrl}, ESequenceAction::TrackEarlier, Tracks},
            {"Cinematica.PistaDespues", FARO_TEXT("Cinematica", "MenuPistaDespues", "Mover hacia a&bajo"), FARO_TEXT("Cinematica", "DescMoverPista", "Cambia el orden de las pistas en la lista."),
             {VK_NEXT, Ctrl}, ESequenceAction::TrackLater, Tracks},

            {"Cinematica.AnadirClave", FARO_TEXT("Cinematica", "MenuAnadirClave", "&Añadir clave..."),
             FARO_TEXT("Cinematica", "DescAnadirClave", "Añade una clave a la pista elegida en el momento del cursor. Es lo mismo que un doble clic en un sitio vacío."), {'K', Ctrl},
             ESequenceAction::AddKey, Keys},
            {"Cinematica.CapturarClave", FARO_TEXT("Cinematica", "MenuCapturarClave", "Clave con la &posición actual"),
             FARO_TEXT("Cinematica", "DescCapturarClave", "Guarda en el momento del cursor cómo está ahora el actor en el nivel. Si ya hay una clave, la cambia."), {'J', Ctrl},
             ESequenceAction::CaptureKey, Keys},
            {"Cinematica.EditarClave", FARO_TEXT("Cinematica", "MenuEditarClave", "&Editar la clave..."),
             FARO_TEXT("Cinematica", "DescEditarClave", "Abre los datos de la clave del cursor. Es lo mismo que un doble clic en ella."), {VK_RETURN, 0}, ESequenceAction::EditKey, Keys, true},
            {"Cinematica.DuplicarClave", FARO_TEXT("Cinematica", "MenuDuplicarClave", "D&uplicar la clave"),
             FARO_TEXT("Cinematica", "DescDuplicarClave", "Hace una copia un segundo después, o en el primer sitio libre."), {'D', Ctrl}, ESequenceAction::DuplicateKey, Keys},
            {"Cinematica.EliminarClave", FARO_TEXT("Cinematica", "MenuEliminarClave", "E&liminar la clave"), FARO_TEXT("Cinematica", "DescEliminarClave", "Elimina la clave del cursor."),
             {VK_DELETE, 0}, ESequenceAction::DeleteKey, Keys, true},
            {"Cinematica.ClaveAtras", FARO_TEXT("Cinematica", "MenuClaveAtras", "Un &fotograma antes"), MoveKeyHelp, {VK_LEFT, Ctrl}, ESequenceAction::KeyBack, Keys, false, true},
            {"Cinematica.ClaveAdelante", FARO_TEXT("Cinematica", "MenuClaveAdelante", "Un fotograma &después"), MoveKeyHelp, {VK_RIGHT, Ctrl}, ESequenceAction::KeyForward, Keys, false, true},
            {"Cinematica.ClaveAtrasLargo", FARO_TEXT("Cinematica", "MenuClaveAtrasLargo", "Un &segundo antes"), MoveKeyHelp, {VK_LEFT, Ctrl | Shift}, ESequenceAction::KeyBackLong, Keys, false,
             true},
            {"Cinematica.ClaveAdelanteLargo", FARO_TEXT("Cinematica", "MenuClaveAdelanteLargo", "U&n segundo después"), MoveKeyHelp, {VK_RIGHT, Ctrl | Shift},
             ESequenceAction::KeyForwardLong, Keys, false, true},

            {"Cinematica.ClaveAnterior", FARO_TEXT("Cinematica", "MenuClaveAnterior", "Clave &anterior"), FARO_TEXT("Cinematica", "DescClaveAnterior", "Va a la clave anterior de la pista."),
             {VK_LEFT, 0}, ESequenceAction::PreviousKey, Go, true},
            {"Cinematica.ClaveSiguiente", FARO_TEXT("Cinematica", "MenuClaveSiguiente", "Clave &siguiente"), FARO_TEXT("Cinematica", "DescClaveSiguiente", "Va a la clave siguiente de la pista."),
             {VK_RIGHT, 0}, ESequenceAction::NextKey, Go, true},
            {"Cinematica.PrimeraClave", FARO_TEXT("Cinematica", "MenuPrimeraClave", "&Primera clave"), FARO_TEXT("Cinematica", "DescPrimeraClave", "Va a la primera clave de la pista."),
             {VK_HOME, 0}, ESequenceAction::FirstKey, Go, true},
            {"Cinematica.UltimaClave", FARO_TEXT("Cinematica", "MenuUltimaClave", "&Última clave"), FARO_TEXT("Cinematica", "DescUltimaClave", "Va a la última clave de la pista."), {VK_END, 0},
             ESequenceAction::LastKey, Go, true},
            {"Cinematica.PistaAnterior", FARO_TEXT("Cinematica", "MenuPistaAnterior", "Pista an&terior"), FARO_TEXT("Cinematica", "DescPistaAnterior", "Elige la pista de encima, sin mover el cursor."),
             {VK_UP, 0}, ESequenceAction::PreviousTrack, Go, true},
            {"Cinematica.PistaSiguiente", FARO_TEXT("Cinematica", "MenuPistaSiguiente", "Pista si&guiente"),
             FARO_TEXT("Cinematica", "DescPistaSiguiente", "Elige la pista de debajo, sin mover el cursor."), {VK_DOWN, 0}, ESequenceAction::NextTrack, Go, true},
            {"Cinematica.CursorAtras", FARO_TEXT("Cinematica", "MenuCursorAtras", "Un &fotograma atrás"), CursorHelp, {VK_LEFT, Alt}, ESequenceAction::CursorBack, Go, false, true},
            {"Cinematica.CursorAdelante", FARO_TEXT("Cinematica", "MenuCursorAdelante", "Un fotograma a&delante"), CursorHelp, {VK_RIGHT, Alt}, ESequenceAction::CursorForward, Go, false, true},
            {"Cinematica.CursorAtrasLargo", FARO_TEXT("Cinematica", "MenuCursorAtrasLargo", "Un segund&o atrás"), CursorHelp, {VK_PRIOR, 0}, ESequenceAction::CursorBackLong, Go, true},
            {"Cinematica.CursorAdelanteLargo", FARO_TEXT("Cinematica", "MenuCursorAdelanteLargo", "Un segundo ade&lante"), CursorHelp, {VK_NEXT, 0},
             ESequenceAction::CursorForwardLong, Go, true},
            {"Cinematica.CursorPrincipio", FARO_TEXT("Cinematica", "MenuCursorPrincipio", "P&rincipio"), FARO_TEXT("Cinematica", "DescCursorPrincipio", "Lleva el cursor al principio."),
             {VK_HOME, Ctrl}, ESequenceAction::CursorStart, Go},
            {"Cinematica.CursorFinal", FARO_TEXT("Cinematica", "MenuCursorFinal", "Fi&nal"), FARO_TEXT("Cinematica", "DescCursorFinal", "Lleva el cursor al final."), {VK_END, Ctrl},
             ESequenceAction::CursorEnd, Go},
            {"Cinematica.IrA", FARO_TEXT("Cinematica", "MenuIrA", "Ir a un &momento..."), FARO_TEXT("Cinematica", "DescIrA", "Pide un tiempo en segundos y lleva allí el cursor."), {'G', Ctrl},
             ESequenceAction::GoToTime, Go},

            {"Cinematica.Reproducir", FARO_TEXT("Cinematica", "MenuReproducir", "&Reproducir"),
             FARO_TEXT("Cinematica", "DescReproducir", "La reproduce en el Viewport desde el cursor, o la detiene. En la línea de tiempo, también con Espacio."), {VK_F5, 0},
             ESequenceAction::Play, View},
            {"Cinematica.ReproducirInicio", FARO_TEXT("Cinematica", "MenuReproducirInicio", "Reproducir desde el &principio"),
             FARO_TEXT("Cinematica", "DescReproducirInicio", "La reproduce entera en el Viewport."), {VK_F5, Shift}, ESequenceAction::PlayFromStart, View},
            {"Cinematica.VistaPrevia", FARO_TEXT("Cinematica", "MenuVistaPrevia", "&Vista previa en el Viewport"),
             FARO_TEXT("Cinematica", "DescVistaPrevia", "Mientras el foco está en el Secuenciador, el Viewport enseña el momento del cursor. Al salir, los actores vuelven a su sitio."),
             {'T', Ctrl}, ESequenceAction::TogglePreview, View},
            {"Cinematica.VerEntera", FARO_TEXT("Cinematica", "MenuVerEntera", "Ver &entera"), FARO_TEXT("Cinematica", "DescVerEntera", "Ajusta la línea de tiempo para que quepa todo."), {'0', Ctrl},
             ESequenceAction::Frame, View},
            {"Cinematica.Acercar", FARO_TEXT("Cinematica", "MenuAcercar", "&Acercar"),
             FARO_TEXT("Cinematica", "DescZoom", "Acerca o aleja la línea de tiempo alrededor del cursor. Con el ratón, la rueda."), {VK_OEM_PLUS, Ctrl}, ESequenceAction::ZoomIn, View, false, true},
            {"Cinematica.Alejar", FARO_TEXT("Cinematica", "MenuAlejar", "A&lejar"),
             FARO_TEXT("Cinematica", "DescZoom", "Acerca o aleja la línea de tiempo alrededor del cursor. Con el ratón, la rueda."), {VK_OEM_MINUS, Ctrl}, ESequenceAction::ZoomOut, View, false, true},
            {"Cinematica.Describir", FARO_TEXT("Cinematica", "MenuDescribir", "Decir dónde e&stoy"),
             FARO_TEXT("Cinematica", "DescDescribir", "Dice el momento del cursor, la pista y la clave que haya."), {'I', Ctrl}, ESequenceAction::Describe, View},
            {"Cinematica.Contar", FARO_TEXT("Cinematica", "MenuContar", "&Contar la cinemática"),
             FARO_TEXT("Cinematica", "DescContar", "Abre un texto con todo lo que pasa, en el orden en que pasa."), {'I', Ctrl | Shift}, ESequenceAction::DescribeAll, View},
        };

        Commands.AddMenu("Cinematica", FARO_TEXT("Cinematica", "Menu", "Ci&nemática"));
        Commands.AddSubmenu(FName(FCommandRegistry::RootMenu), "Cinematica");
        const std::pair<const char*, FText> Submenus[] = {{Tracks, FARO_TEXT("Cinematica", "MenuPistas", "&Pistas")},
                                                          {Keys, FARO_TEXT("Cinematica", "MenuClaves", "C&laves")},
                                                          {Go, FARO_TEXT("Cinematica", "MenuIr", "&Ir a")},
                                                          {View, FARO_TEXT("Cinematica", "MenuVer", "&Reproducir y ver")}};
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddMenu(Id, Label);
        }
        for (const FEntry& Entry : Entries)
        {
            if (*Entry.Id == '\0')
            {
                Commands.AddMenuSeparator("Cinematica");
                continue;
            }
            const ESequenceAction Action = Entry.Action;
            FCommandInfo Desc{.Id = Entry.Id,
                              .Label = Entry.Label,
                              .Description = Entry.Description,
                              .DefaultChord = Entry.Chord,
                              .Context = FName("Sequencer"),
                              .bAllowRepeat = Entry.bRepeat,
                              .bNativeChord = Entry.bNative,
                              .Execute =
                                  [this, Action]
                              {
                                  // Desde el menú o la paleta, primero el foco: el resultado se ve y se lee en su panel.
                                  if (!IsSequencerActive())
                                  {
                                      GoToPanel(EEditorPanelId::Sequencer);
                                  }
                                  if (Context.SequenceAction)
                                  {
                                      Context.SequenceAction(Action);
                                  }
                              },
                              .CanExecute = [this, Action] { return Context.CanSequenceAction && Context.CanSequenceAction(Action); },
                              .DisabledText = FARO_TEXT("Cinematica", "OrdenNo", "Ahora no se puede: hace falta una cinemática abierta."),
                              .DisabledReason = [this, Action] { return Context.DescribeSequenceProblem ? Context.DescribeSequenceProblem(Action) : FString(); }};
            if (Action == ESequenceAction::Play || Action == ESequenceAction::TogglePreview || Action == ESequenceAction::ToggleTrack)
            {
                Desc.IsChecked = [this, Action] { return Context.IsSequenceChecked && Context.IsSequenceChecked(Action); };
            }
            Commands.Register(std::move(Desc));
            Commands.AddMenuCommand(Entry.Menu, Entry.Id);
        }
        for (const auto& [Id, Label] : Submenus)
        {
            Commands.AddSubmenu("Cinematica", Id);
        }
    }

    // Aparte: usa órdenes de otros menús, que tienen que estar ya registradas.
    void FEditorMainWindow::BuildSequencerContextMenu()
    {
        const auto Fill = [this](std::initializer_list<const char*> Ids)
        {
            for (const char* const Id : Ids)
            {
                *Id == '\0' ? Commands.AddMenuSeparator("Sequencer") : Commands.AddMenuCommand("Sequencer", Id);
            }
        };
        Commands.AddMenu("Sequencer", FText());
        Fill({"Cinematica.EditarClave", "Cinematica.AnadirClave", "Cinematica.CapturarClave", "Cinematica.DuplicarClave", "Cinematica.EliminarClave", "", "Cinematica.AnadirPista",
              "Cinematica.EditarPista", "Cinematica.ActivarPista", "Cinematica.EliminarPista", "", "Cinematica.Reproducir", "Cinematica.Describir", "Cinematica.Contar",
              "Cinematica.Comprobar", ""});
        for (const char* const Id : {"Cinematica.Pistas", "Cinematica.Claves", "Cinematica.Ir", "Cinematica.Ver"})
        {
            Commands.AddSubmenu("Sequencer", Id);
        }
        Fill({"", "Editar.Deshacer", "Editar.Rehacer", ""});
        Commands.AddSubmenu("Sequencer", "Ver.Mover");
        Commands.AddMenuCommand("Sequencer", "Ver.OcultarActivo");
        Commands.AddSubmenu("Sequencer", "Ver.Tamano");
        Fill({"", "Herramientas.Paleta"});
    }
}
