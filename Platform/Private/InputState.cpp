// InputState.cpp — estado de entrada independiente del sistema operativo.
#include "InputState.h"

namespace Faro
{
    bool FInputState::WasPressed(FKey Key) const noexcept
    {
        for (const FKeyEvent& Event : Events)
        {
            if (Event.Key == Key && Event.bPressed)
            {
                return true;
            }
        }
        return false;
    }

    void FInputState::SetButton(FKey Key, bool bDown, double Time)
    {
        if (!Key.IsValid())
        {
            return;
        }
        const bool bWasDown = Values[Key.Code] != 0.0f;
        if (bWasDown == bDown && !Key.IsRelative())
        {
            return; // repetición automática del sistema o estado repetido: no es un cambio
        }
        // Los pulsos de la rueda no tienen "subida": cada muesca es una pulsación nueva.
        Values[Key.Code] = bDown ? 1.0f : 0.0f;
        Events.push_back({Key, bDown, Time, MousePosition});
    }

    void FInputState::SetAxis(FKey Key, float Value)
    {
        if (Key.IsValid())
        {
            Values[Key.Code] = Value;
        }
    }

    void FInputState::AddRelative(FKey Key, float Delta)
    {
        if (Key.IsValid())
        {
            Values[Key.Code] += Delta;
        }
    }

    void FInputState::ReleaseAll(double Time)
    {
        for (uint16 Code = 1; Code < KeyCodeCount; ++Code)
        {
            const FKey Key(Code);
            if (Values[Code] == 0.0f)
            {
                continue;
            }
            if (Key.IsAxis())
            {
                Values[Code] = 0.0f;
            }
            else
            {
                SetButton(Key, false, Time);
            }
        }
    }

    void FInputState::EndFrame()
    {
        Events.clear();
        TypedText = FString();
        for (uint16 Code = EKeys::MouseWheelUp.Code; Code <= EKeys::MouseY.Code; ++Code)
        {
            Values[Code] = 0.0f;
        }
    }
}
