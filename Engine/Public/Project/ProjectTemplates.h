// ProjectTemplates.h — el nivel inicial de cada plantilla (etapa 14A).
//
// Se monta con código y se guarda como cualquier nivel: no hay archivos de plantilla que se queden atrás cuando cambia
// el formato, y los nombres de los actores salen en el idioma de quien crea el proyecto.
#pragma once

#include "Json/Json.h"
#include "Project/ProjectFile.h"

namespace Faro
{
    // En el formato de UWorld::SaveLevelToJson.
    bool BuildTemplateLevel(EProjectTemplate Template, FJsonValue& Out);
}
