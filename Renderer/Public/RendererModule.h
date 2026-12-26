// RendererModule.h — identidad del módulo Renderer y su categoría de registro.
//
// Renderer agrupa: dibujado con Direct3D 11 (dispositivo, swap chain, recursos, shaders) y,
// en etapas posteriores, texto con DirectWrite/Direct2D.
#pragma once

#include "Log.h"

namespace Faro::Renderer
{
    // Devuelve el nombre del módulo, legible en voz alta (útil en registros y diagnósticos).
    [[nodiscard]] const char* GetModuleName() noexcept;
}

// Categoría de registro del Renderer (dispositivo, shaders, capa de depuración).
FARO_DECLARE_ENGINE_LOG_CATEGORY(LogRenderer);
