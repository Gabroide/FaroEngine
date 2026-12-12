// GameplayTags.cpp — etiquetas jerárquicas y su registro (ver GameplayTags.h).
#include "GameplayTags/GameplayTags.h"

#include <algorithm>
#include <format>

#include "Log.h"

FARO_DECLARE_LOG_CATEGORY(LogGameplayTags);
FARO_DEFINE_LOG_CATEGORY(LogGameplayTags, Log);

namespace Faro
{
    FARO_IMPLEMENT_STRUCT(FGameplayTag);
    FARO_IMPLEMENT_STRUCT(FGameplayTagContainer);

    namespace
    {
        // "A.B.C" → "A.B"; vacío si no hay punto.
        std::string_view ParentName(std::string_view Name)
        {
            const size_t Dot = Name.rfind('.');
            return Dot == std::string_view::npos ? std::string_view() : Name.substr(0, Dot);
        }

        FString MakeKey(std::string_view Name)
        {
            return FString(Name).ToLower();
        }
    }

    // --- FGameplayTag -----------------------------------------------------------------------------

    FGameplayTag FGameplayTag::RequestTag(std::string_view Name, bool bWarnIfNotFound)
    {
        return FGameplayTagsManager::Get().RequestTag(Name, bWarnIfNotFound);
    }

    bool FGameplayTag::MatchesTag(const FGameplayTag& Other) const
    {
        if (!IsValid() || !Other.IsValid())
        {
            return false;
        }
        // Se sube por los padres comparando FName (sin distinguir mayúsculas, como el resto del
        // motor). No hace falta que estén registradas: la jerarquía está en el propio nombre.
        std::string_view Current = TagName.ToString().View();
        while (!Current.empty())
        {
            if (FName(Current) == Other.TagName)
            {
                return true;
            }
            Current = ParentName(Current);
        }
        return false;
    }

    FGameplayTag FGameplayTag::RequestDirectParent() const
    {
        if (!IsValid())
        {
            return FGameplayTag();
        }
        const std::string_view Parent = ParentName(TagName.ToString().View());
        return Parent.empty() ? FGameplayTag() : FGameplayTag(FName(Parent));
    }

    int32 FGameplayTag::GetDepth() const
    {
        if (!IsValid())
        {
            return 0;
        }
        const std::string_view Name = TagName.ToString().View();
        return static_cast<int32>(std::count(Name.begin(), Name.end(), '.')) + 1;
    }

    FText FGameplayTag::GetDisplayName() const
    {
        return FGameplayTagsManager::Get().GetDisplayName(*this);
    }

    FText FGameplayTag::GetDescription() const
    {
        return FGameplayTagsManager::Get().GetDescription(*this);
    }

    // --- FGameplayTagContainer --------------------------------------------------------------------

    bool FGameplayTagContainer::AddTag(const FGameplayTag& Tag)
    {
        if (!Tag.IsValid() || HasTagExact(Tag))
        {
            return false;
        }
        Tags.push_back(Tag);
        return true;
    }

    bool FGameplayTagContainer::RemoveTag(const FGameplayTag& Tag)
    {
        return std::erase(Tags, Tag) > 0;
    }

    bool FGameplayTagContainer::HasTag(const FGameplayTag& Tag) const
    {
        return std::any_of(Tags.begin(), Tags.end(), [&Tag](const FGameplayTag& Own) { return Own.MatchesTag(Tag); });
    }

    bool FGameplayTagContainer::HasTagExact(const FGameplayTag& Tag) const
    {
        return std::any_of(Tags.begin(), Tags.end(), [&Tag](const FGameplayTag& Own) { return Own.MatchesTagExact(Tag); });
    }

    bool FGameplayTagContainer::HasAny(const FGameplayTagContainer& Other) const
    {
        return std::any_of(Other.Tags.begin(), Other.Tags.end(), [this](const FGameplayTag& Tag) { return HasTag(Tag); });
    }

    bool FGameplayTagContainer::HasAll(const FGameplayTagContainer& Other) const
    {
        return std::all_of(Other.Tags.begin(), Other.Tags.end(), [this](const FGameplayTag& Tag) { return HasTag(Tag); });
    }

    bool FGameplayTagContainer::HasAnyExact(const FGameplayTagContainer& Other) const
    {
        return std::any_of(Other.Tags.begin(), Other.Tags.end(), [this](const FGameplayTag& Tag) { return HasTagExact(Tag); });
    }

    bool FGameplayTagContainer::HasAllExact(const FGameplayTagContainer& Other) const
    {
        return std::all_of(Other.Tags.begin(), Other.Tags.end(), [this](const FGameplayTag& Tag) { return HasTagExact(Tag); });
    }

    FString FGameplayTagContainer::ToString() const
    {
        std::string Result;
        for (const FGameplayTag& Tag : Tags)
        {
            if (!Result.empty())
            {
                Result += ", ";
            }
            Result += Tag.ToString().View();
        }
        return FString(std::string_view(Result));
    }

    // --- FGameplayTagsManager ---------------------------------------------------------------------

    FGameplayTagsManager& FGameplayTagsManager::Get()
    {
        static FGameplayTagsManager Instance;
        return Instance;
    }

    bool FGameplayTagsManager::IsValidTagName(std::string_view Name)
    {
        if (Name.empty() || Name.front() == '.' || Name.back() == '.')
        {
            return false;
        }
        char Previous = '\0';
        for (const char Character : Name)
        {
            const bool bWordChar = (Character >= 'a' && Character <= 'z') || (Character >= 'A' && Character <= 'Z') ||
                                   (Character >= '0' && Character <= '9') || Character == '_';
            if (Character == '.')
            {
                if (Previous == '.')
                {
                    return false;
                }
            }
            else if (!bWordChar)
            {
                return false;
            }
            Previous = Character;
        }
        return true;
    }

