// GameAccessibilitySettings.cpp — ver GameAccessibilitySettings.h.
#include "Accessibility/GameAccessibilitySettings.h"

#include <cmath>

#include "FileSystem/VirtualFileSystem.h"
#include "Math/FaroMath.h"
#include "Serialization/JsonSerializer.h"

namespace Faro
{
    FARO_IMPLEMENT_ENUM(EColorBlindMode);
    FARO_IMPLEMENT_ENUM(ESubtitleBackground);
    FARO_IMPLEMENT_ENUM(ECameraMotion);
    FARO_IMPLEMENT_ENUM(EMenuNarrator);
    FARO_IMPLEMENT_STRUCT(FGameAccessibilitySettings);

    namespace
    {
        constexpr float AimAssistSpeed = 90.0f; // grados por segundo con la ayuda al máximo

        // Un NaN pasaría por Clamp sin cambiar.
        [[nodiscard]] float Limit(float Value, float Minimum, float Maximum, float Default)
        {
            return std::isfinite(Value) ? FMath::Clamp(Value, Minimum, Maximum) : Default;
        }
    }

    void FGameAccessibilitySettings::Sanitize()
    {
        const FGameAccessibilitySettings Default;
        SubtitleScale = Limit(SubtitleScale, 1.0f, 2.5f, Default.SubtitleScale);
        InterfaceScale = Limit(InterfaceScale, 1.0f, 2.0f, Default.InterfaceScale);
        FocusThickness = Limit(FocusThickness, 3.0f, 8.0f, Default.FocusThickness);
        FocusColor = FMath::Clamp(FocusColor, 0, 3);
        GameSpeed = Limit(GameSpeed, 0.3f, 1.0f, Default.GameSpeed);
        AimAssist = Limit(AimAssist, 0.0f, 1.0f, Default.AimAssist);
        NarratorRate = FMath::Clamp(NarratorRate, 0, 100);
        NarratorVolume = FMath::Clamp(NarratorVolume, 10, 100);
    }

    bool FGameAccessibilitySettings::ShouldReduceCameraMotion(bool bSystemReduceMotion) const noexcept
    {
        return CameraMotion == ECameraMotion::Reduced || (CameraMotion == ECameraMotion::FollowSystem && bSystemReduceMotion);
    }

    bool SaveGameAccessibility(const FGameAccessibilitySettings& Settings, std::string_view VirtualPath)
    {
        return FVirtualFileSystem::Get().WriteTextFile(VirtualPath, FJsonSerializer::ToString(Settings).View());
    }

    bool LoadGameAccessibility(FGameAccessibilitySettings& Out, FString& OutError, std::string_view VirtualPath)
    {
        Out = FGameAccessibilitySettings();
        OutError.Empty();
        const FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        if (!FileSystem.Exists(VirtualPath))
        {
            return false;
        }
        FString Text;
        FGameAccessibilitySettings Loaded;
        if (!FileSystem.ReadTextFile(VirtualPath, Text) || !FJsonSerializer::FromString(Text.View(), Loaded, &OutError))
        {
            if (OutError.IsEmpty())
            {
                OutError = FARO_TEXT("Opciones", "NoSeLee", "El archivo no se puede leer.").ToString();
            }
            return false;
        }
        Loaded.Sanitize();
        Out = Loaded;
        return true;
    }

    float ComputeAimAssist(float ViewYaw, float TargetYaw, float Strength, float DeltaSeconds) noexcept
    {
        const float Offset = FMath::UnwindDegrees(TargetYaw - ViewYaw);
        if (Strength <= 0.0f || FMath::Abs(Offset) > AimAssistCone)
        {
            return 0.0f;
        }
        const float Step = AimAssistSpeed * FMath::Min(Strength, 1.0f) * DeltaSeconds;
        return FMath::Clamp(Offset, -Step, Step);
    }
}
