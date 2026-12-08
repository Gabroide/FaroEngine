// Paths.cpp — implementación de FPaths (ver Paths.h).
#include "Paths.h"

#include <string>
#include <system_error>

#include <windows.h>

namespace Faro
{
    std::filesystem::path FPaths::GetExecutableDir()
    {
        // MAX_PATH no basta con rutas largas: se agranda el búfer hasta que quepa.
        std::wstring Buffer(MAX_PATH, L'\0');
        while (true)
        {
            const DWORD Length = GetModuleFileNameW(nullptr, Buffer.data(), static_cast<DWORD>(Buffer.size()));
            if (Length == 0)
            {
                return {};
            }
            if (Length < Buffer.size())
            {
                Buffer.resize(Length);
                return std::filesystem::path(Buffer).parent_path();
            }
            Buffer.resize(Buffer.size() * 2);
        }
    }

    std::filesystem::path FPaths::FindEngineContentDir()
    {
        std::filesystem::path Directory = GetExecutableDir();
        // Unos pocos niveles bastan (Binaries/x64/Config → raíz); así no se recorre todo el disco.
        for (int Level = 0; Level < 6 && !Directory.empty(); ++Level)
        {
            std::error_code ErrorCode;
            const std::filesystem::path Candidate = Directory / L"Content";
            if (std::filesystem::is_directory(Candidate, ErrorCode))
            {
                return Candidate;
            }
            const std::filesystem::path Parent = Directory.parent_path();
            if (Parent == Directory)
            {
                break;
            }
            Directory = Parent;
        }
        return {};
    }
}
