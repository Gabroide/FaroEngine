// VolumeControl.h — cambiar los volúmenes por grupo mientras se juega (etapa 10).
//
//   Teclado                 Ratón (menú de la ventana)      Qué hace
//   F9 / Mayús+F9           Elegir el grupo de volumen      pasa al grupo siguiente o al anterior y lo dice
//   + y −                   Subir y Bajar el volumen        cinco puntos cada vez
//   Ctrl+F9                 Quitar o poner el silencio      silencia el grupo sin perder su valor
//
// Cada cambio se anuncia y se oye con un tono del propio grupo. Se guarda en Saved/Config/Audio.json, el
// mismo archivo que usa el editor.
#pragma once

#include <cstdint>
#include <functional>

#include "AudioMixer.h"

namespace Faro
{
    class FWindow;

    class FVolumeControl
    {
    public:
        // Lee lo guardado y añade las órdenes al menú de la ventana. Announce también lo enseña en la franja.
        void Initialize(FWindow& Window, std::function<void(const FString& Message)> InAnnounce);
        // Una tecla pulsada. true = era suya.
        bool HandleKey(uintptr_t Key);
        // Guarda un momento después del último cambio: mantener + no escribe el archivo en cada paso.
        void Tick(double DeltaSeconds);
        void Shutdown();
        // Para la página Sonido del menú: escribe en los volúmenes y avisa después del grupo que ha cambiado (0 = general, -1 = todos).
        [[nodiscard]] Audio::FAudioMixSettings& GetMix() noexcept { return Mix; }
        void OnChangedFromMenu(int32 Group);
        [[nodiscard]] FString Describe() const; // el último elegido o cambiado

    private:
        void Select(int32 Delta);
        void Change(int32 Delta);
        void ToggleMute();
        void Apply();
        void Save();

        std::function<void(const FString&)> Announce;
        Audio::FAudioMixSettings Mix;
        int32 Selected = 0; // 0 = general; los demás, AudioGroups[Selected - 1]
        double SaveIn = 0.0; // 0 = nada pendiente
    };
}
