// Narrator.cpp — lógica del narrador, sin Windows: Tests compila este archivo directamente (ver Narrator.h).
#include "Narrator.h"

#include <algorithm>

namespace Faro::AccessibilityKit
{
    bool ShouldNarrate(ENarratorMode Mode, bool bScreenReaderRunning) noexcept
    {
        return Mode == ENarratorMode::Always || (Mode == ENarratorMode::Automatic && !bScreenReaderRunning);
    }

    // --- FNarrationQueue ------------------------------------------------------------------------

    bool FNarrationQueue::Add(FNarration Item)
    {
        if (Item.Text.IsEmpty())
        {
            return false;
        }
        bool bCut = false;
        switch (Item.Priority)
        {
        case ENarrationPriority::Interrupt:
            bCut = Current.has_value();
            KeepEssential();
            break;
        case ENarrationPriority::Replace:
        {
            bCut = Current.has_value() && Current->Activity == Item.Activity;
            const auto IsSame = [&Item](const FNarration& Other) { return Other.Activity == Item.Activity; };
            const auto Old = std::find_if(Pending.begin(), Pending.end(), IsSame);
            if (!bCut && Old != Pending.end())
            {
                // Hereda el turno de la que sustituye: si no, un valor que cambia deprisa no se diría nunca.
                *Old = std::move(Item);
                const std::string Activity = Old->Activity;
                Pending.erase(std::remove_if(Old + 1, Pending.end(), [&Activity](const FNarration& Other) { return Other.Activity == Activity; }),
                              Pending.end());
                return false;
            }
            std::erase_if(Pending, IsSame);
            break;
        }
        case ENarrationPriority::Queue: break;
        }
        // Lo que corta va primero: ocupa el sitio de lo que ha callado.
        if (bCut || Item.Priority == ENarrationPriority::Interrupt)
        {
            Pending.push_front(std::move(Item));
        }
        else
        {
            Pending.push_back(std::move(Item));
        }
        if (Pending.size() > MaxPending)
        {
            // Sobra lo más antiguo que no sea esencial, pero nunca lo que acaba de llegar para decirse ya.
            const auto First = Pending.begin() + (bCut ? 1 : 0);
            const auto Oldest = std::find_if(First, Pending.end(), [](const FNarration& Other) { return !Other.bEssential; });
            Pending.erase(Oldest != Pending.end() ? Oldest : First);
        }
        return bCut;
    }

    std::optional<FNarration> FNarrationQueue::Next()
    {
        if (Pending.empty())
        {
            return std::nullopt;
        }
        Current = std::move(Pending.front());
        Pending.pop_front();
        return Current;
    }

    void FNarrationQueue::KeepEssential()
    {
        std::erase_if(Pending, [](const FNarration& Other) { return !Other.bEssential; });
        if (Current.has_value() && Current->bEssential)
        {
            Pending.push_front(std::move(*Current));
        }
        Current.reset();
    }

    void FNarrationQueue::Clear()
    {
        Pending.clear();
        Current.reset();
    }

    // --- FNarrator ------------------------------------------------------------------------------

    void FNarrator::SetMode(ENarratorMode NewMode)
    {
        Mode = NewMode;
        bVoiceFailed = false; // quien cambia el modo quiere oírla: quizá ya hay altavoz
        if (!IsActive())
        {
            Silence();
        }
    }

    void FNarrator::SetScreenReaderRunning(bool bRunning)
    {
        bScreenReader = bRunning;
        if (!IsActive())
        {
            Silence();
        }
    }

    void FNarrator::SetRate(int32 Percent)
    {
        Rate = std::clamp(Percent, 0, 100);
        if (Voice != nullptr)
        {
            Voice->SetRate(Rate);
        }
    }

    void FNarrator::SetVolume(int32 Percent)
    {
        Volume = std::clamp(Percent, 0, 100);
        if (Voice != nullptr)
        {
            Voice->SetVolume(Volume);
        }
    }

    bool FNarrator::EnsureVoice()
    {
        if (Voice == nullptr && !bVoiceFailed)
        {
            Voice = MakeVoice ? MakeVoice() : nullptr;
            bVoiceFailed = Voice == nullptr; // no se reintenta en cada frase
            if (Voice != nullptr)
            {
                Voice->SetRate(Rate);
                Voice->SetVolume(Volume);
            }
        }
        return Voice != nullptr;
    }

    void FNarrator::Say(FNarration Item, bool bEvenIfOff)
    {
        if ((!IsActive() && !bEvenIfOff) || !EnsureVoice())
        {
            return;
        }
        if (Queue.Add(std::move(Item)))
        {
            Voice->Stop();
            Queue.FinishCurrent();
        }
    }

    bool FNarrator::SetPaused(bool bNewPaused)
    {
        if (bPaused == bNewPaused)
        {
            return false;
        }
        bPaused = bNewPaused;
        Queue.KeepEssential(); // al volver, lo dicho mientras tanto ya es viejo
        if (bPaused && Voice != nullptr)
        {
            Voice->Stop();
        }
        return true;
    }

    void FNarrator::Silence()
    {
        Queue.Clear();
        if (Voice != nullptr)
        {
            Voice->Stop();
        }
    }

    void FNarrator::Tick()
    {
        if (bPaused || Voice == nullptr || Voice->IsSpeaking())
        {
            return;
        }
        Queue.FinishCurrent();
        if (const std::optional<FNarration> Item = Queue.Next())
        {
            Voice->Speak(Item->Text);
        }
    }
}
