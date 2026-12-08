// FaroBuild.h — identidad de la configuración de compilación.
//
// Faro.props define exactamente UNA de estas macros según la configuración:
//   FARO_DEBUG        sin optimizar, todas las comprobaciones.
//   FARO_DEVELOPMENT  optimizado, con comprobaciones y herramientas de editor (uso diario).
//   FARO_RELEASE      lo que se distribuye.
// Aquí garantizamos que las tres existen siempre (valen 0 o 1). Así el código puede escribir
// `#if FARO_RELEASE` sin preguntarse si la macro está definida, y un error de configuración
// (ninguna o dos a la vez) se detecta al compilar, no al depurar.
#pragma once

#ifndef FARO_DEBUG
    #define FARO_DEBUG 0
#endif
#ifndef FARO_DEVELOPMENT
    #define FARO_DEVELOPMENT 0
#endif
#ifndef FARO_RELEASE
    #define FARO_RELEASE 0
#endif

static_assert(FARO_DEBUG + FARO_DEVELOPMENT + FARO_RELEASE == 1,
              "Debe definirse exactamente una configuración: FARO_DEBUG, FARO_DEVELOPMENT o FARO_RELEASE.");

// Nombre legible de la configuración (para títulos de ventana, registros y anuncios).
#if FARO_DEBUG
    #define FARO_CONFIG_NAME "Debug"
#elif FARO_DEVELOPMENT
    #define FARO_CONFIG_NAME "Development"
#else
    #define FARO_CONFIG_NAME "Release"
#endif
