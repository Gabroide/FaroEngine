// GameModuleTemplate.h — crea los archivos de un módulo de juego nuevo (etapa 11A).
//
// El módulo es un proyecto normal de Visual Studio (.vcxproj de tipo DLL y su .sln), escrito tal
// cual: sin generadores. Se puede abrir y compilar en Visual Studio o desde el editor de Faro.
#pragma once

#include <filesystem>

#include "String/FaroString.h"

namespace Faro::Scripting
{
    // Vacío si vale; si no, qué le pasa, en una frase para leer en voz alta.
    [[nodiscard]] FString CheckGameModuleName(const FString& Name);

    // Escribe en Folder el proyecto Name y un actor de ejemplo. No sustituye nada: si algún archivo ya
    // existe, falla sin tocar nada. EngineRoot es la carpeta de Faro.props.
    bool CreateGameModule(const std::filesystem::path& Folder, const FString& Name, const std::filesystem::path& EngineRoot,
                          FString* OutError = nullptr);

    // El .vcxproj de la carpeta; vacío si no hay ninguno. Con varios, el primero por orden alfabético.
    [[nodiscard]] std::filesystem::path FindGameProject(const std::filesystem::path& Folder);
}
