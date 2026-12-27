// ProjectFile.cpp — ver ProjectFile.h.
#include "Project/ProjectFile.h"

#include <algorithm>
#include <fstream>
#include <iterator>

#include "FileSystem/VirtualFileSystem.h"
#include "Project/ProjectTemplates.h"
#include "Serialization/JsonSerializer.h"

namespace Faro
{
    FARO_IMPLEMENT_ENUM(EProjectTemplate);
    FARO_IMPLEMENT_STRUCT(FProjectFile);
    FARO_IMPLEMENT_STRUCT(FRecentProjects);

    namespace
    {
        constexpr int32 ProjectVersion = 1;
        constexpr int64 MaxNameLength = 60;
        // Los mismos límites que declaran las propiedades.
        constexpr int32 MinWindowWidth = 640;
        constexpr int32 MaxWindowWidth = 7680;
        constexpr int32 MinWindowHeight = 360;
        constexpr int32 MaxWindowHeight = 4320;

        FString PathText(const std::filesystem::path& Path) { return FString::FromWide(Path.wstring()); }

        bool WriteText(const std::filesystem::path& File, const FString& Text)
        {
            std::ofstream Stream(File, std::ios::binary);
            Stream.write(Text.View().data(), static_cast<std::streamsize>(Text.View().size()));
            Stream.close();
            return static_cast<bool>(Stream);
        }

        bool SameFile(const FString& Left, const std::filesystem::path& Right)
        {
            return Left.EqualsIgnoreCase(PathText(Right).View());
        }
    }

    FText GetProjectTemplateName(EProjectTemplate Template)
    {
        switch (Template)
        {
        case EProjectTemplate::Empty: return FARO_TEXT("Proyecto", "Plantilla.Empty", "Vacía");
        case EProjectTemplate::ThirdPerson: return FARO_TEXT("Proyecto", "Plantilla.ThirdPerson", "Tercera persona");
        case EProjectTemplate::FirstPerson: return FARO_TEXT("Proyecto", "Plantilla.FirstPerson", "Primera persona");
        case EProjectTemplate::Platformer2D: return FARO_TEXT("Proyecto", "Plantilla.Platformer2D", "Plataformas 2D");
        case EProjectTemplate::AudioGame: return FARO_TEXT("Proyecto", "Plantilla.AudioGame", "Juego de audio");
        }
        return FText();
    }

    FText GetProjectTemplateDescription(EProjectTemplate Template)
    {
        switch (Template)
        {
        case EProjectTemplate::Empty:
            return FARO_TEXT("Proyecto", "PlantillaDesc.Empty", "Un suelo sin fin y un punto de inicio. El personaje ya anda, salta y se agacha.");
        case EProjectTemplate::ThirdPerson:
            return FARO_TEXT("Proyecto", "PlantillaDesc.ThirdPerson",
                             "La cámara sigue al personaje desde atrás. Trae una escalera, una plataforma, una rampa, una pared y tres balizas que visitar.");
        case EProjectTemplate::FirstPerson:
            return FARO_TEXT("Proyecto", "PlantillaDesc.FirstPerson",
                             "Se ve por los ojos del personaje. Trae dos salas unidas por una puerta y tres balizas que visitar.");
        case EProjectTemplate::Platformer2D:
            return FARO_TEXT("Proyecto", "PlantillaDesc.Platformer2D",
                             "Se ve de lado y se anda a izquierda y derecha. Trae plataformas, dos fosos que se saltan y una meta. Avisa antes de cada foso.");
        case EProjectTemplate::AudioGame:
            return FARO_TEXT("Proyecto", "PlantillaDesc.AudioGame",
                             "Se juega entero sin mirar la pantalla: se va de baliza en baliza de oído, con sonar para las paredes y narración de todo lo que pasa.");
        }
        return FText();
    }

    void FProjectFile::Mount(FVirtualFileSystem& FileSystem) const { FileSystem.Mount("/Game", GetContentDir()); }

