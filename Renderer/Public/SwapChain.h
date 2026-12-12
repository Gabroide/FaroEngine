// SwapChain.h — cadena de intercambio DXGI en modelo "flip" sobre una ventana.
//
// Modelo flip (FLIP_DISCARD): DXGI entrega los búferes al compositor de Windows sin copiarlos;
// es el modelo recomendado desde Windows 10 (menos latencia, menos consumo). Admite ventanas
// hijas, así que el viewport del editor puede ser una ventana dentro de su panel.
#pragma once

#include "GpuResources.h"

namespace Faro::Renderer
{
    enum class EPresentResult : uint8
    {
        Ok,
        Occluded,   // ventana tapada o minimizada: conviene esperar antes de volver a dibujar
        DeviceLost, // el dispositivo se perdió: hay que llamar a FRenderDevice::HandleDeviceLost
        Failed,
    };

    class FSwapChain
    {
    public:
        FSwapChain() = default;
        ~FSwapChain() { Release(); }
        FSwapChain(const FSwapChain&) = delete;
        FSwapChain& operator=(const FSwapChain&) = delete;

        bool Create(FRenderDevice& Device, void* Hwnd, uint32 Width, uint32 Height);
        void Release() noexcept;
        // Cambia el tamaño de los búferes (0 en cualquier eje = se ignora hasta tener tamaño).
        bool Resize(FRenderDevice& Device, uint32 Width, uint32 Height);
        // bVSync: espera al refresco del monitor (sin tearing y sin gastar GPU de más).
        [[nodiscard]] EPresentResult Present(bool bVSync);

        [[nodiscard]] const FRenderTarget& GetTarget() const noexcept { return Target; }
        [[nodiscard]] bool IsValid() const noexcept { return SwapChain != nullptr && Target.IsValid(); }

    private:
        bool CreateTarget(FRenderDevice& Device);

        TComPtr<IDXGISwapChain1> SwapChain;
        FRenderTarget Target;
    };
}
