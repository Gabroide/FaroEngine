// PlatformModule.cpp — implementación de la identidad del módulo Platform (ver PlatformModule.h).
#include "PlatformModule.h"

#include "PlatformLog.h"

// Categoría de registro del módulo (declarada en PlatformLog.h).
FARO_DEFINE_LOG_CATEGORY(LogPlatform, Log);

namespace Faro::Platform
{
    const char* GetModuleName() noexcept
    {
        return "Platform";
    }
}
