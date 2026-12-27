// InputMapping.cpp — evaluación de contextos, acciones, remapeo y ajustes del jugador.
#include "Input/InputMapping.h"

#include <algorithm>
#include <bitset>
#include <cmath>

#include "FileSystem/VirtualFileSystem.h"
#include "Log.h"
#include "Serialization/JsonSerializer.h"

FARO_DEFINE_LOG_CATEGORY(LogInput, Log);

namespace Faro
{
    FARO_IMPLEMENT_ENUM(EInputValueType);
    FARO_IMPLEMENT_ENUM(EInputTrigger);
    FARO_IMPLEMENT_STRUCT(FInputModifiers);
    FARO_IMPLEMENT_STRUCT(FInputAccessibilityOptions);
    FARO_IMPLEMENT_STRUCT(FInputRemap);
    FARO_IMPLEMENT_STRUCT(FInputUserSettings);

    // ---------------------------------------------------------------- FInputModifiers

    float FInputModifiers::Apply(float Value) const noexcept
    {
        float Result = Value;
        const float Magnitude = std::fabs(Result);
        if (DeadZone > 0.0f)
        {
            const float Zone = std::min(DeadZone, 0.95f);
            Result = Magnitude < Zone ? 0.0f : std::copysign((Magnitude - Zone) / (1.0f - Zone), Result);
        }
        if (bInvert)
        {
            Result = -Result;
        }
        return Result * Scale;
    }

    // ---------------------------------------------------------------- FInputMappingContext

    int32 FInputMappingContext::Map(FName Action, FKey Key, const FInputModifiers& Modifiers, EInputTrigger Trigger)
    {
        int32 Slot = 0;
        for (const FKeyMapping& Mapping : Mappings)
        {
            if (Mapping.Action == Action)
            {
                ++Slot;
            }
        }
        Mappings.push_back({Action, Key, Key, Modifiers, Trigger});
        return Slot;
    }

    FKeyMapping* FInputMappingContext::FindMapping(FName Action, int32 Slot)
    {
        return const_cast<FKeyMapping*>(static_cast<const FInputMappingContext*>(this)->FindMapping(Action, Slot));
    }

    const FKeyMapping* FInputMappingContext::FindMapping(FName Action, int32 Slot) const
    {
        int32 Current = 0;
        for (const FKeyMapping& Mapping : Mappings)
        {
            if (Mapping.Action == Action)
            {
                if (Current == Slot)
                {
                    return &Mapping;
                }
                ++Current;
            }
        }
        return nullptr;
    }

    // ---------------------------------------------------------------- FInputMapper: acciones y contextos

    FInputAction& FInputMapper::AddAction(FName Name, FString DisplayName, EInputValueType Type)
    {
        if (FInputAction* Existing = FindAction(Name))
        {
            FARO_LOG(LogInput, Warning, "La acción {} ya existía: se reutiliza.", Name);
            return *Existing;
        }
        Actions.push_back(std::make_unique<FInputAction>(Name, std::move(DisplayName), Type));
        return *Actions.back();
    }

    FInputAction* FInputMapper::FindAction(FName Name)
    {
        return const_cast<FInputAction*>(static_cast<const FInputMapper*>(this)->FindAction(Name));
    }

    const FInputAction* FInputMapper::FindAction(FName Name) const
    {
        for (const std::unique_ptr<FInputAction>& Action : Actions)
        {
            if (Action->GetName() == Name)
            {
                return Action.get();
            }
        }
        return nullptr;
    }

    void FInputMapper::AddContext(FInputMappingContext& Context, int32 Priority)
    {
        RemoveContext(Context);
        // Se inserta delante de los de igual o menor prioridad: el último añadido queda encima.
        const auto Position = std::find_if(Contexts.begin(), Contexts.end(),
                                           [Priority](const FContextEntry& Entry) { return Entry.Priority <= Priority; });
        Contexts.insert(Position, {&Context, Priority});
        ApplyRemaps(Context);
    }