    bool LoadProject(const std::filesystem::path& File, FProjectFile& Out, FString& OutError)
    {
        std::ifstream Stream(File, std::ios::binary);
        if (!Stream)
        {
            OutError = FormatText(FARO_TEXT("Proyecto", "NoSeAbre", "No se encuentra el proyecto {}, o no se puede leer."), PathText(File));
            return false;
        }
        const std::string Text((std::istreambuf_iterator<char>(Stream)), std::istreambuf_iterator<char>());
        FProjectFile Loaded;
        FString Problem;
        if (!FJsonSerializer::FromString(Text, Loaded, &Problem))
        {
            OutError = FormatText(FARO_TEXT("Proyecto", "Danado", "El archivo del proyecto está dañado. {}"), Problem);
            return false;
        }
        if (Loaded.Version < 1 || Loaded.Version > ProjectVersion)
        {
            OutError = FARO_TEXT("Proyecto", "OtraVersion", "El proyecto es de una versión más nueva de Faro.").ToString();
            return false;
        }
        std::error_code Ignored;
        Loaded.File = std::filesystem::absolute(File, Ignored);
        // Un archivo escrito a mano puede traer cualquier cosa, y una ventana de un píxel no se encuentra.
        Loaded.WindowWidth = std::clamp(Loaded.WindowWidth, MinWindowWidth, MaxWindowWidth);
        Loaded.WindowHeight = std::clamp(Loaded.WindowHeight, MinWindowHeight, MaxWindowHeight);
        if (Loaded.Name.IsEmpty())
        {
            Loaded.Name = PathText(File.stem());
        }
        if (!std::filesystem::is_directory(Loaded.GetContentDir(), Ignored))
        {
            OutError = FormatText(FARO_TEXT("Proyecto", "SinContenido", "Al proyecto {} le falta la carpeta Content."), Loaded.Name);
            return false;
        }
        Out = std::move(Loaded);
        return true;
    }

    FString CheckProjectName(const FString& Name)
    {
        if (Name.IsEmpty())
        {
            return FARO_TEXT("Proyecto", "NombreVacio", "Escribe un nombre para el proyecto.").ToString();
        }
        if (Name.CharCount() > MaxNameLength)
        {
            return FormatText(FARO_TEXT("Proyecto", "NombreLargo", "El nombre es demasiado largo: como mucho, {} caracteres."), MaxNameLength);
        }
        const bool bControl = std::ranges::any_of(Name.View(), [](char Letter) { return static_cast<unsigned char>(Letter) < 32; });
        if (bControl || Name.View().find_first_of("\\/:*?\"<>|") != std::string_view::npos)
        {
            // En palabras: un lector de pantalla puede callarse los signos sueltos.
            return FARO_TEXT("Proyecto", "NombreSignos",
                             "El nombre no puede llevar barras, dos puntos, asterisco, interrogación, comillas, menor, mayor ni barra vertical.")
                .ToString();
        }
        if (Name.View().front() == ' ' || Name.View().back() == ' ' || Name.View().back() == '.')
        {
            return FARO_TEXT("Proyecto", "NombreExtremos", "El nombre no puede empezar ni acabar en espacio, ni acabar en punto.").ToString();
        }
        // Windows se los guarda, también con extensión: «con.txt».
        const FString Stem = FString(Name.View().substr(0, Name.View().find('.'))).ToUpper();
        constexpr std::string_view Reserved[] = {"CON", "PRN", "AUX", "NUL"};
        const bool bPort = Stem.View().size() == 4 && (Stem.StartsWith("COM") || Stem.StartsWith("LPT")) && Stem.View()[3] >= '1' && Stem.View()[3] <= '9';
        if (bPort || std::ranges::find(Reserved, Stem.View()) != std::end(Reserved))
        {
            return FormatText(FARO_TEXT("Proyecto", "NombreReservado", "Windows no deja usar el nombre {}. Elige otro."), Name);
        }
        return {};
    }

    TArray<FString> FindProjectLevels(const FProjectFile& Project)
    {
        TArray<FString> Levels;
        std::error_code Problem;
        const std::filesystem::path Content = Project.GetContentDir();
        for (std::filesystem::recursive_directory_iterator It(Content, Problem), End; !Problem && It != End; It.increment(Problem))
        {
            // En Niveles y sus subcarpetas: en Content también hay otros archivos .json que no son niveles.
            const std::filesystem::path Relative = It->path().lexically_relative(Content);
            if (It->is_regular_file(Problem) && FString::FromWide(Relative.extension().wstring()).EqualsIgnoreCase(".json") && !Relative.empty() &&
                FString::FromWide(Relative.begin()->wstring()).EqualsIgnoreCase("Niveles"))
            {
                Levels.push_back(FString::Printf("/Game/{}", FString::FromWide(Relative.generic_wstring())));
            }
        }
        std::sort(Levels.begin(), Levels.end(), [](const FString& A, const FString& B) { return A.View() < B.View(); });
        return Levels;
    }

    FString CheckProjectSettings(const FProjectFile& Project)
    {
        if (Project.Name.IsEmpty() || Project.Name.Contains("\n"))
        {
            return FARO_TEXT("Ajustes", "SinNombre", "El juego necesita un nombre.").ToString();
        }
        const TArray<FString> Levels = FindProjectLevels(Project);
        if (std::none_of(Levels.begin(), Levels.end(), [&Project](const FString& Level) { return Level.EqualsIgnoreCase(Project.StartLevel.View()); }))
        {
            return FormatText(FARO_TEXT("Ajustes", "SinNivel", "El nivel inicial {} no existe."), Project.StartLevel);
        }
        return FString();
    }

