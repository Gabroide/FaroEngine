// Paths.h — rutas básicas del motor.
//
// Mínimo imprescindible para encontrar Content/ (las tablas de localización) desde cualquier
// ejecutable. Las rutas de proyecto y de usuario llegarán con el sistema de archivos de Platform.
#pragma once

#include <filesystem>

namespace Faro
{
    class FPaths
    {
    public:
        // Carpeta del .exe en ejecución (no la carpeta de trabajo, que depende de cómo se lance).
        [[nodiscard]] static std::filesystem::path GetExecutableDir();
        // Busca la carpeta Content del motor subiendo desde la del .exe (los binarios viven en
        // Binaries/x64/<Config>/). Devuelve una ruta vacía si no la encuentra.
        [[nodiscard]] static std::filesystem::path FindEngineContentDir();
    };
}
