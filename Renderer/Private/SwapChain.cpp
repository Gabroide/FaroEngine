// SwapChain.cpp — implementación de la cadena de intercambio (ver SwapChain.h).
#include "SwapChain.h"

#include "Profiler.h"
#include <algorithm>

#include "RendererModule.h"

namespace Faro::Renderer
{
    bool FSwapChain::Create(FRenderDevice& Device, void* Hwnd, uint32 Width, uint32 Height)
    {
        Release();
        if (!Device.IsValid() || Hwnd == nullptr)
        {
            return false;
        }
        DXGI_SWAP_CHAIN_DESC1 Desc = {};
        // El modelo flip no admite tamaño 0: se crea con 1×1 y se ajusta al llegar el tamaño real.
        Desc.Width = std::max(Width, 1u);
        Desc.Height = std::max(Height, 1u);
        // BGRA sin sRGB: los colores del sistema (alto contraste) se escriben tal cual, sin
        // conversión de gamma, y coinciden exactamente con los de GDI alrededor.
        Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        Desc.SampleDesc.Count = 1;
        Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        Desc.BufferCount = 2;
        Desc.Scaling = DXGI_SCALING_STRETCH;
        Desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        Desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        const HRESULT Result =
            Device.GetFactory()->CreateSwapChainForHwnd(Device.GetDevice(), static_cast<HWND>(Hwnd), &Desc, nullptr, nullptr, &SwapChain);
        if (FAILED(Result))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo crear la swap chain (código {:#010x}).", static_cast<uint32>(Result));
            return false;
        }
        // Alt+Intro lo gestiona el motor (pantalla completa sin bordes), no DXGI.
        Device.GetFactory()->MakeWindowAssociation(static_cast<HWND>(Hwnd), DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
        return CreateTarget(Device);
    }

    bool FSwapChain::CreateTarget(FRenderDevice& Device)
    {
        TComPtr<ID3D11Texture2D> BackBuffer;
        if (FAILED(SwapChain->GetBuffer(0, IID_PPV_ARGS(&BackBuffer))))
        {
            return false;
        }
        return Target.CreateFromTexture(Device.GetDevice(), BackBuffer.Get(), true);
    }

    void FSwapChain::Release() noexcept
    {
        Target.Release();
        SwapChain.Reset();
    }

    bool FSwapChain::Resize(FRenderDevice& Device, uint32 Width, uint32 Height)
    {
        if (SwapChain == nullptr || Width == 0 || Height == 0)
        {
            return false;
        }
        if (Width == Target.GetWidth() && Height == Target.GetHeight())
        {
            return true;
        }
        // ResizeBuffers exige que no quede ninguna referencia a los búferes antiguos, tampoco
        // enlazada en el contexto.
        Target.Release();
        Device.GetContext()->OMSetRenderTargets(0, nullptr, nullptr);
        Device.GetContext()->Flush();
        const HRESULT Result = SwapChain->ResizeBuffers(0, Width, Height, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(Result))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo cambiar el tamaño de la swap chain a {}×{} (código {:#010x}).", Width, Height,
                     static_cast<uint32>(Result));
            return false;
        }
        return CreateTarget(Device);
    }

    EPresentResult FSwapChain::Present(bool bVSync)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::Present);
        if (SwapChain == nullptr)
        {
            return EPresentResult::Failed;
        }
        const HRESULT Result = SwapChain->Present(bVSync ? 1u : 0u, 0);
        if (Result == DXGI_STATUS_OCCLUDED)
        {
            return EPresentResult::Occluded;
        }
        if (FRenderDevice::IsDeviceLostError(Result))
        {
            return EPresentResult::DeviceLost;
        }
        return SUCCEEDED(Result) ? EPresentResult::Ok : EPresentResult::Failed;
    }
}
