// VirtualFileSystem.cpp — montajes y traducción de rutas virtuales (ver VirtualFileSystem.h).
#include "FileSystem/VirtualFileSystem.h"

#include <fstream>
#include <system_error>

#include "Log.h"
#include "Paths.h"

namespace Faro
{
    namespace
    {
        char ToLowerAscii(char Character)
        {
            return Character >= 'A' && Character <= 'Z' ? static_cast<char>(Character - 'A' + 'a') : Character;
        }

        // Un nombre de montaje es una palabra de letras, dígitos o guiones bajos.
        bool IsValidMountName(std::string_view Name)
        {
            if (Name.empty())
            {
                return false;
            }
            for (const char Character : Name)
            {
                const char Lower = ToLowerAscii(Character);
                if (!((Lower >= 'a' && Lower <= 'z') || (Character >= '0' && Character <= '9') || Character == '_'))
                {
                    return false;
                }
            }
            return true;
        }

        // "/Game" o "Game" → "game". Vacío si no es válido.
        std::string NormalizeMountName(std::string_view MountPoint)
        {
            if (!MountPoint.empty() && (MountPoint.front() == '/' || MountPoint.front() == '\\'))
            {
                MountPoint.remove_prefix(1);
            }
            if (!IsValidMountName(MountPoint))
            {
                return {};
            }
            std::string Result(MountPoint);
            for (char& Character : Result)
            {
                Character = ToLowerAscii(Character);
            }
            return Result;
        }

        std::filesystem::path ToPath(std::string_view Utf8)
        {
            return std::filesystem::path(FString(Utf8).ToWide());
        }
    }

    FVirtualFileSystem& FVirtualFileSystem::Get()
    {
        // Se crea al primer uso (sin depender del orden de inicialización de globales).
        static FVirtualFileSystem Instance = []
        {
            FVirtualFileSystem FileSystem;
            const std::filesystem::path EngineContent = FPaths::FindEngineContentDir();
            if (!EngineContent.empty())
            {
                FileSystem.Mount("/Engine", EngineContent);
            }
            return FileSystem;
        }();
        return Instance;
    }

    bool FVirtualFileSystem::Mount(std::string_view MountPoint, const std::filesystem::path& Directory)
    {
        const std::string Name = NormalizeMountName(MountPoint);
        if (Name.empty() || Directory.empty())
        {
            FARO_LOG(LogCore, Error, "No se puede montar «{}»: el nombre debe ser una palabra tras la barra, como /Game.",
                     MountPoint);
            return false;
        }
        Unmount(Name);
        const std::string_view Display = MountPoint.front() == '/' || MountPoint.front() == '\\' ? MountPoint.substr(1) : MountPoint;
        Mounts.push_back(FMount{FString(Name), FString(Display), Directory});
        FARO_LOG(LogCore, Log, "Montado /{} en {}.", Name, FString::FromWide(Directory.wstring()));
        return true;
    }

    bool FVirtualFileSystem::Unmount(std::string_view MountPoint)
    {
        const std::string Name = NormalizeMountName(MountPoint);
        return std::erase_if(Mounts, [&Name](const FMount& Mount) { return Mount.Name.View() == Name; }) > 0;
    }

    bool FVirtualFileSystem::IsMounted(std::string_view MountPoint) const
    {
        const std::string Name = NormalizeMountName(MountPoint);
        return !Name.empty() && FindMount(Name) != nullptr;
    }

    const FVirtualFileSystem::FMount* FVirtualFileSystem::FindMount(std::string_view LowerName) const
    {
        for (const FMount& Mount : Mounts)
        {
            if (Mount.Name.View() == LowerName)
            {
                return &Mount;
            }
        }
        return nullptr;
    }

    std::optional<std::filesystem::path> FVirtualFileSystem::Resolve(std::string_view VirtualPath) const
    {
        std::string Normalized(VirtualPath);
        for (char& Character : Normalized)
        {
            if (Character == '\\')
            {
                Character = '/';
            }
        }
        if (Normalized.empty() || Normalized.front() != '/')
        {
            return std::nullopt;
        }

        // Primer segmento = punto de montaje; el resto, la ruta relativa dentro de él.
        const size_t MountEnd = Normalized.find('/', 1);
        const std::string_view MountName =
            std::string_view(Normalized).substr(1, MountEnd == std::string::npos ? std::string::npos : MountEnd - 1);
        const FMount* const Mount = FindMount(NormalizeMountName(MountName));
        if (Mount == nullptr)
        {
            return std::nullopt;
        }

        std::filesystem::path Result = Mount->Directory;
        if (MountEnd == std::string::npos)
        {
            return Result;
        }
        std::string_view Rest = std::string_view(Normalized).substr(MountEnd + 1);
        while (!Rest.empty())
        {
            const size_t Slash = Rest.find('/');
            const std::string_view Segment = Rest.substr(0, Slash);
            Rest = Slash == std::string_view::npos ? std::string_view() : Rest.substr(Slash + 1);
            if (Segment.empty() || Segment == ".")
            {
                continue;
            }
            // ".." saldría de la carpeta montada; ":" permitiría "C:" o flujos alternativos NTFS.
            if (Segment == ".." || Segment.find(':') != std::string_view::npos)
            {
                return std::nullopt;
            }
            Result /= ToPath(Segment);
        }
        return Result;
    }

