// EditorPreferences.cpp — ver EditorPreferences.h.
#include "Preferences/EditorPreferences.h"

#include <algorithm>

namespace Faro::Editor
{
    bool FEditorPreferences::Sanitize()
    {
        const FEditorPreferences Before = *this;
        // Tamaño en pasos del diálogo (100, 125, 150…): así el valor guardado siempre se puede
        // elegir en la lista.
        FontScalePercent = std::clamp(FontScalePercent, MinFontScalePercent, MaxFontScalePercent);
        FontScalePercent = MinFontScalePercent +
                           ((FontScalePercent - MinFontScalePercent + FontScaleStepPercent / 2) / FontScaleStepPercent) * FontScaleStepPercent;
        FocusThickness = std::clamp(FocusThickness, MinFocusThicknessDip, MaxFocusThicknessDip);
        ViewportLinePixels = std::clamp(ViewportLinePixels, MinViewportLinePixels, MaxViewportLinePixels);
        ViewportMoveStep = NearestStep(ViewportMoveSteps, ViewportMoveStep);
        ViewportRotateStep = NearestStep(ViewportRotateSteps, ViewportRotateStep);
        ViewportScaleStep = NearestStep(ViewportScaleSteps, ViewportScaleStep);
        // Un nombre de familia de Windows cabe en LOGFONT (32 caracteres con el nulo).
        if (FontFace.CharCount() > 31)
        {
            FontFace = FString();
        }
        return Before.FontScalePercent != FontScalePercent || Before.FocusThickness != FocusThickness ||
               Before.FontFace != FontFace || Before.ViewportLinePixels != ViewportLinePixels ||
               Before.ViewportMoveStep != ViewportMoveStep || Before.ViewportRotateStep != ViewportRotateStep ||
               Before.ViewportScaleStep != ViewportScaleStep;
    }

    bool FEditorPreferences::ShouldReduceMotion(bool bSystemReduceMotion) const noexcept
    {
        switch (ReduceMotion)
        {
        case EReduceMotionMode::Always:
            return true;
        case EReduceMotionMode::Never:
            return false;
        case EReduceMotionMode::FollowSystem:
        default:
            return bSystemReduceMotion;
        }
    }

    const FThemePalette* GetSchemePalette(EEditorColorScheme Scheme)
    {
        // Orden: Window, WindowText, Face, FaceText, Highlight, HighlightText, Border.
        static const FThemePalette Light = {{
            FColor::FromHex(0xFFFFFF),
            FColor::FromHex(0x1A1A1A),
            FColor::FromHex(0xF3F3F3),
            FColor::FromHex(0x1A1A1A),
            FColor::FromHex(0x0063B1),
            FColor::FromHex(0xFFFFFF),
            FColor::FromHex(0x6E6E6E),
        }};
        static const FThemePalette Dark = {{
            FColor::FromHex(0x1E1E1E),
            FColor::FromHex(0xF0F0F0),
            FColor::FromHex(0x2B2B2B),
            FColor::FromHex(0xF0F0F0),
            FColor::FromHex(0x4CC2FF),
            FColor::FromHex(0x000000),
            FColor::FromHex(0x8A8A8A),
        }};
        switch (Scheme)
        {
        case EEditorColorScheme::Light:
            return &Light;
        case EEditorColorScheme::Dark:
            return &Dark;
        case EEditorColorScheme::System:
        default:
            return nullptr;
        }
    }

    EEditorColorScheme ResolveColorScheme(EEditorColorScheme Preferred, bool bSystemHighContrast) noexcept
    {
        return bSystemHighContrast ? EEditorColorScheme::System : Preferred;
    }
}
