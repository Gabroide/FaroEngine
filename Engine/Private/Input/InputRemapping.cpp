// InputRemapping.cpp — ver InputRemapping.h.
#include "Input/InputRemapping.h"

#include <algorithm>
#include <iterator>

namespace Faro
{
    namespace
    {
        // Un gatillo es un eje, y no produce eventos: está apretado al pasar de la mitad.
        constexpr FKey Triggers[] = {EKeys::GamepadLeftTrigger, EKeys::GamepadRightTrigger};

        [[nodiscard]] bool IsTrigger(FKey Key) { return std::ranges::find(Triggers, Key) != std::end(Triggers); }
        [[nodiscard]] bool IsTriggerDown(const FInputState& State, FKey Key) { return State.GetValue(Key) >= FInputMapper::ActuationThreshold; }
    }

    bool IsAnyButtonDown(const FInputState& State)
    {
        for (uint16 Code = 1; Code < KeyCodeCount; ++Code)
        {
            if (const FKey Key(Code); IsTrigger(Key) ? IsTriggerDown(State, Key) : State.IsDown(Key) && !Key.IsAxis())
            {
                return true;
            }
        }
        return false;
    }

    bool IsScreenReaderKey(FKey Key)
    {
        constexpr FKey Keys[] = {FKey(0x11), FKey(0xA2), FKey(0xA3), FKey(0x2D), FKey(0x14)}; // Control, Insertar, Bloq Mayús
        return std::ranges::find(Keys, Key) != std::end(Keys);
    }

    FString FInputRemapSession::Start(const FRemapTarget& InTarget, double Now)
    {
        if (InTarget.Slot >= 0)
        {
            const FInputBindingDesc* const Binding = Config.FindBinding(InTarget.Context, InTarget.Action, InTarget.Slot);
            if (Binding == nullptr || !IsBindingRemappable(*Binding))
            {
                return FString();
            }
        }
        Target = InTarget;
        bActive = true;
        bArmed = false;
        Deadline = Now + Timeout;
        return FormatText(FARO_TEXT("Controles", "Pulsa",
                                    "{}: pulsa la tecla, el botón del ratón o el botón del mando nuevo. Escape o Start cancelan."),
                          Config.DescribeBinding(Target.Context, Target.Action, FMath::Max(Target.Slot, 0)));
    }

    FRemapEvent FInputRemapSession::Update(const FInputState& State, double Now)
    {
        if (!bActive)
        {
            return {};
        }
        if (Now >= Deadline)
        {
            bActive = false;
            return {ERemapResult::Cancelled, FormatText(FARO_TEXT("Controles", "SinTiempo", "Cambio cancelado: no se pulsó ninguna tecla en {} segundos."),
                                                        static_cast<int32>(Timeout))};
        }
        if (!bArmed)
        {
            bArmed = !IsAnyButtonDown(State);
            return {};
        }
        TArray<FKey> Pressed;
        for (const FKeyEvent& Event : State.GetEvents())
        {
            if (Event.bPressed)
            {
                Pressed.push_back(Event.Key);
            }
        }
        std::ranges::copy_if(Triggers, std::back_inserter(Pressed), [&State](FKey Key) { return IsTriggerDown(State, Key); });
        for (const FKey Key : Pressed)
        {
            const ERemapPress Press = IsScreenReaderKey(Key) ? ERemapPress::Ignore : Filter ? Filter(Key) : ERemapPress::Use;
            if (Press == ERemapPress::Ignore)
            {
                Deadline = Now + Timeout;
                continue;
            }
            if (Press == ERemapPress::Cancel || Key == EKeys::Escape || Key == EKeys::GamepadStart)
            {
                bActive = false;
                return {ERemapResult::Cancelled, FARO_TEXT("Controles", "Cancelado", "Cambio cancelado.").ToString()};
            }
            FRemapEvent Result = Assign(Key);
            if (Result.Result == ERemapResult::Assigned)
            {
                bActive = false;
            }
            else
            {
                Deadline = Now + Timeout; // probar otra no debe hacerse a contrarreloj
                bArmed = false;           // un gatillo sigue apretado: no hay que decirlo en cada fotograma
            }
            return Result;
        }
        return {};
    }

