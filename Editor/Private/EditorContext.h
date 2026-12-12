// EditorContext.h — servicios compartidos entre la ventana principal y los paneles del editor.
//
// Los paneles no conocen la ventana principal: reciben este contexto con lo que necesitan
// (fuente actual, escala DPI, barra de estado y anuncios al lector de pantalla). Así un panel
// se puede mover de zona, o en el futuro a otra ventana, sin cambiar su código.
#pragma once

#include <windows.h>

#include <format>
#include <functional>

#include "Announcer.h"
#include "Log.h"
#include "String/FaroString.h"
#include "String/Text.h"

FARO_DECLARE_LOG_CATEGORY(LogEditor);

namespace Faro::Editor
{
    struct FEditorLayout;

    struct FEditorContext
    {
        HFONT Font = nullptr;
        float DpiScale = 1.0f;
        FEditorLayout* Layout = nullptr;
        FMemoryLogSink* LogSink = nullptr;
        // Pausa propia de la animación del viewport (orden Ver > Pausar animación), además de
        // "reducir animaciones": cualquier contenido en movimiento debe poder detenerse.
        bool bViewportAnimationPaused = false;
        // Muestra el texto en la barra de estado y, si bAnnounce, lo anuncia por UIA con
        // importancia normal (se dice salvo con verbosidad mínima; siempre queda en el historial).
        std::function<void(const FString& Text, bool bAnnounce)> SetStatus;
        // Como SetStatus, pero con importancia, prioridad y señal sonora a elegir.
        std::function<void(const AccessibilityKit::FAnnounceRequest& Request)> Announce;

        [[nodiscard]] int Px(float Dip) const { return static_cast<int>(Dip * DpiScale + 0.5f); }
    };

    // Formatea un texto traducido con marcadores {} (std::format). Si una traducción trae
    // marcadores incorrectos, se devuelve el texto sin formatear en vez de lanzar una excepción.
    template <typename... TArgs>
    [[nodiscard]] FString FormatText(const FText& Pattern, const TArgs&... Args)
    {
        const FString PatternText = Pattern.ToString();
        try
        {
            return FString(std::vformat(PatternText.View(), std::make_format_args(Args...)));
        }
        catch (const std::format_error&)
        {
            return PatternText;
        }
    }
}
