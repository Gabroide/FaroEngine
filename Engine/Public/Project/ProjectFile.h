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
        FARO_PROPERTY("Proyecto", int32, Version, .HideInDetails()) = 1;
        FARO_PROPERTY("Proyecto", FString, Name,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.Name", "Nombre del juego"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.Name.Ayuda", "Es el título de la ventana y lo primero que dice el lector de pantalla. No cambia el nombre de la carpeta.")));
        FARO_PROPERTY("Proyecto", FString, Description,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.Description", "Descripción"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.Description.Ayuda", "De qué va el juego, en una o dos frases. Se lee en el menú, antes de los controles.")));
        FARO_PROPERTY("Proyecto", FString, GameVersion,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.GameVersion", "Versión del juego"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.GameVersion.Ayuda", "La que ve quien juega. Por ejemplo, 1.0."))) = "1.0";
        FARO_PROPERTY("Proyecto", EProjectTemplate, Template,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.Template", "Plantilla de la que salió"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.Template.Ayuda", "Solo informa: cambiarla no cambiaría el nivel.")).ReadOnly()) = EProjectTemplate::Empty;
        FARO_PROPERTY("Proyecto", FString, StartLevel,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.StartLevel", "Nivel inicial"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.StartLevel.Ayuda", "El nivel con el que empieza el juego, y el que abre el editor la próxima vez."))) = "/Game/Niveles/Principal.json";
        FARO_PROPERTY("Ventana", int32, WindowWidth,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.WindowWidth", "Ancho de la ventana"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.WindowWidth.Ayuda", "Ancho de la imagen, a escala 100 %. Vale para el juego y para Jugar en una ventana nueva.")).Units(FARO_TEXT("Unidades", "Pixeles", "píxeles")).Range(640, 7680).Step(10)) = 1280;
        FARO_PROPERTY("Ventana", int32, WindowHeight,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.WindowHeight", "Alto de la ventana"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.WindowHeight.Ayuda", "Alto de la imagen, a escala 100 %. Vale para el juego y para Jugar en una ventana nueva.")).Units(FARO_TEXT("Unidades", "Pixeles", "píxeles")).Range(360, 4320).Step(10)) = 720;
        FARO_PROPERTY("Ventana", bool, bStartFullscreen,
                      .DisplayName(FARO_TEXT("Ajustes", "Proyecto.bStartFullscreen", "Empezar a pantalla completa"))
                          .Tooltip(FARO_TEXT("Ajustes", "Proyecto.bStartFullscreen.Ayuda", "El juego se abre a pantalla completa. F11 la quita y la pone."))) = false;

        std::filesystem::path File; // de dónde se leyó; no se guarda

        [[nodiscard]] std::filesystem::path GetRoot() const { return File.parent_path(); }
        [[nodiscard]] std::filesystem::path GetContentDir() const { return File.parent_path() / L"Content"; }
        void Mount(FVirtualFileSystem& FileSystem) const; // /Game
    };

    // Si falla, OutError es una frase para leer en voz alta.
    bool LoadProject(const std::filesystem::path& File, FProjectFile& Out, FString& OutError);

    // Escribe los ajustes en su archivo. O queda entero, o el que había no se toca.
    bool SaveProject(const FProjectFile& Project, FString& OutError);
    // Lo mismo que se comprueba al guardar. Vacío si valen; si no, qué les pasa.
    [[nodiscard]] FString CheckProjectSettings(const FProjectFile& Project);
    // Los niveles que hay en la carpeta Content, como rutas virtuales: /Game/Niveles/Principal.json.
    [[nodiscard]] TArray<FString> FindProjectLevels(const FProjectFile& Project);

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
