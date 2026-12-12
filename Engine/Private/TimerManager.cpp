// TimerManager.cpp — FTimerManager (ver TimerManager.h).
//
// Implementación deliberadamente simple: un mapa ordenado por identificador y, en cada Tick, se
// busca repetidamente el temporizador que vence antes. Es O(n) por disparo, de sobra para las
// decenas o pocos cientos de temporizadores de una partida, y no hay montículo que mantener
// coherente cuando un disparo crea, borra o pausa otros.
#include "TimerManager.h"

#include <limits>

#include "Log.h"

namespace Faro
{
    FTimerManager::FTimerData* FTimerManager::Find(FTimerHandle Handle)
    {
        const auto It = Timers.find(Handle.Id);
        return It != Timers.end() ? &It->second : nullptr;
    }

    const FTimerManager::FTimerData* FTimerManager::Find(FTimerHandle Handle) const
    {
        const auto It = Timers.find(Handle.Id);
        return It != Timers.end() ? &It->second : nullptr;
    }

    bool FTimerManager::IsOwnerGone(const FTimerData& Timer) const
    {
        return Timer.bHasOwner && !Timer.Owner.IsValid();
    }

    void FTimerManager::SetTimer(FTimerHandle& InOutHandle, FTimerDelegate Delegate, float Rate, bool bLoop, float FirstDelay,
                                 const UObject* Owner)
    {
        ClearTimer(InOutHandle);
        if (Rate <= 0.0f || !Delegate.IsBound())
        {
            return;
        }
        FTimerData Timer;
        Timer.Delegate = std::move(Delegate);
        if (Owner != nullptr)
        {
            Timer.Owner = const_cast<UObject*>(Owner);
            Timer.bHasOwner = true;
        }
        Timer.Rate = Rate;
        Timer.bLoop = bLoop;
        const double FirstInterval = FirstDelay >= 0.0f ? static_cast<double>(FirstDelay) : static_cast<double>(Rate);
        Timer.ExpireTime = Time + FirstInterval;
        Timer.PausedRemaining = FirstInterval;
        Timer.IntervalLength = FirstInterval;
        Timer.CreatedInTick = TickCount;
        InOutHandle.Id = ++LastId;
        Timers.emplace(InOutHandle.Id, std::move(Timer));
    }

    FTimerHandle FTimerManager::SetTimerForNextTick(FTimerDelegate Delegate, const UObject* Owner)
    {
        FTimerHandle Handle;
        // Cualquier intervalo vale: bNextTick hace que se dispare en el próximo Tick.
        SetTimer(Handle, std::move(Delegate), 1.0f, false, 0.0f, Owner);
        if (FTimerData* Timer = Find(Handle))
        {
            Timer->bNextTick = true;
        }
        return Handle;
    }

    void FTimerManager::ClearTimer(FTimerHandle& InOutHandle)
    {
        if (InOutHandle.IsValid())
        {
            Timers.erase(InOutHandle.Id);
        }
        InOutHandle.Invalidate();
    }

    int32 FTimerManager::ClearAllTimersForObject(const UObject* Owner)
    {
        if (Owner == nullptr)
        {
            return 0;
        }
        return static_cast<int32>(std::erase_if(Timers, [Owner](const auto& Pair)
                                                { return Pair.second.bHasOwner && Pair.second.Owner.Get(true) == Owner; }));
    }

    void FTimerManager::ClearAllTimers()
    {
        Timers.clear();
    }

    void FTimerManager::PauseTimer(FTimerHandle Handle)
    {
        FTimerData* Timer = Find(Handle);
        if (Timer == nullptr || Timer->bPaused)
        {
            return;
        }
        Timer->bPaused = true;
        Timer->PausedRemaining = Timer->ExpireTime - Time;
    }

    void FTimerManager::UnPauseTimer(FTimerHandle Handle)
    {
        FTimerData* Timer = Find(Handle);
        if (Timer == nullptr || !Timer->bPaused)
        {
            return;
        }
        Timer->bPaused = false;
        Timer->ExpireTime = Time + Timer->PausedRemaining;
    }

    bool FTimerManager::TimerExists(FTimerHandle Handle) const
    {
        const FTimerData* Timer = Find(Handle);
        return Timer != nullptr && !IsOwnerGone(*Timer);
    }

