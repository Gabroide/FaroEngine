// SceneViewport.cpp — implementación del viewport de escena (ver SceneViewport.h).
#include "SceneViewport.h"

#include "RendererModule.h"

namespace Faro::Renderer
{
    bool FSceneViewport::Initialize(FRenderDevice& InDevice, FShaderLibrary& InShaders, void* InHwnd, uint32 Width, uint32 Height)
    {
        Shutdown();
        Device = &InDevice;
        Shaders = &InShaders;
        Hwnd = InHwnd;
        PendingWidth = Width;
        PendingHeight = Height;
        LostHandle = Device->OnDeviceLost.Add([this] { OnDeviceLost(); });
        RestoredHandle = Device->OnDeviceRestored.Add([this] { OnDeviceRestored(); });
        OnDeviceRestored();
        return IsReady();
    }

    void FSceneViewport::Shutdown()
    {
        if (Device == nullptr)
        {
            return;
        }
        Device->OnDeviceLost.Remove(LostHandle);
        Device->OnDeviceRestored.Remove(RestoredHandle);
        OnDeviceLost();
        Device = nullptr;
        Shaders = nullptr;
        Hwnd = nullptr;
    }

    void FSceneViewport::OnDeviceLost()
    {
        Scene.Release();
        SwapChain.Release();
    }

    void FSceneViewport::OnDeviceRestored()
    {
        // El ángulo se conserva: tras recuperarse, las figuras siguen donde estaban.
        const float Angle = Scene.GetAngleRadians();
        if (SwapChain.Create(*Device, Hwnd, PendingWidth, PendingHeight))
        {
            Scene.Initialize(*Device, *Shaders);
            Scene.SetAngleRadians(Angle);
        }
    }

    void FSceneViewport::Resize(uint32 Width, uint32 Height)
    {
        PendingWidth = Width;
        PendingHeight = Height;
        if (Device != nullptr && Width > 0 && Height > 0)
        {
            SwapChain.Resize(*Device, Width, Height);
        }
    }

    EPresentResult FSceneViewport::RenderFrame(const FSceneStyle& Style, bool bVSync)
    {
        if (Device == nullptr || PendingWidth == 0 || PendingHeight == 0)
        {
            return EPresentResult::Occluded;
        }
        if (!Device->IsValid() || !IsReady())
        {
            // Un fallo anterior (recuperación incompleta, dispositivo sin crear): reintento espaciado.
            const auto Now = std::chrono::steady_clock::now();
            if (Now < NextRecoveryAttempt)
            {
                return EPresentResult::Failed;
            }
            NextRecoveryAttempt = Now + std::chrono::seconds(3);
            if (!Device->IsValid())
            {
                Device->HandleDeviceLost(); // si lo logra, OnDeviceRestored reconstruye lo nuestro
            }
            else
            {
                OnDeviceLost();
                OnDeviceRestored();
            }
            if (!Device->IsValid() || !IsReady())
            {
                return EPresentResult::Failed;
            }
        }
        ID3D11DeviceContext* Context = Device->GetContext();
        const FRenderTarget& Target = SwapChain.GetTarget();
        Target.Bind(Context);
        Target.Clear(Context, Style.Background);
        Scene.Render(Context, Target, Style);
        const EPresentResult Result = SwapChain.Present(bVSync);
        Device->FlushDebugMessages();
        if (Result == EPresentResult::DeviceLost)
        {
            Device->HandleDeviceLost();
        }
        return Result;
    }
}