    bool FGameplayTagsManager::RegisterTag(std::string_view Name, FText DisplayName, FText Description)
    {
        if (!IsValidTagName(Name))
        {
            FARO_LOG(LogGameplayTags, Warning,
                     "La etiqueta \"{}\" no es válida: usa letras, dígitos o guion bajo separados por puntos, sin espacios.", Name);
            return false;
        }
        // Primero los padres (sin textos propios si no se registraron antes).
        for (std::string_view Parent = ParentName(Name); !Parent.empty(); Parent = ParentName(Parent))
        {
            Entries.try_emplace(MakeKey(Parent), FEntry{FName(Parent), FText(), FText()});
        }
        FEntry& Entry = Entries.try_emplace(MakeKey(Name), FEntry{FName(Name), FText(), FText()}).first->second;
        // Registrar de nuevo con textos los completa; sin textos no borra los que había.
        if (!DisplayName.IsEmpty())
        {
            Entry.DisplayName = std::move(DisplayName);
        }
        if (!Description.IsEmpty())
        {
            Entry.Description = std::move(Description);
        }
        return true;
    }

    int32 FGameplayTagsManager::RegisterTagsFromJson(const FJsonValue& Json, FString* OutError)
    {
        auto ReportError = [OutError](FString Message)
        {
            FARO_LOG(LogGameplayTags, Warning, "{}", Message);
            if (OutError != nullptr && OutError->IsEmpty())
            {
                *OutError = std::move(Message);
            }
        };
        const FJsonValue* List = Json.IsObject() ? Json.Find("Tags") : nullptr;
        if (List == nullptr || !List->IsArray())
        {
            ReportError(FString("La lista de etiquetas debería ser un objeto con un campo Tags que sea una lista."));
            return 0;
        }
        int32 Registered = 0;
        for (int32 Index = 0; Index < List->Num(); ++Index)
        {
            const FJsonValue& Entry = List->GetChild(Index);
            const FJsonValue* NameField = Entry.IsObject() ? Entry.Find("Name") : nullptr;
            if (NameField == nullptr || !NameField->IsString())
            {
                ReportError(FString(std::string_view(std::format("La etiqueta número {} no tiene nombre.", Index + 1))));
                continue;
            }
            FText DisplayName;
            FText Description;
            if (const FJsonValue* Field = Entry.Find("DisplayName"); Field != nullptr && Field->IsString())
            {
                DisplayName = FText::AsCultureInvariant(Field->AsString());
            }
            if (const FJsonValue* Field = Entry.Find("Description"); Field != nullptr && Field->IsString())
            {
                Description = FText::AsCultureInvariant(Field->AsString());
            }
            if (RegisterTag(NameField->AsString().View(), std::move(DisplayName), std::move(Description)))
            {
                ++Registered;
            }
            else
            {
                ReportError(FString(std::string_view(
                    std::format("La etiqueta número {} (\"{}\") tiene un nombre no válido.", Index + 1, NameField->AsString()))));
            }
        }
        return Registered;
    }

    const FGameplayTagsManager::FEntry* FGameplayTagsManager::FindEntry(FName Name) const
    {
        if (Name.IsNone())
        {
            return nullptr;
        }
        const auto It = Entries.find(MakeKey(Name.ToString().View()));
        return It != Entries.end() ? &It->second : nullptr;
    }

    bool FGameplayTagsManager::IsRegistered(FName Name) const
    {
        return FindEntry(Name) != nullptr;
    }

    FGameplayTag FGameplayTagsManager::RequestTag(std::string_view Name, bool bWarnIfNotFound) const
    {
        const auto It = Entries.find(MakeKey(Name));
        if (It == Entries.end())
        {
            if (bWarnIfNotFound)
            {
                FARO_LOG(LogGameplayTags, Warning, "La etiqueta \"{}\" no está registrada.", Name);
            }
            return FGameplayTag();
        }
        return FGameplayTag(It->second.Name);
    }

    TArray<FGameplayTag> FGameplayTagsManager::GetAllTags() const
    {
        TArray<FGameplayTag> Result;
        Result.reserve(Entries.size());
        for (const auto& [Key, Entry] : Entries)
        {
            Result.push_back(FGameplayTag(Entry.Name));
        }
        return Result;
    }

    TArray<FGameplayTag> FGameplayTagsManager::GetChildTags(const FGameplayTag& Parent, bool bRecursive) const
    {
        TArray<FGameplayTag> Result;
        if (!Parent.IsValid())
        {
            return Result;
        }
        const int32 ParentDepth = Parent.GetDepth();
        for (const auto& [Key, Entry] : Entries)
        {
            const FGameplayTag Tag(Entry.Name);
            if (Tag == Parent || !Tag.MatchesTag(Parent))
            {
                continue;
            }
            if (bRecursive || Tag.GetDepth() == ParentDepth + 1)
            {
                Result.push_back(Tag);
            }
        }
        return Result;
    }

    FText FGameplayTagsManager::GetDisplayName(const FGameplayTag& Tag) const
    {
        const FEntry* Entry = FindEntry(Tag.GetTagName());
        if (Entry != nullptr && !Entry->DisplayName.IsEmpty())
        {
            return Entry->DisplayName;
        }
        return FText::AsCultureInvariant(Tag.ToString());
    }

    FText FGameplayTagsManager::GetDescription(const FGameplayTag& Tag) const
    {
        const FEntry* Entry = FindEntry(Tag.GetTagName());
        return Entry != nullptr ? Entry->Description : FText();
    }
}