    bool FTimerManager::IsTimerActive(FTimerHandle Handle) const
    {
        const FTimerData* Timer = Find(Handle);
        return Timer != nullptr && !Timer->bPaused && !IsOwnerGone(*Timer);
    }

    bool FTimerManager::IsTimerPaused(FTimerHandle Handle) const
    {
        const FTimerData* Timer = Find(Handle);
        return Timer != nullptr && Timer->bPaused;
    }

    float FTimerManager::GetTimerRemaining(FTimerHandle Handle) const
    {
        const FTimerData* Timer = Find(Handle);
        if (Timer == nullptr)
        {
            return -1.0f;
        }
        return static_cast<float>(Timer->bPaused ? Timer->PausedRemaining : Timer->ExpireTime - Time);
    }

    float FTimerManager::GetTimerElapsed(FTimerHandle Handle) const
    {
        const FTimerData* Timer = Find(Handle);
        if (Timer == nullptr)
        {
            return -1.0f;
        }
        const double Remaining = Timer->bPaused ? Timer->PausedRemaining : Timer->ExpireTime - Time;
        return static_cast<float>(Timer->IntervalLength - Remaining);
    }

    float FTimerManager::GetTimerRate(FTimerHandle Handle) const
    {
        const FTimerData* Timer = Find(Handle);
        return Timer != nullptr ? static_cast<float>(Timer->Rate) : -1.0f;
    }

    void FTimerManager::Tick(float DeltaSeconds)
    {
        if (bIsTicking)
        {
            FARO_LOG(LogObject, Error, "FTimerManager::Tick reentrante: se ignora.");
            return;
        }
        bIsTicking = true;
        ++TickCount;
        Time += static_cast<double>(DeltaSeconds > 0.0f ? DeltaSeconds : 0.0f);

        // Los de objetos destruidos desaparecen sin dispararse.
        std::erase_if(Timers, [this](const auto& Pair) { return IsOwnerGone(Pair.second); });

        constexpr double NextTickPriority = -std::numeric_limits<double>::infinity();
        // Freno de seguridad: un intervalo minúsculo con un fotograma enorme (p. ej. tras parar en
        // el depurador) no debe congelar el juego recuperando millones de disparos.
        constexpr int32 MaxFiresPerTick = 100000;
        for (int32 Fires = 0;; ++Fires)
        {
            if (Fires >= MaxFiresPerTick)
            {
                FARO_LOG(LogObject, Warning, "Demasiados disparos de temporizador en un fotograma ({}): se aplazan los restantes.",
                         MaxFiresPerTick);
                for (auto& [Id, Timer] : Timers)
                {
                    if (!Timer.bPaused && Timer.ExpireTime <= Time)
                    {
                        Timer.ExpireTime = Time + Timer.Rate;
                    }
                }
                break;
            }
            // El que vence antes; a igualdad, el más antiguo (el mapa recorre por identificador
            // y solo se sustituye con un vencimiento ESTRICTAMENTE menor).
            uint64 BestId = 0;
            double BestTime = std::numeric_limits<double>::infinity();
            for (const auto& [Id, Timer] : Timers)
            {
                if (Timer.bPaused || Timer.CreatedInTick >= TickCount)
                {
                    continue;
                }
                const double Due = Timer.bNextTick ? NextTickPriority : Timer.ExpireTime;
                if ((Timer.bNextTick || Due <= Time) && Due < BestTime)
                {
                    BestTime = Due;
                    BestId = Id;
                }
            }
            if (BestId == 0)
            {
                break;
            }

            const auto It = Timers.find(BestId);
            FTimerData& Timer = It->second;
            if (IsOwnerGone(Timer))
            {
                Timers.erase(It);
                continue;
            }
            // Copia del delegado: el disparo puede borrar este temporizador (o todos).
            const FTimerDelegate Delegate = Timer.Delegate;
            if (Timer.bLoop && !Timer.bNextTick)
            {
                Timer.ExpireTime += Timer.Rate;
                Timer.IntervalLength = Timer.Rate;
            }
            else
            {
                Timers.erase(It);
            }
            Delegate.Execute();
        }
        bIsTicking = false;
    }
}