    bool FInputMapper::RemoveContext(const FInputMappingContext& Context)
    {
        const auto It = std::find_if(Contexts.begin(), Contexts.end(),
                                     [&Context](const FContextEntry& Entry) { return Entry.Context == &Context; });
        if (It == Contexts.end())
        {
            return false;
        }
        Contexts.erase(It);
        return true;
    }

    FInputMappingContext* FInputMapper::FindContext(FName Name)
    {
        for (const FContextEntry& Entry : Contexts)
        {
            if (Entry.Context->GetName() == Name)
            {
                return Entry.Context;
            }
        }
        return nullptr;
    }

    const FInputMappingContext* FInputMapper::FindContext(FName Name) const { return const_cast<FInputMapper*>(this)->FindContext(Name); }

    // ---------------------------------------------------------------- FInputMapper: evaluación

    void FInputMapper::Update(const FInputState& State, double Now)
    {
        const FInputAccessibilityOptions& Options = Settings.Accessibility;

        // 1. Dobles toques del fotograma: una pulsación que llega a tiempo y cerca de la anterior
        //    de la misma tecla. La distancia solo importa con los botones del ratón.
        std::bitset<KeyCodeCount> DoubleTapped;
        for (const FKeyEvent& Event : State.GetEvents())
        {
            if (!Event.bPressed)
            {
                continue;
            }
            auto Last = std::find_if(LastPresses.begin(), LastPresses.end(),
                                     [&Event](const FKeyEvent& Previous) { return Previous.Key == Event.Key; });
            if (Last == LastPresses.end())
            {
                LastPresses.push_back(Event);
                continue;
            }
            const bool bInTime = Event.Time - Last->Time <= static_cast<double>(Options.DoubleClickTime);
            const bool bIsMouse = Event.Key.GetDevice() == EKeyDevice::Mouse;
            const bool bClose = !bIsMouse || (Event.MousePosition - Last->MousePosition).Length() <= Options.DoubleClickDistance;
            if (bInTime && bClose)
            {
                DoubleTapped.set(Event.Key.Code);
                // Se olvida la pulsación: un triple clic no produce dos dobles clics.
                LastPresses.erase(Last);
            }
            else
            {
                *Last = Event;
            }
        }

        // 2. Contextos de mayor a menor prioridad. Las teclas que usa un contexto que consume la
        //    entrada quedan vedadas para los de debajo (pero no para el resto del mismo contexto).
        struct FAccumulator
        {
            FVector2 Sum;
            float MaxMagnitude = 0.0f;
        };
        std::vector<FAccumulator> Accumulators(Actions.size());
        std::bitset<KeyCodeCount> Consumed;
        for (const FContextEntry& Entry : Contexts)
        {
            std::bitset<KeyCodeCount> UsedHere;
            for (const FKeyMapping& Mapping : Entry.Context->Mappings)
            {
                if (!Mapping.Key.IsValid() || Consumed.test(Mapping.Key.Code))
                {
                    continue;
                }
                const auto ActionIt = std::find_if(Actions.begin(), Actions.end(),
                                                   [&Mapping](const auto& Action) { return Action->GetName() == Mapping.Action; });
                if (ActionIt == Actions.end())
                {
                    continue;
                }
                UsedHere.set(Mapping.Key.Code);

                float Raw = 0.0f;
                if (Mapping.Trigger == EInputTrigger::DoubleTap)
                {
                    Raw = DoubleTapped.test(Mapping.Key.Code) ? 1.0f : 0.0f;
                }
                else
                {
                    Raw = State.GetValue(Mapping.Key);
                    // Pulsación y liberación dentro del mismo fotograma: cuenta como pulsada.
                    if (Raw == 0.0f && !Mapping.Key.IsAxis() && State.WasPressed(Mapping.Key))
                    {
                        Raw = 1.0f;
                    }
                }
                const float Value = Mapping.Modifiers.Apply(Raw);
                FAccumulator& Accumulator = Accumulators[static_cast<size_t>(ActionIt - Actions.begin())];
                if (Mapping.Modifiers.bToYAxis)
                {
                    Accumulator.Sum.Y += Value;
                }
                else
                {
                    Accumulator.Sum.X += Value;
                }
                Accumulator.MaxMagnitude = std::max(Accumulator.MaxMagnitude, std::fabs(Value));
            }
            if (Entry.Context->ConsumesInput())
            {
                Consumed |= UsedHere;
            }
        }

        // 3. Estado y eventos de cada acción.
        for (size_t Index = 0; Index < Actions.size(); ++Index)
        {
            FInputAction& Action = *Actions[Index];
            const FAccumulator& Accumulator = Accumulators[Index];
            bool bRawActive = false;
            FVector2 Value = Accumulator.Sum;
            switch (Action.Type)
            {
            case EInputValueType::Digital:
                bRawActive = Accumulator.MaxMagnitude >= ActuationThreshold;
                Value = FVector2(bRawActive ? 1.0f : 0.0f, 0.0f);
                break;
            case EInputValueType::Axis1D:
                Value.Y = 0.0f;
                bRawActive = Value.X != 0.0f;
                break;
            case EInputValueType::Axis2D:
                bRawActive = Value.X != 0.0f || Value.Y != 0.0f;
                break;
            }
            UpdateAction(Action, Value, bRawActive, Now);
        }
    }

