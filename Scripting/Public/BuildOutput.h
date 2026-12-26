// BuildOutput.h — de las líneas de MSBuild a errores que se entienden al oírlos (etapa 11A).
//
//   C:\Juego\Source\Faro.cpp(12,5): error C2065: 'x': identificador no declarado [C:\Juego\Juego.vcxproj]
//
// pasa a ser   Source\Faro.cpp, línea 12, columna 5: 'x': identificador no declarado (C2065)
//
// Solo texto, sin procesos: lo prueban los Tests.
#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::Scripting
{
    struct FBuildDiagnostic
    {
        FString File; // relativo al proyecto si está dentro; o quien da el error ("LINK")
        int32 Line = 0; // 0 = el error no es de una línea concreta (enlazador, MSBuild)
        int32 Column = 0;
        FString Code; // "C2065"; puede faltar
        FString Message;

        friend bool operator==(const FBuildDiagnostic&, const FBuildDiagnostic&) = default;
    };

    // Vacío si la línea no es un error.
    [[nodiscard]] std::optional<FBuildDiagnostic> ParseBuildError(std::string_view Line, const std::filesystem::path& ProjectFolder);

    // Todos los errores de un registro de MSBuild en UTF-8, en orden y sin repetir. Con los avisos
    // tratados como errores, el compilador solo dice "un aviso se trata como error" (C2220) y el motivo
    // va en el aviso: se devuelve el aviso.
    [[nodiscard]] TArray<FBuildDiagnostic> ParseBuildErrors(std::string_view Log, const std::filesystem::path& ProjectFolder);

    [[nodiscard]] FString DescribeBuildError(const FBuildDiagnostic& Error);
}
