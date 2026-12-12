// TimerManager.h — FTimerManager: "llama a esto dentro de N segundos" (una vez o en bucle).
//
// Cada UWorld tiene uno (UWorld::GetTimerManager) y lo avanza al principio de su tick, con el
// tiempo del juego: si el mundo no hace tick (pausa), los temporizadores tampoco avanzan.
//
//   FTimerHandle Parpadeo;
//   World->GetTimerManager().SetTimer(Parpadeo, this, &AFarola::Parpadear, 0.5f, true);
//   ...
//   World->GetTimerManager().ClearTimer(Parpadeo);
//
// Garantías (las comprueban las pruebas):
//  - Orden determinista: en un mismo fotograma, los disparos ocurren por orden de vencimiento; a
//    igual vencimiento, por orden de creación.
//  - Recuperación: si un fotograma dura más que el intervalo de un temporizador en bucle, se
//    dispara tantas veces como intervalos cupieron (un temporizador de 0,1 s con un fotograma de
//    0,35 s se dispara 3 veces y le quedan 0,05 s para el siguiente). Así la cuenta de disparos no
//    depende de la velocidad del equipo.
//  - Un temporizador creado durante un disparo no se dispara en ese mismo fotograma aunque su
//    intervalo sea minúsculo (no hay bucles infinitos por crear temporizadores desde otros).
//  - Si el temporizador pertenece a un UObject (SetTimer con objeto), se borra solo cuando ese
//    objeto se destruye: nunca se llama a un objeto muerto.
//  - Se puede crear, borrar o pausar cualquier temporizador desde dentro de un disparo.
#pragma once

#include <map>

#include "CoreTypes.h"
#include "Delegate.h"
#include "Object/Object.h"
#include "Object/WeakObjectPtr.h"

namespace Faro
{
    // Identifica un temporizador. 0 = ninguno. Los identificadores no se reutilizan.
    struct FTimerHandle
    {
        uint64 Id = 0;

        [[nodiscard]] bool IsValid() const noexcept { return Id != 0; }
        void Invalidate() noexcept { Id = 0; }
        friend bool operator==(const FTimerHandle&, const FTimerHandle&) = default;
    };

    using FTimerDelegate = TDelegate<void()>;

    class FTimerManager
    {
    public:
        // Programa Delegate cada Rate segundos (o una vez si !bLoop). FirstDelay < 0 = usar Rate
        // para el primer disparo. Si Handle ya apuntaba a un temporizador, ese se borra antes.
        // Rate <= 0 solo borra (como en Unreal): Handle queda inválido.
        // Owner (opcional): si se destruye, el temporizador desaparece sin dispararse.
        void SetTimer(FTimerHandle& InOutHandle, FTimerDelegate Delegate, float Rate, bool bLoop = false, float FirstDelay = -1.0f,
                      const UObject* Owner = nullptr);

        // Método de un UObject: queda ligado a la vida del objeto.
        template <typename T>
            requires std::derived_from<T, UObject>
        void SetTimer(FTimerHandle& InOutHandle, T* Object, void (T::*Method)(), float Rate, bool bLoop = false,
                      float FirstDelay = -1.0f)
        {
            SetTimer(InOutHandle, FTimerDelegate::CreateRaw(Object, Method), Rate, bLoop, FirstDelay, Object);
        }

        // Se dispara en el próximo Tick, sea cual sea su duración.
        FTimerHandle SetTimerForNextTick(FTimerDelegate Delegate, const UObject* Owner = nullptr);

        // Borra el temporizador e invalida el identificador. Seguro aunque ya no exista.
        void ClearTimer(FTimerHandle& InOutHandle);
        // Borra todos los temporizadores de ese objeto. Devuelve cuántos.
        int32 ClearAllTimersForObject(const UObject* Owner);
        void ClearAllTimers();

        void PauseTimer(FTimerHandle Handle);
        void UnPauseTimer(FTimerHandle Handle);

        // Existe (pausado o no). Un temporizador de una sola vez deja de existir al dispararse.
        [[nodiscard]] bool TimerExists(FTimerHandle Handle) const;
        // Existe y no está pausado.
        [[nodiscard]] bool IsTimerActive(FTimerHandle Handle) const;
        [[nodiscard]] bool IsTimerPaused(FTimerHandle Handle) const;
        // Segundos hasta el próximo disparo; -1 si no existe.
        [[nodiscard]] float GetTimerRemaining(FTimerHandle Handle) const;
        // Segundos desde el último disparo (o desde que se creó); -1 si no existe.
        [[nodiscard]] float GetTimerElapsed(FTimerHandle Handle) const;
        [[nodiscard]] float GetTimerRate(FTimerHandle Handle) const;
        [[nodiscard]] int32 GetNumTimers() const noexcept { return static_cast<int32>(Timers.size()); }

        // Avanza el reloj y dispara lo que venza. Lo llama UWorld::Tick.
        void Tick(float DeltaSeconds);
        [[nodiscard]] double GetTime() const noexcept { return Time; }

    private:
        struct FTimerData
        {
            FTimerDelegate Delegate;
            TWeakObjectPtr<UObject> Owner;
            bool bHasOwner = false;
            double Rate = 0.0;
            double ExpireTime = 0.0;      // En el reloj interno; si está pausado, no se usa.
            double PausedRemaining = 0.0; // Tiempo que le quedaba al pausarlo.
            double IntervalLength = 0.0;  // Duración del intervalo en curso (retardo inicial o Rate).
            bool bLoop = false;
            bool bPaused = false;
            bool bNextTick = false;
            uint64 CreatedInTick = 0; // Para no dispararse en el fotograma en que se creó.
        };

        FTimerData* Find(FTimerHandle Handle);
        [[nodiscard]] const FTimerData* Find(FTimerHandle Handle) const;
        [[nodiscard]] bool IsOwnerGone(const FTimerData& Timer) const;

        // std::map: recorrido ordenado por identificador = orden de creación (desempate estable).
        std::map<uint64, FTimerData> Timers;
        double Time = 0.0;
        uint64 LastId = 0;
        uint64 TickCount = 0;
        bool bIsTicking = false;
    };
}