    std::vector<FString> FVirtualFileSystem::GetMountPoints() const
    {
        std::vector<FString> Result;
        for (const FMount& Mount : Mounts)
        {
            Result.push_back(FString("/" + Mount.DisplayName.ToStdString()));
        }
        return Result;
    }

    std::optional<FString> FVirtualFileSystem::MakeVirtual(const std::filesystem::path& RealPath) const
    {
        const auto Normalize = [](const std::filesystem::path& Path)
        {
            // weakly_canonical resuelve "..", enlaces y mayúsculas aunque el final no exista todavía.
            std::error_code Error;
            const std::filesystem::path Result = std::filesystem::weakly_canonical(Path, Error);
            return Error ? Path.lexically_normal() : Result;
        };
        const std::filesystem::path Real = Normalize(RealPath);
        std::optional<FString> Best;
        size_t BestLength = 0;
        for (const FMount& Mount : Mounts)
        {
            const std::filesystem::path Directory = Normalize(Mount.Directory);
            const std::filesystem::path Relative = Real.lexically_relative(Directory);
            if (Relative.empty() || *Relative.begin() == L"..")
            {
                continue;
            }
            const size_t Length = Directory.native().size();
            if (!Best.has_value() || Length > BestLength)
            {
                std::string Path = "/" + Mount.DisplayName.ToStdString();
                if (Relative != L".")
                {
                    Path += "/" + FString::FromWide(Relative.generic_wstring()).ToStdString();
                }
                Best = FString(std::move(Path));
                BestLength = Length;
            }
        }
        return Best;
    }

    bool FVirtualFileSystem::Exists(std::string_view VirtualPath) const
    {
        const std::optional<std::filesystem::path> Path = Resolve(VirtualPath);
        std::error_code Error;
        return Path.has_value() && std::filesystem::exists(*Path, Error);
    }

    bool FVirtualFileSystem::ReadFile(std::string_view VirtualPath, std::vector<uint8>& OutData) const
    {
        const std::optional<std::filesystem::path> Path = Resolve(VirtualPath);
        if (!Path.has_value())
        {
            return false;
        }
        std::ifstream File(*Path, std::ios::binary | std::ios::ate);
        if (!File)
        {
            return false;
        }
        const std::streamoff Size = File.tellg();
        if (Size < 0)
        {
            return false;
        }
        OutData.resize(static_cast<size_t>(Size));
        File.seekg(0);
        return static_cast<bool>(File.read(reinterpret_cast<char*>(OutData.data()), static_cast<std::streamsize>(Size)));
    }

    bool FVirtualFileSystem::ReadTextFile(std::string_view VirtualPath, FString& OutText) const
    {
        std::vector<uint8> Data;
        if (!ReadFile(VirtualPath, Data))
        {
            return false;
        }
        std::string_view Text(reinterpret_cast<const char*>(Data.data()), Data.size());
        // El Bloc de notas puede añadir la marca BOM de UTF-8 al guardar: se descarta.
        if (Text.starts_with("\xEF\xBB\xBF"))
        {
            Text.remove_prefix(3);
        }
        OutText = FString(Text);
        return true;
    }

    bool FVirtualFileSystem::WriteFile(std::string_view VirtualPath, std::span<const uint8> Data) const
    {
        const std::optional<std::filesystem::path> Path = Resolve(VirtualPath);
        if (!Path.has_value() || !Path->has_parent_path())
        {
            return false;
        }
        std::error_code Error;
        std::filesystem::create_directories(Path->parent_path(), Error);
        std::ofstream File(*Path, std::ios::binary | std::ios::trunc);
        if (!File)
        {
            FARO_LOG(LogCore, Error, "No se puede escribir el archivo {}.", VirtualPath);
            return false;
        }
        File.write(reinterpret_cast<const char*>(Data.data()), static_cast<std::streamsize>(Data.size()));
        return static_cast<bool>(File);
    }

    bool FVirtualFileSystem::WriteTextFile(std::string_view VirtualPath, std::string_view Text) const
    {
        return WriteFile(VirtualPath, std::span(reinterpret_cast<const uint8*>(Text.data()), Text.size()));
    }
}
