// SceneViewport.h — una ventana donde se dibuja la escena: swap chain + escena + recuperación.
//
// Lo comparten el editor (ventana hija del panel Viewport) y el Runtime (ventana hija sobre la
// franja de estado). Se encarga de:
//   - redimensionar la swap chain cuando cambia la ventana;
//   - dibujar y presentar un fotograma;
//   - si Present informa de pérdida de dispositivo, pedir al FRenderDevice que se recree y
//     reconstruir su swap chain y su escena (suscrito a OnDeviceLost/OnDeviceRestored).
#pragma once

#include <chrono>

#include "DemoScene.h"
#include "SwapChain.h"

namespace Faro::Renderer
{
    class FSceneViewport
    {
    public:
        FSceneViewport() = default;
        ~FSceneViewport() { Shutdown(); }
        FSceneViewport(const FSceneViewport&) = delete;
        FSceneViewport& operator=(const FSceneViewport&) = delete;

        bool Initialize(FRenderDevice& InDevice, FShaderLibrary& InShaders, void* InHwnd, uint32 Width, uint32 Height);
        void Shutdown();
        [[nodiscard]] bool IsReady() const noexcept { return SwapChain.IsValid() && Scene.IsValid(); }

        void Resize(uint32 Width, uint32 Height);
        void Tick(double DeltaSeconds, bool bAnimate) { Scene.Tick(DeltaSeconds, bAnimate); }
        // Dibuja y presenta. Con DeviceLost ya intentó recuperarse (el siguiente fotograma vale).
        EPresentResult RenderFrame(const FSceneStyle& Style, bool bVSync = true);

        [[nodiscard]] FDemoScene& GetScene() noexcept { return Scene; }

    private:
        void OnDeviceLost();
        void OnDeviceRestored();

        FRenderDevice* Device = nullptr;
        FShaderLibrary* Shaders = nullptr;
        void* Hwnd = nullptr;
        uint32 PendingWidth = 0;
        uint32 PendingHeight = 0;
        FSwapChain SwapChain;
        FDemoScene Scene;
        FDelegateHandle LostHandle;
        FDelegateHandle RestoredHandle;
        // Si la recuperación falla, se reintenta cada pocos segundos (no en cada fotograma: eso
        // llenaría el registro y no daría más probabilidades de éxito).
        std::chrono::steady_clock::time_point NextRecoveryAttempt{};
    };
}