    FRemapEvent FInputRemapSession::Reject(FKey Key, const FString& Reason) const
    {
        return {ERemapResult::Rejected, FormatText(FARO_TEXT("Controles", "NoVale", "{} no se puede usar: {}. Pulsa otra, o Escape o Start para cancelar."),
                                                   Key.GetDisplayName(), Reason)};
    }

    FRemapEvent FInputRemapSession::Assign(FKey Key)
    {
        if (Key.IsRelative() || (Key.IsAxis() && !IsTrigger(Key)))
        {
            return Reject(Key, FARO_TEXT("Controles", "EsEje", "la rueda, el movimiento del ratón y las palancas no se pulsan").ToString());
        }
        if (Config.IsReserved(Key))
        {
            return Reject(Key, FARO_TEXT("Controles", "Reservada", "es una tecla reservada del sistema o del juego").ToString());
        }
        const FInputMappingContext* const Context = Mapper.FindContext(Target.Context);
        const FInputContextDesc* const Desc = Config.FindContext(Target.Context);
        if (Context == nullptr || Desc == nullptr)
        {
            return Reject(Key, FARO_TEXT("Controles", "SinAccion", "la acción ya no existe").ToString());
        }
        int32 Slot = Target.Slot;
        if (Slot < 0)
        {
            Slot = 0;
            for (int32 Index = 0; const FKeyMapping* const Mapping = Context->FindMapping(Target.Action, Index); ++Index)
            {
                if (Mapping->DefaultKey.GetDevice() == Key.GetDevice())
                {
                    Slot = Index;
                    break;
                }
            }
        }
        const FKeyMapping* const Current = Context->FindMapping(Target.Action, Slot);
        if (Current == nullptr)
        {
            return Reject(Key, FARO_TEXT("Controles", "SinAccion", "la acción ya no existe").ToString());
        }
        const FKey OldKey = Current->Key;
        const FString Name = Config.DescribeBinding(Target.Context, Target.Action, Slot);

        // ¿Quién la tiene ya? Los menús y el juego no se estorban: solo se mira entre los de su clase.
        FString Swapped;
        for (const FInputContextDesc& Other : Config.Contexts)
        {
            const FInputMappingContext* const OtherContext = Other.bInterface == Desc->bInterface ? Mapper.FindContext(Other.Name) : nullptr;
            if (OtherContext == nullptr || !Swapped.IsEmpty())
            {
                continue;
            }
            for (const FInputActionDesc& Action : Config.Actions)
            {
                for (int32 Index = 0; const FKeyMapping* const Mapping = OtherContext->FindMapping(Action.Name, Index); ++Index)
                {
                    if (Mapping->Key != Key || Mapping == Current || !Swapped.IsEmpty())
                    {
                        continue;
                    }
                    const FString OtherName = Config.DescribeBinding(Other.Name, Action.Name, Index);
                    const FInputBindingDesc* const Binding = Config.FindBinding(Other.Name, Action.Name, Index);
                    if (Binding == nullptr || !IsBindingRemappable(*Binding))
                    {
                        return Reject(Key, FormatText(FARO_TEXT("Controles", "LaUsaFija", "la usa {}, que no se puede cambiar"), OtherName));
                    }
                    Mapper.Remap(Other.Name, Action.Name, Index, OldKey);
                    Swapped = FormatText(FARO_TEXT("Controles", "Intercambio", " {} la tenía y pasa a {}."), OtherName, OldKey.GetDisplayName());
                }
            }
        }
        if (!Mapper.Remap(Target.Context, Target.Action, Slot, Key))
        {
            return Reject(Key, FARO_TEXT("Controles", "SinAccion", "la acción ya no existe").ToString());
        }
        return {ERemapResult::Assigned, FormatText(FARO_TEXT("Controles", "Asignada", "{}: {}."), Name, Key.GetDisplayName()) + Swapped};
    }
}
