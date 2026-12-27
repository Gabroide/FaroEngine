// EditorSettings.cpp — ver EditorSettings.h.
#include "Settings/EditorSettings.h"

namespace Faro::Editor
{
    FARO_IMPLEMENT_CLASS(UEditorSettings);
    FARO_IMPLEMENT_CLASS(UProjectSettings);

    namespace
    {
        template <size_t N>
        TArray<FSettingChoice> MakeSteps(const int32 (&Steps)[N], const FText& Format)
        {
            TArray<FSettingChoice> Choices;
            for (const int32 Step : Steps)
            {
                Choices.push_back({FString::Printf("{}", Step), FormatText(Format, Step)});
            }
            return Choices;
        }
    }

    TArray<FSettingChoice> GetEditorSettingChoices(const FProperty& Property, const std::vector<std::wstring>& Faces)
    {
        const FName Name = Property.GetName();
        if (Name == FName("FontFace"))
        {
            TArray<FSettingChoice> Choices{{FString(), FARO_TEXT("Editor", "PrefFuenteSistema", "Fuente del sistema").ToString()}};
            for (const std::wstring& Face : Faces)
            {
                if (!Face.empty())
                {
                    Choices.push_back({FString::FromWide(Face), FString::FromWide(Face)});
                }
            }
            return Choices;
        }
        if (Name == FName("FontScalePercent"))
        {
            TArray<FSettingChoice> Choices;
            for (int32 Percent = MinFontScalePercent; Percent <= MaxFontScalePercent; Percent += FontScaleStepPercent)
            {
                Choices.push_back({FString::Printf("{}", Percent), FString::Printf("{} %", Percent)});
            }
            return Choices;
        }
        if (Name == FName("FocusThickness") || Name == FName("ViewportLinePixels"))
        {
            const bool bFocus = Name == FName("FocusThickness");
            TArray<FSettingChoice> Choices;
            for (int32 Pixels = bFocus ? MinFocusThicknessDip : MinViewportLinePixels; Pixels <= (bFocus ? MaxFocusThicknessDip : MaxViewportLinePixels); ++Pixels)
            {
                Choices.push_back({FString::Printf("{}", Pixels), Pixels == 1 ? FARO_TEXT("Ajustes", "UnPixel", "1 píxel").ToString()
                                                                              : FormatText(FARO_TEXT("Editor", "PrefFocoValor", "{} píxeles"), Pixels)});
            }
            return Choices;
        }
        // Un archivo guarda solo pasos de estas listas: cualquier otro se lleva al más cercano (Sanitize).
        if (Name == FName("ViewportMoveStep"))
        {
            return MakeSteps(ViewportMoveSteps, FARO_TEXT("Ajustes", "PasoCm", "{} cm"));
        }
        if (Name == FName("ViewportRotateStep"))
        {
            return MakeSteps(ViewportRotateSteps, FARO_TEXT("Ajustes", "PasoGrados", "{}°"));
        }
        if (Name == FName("ViewportScaleStep"))
        {
            return MakeSteps(ViewportScaleSteps, FARO_TEXT("Editor", "PrefPasoPorcentaje", "{} %"));
        }
        return {};
    }

    TArray<FSettingChoice> GetProjectSettingChoices(const FProperty& Property, const TArray<FString>& Levels)
    {
        TArray<FSettingChoice> Choices;
        if (Property.GetName() == FName("StartLevel"))
        {
            for (const FString& Level : Levels)
            {
                Choices.push_back({Level, Level});
            }
        }
        return Choices;
    }
}
