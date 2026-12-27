// ViewportStyle.h — colores y modos visuales con los que el editor dibuja en 3D.
//
// Los comparten el viewport (04C) y la previsualización de efectos (13C): las preferencias de contraste, daltonismo y
// anti-parpadeo valen igual en los dos.
#pragma once

#include "DemoScene.h"
#include "EditorContext.h"
#include "Preferences/EditorPreferences.h"
#include "Preferences/EditorTheme.h"
#include "SystemSettings.h"

namespace Faro::Editor
{
    // Swap chain sin sRGB: los valores de 8 bits pasan tal cual (mismo color que GDI).
    [[nodiscard]] inline FLinearColor ToLinearColor(COLORREF Color) noexcept
    {
        return {GetRValue(Color) / 255.0f, GetGValue(Color) / 255.0f, GetBValue(Color) / 255.0f, 1.0f};
    }

    // Colores del tema + modos visuales de las preferencias. El alto contraste de Windows
    // activa al menos los contornos aunque el modo propio esté desactivado.
    [[nodiscard]] inline Renderer::FSceneStyle MakeViewportStyle(const FEditorContext& Context)
    {
        Renderer::FSceneStyle Style;
        Style.Background = ToLinearColor(Theme::GetColor(EThemeColor::Window));
        Style.Foreground = ToLinearColor(Theme::GetColor(EThemeColor::WindowText));
        const bool bSystemContrast = FSystemSettings::Get().IsHighContrast();
        if (const FEditorPreferences* Prefs = Context.Preferences)
        {
            Style.bHighContrast = bSystemContrast || Prefs->ViewportContrast != EViewportContrastMode::Off;
            Style.bSilhouettes = Prefs->ViewportContrast == EViewportContrastMode::Silhouettes;
            // Píxeles físicos: el grosor elegido se multiplica por la escala del monitor.
            Style.LinePixels = static_cast<float>(Prefs->ViewportLinePixels) * Context.DpiScale;
            Style.bShadows = Prefs->bViewportShadows;
            Style.bSkyAndFog = Prefs->bViewportSkyAndFog;
            Style.ColorVision = static_cast<Renderer::EColorVisionDeficiency>(Prefs->ViewportColorVision);
            Style.ColorVisionFilter = static_cast<Renderer::EColorVisionFilter>(Prefs->ViewportColorFilter);
            Style.bAntiFlicker = Prefs->bViewportAntiFlicker;
        }
        else
        {
            Style.bHighContrast = bSystemContrast;
            Style.LinePixels = DefaultViewportLinePixels * Context.DpiScale;
        }
        return Style;
    }
}
