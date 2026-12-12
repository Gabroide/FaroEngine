// RendererModule.cpp — identidad del módulo Renderer (ver RendererModule.h).
#include "RendererModule.h"

FARO_DEFINE_LOG_CATEGORY(LogRenderer, Log);

namespace Faro::Renderer
{
    const char* GetModuleName() noexcept
    {
        return "Renderer";
    }
}
