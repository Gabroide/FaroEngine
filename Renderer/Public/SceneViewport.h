// SceneViewport.h — una ventana donde se dibuja la escena: swap chain + escena + recuperación.
//
// Lo comparten el editor (ventana hija del panel Viewport) y el Runtime (ventana hija sobre la
// franja de estado). Desde 04B muestra una malla (FMeshScene) si se le indica una y se pudo
// cargar; si no, la escena de demostración de 04A. Se encarga de:
//   - redimensionar la swap chain cuando cambia la ventana;
//   - dibujar y presentar un fotograma;
//   - si Present informa de pérdida de dispositivo, pedir al FRenderDevice que se recree y
//     reconstruir su swap chain y su escena (suscrito a OnDeviceLost/OnDeviceRestored).
// Desde 04C la escena se dibuja en una textura intermedia y FPostProcess la lleva a la swap
// chain aplicando el filtro de daltonismo y el anti-parpadeo. Si el post-proceso falta (shader
// sin compilar), se dibuja directamente en la swap chain, sin filtros.
// Desde 06A, para el editor: una superposición (gizmos, selección) dibujada encima de la escena
// antes del post-proceso (así el filtro de daltonismo también la corrige) y la selección con el
// ratón por búfer de identificadores (FPickingPass) sobre las instancias de la malla.
// Desde 12A, para el juego: la interfaz 2D (FUIDrawList), también antes del post-proceso para que el
// filtro de daltonismo y el anti-parpadeo la alcancen.
#pragma once

#include <chrono>
#include <filesystem>

#include "DemoScene.h"
#include "GpuProfiler.h"
#include "MeshScene.h"
#include "OverlayRenderer.h"
#include "ParticleRenderer.h"
#include "PickingPass.h"
#include "PostProcess.h"
#include "SwapChain.h"
#include "UIRenderer.h"

namespace Faro::Renderer
{
    class FSceneViewport
    {
    public:
        FSceneViewport() = default;
        ~FSceneViewport() { Shutdown(); }
        FSceneViewport(const FSceneViewport&) = delete;
        FSceneViewport& operator=(const FSceneViewport&) = delete;

        // MeshPath: malla (.gltf, .glb, .obj) a mostrar; vacía o fallida = escena de demostración.
        // El motivo del fallo queda en GetMeshError() para que la aplicación lo anuncie.
        bool Initialize(FRenderDevice& InDevice, FShaderLibrary& InShaders, void* InHwnd, uint32 Width, uint32 Height,
                        const std::filesystem::path& MeshPath = {});
        void Shutdown();
        [[nodiscard]] bool IsReady() const noexcept { return SwapChain.IsValid() && (IsShowingMesh() || Scene.IsValid()); }

        void Resize(uint32 Width, uint32 Height);
        void Tick(double DeltaSeconds, bool bAnimate);
        // Dibuja y presenta. Con DeviceLost ya intentó recuperarse (el siguiente fotograma vale).
        EPresentResult RenderFrame(const FSceneStyle& Style, bool bVSync = true);

        [[nodiscard]] FDemoScene& GetScene() noexcept { return Scene; }
        [[nodiscard]] FMeshScene& GetMeshScene() noexcept { return MeshScene; }
        // true si se dibuja la malla (cargada y con sus recursos de GPU listos).
        [[nodiscard]] bool IsShowingMesh() const noexcept { return MeshScene.IsValid(); }
        [[nodiscard]] const FString& GetMeshError() const noexcept { return MeshError; }
        [[nodiscard]] bool HasPostProcess() const noexcept { return PostProcess.IsValid(); }

        // Tiempo medio de los últimos fotogramas dibujados (ms) y fotogramas por segundo que
        // supondría, para anunciar el rendimiento (criterio de 60 FPS de 04C). 0 si aún no hay datos.
        [[nodiscard]] double GetAverageFrameMilliseconds() const noexcept;
        [[nodiscard]] double GetAverageFramesPerSecond() const noexcept;
        // Prueba de rendimiento: dibuja Frames fotogramas seguidos SIN sincronía vertical (la
        // escena no se mueve) y devuelve los ms medios por fotograma, GPU incluida. Sirve aunque
        // el editor esté quieto (con animaciones reducidas no dibuja sin parar). < 0 si falla.
        // Se mide sin anti-parpadeo (alteraría el historial) y la espera a la GPU tiene tope.
        double MeasureFrameMilliseconds(const FSceneStyle& Style, uint32 Frames = 120);

        // --- Editor (06A) ---------------------------------------------------------------------
        // Tandas a dibujar encima de la escena en cada fotograma (vacío = nada) hasta que se cambien.
        void SetOverlay(TArray<FOverlayBatch> Batches) { OverlayBatches = std::move(Batches); }
        // Partículas (13C), en el mundo. Solo con malla: usan su cámara. Van antes del post-proceso, así que el filtro
        // de daltonismo y el anti-parpadeo también las alcanzan.
        void SetParticles(TArray<FParticleSprite> Sprites) { Particles = std::move(Sprites); }
        // Índices de las instancias de la malla visibles en Rect (píxeles de la vista) con la
        // vista-proyección dada. false si no hay malla o el búfer de selección no está disponible.
        bool PickInstances(const FMatrix44& ViewProjection, FPickRect Rect, TArray<uint32>& OutIndices);
        [[nodiscard]] bool HasPicking() const noexcept { return Picking.IsValid() && IsShowingMesh(); }
        [[nodiscard]] uint32 GetWidth() const noexcept { return PendingWidth; }
        [[nodiscard]] uint32 GetHeight() const noexcept { return PendingHeight; }

        // --- Interfaz de juego (12A) ----------------------------------------------------------
        // Se dibuja encima de todo en cada fotograma hasta que se cambie (vacía = nada).
        void SetUI(FUIDrawList List) { UIList = std::move(List); }
        // Para medir texto con la misma fuente con la que se dibujará.
        [[nodiscard]] FUIRenderer& GetUIRenderer() noexcept { return UI; }

        // Anti-parpadeo: avisar de un cambio de contenido y saber si el fundido sigue en curso.
        void RestartAntiFlickerSettle() noexcept { PostProcess.RestartSettle(); }
        [[nodiscard]] bool IsAntiFlickerSettling() const noexcept { return PostProcess.IsSettling(); }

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
        FMeshScene MeshScene;
        FPostProcess PostProcess;
        FOverlayRenderer Overlay;
        FPickingPass Picking;
        TArray<FOverlayBatch> OverlayBatches;
        FParticleRenderer ParticleRenderer;
        TArray<FParticleSprite> Particles;
        FUIRenderer UI;
        FUIDrawList UIList;
        FGpuProfiler GpuProfiler;
        FString MeshError;
        // Intervalos entre fotogramas seguidos (solo tiene sentido mientras se dibuja sin parar).
        static constexpr uint32 FrameSampleCount = 60;
        double FrameSamples[FrameSampleCount] = {};
        uint32 FrameSampleNext = 0;
        uint32 FrameSampleFilled = 0;
        std::chrono::steady_clock::time_point LastPresent{};
        FDelegateHandle LostHandle;
        FDelegateHandle RestoredHandle;
        // Si la recuperación falla, se reintenta cada pocos segundos (no en cada fotograma: eso
        // llenaría el registro y no daría más probabilidades de éxito).
        std::chrono::steady_clock::time_point NextRecoveryAttempt{};
    };
}
