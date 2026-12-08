// Text.cpp — implementación de FText (ver Text.h).
#include "String/Text.h"

#include <optional>

#include "String/TextLocalization.h"

namespace Faro
{
    FText FText::FromKey(FString Namespace, FString Key, FString Source)
    {
        FText Result;
        Result.Namespace = std::move(Namespace);
        Result.Key = std::move(Key);
        Result.Source = std::move(Source);
        return Result;
    }

    FText FText::AsCultureInvariant(FString Text)
    {
        FText Result;
        Result.Source = std::move(Text);
        return Result;
    }

    FString FText::ToString() const
    {
        if (Key.IsEmpty())
        {
            return Source;
        }
        std::optional<FString> Translation = FTextLocalization::FindTranslation(Namespace, Key);
        return Translation.has_value() ? std::move(*Translation) : Source;
    }
}
