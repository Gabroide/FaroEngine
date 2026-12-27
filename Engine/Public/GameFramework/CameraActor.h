// CameraActor.h — ACameraActor: una cámara puesta en el nivel (etapa 13D).
//
// La usan las cinemáticas. Mira hacia delante (su eje X). No toma la vista por sí sola: su cámara solo se usa cuando un
// corte de la cinemática la elige.
#pragma once

#include "GameFramework/Actor.h"

namespace Faro
{
    class UCameraComponent;

    class ACameraActor : public AActor
    {
        FARO_CLASS(ACameraActor, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "ACameraActor", "cámara de cinemática"),
                           FARO_TEXT("Tipos", "ACameraActor.Description", "Un punto de vista del nivel, para las cinemáticas. No se ve en el juego."))
    public:
        ACameraActor();
        [[nodiscard]] UCameraComponent* GetCamera() const noexcept { return Camera; }

    private:
        UCameraComponent* Camera = nullptr; // lo mantiene vivo la lista de componentes del actor
    };
}
