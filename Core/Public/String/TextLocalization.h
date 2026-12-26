// TextLocalization.h — tablas de traducción de FText.
//
// Formato de las tablas: un archivo JSON por idioma (Content/Localization/es.json, en.json...),
// con dos niveles: espacio de nombres → clave → texto.
//   {
//     "Editor": { "TituloVentana": "Faro Editor" },
//     "Categorias": { "Salud": "Health" }
//   }
// El nombre del archivo (sin .json) es el código del idioma.
//
// Todo es estático y seguro entre hilos: la interfaz lee textos mientras el juego puede cambiar
// de idioma.
#pragma once

#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

#include "CoreTypes.h"
#include "Log.h"
#include "String/FaroString.h"

namespace Faro
{
    class FTextLocalization
    {
    public:
        // Idioma por defecto: español ("es"), el de los textos fuente del código.
        static void SetCurrentCulture(std::string_view Culture);
        [[nodiscard]] static FString GetCurrentCulture();
        // Idiomas con tabla cargada, en orden alfabético.
        [[nodiscard]] static std::vector<FString> GetAvailableCultures();

        // Carga (o sustituye) la tabla de un idioma. Devuelve false y describe el error si el
        // JSON no es válido o no tiene la forma esperada; en ese caso no se cambia nada.
        static bool LoadCultureFromJson(std::string_view Culture, std::string_view JsonText, FString* OutError = nullptr);
        static bool LoadCultureFromFile(std::string_view Culture, const std::filesystem::path& FilePath,
                                        FString* OutError = nullptr);
        // Carga todos los <idioma>.json de una carpeta. Devuelve cuántos se cargaron; los
        // errores se registran en LogLocalization.
        static int32 LoadCulturesFromDirectory(const std::filesystem::path& Directory);
        static void UnloadAll();

        // Traducción en el idioma actual, si existe.
        [[nodiscard]] static std::optional<FString> FindTranslation(std::string_view Namespace, std::string_view Key);

        // Aumenta cada vez que cambia el idioma o una tabla. La interfaz lo consulta para saber
        // si debe volver a pedir sus textos (y volver a exponerlos por UI Automation).
        [[nodiscard]] static uint64 GetRevision() noexcept;
    };
}

FARO_DECLARE_ENGINE_LOG_CATEGORY(LogLocalization);
