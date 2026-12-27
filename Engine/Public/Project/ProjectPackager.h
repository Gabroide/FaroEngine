// ProjectPackager.h — de un proyecto a una carpeta que se puede repartir (etapa 14C).
//
//   MiJuego para Windows/
//     MiJuego.exe                 el Runtime
//     LEEME.html                  cómo se juega; con encabezados y tablas, para leerlo con un lector de pantalla
//     *.dll                       las bibliotecas de Visual C++: en el otro equipo no hay Visual Studio
//     Shaders/                    ya compilados
//     Content/                    lo que el motor necesita: textos, controles y mallas
//     Juego/                      el proyecto; es lo que busca el Runtime para saber que es un juego empaquetado
//       MiJuego.faroproject
//       Content/                  niveles y demás archivos sueltos
//       Cocinado/                 los assets (AssetCooker.h)
//       FaroPaquete.txt           qué archivos ha puesto el motor
//
// Aquí solo se juntan archivos ya hechos. Compilar es cosa de quien llama, así que las pruebas empaquetan sin MSBuild.
#pragma once

#include <filesystem>
#include <functional>

#include "Containers/Array.h"
#include "Project/ProjectFile.h"

namespace Faro
{
    class FVirtualFileSystem;
    struct FInputConfig;

    struct FPackageRequest
    {
        FProjectFile Project;
        std::filesystem::path Destination; // dentro se crea la carpeta del juego
        std::filesystem::path EngineContent;
        // Lo que sale de compilar. CheckPackageRequest no lo mira: se llama antes.
        std::filesystem::path Program;          // Runtime.exe
        std::filesystem::path Shaders;          // carpeta con los .cso
        std::filesystem::path RuntimeLibraries; // carpeta con las DLL de Visual C++
    };

    enum class EPackagePhase : uint8
    {
        Building, // la pone quien compila: PackageProject no la usa
        Cooking,
        Copying,
        Finishing,
    };
    [[nodiscard]] FText GetPackagePhaseName(EPackagePhase Phase);

    // De 0 a 1. Falso = cancelar.
    using FPackageProgress = std::function<bool(EPackagePhase Phase, float Fraction)>;

    struct FPackageResult
    {
        std::filesystem::path Folder;
        std::filesystem::path Program; // el .exe que se abre
        int32 AssetCount = 0;
        uint64 Bytes = 0;
        TArray<FString> Warnings;
        FString Error; // vacío y sin éxito = cancelado
    };

    // La carpeta que se crearía: «<Destino>/MiJuego para Windows».
    [[nodiscard]] std::filesystem::path GetPackageFolder(const FPackageRequest& Request);

    // Lo que se puede saber antes de compilar, que tarda. Vacío si se puede empaquetar; si no, qué pasa y qué hacer.
    [[nodiscard]] FString CheckPackageRequest(const FPackageRequest& Request);

    // Se monta en una carpeta aparte y solo ocupa su sitio al final: si algo falla, el paquete anterior sigue entero. Un
    // paquete anterior se sustituye; una carpeta con algo que no puso el motor, nunca. Se puede llamar desde otro hilo.
    bool PackageProject(const FPackageRequest& Request, FPackageResult& Out, const FPackageProgress& Progress = {});

    // LEEME.html, en el idioma actual y con las teclas de serie.
    [[nodiscard]] FString BuildPackageReadme(const FProjectFile& Project, const FInputConfig& Controls);

    // --- En el Runtime ---------------------------------------------------------------------------
    // El proyecto que acompaña al ejecutable; vacío si no es un juego empaquetado. Si lo es pero le falta el archivo, la ruta
    // en la que debería estar: así abrirlo falla y se dice, en vez de empezar otra cosa.
    [[nodiscard]] std::filesystem::path FindPackagedProject(const std::filesystem::path& ExecutableDir);
    [[nodiscard]] std::filesystem::path GetCookedDir(const FProjectFile& Project);
}