    void FInputMapper::UpdateAction(FInputAction& Action, FVector2 Value, bool bRawActive, double Now)
    {
        const FInputAccessibilityOptions& Options = Settings.Accessibility;
        const bool bToggleMode = Options.bHoldToToggle && Action.bAllowToggle && Action.Type == EInputValueType::Digital;

        bool bActive = bRawActive;
        if (bToggleMode)
        {
            // Cada nueva pulsación invierte el estado; soltar no hace nada.
            if (bRawActive && !Action.bRawWasActive)
            {
                Action.bToggledOn = !Action.bToggledOn;
            }
            bActive = Action.bToggledOn;
            Value = FVector2(bActive ? 1.0f : 0.0f, 0.0f);
        }
        else
        {
            Action.bToggledOn = false; // al desactivar la opción no queda nada "enganchado"
        }
        Action.bRawWasActive = bRawActive;

        const bool bWasActive = Action.Current.bActive;
        Action.Current.Value = Value;
        Action.Current.bActive = bActive;

        if (bActive && !bWasActive)
        {
            Action.NextRepeatTime = Now + static_cast<double>(Options.RepeatDelay);
            Action.OnStarted.Broadcast(Action.Current);
            Action.OnTriggered.Broadcast(Action.Current);
        }
        else if (bActive)
        {
            if (!Action.bRepeat)
            {
                Action.OnTriggered.Broadcast(Action.Current);
            }
            else if (Now >= Action.NextRepeatTime)
            {
                // Una repetición por fotograma como mucho; si el fotograma fue largo no se
                // acumulan repeticiones atrasadas (en un menú saltarían varias opciones de golpe).
                Action.NextRepeatTime = std::max(Action.NextRepeatTime + Options.RepeatInterval,
                                                 Now + static_cast<double>(std::max(Options.RepeatInterval, 0.02f)) * 0.5);
                Action.OnTriggered.Broadcast(Action.Current);
            }
        }
        else if (bWasActive)
        {
            Action.OnCompleted.Broadcast(Action.Current);
        }
    }

    // ---------------------------------------------------------------- Remapeo y ajustes

