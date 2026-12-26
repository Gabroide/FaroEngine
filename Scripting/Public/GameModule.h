// GameModule.h — lo que declara la DLL de un juego para que el editor la acepte (etapa 11A).
//
// En UN .cpp del juego (la plantilla ya lo trae):   FARO_IMPLEMENT_GAME_MODULE()
//
// La DLL y el editor comparten clases de C++, así que tienen que estar compilados igual: una lista
// de Debug no ocupa lo mismo que una de Release y mezclarlas corrompería la memoria. La función que
// exporta esta macro dice con qué se compiló, y el editor rechaza la DLL si no coincide.
#pragma once

#include "FaroBuild.h"

// Se sube si cambia lo que el editor espera de un módulo.
#define FARO_GAME_MODULE_API "1"

#if FARO_DEBUG
#define FARO_GAME_MODULE_CONFIGURATION "Debug"
#elif FARO_DEVELOPMENT
#define FARO_GAME_MODULE_CONFIGURATION "Development"
#else
#define FARO_GAME_MODULE_CONFIGURATION "Release"
#endif

#define FARO_GAME_MODULE_INFO "FaroGameModule " FARO_GAME_MODULE_API " " FARO_GAME_MODULE_CONFIGURATION

#define FARO_IMPLEMENT_GAME_MODULE()                                      \
    extern "C" __declspec(dllexport) const char* FaroGameModuleInfo()     \
    {                                                                     \
        return FARO_GAME_MODULE_INFO;                                     \
    }
