// InputConfig.cpp — ver InputConfig.h.
#include "Input/InputConfig.h"

#include <algorithm>
#include <fstream>
#include <iterator>

#include "Paths.h"
#include "Serialization/JsonSerializer.h"

namespace Faro
{
    FARO_IMPLEMENT_STRUCT(FInputActionDesc);
    FARO_IMPLEMENT_STRUCT(FInputBindingDesc);
    FARO_IMPLEMENT_STRUCT(FInputContextDesc);
    FARO_IMPLEMENT_STRUCT(FInputConfig);

    const FInputActionDesc* FInputConfig::FindAction(FName Name) const
    {
        const auto Found = std::ranges::find(Actions, Name, &FInputActionDesc::Name);
        return Found != Actions.end() ? &*Found : nullptr;
    }

    const FInputContextDesc* FInputConfig::FindContext(FName Name) const
    {
        const auto Found = std::ranges::find(Contexts, Name, &FInputContextDesc::Name);
        return Found != Contexts.end() ? &*Found : nullptr;
    }

    const FInputBindingDesc* FInputConfig::FindBinding(FName Context, FName Action, int32 Slot) const
    {
        if (const FInputContextDesc* const Owner = FindContext(Context))
        {
            for (const FInputBindingDesc& Binding : Owner->Bindings)
            {
                if (Binding.Action == Action && Slot-- == 0)
                {
                    return &Binding;
                }
            }
        }
        return nullptr;
    }

    FString FInputConfig::DescribeBinding(FName Context, FName Action, int32 Slot) const
    {
        const FInputActionDesc* const Desc = FindAction(Action);
        const FString Name = Desc != nullptr && !Desc->DisplayName.IsEmpty() ? Desc->DisplayName.ToString() : Action.ToString();
        const FInputBindingDesc* const Binding = FindBinding(Context, Action, Slot);
        return Binding != nullptr && !Binding->Label.IsEmpty() ? FString::Printf("{}, {}", Name, Binding->Label) : Name;
    }

    void FInputConfig::Apply(FInputMapper& Mapper, std::vector<std::unique_ptr<FInputMappingContext>>& OutContexts) const
    {
        const auto IsOnlyInterface = [this](FName Action)
        {
            bool bUsed = false;
            for (const FInputContextDesc& Context : Contexts)
            {
                if (std::ranges::find(Context.Bindings, Action, &FInputBindingDesc::Action) != Context.Bindings.end())
                {
                    if (!Context.bInterface)
                    {
                        return false;
                    }
                    bUsed = true;
                }
            }
            return bUsed;
        };
        for (const FInputActionDesc& Action : Actions)
        {
            // Las de los menús no son del juego: las lee FWidgetNavigator. Aquí solo se guardan sus teclas.
            if (!IsOnlyInterface(Action.Name))
            {
                FInputAction& Added = Mapper.AddAction(Action.Name, Action.DisplayName.ToString(), Action.Type);
                Added.bAllowToggle = Action.bAllowToggle;
                Added.bRepeat = Action.bRepeat;
            }
        }
        for (const FInputContextDesc& Desc : Contexts)
        {
            auto Context = std::make_unique<FInputMappingContext>(Desc.Name, !Desc.bInterface);
            for (const FInputBindingDesc& Binding : Desc.Bindings)
            {
                // Con tecla desconocida también: si no, las ranuras siguientes cambiarían de número.
                Context->Map(Binding.Action, FKey::FromName(Binding.Key.View()), Binding.Modifiers, Binding.Trigger);
            }
            Mapper.AddContext(*Context, Desc.Priority);
            OutContexts.push_back(std::move(Context));
        }
    }

    bool FInputConfig::IsReserved(FKey Key) const
    {
        return std::ranges::any_of(ReservedKeys, [Key](const FString& Name) { return FKey::FromName(Name.View()) == Key; });
    }

    bool IsBindingRemappable(const FInputBindingDesc& Binding)
    {
        const FKey Key = FKey::FromName(Binding.Key.View());
        // Un gatillo es un eje, pero se aprieta como un botón.
        const bool bTrigger = Key == EKeys::GamepadLeftTrigger || Key == EKeys::GamepadRightTrigger;
        return Binding.bRemappable && (bTrigger || !Key.IsAxis());
    }

    std::filesystem::path GetInputConfigFile() { return FPaths::FindEngineContentDir() / L"Config" / L"Controles.json"; }

    bool LoadInputConfig(const std::filesystem::path& File, FInputConfig& Out, FString& OutError)
    {
        std::ifstream Stream(File, std::ios::binary);
        if (!Stream)
        {
            OutError = FormatText(FARO_TEXT("Controles", "SinArchivo", "No se encuentra el archivo de controles {}."), FString::FromWide(File.wstring()));
            return false;
        }
        const std::string Text{std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>()};
        FInputConfig Loaded;
        FString Error;
        if (!FJsonSerializer::FromString(Text, Loaded, &Error))
        {
            OutError = FormatText(FARO_TEXT("Controles", "ArchivoDanado", "El archivo de controles está dañado. {}"), Error);
            return false;
        }
        Out = std::move(Loaded);
        return true;
    }
}