    bool SaveProject(const FProjectFile& Project, FString& OutError)
    {
        OutError = CheckProjectSettings(Project);
        if (!OutError.IsEmpty())
        {
            return false;
        }
        std::filesystem::path Temporary = Project.File;
        Temporary += L".tmp";
        std::error_code Problem;
        bool bWritten = WriteText(Temporary, FJsonSerializer::ToString(Project));
        if (bWritten)
        {
            std::filesystem::rename(Temporary, Project.File, Problem);
            bWritten = !Problem;
        }
        if (!bWritten)
        {
            std::filesystem::remove(Temporary, Problem);
            OutError = FormatText(FARO_TEXT("Ajustes", "NoEscribe", "No se ha podido guardar {}. Comprueba que hay sitio y que el archivo no es de solo lectura."),
                                  PathText(Project.File));
        }
        return bWritten;
    }

    bool CreateProject(const FNewProject& Desc, FProjectFile& Out, FString& OutError)
    {
        OutError = CheckProjectName(Desc.Name);
        if (!OutError.IsEmpty())
        {
            return false;
        }
        if (!Desc.Folder.is_absolute())
        {
            OutError = FARO_TEXT("Proyecto", "CarpetaRelativa", "Escribe la carpeta completa, con su unidad. Por ejemplo, C:\\Juegos.").ToString();
            return false;
        }
        const std::filesystem::path Root = Desc.Folder / Desc.Name.ToWide();
        std::error_code Problem;
        if (std::filesystem::exists(Root, Problem) || Problem)
        {
            OutError = Problem ? FormatText(FARO_TEXT("Proyecto", "CarpetaMal", "No se puede usar la carpeta {}."), PathText(Desc.Folder))
                               : FormatText(FARO_TEXT("Proyecto", "YaExiste", "Ya existe una carpeta {} ahí. Elige otro nombre u otra carpeta."), Desc.Name);
            return false;
        }
        // El nivel, antes de tocar el disco.
        FJsonValue Level;
        if (!BuildTemplateLevel(Desc.Template, Level))
        {
            OutError = FARO_TEXT("Proyecto", "PlantillaFallo", "No se ha podido montar el nivel de la plantilla.").ToString();
            return false;
        }
        FProjectFile Project;
        Project.Name = Desc.Name;
        Project.Template = Desc.Template;
        Project.File = Root / (Desc.Name.ToWide() + std::wstring(ProjectExtension));

        std::filesystem::create_directories(Root / L"Content" / L"Niveles", Problem);
        const bool bWritten = !Problem && WriteText(Root / L"Content" / L"Niveles" / L"Principal.json", Level.ToString(true)) &&
                              WriteText(Project.File, FJsonSerializer::ToString(Project));
        if (!bWritten)
        {
            // La carpeta del proyecto no existía: todo lo que hay dentro es de ahora. La que la contiene se deja.
            std::error_code Ignored;
            std::filesystem::remove_all(Root, Ignored);
            OutError = FormatText(FARO_TEXT("Proyecto", "NoEscribe", "No se ha podido escribir en {}. Comprueba que la carpeta admite cambios y que hay sitio."),
                                  PathText(Desc.Folder));
            return false;
        }
        Out = std::move(Project);
        return true;
    }

    void FRecentProjects::Add(const std::filesystem::path& File)
    {
        Remove(File);
        Files.insert(Files.begin(), PathText(File));
        if (Files.size() > MaxFiles)
        {
            Files.resize(MaxFiles);
        }
    }

    void FRecentProjects::Remove(const std::filesystem::path& File)
    {
        std::erase_if(Files, [&File](const FString& Other) { return SameFile(Other, File); });
    }

    FRecentProjects LoadRecentProjects(std::string_view VirtualPath)
    {
        FString Text;
        FRecentProjects Loaded;
        const FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        if (!FileSystem.Exists(VirtualPath) || !FileSystem.ReadTextFile(VirtualPath, Text) || !FJsonSerializer::FromString(Text.View(), Loaded))
        {
            return {}; // la lista es una comodidad: dañada, se empieza otra
        }
        return Loaded;
    }

    bool SaveRecentProjects(const FRecentProjects& Projects, std::string_view VirtualPath)
    {
        return FVirtualFileSystem::Get().WriteTextFile(VirtualPath, FJsonSerializer::ToString(Projects).View());
    }
}
