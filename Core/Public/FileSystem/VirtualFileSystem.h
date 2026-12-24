// VirtualFileSystem.h — rutas virtuales /Game/... y /Engine/... mapeadas a carpetas reales.
//
// Por qué: el juego y el editor nunca deben depender de dónde está instalado el motor ni de
// la carpeta del proyecto. Un asset se nombra "/Game/Personajes/Heroe.json" y el sistema de
// archivos virtual (VFS) decide en qué carpeta del disco vive. Así las rutas guardadas en los
// assets son portables, cortas y fáciles de leer en voz alta.
//
// Reglas de las rutas virtuales:
//  - Empiezan por un punto de montaje ("/Game", "/Engine" o el que se monte). Sin distinguir
//    mayúsculas en el punto de montaje: "/game/x" vale.
//  - Separador "/" (también se acepta "\", que se convierte).
//  - Prohibido ".." y las unidades ("C:"): una ruta virtual no puede salir de su carpeta.
//
// Rutas reales en std::filesystem::path (UTF-16 en Windows); rutas virtuales en FString UTF-8.
#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <vector>

#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro
{
    class FVirtualFileSystem
    {
    public:
        // Instancia global del motor. Monta "/Engine" en la carpeta Content del motor si la
        // encuentra (FPaths::FindEngineContentDir). "/Game" lo monta quien abre un proyecto.
        [[nodiscard]] static FVirtualFileSystem& Get();

        // MountPoint: "/Game", "/Engine"... (una sola palabra tras la barra). Sustituye un
        // montaje anterior con el mismo nombre. false si el nombre no es válido.
        bool Mount(std::string_view MountPoint, const std::filesystem::path& Directory);
        bool Unmount(std::string_view MountPoint);
        [[nodiscard]] bool IsMounted(std::string_view MountPoint) const;

        // Ruta real de una ruta virtual. nullopt si no es válida o su punto no está montado.
        [[nodiscard]] std::optional<std::filesystem::path> Resolve(std::string_view VirtualPath) const;

        // Inversa de Resolve: la ruta virtual de un archivo del disco, o nullopt si está fuera de todo
        // montaje. Con montajes anidados (/Game dentro de /Engine) gana el más profundo.
        [[nodiscard]] std::optional<FString> MakeVirtual(const std::filesystem::path& RealPath) const;

        // Puntos montados: "/Engine", "/Game"...
        [[nodiscard]] std::vector<FString> GetMountPoints() const;

        [[nodiscard]] bool Exists(std::string_view VirtualPath) const;
        [[nodiscard]] bool ReadFile(std::string_view VirtualPath, std::vector<uint8>& OutData) const;
        [[nodiscard]] bool ReadTextFile(std::string_view VirtualPath, FString& OutText) const;
        // Crea las carpetas que falten.
        [[nodiscard]] bool WriteFile(std::string_view VirtualPath, std::span<const uint8> Data) const;
        [[nodiscard]] bool WriteTextFile(std::string_view VirtualPath, std::string_view Text) const;

    private:
        struct FMount
        {
            FString Name; // Sin barra y en minúsculas: "game".
            FString DisplayName; // Sin barra, como se montó: "Game".
            std::filesystem::path Directory;
        };

        [[nodiscard]] const FMount* FindMount(std::string_view LowerName) const;

        std::vector<FMount> Mounts;
    };
}
