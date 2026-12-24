// SoundEdit.h — sonidos y balizas de los actores del nivel: añadir, quitar y describir (etapa 10).
//
// Como las formas de colisión, son componentes añadidos a un actor que ya existe y sus valores se
// ajustan en Detalles.
#pragma once

#include "Components/AudioComponent.h"

namespace Faro::Editor
{
    // SoundPath vacío solo tiene sentido en una baliza (da su pitido). nullptr si no se pudo.
    UAudioComponent* AddAudio(AActor& Actor, bool bBeacon, const FString& SoundPath);
    // Cuántos ha quitado. La pieza principal de un actor no se quita.
    int32 RemoveAudio(AActor& Actor);
    [[nodiscard]] bool HasRemovableAudio(const AActor& Actor);
    void CopyAudio(const AActor& Source, AActor& Target);

    // "Baliza sonora Salida: pitido de 880 hercios cada 2 segundos, se oye hasta a 31 metros".
    [[nodiscard]] FString DescribeAudio(const UAudioComponent& Component);
}
