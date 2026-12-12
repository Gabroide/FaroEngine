// PostProcess.h — pasada final sobre la imagen ya dibujada (etapa 04C).
//
// La escena se dibuja primero en una textura intermedia (GetSceneTarget) y esta pasada la copia
// al búfer de la swap chain aplicando, píxel a píxel:
//   1. La matriz de daltonismo (simulación o corrección, ver ColorVision.h). Sin filtro es la
//      identidad y la imagen sale igual.
//   2. Anti-parpadeo (opcional): cada canal de cada píxel puede cambiar como mucho una fracción
//      por fotograma respecto al fotograma anterior, de modo que pasar de negro a blanco tarda
//      AntiFlickerFullSwingSeconds. Así ningún destello puede repetirse más de ~1,4 veces por
//      segundo (las pautas WCAG 2.3.1 piden no más de 3), venga de donde venga: una luz que
//      parpadea, un corte de cámara, un shader roto. El precio: los cambios bruscos se ven como
//      un fundido corto.
//
// Para el anti-parpadeo hace falta recordar el fotograma anterior: se dibuja en una de dos
// texturas de historial (se alternan) y luego se copia a la swap chain con CopyResource.
#pragma once

#include <chrono>

#include "DemoScene.h" // FSceneStyle
#include "GpuResources.h"
#include "ShaderLibrary.h"

namespace Faro::Renderer
{
    class FPostProcess
    {
    public:
        static constexpr float AntiFlickerFullSwingSeconds = 0.7f;

        bool Initialize(FRenderDevice& Device, FShaderLibrary& Shaders);
        void Release() noexcept;
        [[nodiscard]] bool IsValid() const noexcept { return Program != nullptr && Constants.IsValid(); }

        // Textura donde dibujar la escena, del tamaño pedido (se recrea si cambia). Nula si falla.
        const FRenderTarget* GetSceneTarget(ID3D11Device* Device, uint32 Width, uint32 Height);
        // Lleva la escena a Output (mismo tamaño) con los filtros de Style.
        void Apply(ID3D11Device* Device, ID3D11DeviceContext* Context, const FRenderTarget& Output, const FSceneStyle& Style);
        // Olvida el fotograma anterior (tras perder el dispositivo o redimensionar).
        void ResetHistory() noexcept { bHistoryValid = false; }

        // Fundido del anti-parpadeo: tras un cambio de contenido, RestartSettle; IsSettling dice si la
        // imagen aún puede no haber llegado a su valor final (la suma de pasos no cubre un cambio
        // completo). Se cuenta por fotogramas dibujados, no por tiempo: a pocos FPS el fundido
        // dura más y la aplicación debe seguir dibujando hasta el final.
        void RestartSettle() noexcept { SettleProgress = bHistoryValid ? 0.0f : 1.0f; }
        [[nodiscard]] bool IsSettling() const noexcept { return bHistoryValid && SettleProgress < 1.0f; }

        // Fracción máxima de cambio por fotograma para un intervalo dado (pura: la usa Tests).
        // El intervalo se limita a 1/30 s: tras un rato sin dibujar, el primer fotograma no
        // puede saltar de golpe.
        [[nodiscard]] static float ComputeAntiFlickerStep(double DeltaSeconds) noexcept;

    private:
        FShaderProgram* Program = nullptr;
        FGpuBuffer Constants;
        FPipelineState State;
        FRenderTarget SceneTarget;
        FRenderTarget History[2];
        uint32 HistoryIndex = 0;
        bool bHistoryValid = false;
        float SettleProgress = 1.0f; // 1 = la imagen ya es la de la escena
        std::chrono::steady_clock::time_point LastApply{};
    };
}
