// RuntimeMain.cpp — punto de entrada del ejecutable que lanza un juego empaquetado.
//
// Etapa 00: todavía no hay juego que cargar; solo informa de ello y termina con éxito
// para que la solución completa se pueda compilar y ejecutar desde el primer día.
#include <windows.h>

#include <cstdio>

#include "FaroBuild.h"

int main()
{
    // La consola usa UTF-8 para que las tildes se muestren (y se lean) correctamente.
    SetConsoleOutputCP(CP_UTF8);
    std::printf("Faro Runtime, configuración %s: todavía no hay ningún juego que ejecutar.\n", FARO_CONFIG_NAME);
    return 0;
}
