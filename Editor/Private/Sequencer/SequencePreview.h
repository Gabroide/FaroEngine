// SequencePreview.h — enseñar un instante de la cinemática en el nivel que se está editando (etapa 13D). Sin ventanas.
//
// Los actores del nivel se mueven DE VERDAD, porque la vista los dibuja donde están, pero es un préstamo: End los deja
// como estaban. No pasa por el historial. Quien use esta clase debe llamar a End antes de que cualquier otra cosa lea o
// cambie el nivel: si no, un cambio guardaría como suya una posición de la cinemática.
#pragma once

#include <optional>

#include "Camera.h"
#include "Cinematics/LevelSequence.h"
#include "GameFramework/Actor.h"
#include "Object/WeakObjectPtr.h"

namespace Faro::Editor
{
    class FSequencePreview
    {
    public:
        // Coloca el nivel en ese instante. Los actores que ya no tengan pista vuelven a su sitio.
        void Show(const FLevelSequence& Sequence, UWorld& World, float Frame, bool bReduceMotion);
        // Falso si no había nada prestado.
        bool End();
        [[nodiscard]] bool IsActive() const noexcept { return !Before.empty() || Camera.has_value(); }
        // Desde dónde se ve; vacío = la cámara propia del editor.
        [[nodiscard]] const std::optional<Renderer::FCamera>& GetCamera() const noexcept { return Camera; }

    private:
        void Restore();

        TArray<std::pair<TWeakObjectPtr<AActor>, FTransform>> Before; // relativa a su padre: da igual en qué orden se devuelvan
        std::optional<Renderer::FCamera> Camera;
    };
}
