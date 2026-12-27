// ProjectPackager.cpp — ver ProjectPackager.h.
#include "Project/ProjectPackager.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>

#include "Assets/AssetCooker.h"
#include "Assets/AssetRegistry.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Input/InputConfig.h"
#include "String/TextLocalization.h"

namespace Faro
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr const wchar_t* GameFolder = L"Juego";
        constexpr const wchar_t* CookedFolder = L"Cocinado";
        constexpr const wchar_t* ManifestName = L"FaroPaquete.txt";
        constexpr const wchar_t* ReadmeName = L"LEEME.html";

        // Qué parte del total es cada fase. Copiar es lo que más tarda en un disco lento.
        constexpr float CookingEnd = 0.4f;
        constexpr float CopyingEnd = 0.95f;

        FString PathText(const fs::path& Path) { return FString::FromWide(Path.wstring()); }

        // «Juego/Content/Niveles/Principal.json», en minúsculas: Windows no las distingue.
        std::string MakeKey(const fs::path& Relative) { return FString::FromWide(Relative.generic_wstring()).ToLower().ToStdString(); }

        bool IsInside(const fs::path& Path, const fs::path& Folder)
        {
            std::error_code Problem;
            const fs::path Relative = fs::weakly_canonical(Path, Problem).lexically_relative(fs::weakly_canonical(Folder, Problem));
            return !Problem && !Relative.empty() && *Relative.begin() != L"..";
        }

        std::optional<std::string> ReadText(const fs::path& File)
        {
            std::ifstream Stream(File, std::ios::binary);
            if (!Stream)
            {
                return std::nullopt;
            }
            return std::string(std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>());
        }

        // Por qué no se ha podido, en palabras y con lo que se puede hacer.
        FString DescribeReason(const std::error_code& Problem)
        {
            switch (Problem.value())
            {
            case ERROR_DISK_FULL:
            case ERROR_HANDLE_DISK_FULL: return FARO_TEXT("Empaquetar", "SinSitio", "No queda sitio en el disco: libera espacio o elige otra unidad.").ToString();
            case ERROR_ACCESS_DENIED:
            case ERROR_WRITE_PROTECT: return FARO_TEXT("Empaquetar", "SinPermiso", "Windows no deja escribir ahí. Elige una carpeta tuya, por ejemplo Documentos.").ToString();
            case ERROR_SHARING_VIOLATION:
            case ERROR_LOCK_VIOLATION: return FARO_TEXT("Empaquetar", "EnUso", "Otro programa lo está usando: ciérralo y vuelve a empaquetar.").ToString();
            case ERROR_FILE_NOT_FOUND:
            case ERROR_PATH_NOT_FOUND: return FARO_TEXT("Empaquetar", "NoEsta", "No se encuentra, o la ruta es demasiado larga. Prueba con una carpeta más cerca de la raíz del disco.").ToString();
            default: return FormatText(FARO_TEXT("Empaquetar", "OtroMotivo", "Windows da el error {}. Prueba con otra carpeta."), Problem.value());
            }
        }

        // Los archivos que puso el motor en un paquete. Nada si la carpeta no es un paquete.
        std::optional<std::set<std::string>> ReadManifest(const fs::path& Package)
        {
            const std::optional<std::string> Text = ReadText(Package / GameFolder / ManifestName);
            if (!Text)
            {
                return std::nullopt;
            }
            std::set<std::string> Files;
            for (size_t Start = 0; Start < Text->size();)
            {
                const size_t End = std::min(Text->find('\n', Start), Text->size());
                Files.insert(Text->substr(Start, End - Start));
                Start = End + 1;
            }
            return Files;
        }

        // Vacío si no hay nada en Target, o si todo lo que hay lo puso el motor.
        FString CheckReplace(const fs::path& Target)
        {
            std::error_code Problem;
            if (!fs::exists(Target, Problem) && !Problem)
            {
                return {};
            }
            const std::optional<std::set<std::string>> Known = ReadManifest(Target);
            if (!Known)
            {
                return FormatText(FARO_TEXT("Empaquetar", "CarpetaAjena", "Ya existe {} y no es un juego empaquetado. Cámbiale el nombre o elige otra carpeta."), PathText(Target));
            }
            for (fs::recursive_directory_iterator It(Target, Problem), End; !Problem && It != End; It.increment(Problem))
            {
                const fs::path Relative = It->path().lexically_relative(Target);
                if (!It->is_directory(Problem) && !Known->contains(MakeKey(Relative)))
                {
                    return FormatText(FARO_TEXT("Empaquetar", "ArchivoAjeno", "En {} hay un archivo que no es del juego: {}. Llévalo a otro sitio, para que no se pierda, y vuelve a empaquetar."),
                                      PathText(Target), PathText(Relative));
                }
            }
            return Problem ? FormatText(FARO_TEXT("Empaquetar", "NoSeMira", "No se puede leer {}. {}"), PathText(Target), DescribeReason(Problem)) : FString();
        }

        // Un nombre libre junto a Target. Lo que quedara de un corte de luz no se toca: podría no ser nuestro.
        fs::path MakeSibling(const fs::path& Target, const wchar_t* Suffix)
        {
            for (int32 Number = 1;; ++Number)
            {
                fs::path Candidate = Target;
                Candidate += std::wstring(L" (") + Suffix + (Number > 1 ? L" " + std::to_wstring(Number) : std::wstring()) + L")";
                std::error_code Problem;
                if (!fs::exists(Candidate, Problem))
                {
                    return Candidate;
                }
            }
        }

        // El antivirus y el indizador de Windows abren un momento lo recién copiado, y mientras tanto la carpeta no se puede
        // renombrar. Se espera un poco antes de darlo por imposible.
        void RenameFolder(const fs::path& From, const fs::path& To, std::error_code& Problem)
        {
            constexpr int32 Attempts = 20;
            constexpr DWORD WaitMs = 100;
            for (int32 Attempt = 1;; ++Attempt)
            {
                fs::rename(From, To, Problem);
                const bool bBusy = Problem.value() == ERROR_ACCESS_DENIED || Problem.value() == ERROR_SHARING_VIOLATION;
                if (!Problem || !bBusy || Attempt == Attempts)
                {
                    return;
                }
                Sleep(WaitMs);
            }
        }

        // Quita la carpeta a medio hacer si no se llega al final.
        struct FScopedFolder
        {
            fs::path Path;
            explicit FScopedFolder(fs::path InPath) : Path(std::move(InPath)) {}
            ~FScopedFolder()
            {
                std::error_code Ignored;
                fs::remove_all(Path, Ignored);
            }
            FScopedFolder(const FScopedFolder&) = delete;
            FScopedFolder& operator=(const FScopedFolder&) = delete;
        };

        struct FCopy
        {
            fs::path From;
            fs::path To; // relativa al paquete
        };

        // Todos los archivos de una carpeta por los que Accept diga que sí. Accept recibe la ruta relativa.
        bool AddFolder(const fs::path& From, const fs::path& To, const std::function<bool(const fs::path&)>& Accept, TArray<FCopy>& Out, FString& OutError)
        {
            std::error_code Problem;
            for (fs::recursive_directory_iterator It(From, Problem), End; !Problem && It != End; It.increment(Problem))
            {
                const fs::path Relative = It->path().lexically_relative(From);
                if (It->is_regular_file(Problem) && Accept(Relative))
                {
                    Out.push_back({It->path(), To / Relative});
                }
            }
            if (Problem)
            {
                OutError = FormatText(FARO_TEXT("Empaquetar", "NoSeMira", "No se puede leer {}. {}"), PathText(From), DescribeReason(Problem));
            }
            return !Problem;
        }

        bool IsAssetFile(const fs::path& Path)
        {
            const FString Name = PathText(Path.filename()).ToLower();
            return Name.EndsWith(AssetExtension) || Name.EndsWith(AssetTextExtension);
        }

        // Los originales de los assets (el .gltf, el .wav...) ya están dentro de lo cocinado, y quien hizo el juego no espera
        // repartirlos. Pero un nivel también puede usar un archivo suelto por su ruta: ese hace falta.
        std::set<std::string> FindUnusedSources(const FAssetRegistry& Registry, const FProjectFile& Project)
        {
            std::string Levels;
            for (const FString& Level : FindProjectLevels(Project))
            {
                Levels += FString(ReadText(*Registry.GetFileSystem().Resolve(Level.View())).value_or(std::string())).ToLower().ToStdString();
            }
            std::set<std::string> Unused;
            for (const FAssetInfo* const Info : Registry.GetAssets())
            {
                // Van juntos: el .bin no sale en el nivel, solo el .gltf que lo lee.
                const bool bUsed = std::ranges::any_of(Info->Header.Sources, [&Levels](const FAssetSourceFile& Source)
                                                       { return Levels.find(Source.Path.ToLower().ToStdString()) != std::string::npos; });
                for (const FAssetSourceFile& Source : Info->Header.Sources)
                {
                    if (!bUsed)
                    {
                        Unused.insert(Source.Path.ToLower().ToStdString());
                    }
                }
            }
            return Unused;
        }

        bool WriteText(const fs::path& File, const std::string_view Text)
        {
            std::ofstream Stream(File, std::ios::binary);
            Stream.write(Text.data(), static_cast<std::streamsize>(Text.size()));
            Stream.close();
            return static_cast<bool>(Stream);
        }

        FString Escape(const FString& Text)
        {
            std::string Result;
            for (const char Letter : Text.View())
            {
                switch (Letter)
                {
                case '&': Result += "&amp;"; break;
                case '<': Result += "&lt;"; break;
                case '>': Result += "&gt;"; break;
                case '"': Result += "&quot;"; break;
                default: Result += Letter;
                }
            }
            return FString(Result);
        }

        FString MakeElement(const char* Tag, const FString& Text) { return FString::Printf("<{}>{}</{}>\n", Tag, Escape(Text), Tag); }

        // Las teclas de una acción en un dispositivo: «W (adelante), S (atrás)».
        FString DescribeKeys(const FInputContextDesc& Context, const FInputActionDesc& Action, EKeyDevice Device)
        {
            FString Result;
            for (const FInputBindingDesc& Binding : Context.Bindings)
            {
                const FKey Key = FKey::FromName(Binding.Key.View());
                if (Binding.Action != Action.Name || Key.GetDevice() != Device)
                {
                    continue;
                }
                FString Text = Key.GetDisplayName();
                if (const FString Label = Binding.Label.ToString(); !Label.IsEmpty())
                {
                    Text = FString::Printf("{} ({})", Text, Label);
                }
                if (Binding.Trigger == EInputTrigger::DoubleTap)
                {
                    Text = FormatText(FARO_TEXT("Empaquetar", "DosVeces", "{} dos veces seguidas"), Text);
                }
                Result = Result.IsEmpty() ? Text : FString::Printf("{}, {}", Result, Text);
            }
            // Una celda vacía deja la duda de si el lector se la ha saltado.
            if (Result.IsEmpty())
            {
                // Puede que sí se pueda, pero de otra forma: lo cuenta la nota que va bajo la tabla.
                return (Action.Exception.ToString().IsEmpty() ? FARO_TEXT("Empaquetar", "SinTecla", "No tiene") : FARO_TEXT("Empaquetar", "VerNota", "Ver la nota")).ToString();
            }
            return Result;
        }

        // Están en Controles.json para el código C++ y los grafos, que el juego empaquetado todavía no carga: hoy no hacen nada.
        bool IsUnusedAction(const FInputActionDesc& Action)
        {
            return Action.Name == FName("Disparar") || Action.Name == FName("Interactuar") || Action.Name == FName("Inspeccionar");
        }

        FString MakeControlsTable(const FInputConfig& Controls, const FInputContextDesc& Context)
        {
            FString Html = FString::Printf("<table>\n<caption>{}</caption>\n<thead><tr>", Escape(Context.DisplayName.ToString()));
            for (const FText& Header : {FARO_TEXT("Empaquetar", "ColAccion", "Acción"), FARO_TEXT("Empaquetar", "ColTeclado", "Teclado"),
                                        FARO_TEXT("Empaquetar", "ColRaton", "Ratón"), FARO_TEXT("Empaquetar", "ColMando", "Mando")})
            {
                Html += FString::Printf("<th scope=\"col\">{}</th>", Escape(Header.ToString()));
            }
            Html += "</tr></thead>\n<tbody>\n";
            for (const FInputActionDesc& Action : Controls.Actions)
            {
                if (IsUnusedAction(Action) || std::ranges::none_of(Context.Bindings, [&Action](const FInputBindingDesc& Binding) { return Binding.Action == Action.Name; }))
                {
                    continue;
                }
                Html += FString::Printf("<tr><th scope=\"row\">{}</th>", Escape(Action.DisplayName.ToString()));
                for (const EKeyDevice Device : {EKeyDevice::Keyboard, EKeyDevice::Mouse, EKeyDevice::Gamepad})
                {
                    Html += FString::Printf("<td>{}</td>", Escape(DescribeKeys(Context, Action, Device)));
                }
                Html += "</tr>\n";
            }
            Html += "</tbody>\n</table>\n";
            // Dónde está lo que en la tabla sale como «No tiene».
            FString Notes;
            for (const FInputActionDesc& Action : Controls.Actions)
            {
                const FString Note = Action.Exception.ToString();
                if (!Note.IsEmpty() && !IsUnusedAction(Action) && std::ranges::any_of(Context.Bindings, [&Action](const FInputBindingDesc& Binding) { return Binding.Action == Action.Name; }))
                {
                    Notes += FString::Printf("<li>{}: {}</li>\n", Escape(Action.DisplayName.ToString()), Escape(Note));
                }
            }
            if (!Notes.IsEmpty())
            {
                Html += FString::Printf("<ul>\n{}</ul>\n", Notes);
            }
            if (Context.bInterface)
            {
                Html += MakeElement("p", FARO_TEXT("Empaquetar", "LeemeRatonMenus", "Con el ratón, los menús se usan apuntando y haciendo clic.").ToString());
            }
            return Html;
        }
    }

    FText GetPackagePhaseName(EPackagePhase Phase)
    {
        switch (Phase)
        {
        case EPackagePhase::Building: return FARO_TEXT("Empaquetar", "FaseCompilar", "Compilando el programa");
        case EPackagePhase::Cooking: return FARO_TEXT("Empaquetar", "FaseCocinar", "Preparando los assets");
        case EPackagePhase::Copying: return FARO_TEXT("Empaquetar", "FaseCopiar", "Copiando archivos");
        case EPackagePhase::Finishing: return FARO_TEXT("Empaquetar", "FaseTerminar", "Terminando");
        }
        return FText();
    }

    std::filesystem::path GetPackageFolder(const FPackageRequest& Request)
    {
        // Con apellido: lo normal es elegir la carpeta que contiene el proyecto, y ahí «MiJuego» ya existe.
        return Request.Destination / FormatText(FARO_TEXT("Empaquetar", "Carpeta", "{} para Windows"), PathText(Request.Project.File.stem())).ToWide();
    }

    FString CheckPackageRequest(const FPackageRequest& Request)
    {
        if (const FString Problem = CheckProjectSettings(Request.Project); !Problem.IsEmpty())
        {
            return FormatText(FARO_TEXT("Empaquetar", "AjustesMal", "{} Corrígelo en Editar, Ajustes del proyecto."), Problem);
        }
        if (!Request.Destination.is_absolute())
        {
            return FARO_TEXT("Proyecto", "CarpetaRelativa", "Escribe la carpeta completa, con su unidad. Por ejemplo, C:\\Juegos.").ToString();
        }
        if (IsInside(Request.Destination, Request.Project.GetContentDir()) || IsInside(Request.Destination, Request.EngineContent))
        {
            return FARO_TEXT("Empaquetar", "DentroContenido", "El juego no se puede empaquetar dentro de una carpeta Content: el editor tomaría la copia por parte del proyecto. Elige otra.").ToString();
        }
        return CheckReplace(GetPackageFolder(Request));
    }

    bool PackageProject(const FPackageRequest& Request, FPackageResult& Out, const FPackageProgress& Progress)
    {
        Out = {};
        Out.Error = CheckPackageRequest(Request);
        if (!Out.Error.IsEmpty())
        {
            return false;
        }
        const auto Report = [&Progress](EPackagePhase Phase, float Fraction) { return !Progress || Progress(Phase, Fraction); };
        const fs::path Target = GetPackageFolder(Request);
        const fs::path Game = GameFolder;
        const std::wstring Stem = Request.Project.File.stem().wstring();

        std::error_code Problem;
        fs::create_directories(Request.Destination, Problem);
        const FScopedFolder Work(MakeSibling(Target, L"sin terminar"));
        if (!Problem)
        {
            fs::create_directories(Work.Path / Game, Problem);
        }
        if (Problem)
        {
            Out.Error = FormatText(FARO_TEXT("Empaquetar", "SinCarpeta", "No se puede crear la carpeta del juego en {}. {}"), PathText(Request.Destination), DescribeReason(Problem));
            return false;
        }

        // 1. Los assets. Con un sistema de archivos y un registro propios: los del editor son de su hilo.
        FVirtualFileSystem Files;
        Files.Mount("/Engine", Request.EngineContent);
        Request.Project.Mount(Files);
        FAssetRegistry Registry(Files);
        if (!Report(EPackagePhase::Cooking, 0.0f))
        {
            return false;
        }
        Out.Warnings = Registry.Scan();
        FCookResult Cooked;
        if (!CookAssets(Registry, Work.Path / Game / CookedFolder, Cooked,
                        [&Report](int32 Done, int32 Total) { return Report(EPackagePhase::Cooking, CookingEnd * static_cast<float>(Done) / static_cast<float>(Total)); }))
        {
            if (!Cooked.Error.IsEmpty())
            {
                Out.Error = FormatText(FARO_TEXT("Empaquetar", "AssetMal", "No se ha podido preparar un asset. {} Vuelve a importarlo y empaqueta otra vez."), Cooked.Error);
            }
            return false;
        }
        Out.AssetCount = Cooked.AssetCount;
        Out.Warnings.insert(Out.Warnings.end(), Cooked.Warnings.begin(), Cooked.Warnings.end());

        // 2. Lo demás se copia tal cual.
        TArray<FCopy> Copies;
        Copies.push_back({Request.Program, fs::path(Stem + L".exe")});
        Copies.push_back({Request.Project.File, Game / Request.Project.File.filename()});
        const std::set<std::string> Unused = FindUnusedSources(Registry, Request.Project);
        const auto IsLibrary = [](const fs::path& Relative) { return PathText(Relative.extension()).EqualsIgnoreCase(".dll"); };
        const auto IsShader = [](const fs::path& Relative) { return PathText(Relative.extension()).EqualsIgnoreCase(".cso"); };
        // El código de los shaders no hace falta, y Content/Game es el proyecto de ejemplo del motor.
        const auto IsEngineFile = [](const fs::path& Relative)
        {
            const FString First = PathText(*Relative.begin());
            return !IsAssetFile(Relative) && !First.EqualsIgnoreCase("Shaders") && !First.EqualsIgnoreCase("Game");
        };
        const auto IsProjectFile = [&Unused](const fs::path& Relative) { return !IsAssetFile(Relative) && !Unused.contains("/game/" + MakeKey(Relative)); };
        if (!AddFolder(Request.RuntimeLibraries, {}, IsLibrary, Copies, Out.Error) || !AddFolder(Request.Shaders, L"Shaders", IsShader, Copies, Out.Error) ||
            !AddFolder(Request.EngineContent, L"Content", IsEngineFile, Copies, Out.Error) ||
            !AddFolder(Request.Project.GetContentDir(), Game / L"Content", IsProjectFile, Copies, Out.Error))
        {
            return false;
        }
        for (size_t Index = 0; Index < Copies.size(); ++Index)
        {
            if (!Report(EPackagePhase::Copying, CookingEnd + (CopyingEnd - CookingEnd) * static_cast<float>(Index) / static_cast<float>(Copies.size())))
            {
                return false;
            }
            const FCopy& Copy = Copies[Index];
            const fs::path To = Work.Path / Copy.To;
            fs::create_directories(To.parent_path(), Problem);
            if (!Problem)
            {
                fs::copy_file(Copy.From, To, Problem);
            }
            if (!Problem)
            {
                // Un original de solo lectura daría una copia que luego no se podría sustituir.
                fs::permissions(To, fs::perms::owner_write, fs::perm_options::add, Problem);
            }
            if (Problem)
            {
                Out.Error = FormatText(FARO_TEXT("Empaquetar", "NoCopia", "No se ha podido copiar {}. {}"), PathText(Copy.From), DescribeReason(Problem));
                return false;
            }
        }

        // 3. El LEEME y la lista de archivos.
        if (!Report(EPackagePhase::Finishing, CopyingEnd))
        {
            return false;
        }
        FInputConfig Controls;
        if (!LoadInputConfig(Request.EngineContent / L"Config" / L"Controles.json", Controls, Out.Error))
        {
            return false;
        }
        bool bWritten = WriteText(Work.Path / ReadmeName, BuildPackageReadme(Request.Project, Controls).View());
        std::string Manifest = MakeKey(Game / ManifestName) + "\n";
        for (fs::recursive_directory_iterator It(Work.Path, Problem), End; !Problem && It != End; It.increment(Problem))
        {
            if (It->is_regular_file(Problem))
            {
                Manifest += MakeKey(It->path().lexically_relative(Work.Path)) + "\n";
                Out.Bytes += It->file_size(Problem);
            }
        }
        bWritten = bWritten && !Problem && WriteText(Work.Path / Game / ManifestName, Manifest);
        if (!bWritten)
        {
            Out.Error = FormatText(FARO_TEXT("Empaquetar", "NoEscribe", "No se ha podido escribir en {}. Comprueba que queda sitio en el disco."), PathText(Request.Destination));
            return false;
        }

        // 4. A su sitio. Se vuelve a mirar: ha pasado un rato.
        Out.Error = CheckReplace(Target);
        if (!Out.Error.IsEmpty())
        {
            return false;
        }
        const bool bReplace = fs::exists(Target, Problem);
        const fs::path Previous = MakeSibling(Target, L"anterior");
        if (bReplace)
        {
            RenameFolder(Target, Previous, Problem);
            if (Problem)
            {
                Out.Error = FormatText(FARO_TEXT("Empaquetar", "Abierto", "No se puede sustituir {}. Si el juego está abierto, o su carpeta en otra ventana, ciérralo y vuelve a empaquetar."),
                                       PathText(Target));
                return false;
            }
        }
        RenameFolder(Work.Path, Target, Problem);
        if (Problem)
        {
            Out.Error = FormatText(FARO_TEXT("Empaquetar", "NoCopia", "No se ha podido copiar {}. {}"), PathText(Target), DescribeReason(Problem));
            if (bReplace)
            {
                std::error_code Ignored;
                RenameFolder(Previous, Target, Ignored);
            }
            return false;
        }
        if (bReplace)
        {
            fs::remove_all(Previous, Problem);
            if (Problem)
            {
                Out.Warnings.push_back(FormatText(FARO_TEXT("Empaquetar", "QuedaAnterior", "No se ha podido borrar el paquete anterior, que está en {}."), PathText(Previous)));
            }
        }
        Out.Folder = Target;
        Out.Program = Target / (Stem + L".exe");
        Report(EPackagePhase::Finishing, 1.0f); // ya está hecho: cancelar aquí no cambia nada
        return true;
    }

    FString BuildPackageReadme(const FProjectFile& Project, const FInputConfig& Controls)
    {
        const FString Name = Escape(Project.Name);
        const FString Program = FString::Printf("{}.exe", PathText(Project.File.stem()));
        // Sin colores fijos: manda el tema del navegador, también en alto contraste.
        FString Html = FString::Printf("<!DOCTYPE html>\n<html lang=\"{}\">\n<head>\n<meta charset=\"utf-8\">\n"
                                       "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>{}</title>\n<style>\n"
                                       ":root {{ color-scheme: light dark; }}\n"
                                       "body {{ font: 1.125rem/1.6 system-ui, sans-serif; max-width: 45rem; margin: 0 auto; padding: 1rem; }}\n"
                                       "table {{ border-collapse: collapse; margin: 1rem 0 2rem; }}\n"
                                       "caption {{ font-weight: bold; text-align: start; padding: 0.5rem 0; }}\n"
                                       "th, td {{ border: 1px solid; padding: 0.4rem 0.6rem; text-align: start; vertical-align: top; }}\n"
                                       "</style>\n</head>\n<body>\n<main>\n<h1>{}</h1>\n",
                                       FTextLocalization::GetCurrentCulture(), Name, Name);
        if (!Project.Description.IsEmpty())
        {
            Html += MakeElement("p", Project.Description);
        }
        Html += MakeElement("p", FormatText(FARO_TEXT("Empaquetar", "LeemeVersion", "Versión {}."), Project.GameVersion));

        Html += MakeElement("h2", FARO_TEXT("Empaquetar", "LeemeEmpezar", "Empezar a jugar").ToString());
        Html += MakeElement("p", FormatText(FARO_TEXT("Empaquetar", "LeemeAbrir", "Abre {}, en esta misma carpeta. No hay que instalar nada, pero el programa necesita los demás archivos: si lo cambias de sitio, lleva la carpeta entera."), Program));
        Html += MakeElement("p", FARO_TEXT("Empaquetar", "LeemeSmartScreen", "La primera vez, Windows puede avisar de que no conoce a quien ha hecho el programa. Si te fías de quien te lo ha dado, elige «Más información» y después «Ejecutar de todas formas».").ToString());
        Html += MakeElement("p", FARO_TEXT("Empaquetar", "LeemeRequisitos", "Necesita Windows 10 u 11 de 64 bits y una tarjeta gráfica compatible con DirectX 11.").ToString());

        Html += MakeElement("h2", FARO_TEXT("Empaquetar", "LeemeControles", "Controles").ToString());
        Html += MakeElement("p", FARO_TEXT("Empaquetar", "LeemeCambiar", "Estas son las teclas de serie. Casi todas se pueden cambiar dentro del juego: abre el menú con Escape, o con Start en el mando, y ve a Opciones, Controles.").ToString());
        for (const FInputContextDesc& Context : Controls.Contexts)
        {
            Html += MakeControlsTable(Controls, Context);
        }
        Html += MakeElement("h3", FARO_TEXT("Empaquetar", "LeemeFijas", "Teclas que no cambian").ToString()) + "<ul>\n";
        for (const FText& Line :
             {FARO_TEXT("Empaquetar", "LeemeF5", "F5: pausa."), FARO_TEXT("Empaquetar", "LeemeF6", "F6: cuándo habla el narrador del juego. Control lo calla."),
              FARO_TEXT("Empaquetar", "LeemeF7", "F7: decir cómo va la partida."), FARO_TEXT("Empaquetar", "LeemeF8", "F8: decir qué hay alrededor."),
              FARO_TEXT("Empaquetar", "LeemeF9", "F9: elegir un volumen; las teclas más y menos lo cambian."), FARO_TEXT("Empaquetar", "LeemeF11", "F11 o Alt+Intro: pantalla completa."),
              FARO_TEXT("Empaquetar", "LeemeF4", "Alt+F4: salir."),
              FARO_TEXT("Empaquetar", "LeemeMenuVentana", "Alt+Espacio, o clic en la franja de texto de abajo: menú con estas mismas órdenes, para usarlas con el ratón. También sirve a pantalla completa.")})
        {
            Html += MakeElement("li", Line.ToString());
        }
        Html += "</ul>\n";

        Html += MakeElement("h2", FARO_TEXT("Empaquetar", "LeemeAccesibilidad", "Accesibilidad").ToString()) + "<ul>\n";
        for (const FText& Line :
             {FARO_TEXT("Empaquetar", "LeemeLector", "Está hecho para usarse con NVDA, JAWS y el Narrador de Windows. Si no hay ninguno en marcha, habla el narrador del propio juego. F6 cambia cuándo habla."),
              FARO_TEXT("Empaquetar", "LeemeDispositivos", "Se juega solo con el teclado, solo con el ratón o solo con un mando."),
              FARO_TEXT("Empaquetar", "LeemeOpciones", "En Opciones, dentro del menú, están los subtítulos, el tamaño de la interfaz, la corrección para daltonismo, la velocidad del juego, la ayuda de puntería y pulsar una vez en lugar de mantener."),
              FARO_TEXT("Empaquetar", "LeemeAuriculares", "El sonido dice de dónde viene cada cosa: se nota más con auriculares."),
              FARO_TEXT("Empaquetar", "LeemeSistema", "Respeta el alto contraste, el tamaño del texto y la reducción de animaciones de Windows.")})
        {
            Html += MakeElement("li", Line.ToString());
        }
        Html += "</ul>\n";

        Html += MakeElement("h2", FARO_TEXT("Empaquetar", "LeemeDatos", "Tus ajustes y cómo desinstalar").ToString());
        Html += MakeElement("p", FormatText(FARO_TEXT("Empaquetar", "LeemeCarpeta", "Las opciones y las teclas que elijas se guardan en %LOCALAPPDATA%\\Faro\\{}. Para quitar el juego, borra la carpeta en la que está este archivo y la de los ajustes."), PathText(Project.File.stem())));
        Html += MakeElement("p", FARO_TEXT("Empaquetar", "LeemeMotor", "Hecho con Faro Engine. Incluye las bibliotecas de Microsoft Visual C++.").ToString());
        return Html + "</main>\n</body>\n</html>\n";
    }

    std::filesystem::path FindPackagedProject(const std::filesystem::path& ExecutableDir)
    {
        std::error_code Problem;
        for (fs::directory_iterator It(ExecutableDir / GameFolder, Problem), End; !Problem && It != End; It.increment(Problem))
        {
            if (PathText(It->path().extension()).EqualsIgnoreCase(FString::FromWide(ProjectExtension).View()))
            {
                return It->path();
            }
        }
        const bool bPackage = fs::exists(ExecutableDir / GameFolder / ManifestName, Problem) || fs::exists(ExecutableDir / GameFolder / CookedFolder, Problem);
        return bPackage ? ExecutableDir / GameFolder / (L"Juego" + std::wstring(ProjectExtension)) : fs::path();
    }

    std::filesystem::path GetCookedDir(const FProjectFile& Project) { return Project.GetRoot() / CookedFolder; }
}
