// ProjectBrowserDialog.h — Project Browser (etapa 14A): abrir un proyecto reciente o crear uno de una plantilla.
//
// Es lo primero que se ve al arrancar, antes que la ventana principal. Todo está en una sola pantalla y en orden de Tab,
// sin pestañas ni páginas: recientes, plantilla con su descripción, nombre, carpeta y crear.
#pragma once

#include <windows.h>

#include "Project/ProjectFile.h"

namespace Faro::Editor
{
    // bCreate: empieza por la parte de crear. false si se cierra sin elegir. Owner puede ser nulo, al arrancar.
    // Notice: algo que decir al abrirse, como que el proyecto pedido no existe.
    bool RunProjectBrowser(HWND Owner, HFONT Font, bool bCreate, const FString& Notice, FProjectFile& Out);
}
