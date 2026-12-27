// ProjectFile.h — un proyecto de juego en disco (etapa 14A).
//
//   MiJuego/
//     MiJuego.faroproject         este archivo, en JSON: se puede leer y versionar
//     Content/                    lo que el motor ve como /Game
//       Niveles/Principal.json    el nivel con el que se empieza
//
// Abrir un proyecto es montar su Content en /Game: el resto del motor no sabe que hay proyectos.
#pragma once

#include <filesystem>
#include <string_view>

#include "Containers/Array.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"
#include "String/Text.h"

namespace Faro
{
    class FVirtualFileSystem;

    FARO_ENUM(EProjectTemplate, uint8, Empty, ThirdPerson, FirstPerson, Platformer2D, AudioGame);
    inline constexpr int32 ProjectTemplateCount = 5;

    [[nodiscard]] FText GetProjectTemplateName(EProjectTemplate Template);
    [[nodiscard]] FText GetProjectTemplateDescription(EProjectTemplate Template);

    inline constexpr std::wstring_view ProjectExtension = L".faroproject";

    struct FProjectFile
    {
        FARO_STRUCT(FProjectFile)
        FARO_PROPERTY("Proyecto", int32, Version) = 1;
        FARO_PROPERTY("Proyecto", FString, Name);
        FARO_PROPERTY("Proyecto", EProjectTemplate, Template) = EProjectTemplate::Empty; // de cuál salió: solo informa
        FARO_PROPERTY("Proyecto", FString, StartLevel) = "/Game/Niveles/Principal.json";

        std::filesystem::path File; // de dónde se leyó; no se guarda

        [[nodiscard]] std::filesystem::path GetRoot() const { return File.parent_path(); }
        [[nodiscard]] std::filesystem::path GetContentDir() const { return File.parent_path() / L"Content"; }
        void Mount(FVirtualFileSystem& FileSystem) const; // /Game
    };

    // Si falla, OutError es una frase para leer en voz alta.
    bool LoadProject(const std::filesystem::path& File, FProjectFile& Out, FString& OutError);

    // Vacío si vale; si no, qué le pasa. El nombre es también el de la carpeta y el del archivo.
    [[nodiscard]] FString CheckProjectName(const FString& Name);

    struct FNewProject
    {
        FString Name;
        std::filesystem::path Folder; // dentro se crea la carpeta del proyecto
        EProjectTemplate Template = EProjectTemplate::Empty;
    };
    // Crea la carpeta, el archivo y el nivel inicial. No toca nada que ya exista, y si algo falla quita lo que hubiera creado.
    bool CreateProject(const FNewProject& Desc, FProjectFile& Out, FString& OutError);

    // --- Proyectos recientes ---------------------------------------------------------------------
    // Primero el último abierto. Los que ya no están en el disco no se borran solos: puede ser una unidad sin conectar.
    struct FRecentProjects
    {
        FARO_STRUCT(FRecentProjects)
        FARO_PROPERTY("Proyectos", int32, Version) = 1;
        FARO_PROPERTY("Proyectos", TArray<FString>, Files);

        static constexpr size_t MaxFiles = 10;
        void Add(const std::filesystem::path& File);
        void Remove(const std::filesystem::path& File);
    };

    inline constexpr std::string_view RecentProjectsPath = "/Saved/Config/RecentProjects.json";
    [[nodiscard]] FRecentProjects LoadRecentProjects(std::string_view VirtualPath = RecentProjectsPath); // sin archivo, vacía
    bool SaveRecentProjects(const FRecentProjects& Projects, std::string_view VirtualPath = RecentProjectsPath);
}