    bool FInputMapper::Remap(FName ContextName, FName ActionName, int32 Slot, FKey NewKey)
    {
        FInputMappingContext* Context = FindContext(ContextName);
        FKeyMapping* Mapping = Context != nullptr ? Context->FindMapping(ActionName, Slot) : nullptr;
        if (Mapping == nullptr || !NewKey.IsValid())
        {
            FARO_LOG(LogInput, Warning, "No se puede remapear la acción {} (ranura {}) del contexto {}: no existe.", ActionName, Slot,
                     ContextName);
            return false;
        }
        Mapping->Key = NewKey;

        TArray<FInputRemap>& Remaps = Settings.Remaps;
        const auto It = std::find_if(Remaps.begin(), Remaps.end(), [&](const FInputRemap& Remap) {
            return Remap.Context == ContextName && Remap.Action == ActionName && Remap.Slot == Slot;
        });
        if (NewKey == Mapping->DefaultKey)
        {
            // Volver a la tecla de diseño no es un remapeo: no se guarda.
            if (It != Remaps.end())
            {
                Remaps.erase(It);
            }
        }
        else if (It != Remaps.end())
        {
            It->Key = NewKey.GetName();
        }
        else
        {
            FInputRemap Remap;
            Remap.Context = ContextName;
            Remap.Action = ActionName;
            Remap.Slot = Slot;
            Remap.Key = NewKey.GetName();
            Remaps.push_back(std::move(Remap));
        }
        FARO_LOG(LogInput, Log, "Acción {} (ranura {}) asignada a {}.", ActionName, Slot, NewKey.GetDisplayName());
        return true;
    }

    void FInputMapper::ResetRemaps()
    {
        Settings.Remaps.clear();
        for (const FContextEntry& Entry : Contexts)
        {
            for (FKeyMapping& Mapping : Entry.Context->Mappings)
            {
                Mapping.Key = Mapping.DefaultKey;
            }
        }
    }

    void FInputMapper::SetSettings(const FInputUserSettings& NewSettings)
    {
        Settings = NewSettings;
        for (const FContextEntry& Entry : Contexts)
        {
            ApplyRemaps(*Entry.Context);
        }
    }

    void FInputMapper::ApplyRemaps(FInputMappingContext& Context)
    {
        for (FKeyMapping& Mapping : Context.Mappings)
        {
            Mapping.Key = Mapping.DefaultKey;
        }
        for (const FInputRemap& Remap : Settings.Remaps)
        {
            if (Remap.Context != Context.GetName())
            {
                continue;
            }
            FKeyMapping* Mapping = Context.FindMapping(Remap.Action, Remap.Slot);
            const FKey Key = FKey::FromName(Remap.Key.View());
            if (Mapping == nullptr || !Key.IsValid())
            {
                // Un remapeo de una versión anterior del juego (acción borrada o tecla
                // desconocida) se ignora, pero se conserva por si vuelve a existir.
                FARO_LOG(LogInput, Warning, "Remapeo ignorado: acción {}, ranura {}, tecla {}.", Remap.Action, Remap.Slot, Remap.Key);
                continue;
            }
            Mapping->Key = Key;
        }
    }

    bool FInputMapper::SaveSettings(std::string_view VirtualPath) const
    {
        const FString Json = FJsonSerializer::ToString(Settings);
        if (!FVirtualFileSystem::Get().WriteTextFile(VirtualPath, Json.View()))
        {
            FARO_LOG(LogInput, Error, "No se pudieron guardar los ajustes de entrada en {}.", VirtualPath);
            return false;
        }
        return true;
    }

    bool FInputMapper::LoadSettings(std::string_view VirtualPath, FString* OutError)
    {
        FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        if (!FileSystem.Exists(VirtualPath))
        {
            return false;
        }
        FString Text;
        FInputUserSettings Loaded;
        FString Error;
        if (!FileSystem.ReadTextFile(VirtualPath, Text) || !FJsonSerializer::FromString(Text.View(), Loaded, &Error))
        {
            FARO_LOG(LogInput, Error, "Los ajustes de entrada de {} no se pudieron leer: {}", VirtualPath, Error);
            if (OutError != nullptr)
            {
                *OutError = Error;
            }
            return false;
        }
        SetSettings(Loaded);
        return true;
    }
}
