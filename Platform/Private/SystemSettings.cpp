// SystemSettings.cpp — lectura de las preferencias de accesibilidad (ver SystemSettings.h).
#include "SystemSettings.h"

#include <windows.h>

#include <algorithm>

#include "Log.h"
#include "PlatformLog.h"

namespace Faro
{
    namespace
    {
        // El tamaño de texto no tiene SystemParametersInfo: Windows lo guarda en el registro
        // (valor DWORD de 100 a 225, en porcentaje). Si no existe, el usuario nunca lo cambió.
        float QueryTextScale()
        {
            DWORD Value = 0;
            DWORD Size = sizeof(Value);
            const LSTATUS Status = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility",
                                                L"TextScaleFactor", RRF_RT_REG_DWORD, nullptr, &Value, &Size);
            if (Status != ERROR_SUCCESS)
            {
                return 1.0f;
            }
            return std::clamp(static_cast<float>(Value) / 100.0f, 1.0f, 2.25f);
        }
    }

    FSystemSettings& FSystemSettings::Get()
    {
        static FSystemSettings Instance;
        return Instance;
    }

    FSystemSettings::FSystemSettings() : Current(Query()) {}

    FSystemAccessibilitySettings FSystemSettings::Query()
    {
        FSystemAccessibilitySettings Result;

        HIGHCONTRASTW HighContrast{};
        HighContrast.cbSize = sizeof(HighContrast);
        if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(HighContrast), &HighContrast, 0))
        {
            Result.bHighContrast = (HighContrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
            if (Result.bHighContrast && HighContrast.lpszDefaultScheme != nullptr)
            {
                Result.HighContrastScheme = FString::FromWide(HighContrast.lpszDefaultScheme);
            }
        }

        BOOL bAnimations = TRUE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &bAnimations, 0))
        {
            Result.bReduceMotion = bAnimations == FALSE;
        }

        Result.TextScale = QueryTextScale();
        return Result;
    }

    bool FSystemSettings::Refresh()
    {
        FSystemAccessibilitySettings Latest = Query();
        if (Latest == Current)
        {
            return false;
        }
        const FSystemAccessibilitySettings Old = Current;
        Current = std::move(Latest);
        FARO_LOG(LogPlatform, Log, "Cambian las preferencias del sistema: {}", Describe(Current));
        OnChanged.Broadcast(Old, Current);
        return true;
    }

    FString FSystemSettings::Describe(const FSystemAccessibilitySettings& Settings)
    {
        const FString Contrast = Settings.bHighContrast
                                     ? (Settings.HighContrastScheme.IsEmpty()
                                            ? FString("alto contraste activado")
                                            : FString::Printf("alto contraste activado ({})", Settings.HighContrastScheme))
                                     : FString("alto contraste desactivado");
        return FString::Printf("{}; animaciones {}; tamaño del texto {} %.", Contrast,
                               Settings.bReduceMotion ? "reducidas" : "activadas",
                               static_cast<int32>(Settings.TextScale * 100.0f + 0.5f));
    }
}
