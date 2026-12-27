// SceneViewport.cpp — implementación del viewport de escena (ver SceneViewport.h).
#include "SceneViewport.h"

#include "RendererModule.h"

namespace Faro::Renderer
{
    bool FSceneViewport::Initialize(FRenderDevice& InDevice, FShaderLibrary& InShaders, void* InHwnd, uint32 Width, uint32 Height,
                                    const std::filesystem::path& MeshPath)
    {
        Shutdown();
        MeshError.Empty();
        // La malla se lee del disco una sola vez; tras perder el dispositivo solo se resube.
        if (!MeshPath.empty() && !MeshScene.LoadMesh(MeshPath, MeshError))
        {
            FARO_LOG(LogRenderer, Warning, "Se muestra la escena de demostración: {}", MeshError);
        }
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

    void FSceneViewport::Tick(double DeltaSeconds, bool bAnimate)
    {
        if (IsShowingMesh())
        {
            MeshScene.Tick(DeltaSeconds, bAnimate);
        }
        else
        {
            Scene.Tick(DeltaSeconds, bAnimate);
        }
    }

    void FSceneViewport::OnDeviceLost()
    {
        GpuProfiler.Release();
        UI.ReleaseTarget();
        PostProcess.Release();
        Overlay.Release();
        ParticleRenderer.Release();
        Picking.Release();
        MeshScene.Release();
        Scene.Release();
        SwapChain.Release();
    }

    void FSceneViewport::OnDeviceRestored()
    {
        // El ángulo se conserva: tras recuperarse, las figuras siguen donde estaban.
        const float Angle = Scene.GetAngleRadians();
        if (SwapChain.Create(*Device, Hwnd, PendingWidth, PendingHeight))
        {
            GpuProfiler.Initialize(Device->GetDevice()); // opcional: sin él no hay tiempos de GPU
            PostProcess.Initialize(*Device, *Shaders); // opcional: sin él no hay filtros
            Overlay.Initialize(*Device, *Shaders);     // opcionales: sin ellos no hay gizmos ni selección
            Picking.Initialize(*Device, *Shaders);
            ParticleRenderer.Initialize(*Device, *Shaders);
            // Con malla, la escena de demostración no hace falta (ni ocupa memoria de GPU).
            if (!MeshScene.HasMesh() || !MeshScene.Initialize(*Device, *Shaders))
            {
                Scene.Initialize(*Device, *Shaders);
                Scene.SetAngleRadians(Angle);
            }
        }
    }

    void FSceneViewport::Resize(uint32 Width, uint32 Height)
    {
        PendingWidth = Width;
        PendingHeight = Height;
        if (Device != nullptr && Width > 0 && Height > 0)
        {
            UI.ReleaseTarget(true); // sin post-proceso apunta al búfer de la swap chain, y eso impide redimensionarla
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
        FARO_PROFILE_SCOPE(EProfileTrack::Render);
        ID3D11DeviceContext* Context = Device->GetContext();
        GpuProfiler.Begin(Context);
        const FRenderTarget& Output = SwapChain.GetTarget();
        // Con post-proceso, la escena va a la textura intermedia; sin él, directa a la swap chain.
        const FRenderTarget* SceneTarget =
            PostProcess.IsValid() ? PostProcess.GetSceneTarget(Device->GetDevice(), Output.GetWidth(), Output.GetHeight()) : nullptr;
        const FRenderTarget& Target = SceneTarget != nullptr ? *SceneTarget : Output;
        Target.Bind(Context);
        Target.Clear(Context, Style.Background);
        if (IsShowingMesh())
        {
            MeshScene.Render(Context, Target, Style, &GpuProfiler);
            GpuProfiler.Mark(Context, EProfileTrack::GpuScene);
            ParticleRenderer.Render(Device->GetDevice(), Context, Target, Particles, MeshScene.GetCamera(), Style);
            GpuProfiler.Mark(Context, EProfileTrack::GpuParticles);
        }
        else
        {
            Scene.Render(Context, Target, Style);
            GpuProfiler.Mark(Context, EProfileTrack::GpuScene);
        }
        if (!OverlayBatches.empty())
        {
            Target.Bind(Context);
            for (const FOverlayBatch& Batch : OverlayBatches)
            {
                Overlay.Render(Device->GetDevice(), Context, Batch);
            }
            GpuProfiler.Mark(Context, EProfileTrack::GpuOverlay);
        }
        if (!UIList.IsEmpty())
        {
            UI.Render(Target, UIList);
            GpuProfiler.Mark(Context, EProfileTrack::GpuUI);
        }
        if (SceneTarget != nullptr)
        {
            PostProcess.Apply(Device->GetDevice(), Context, Output, Style);
            GpuProfiler.Mark(Context, EProfileTrack::GpuPostProcess);
        }
        GpuProfiler.End(Context);
        // Intervalo entre presentaciones: con sincronía vertical, el ritmo real de la pantalla.
        // Si pasa más de medio segundo (el editor estaba quieto), no cuenta: no es un fotograma lento.
        const auto Now = std::chrono::steady_clock::now();
        const double Interval = std::chrono::duration<double, std::milli>(Now - LastPresent).count();
        LastPresent = Now;
        if (Interval > 0.0 && Interval < 500.0)
        {
            FrameSamples[FrameSampleNext] = Interval;
            FrameSampleNext = (FrameSampleNext + 1) % FrameSampleCount;
            FrameSampleFilled = FrameSampleFilled < FrameSampleCount ? FrameSampleFilled + 1 : FrameSampleCount;
        }
        const EPresentResult Result = SwapChain.Present(bVSync);
        Device->FlushDebugMessages();
        if (Result == EPresentResult::DeviceLost)
        {
            Device->HandleDeviceLost();
        }
        return Result;
    }

    bool FSceneViewport::PickInstances(const FMatrix44& ViewProjection, FPickRect Rect, TArray<uint32>& OutIndices)
    {
        OutIndices.clear();
        if (Device == nullptr || !Device->IsValid() || !HasPicking())
        {
            return false;
        }
        const TArray<FMatrix44>& Instances = MeshScene.GetInstances();
        TArray<const FStaticMesh*> Meshes;
        for (size_t Index = 0; Index < Instances.size(); ++Index)
        {
            Meshes.push_back(&MeshScene.GetInstanceMesh(Index));
        }
        return Picking.Pick(Device->GetDevice(), Device->GetContext(), Meshes, Instances, ViewProjection, PendingWidth,
                            PendingHeight, Rect, OutIndices);
    }

    double FSceneViewport::GetAverageFrameMilliseconds() const noexcept
    {
        if (FrameSampleFilled == 0)
        {
            return 0.0;
        }
        double Sum = 0.0;
        for (uint32 Index = 0; Index < FrameSampleFilled; ++Index)
        {
            Sum += FrameSamples[Index];
        }
        return Sum / FrameSampleFilled;
    }

    double FSceneViewport::GetAverageFramesPerSecond() const noexcept
    {
        const double Milliseconds = GetAverageFrameMilliseconds();
        return Milliseconds > 0.0 ? 1000.0 / Milliseconds : 0.0;
    }

    double FSceneViewport::MeasureFrameMilliseconds(const FSceneStyle& InStyle, uint32 Frames)
    {
        if (Device == nullptr || !IsReady() || Frames == 0)
        {
            return -1.0;
        }
        FSceneStyle Style = InStyle;
        Style.bAntiFlicker = false;
        // Un fotograma de calentamiento (crea texturas intermedias, sube constantes) fuera de la medida.
        if (RenderFrame(Style, false) != EPresentResult::Ok)
        {
            return -1.0;
        }
        const auto Start = std::chrono::steady_clock::now();
        for (uint32 Index = 0; Index < Frames; ++Index)
        {
            if (RenderFrame(Style, false) != EPresentResult::Ok)
            {
                return -1.0;
            }
        }
        // Espera a que la GPU termine lo encolado: si no, se mediría solo el coste de CPU.
        D3D11_QUERY_DESC QueryDesc = {D3D11_QUERY_EVENT, 0};
        TComPtr<ID3D11Query> Query;
        if (SUCCEEDED(Device->GetDevice()->CreateQuery(&QueryDesc, &Query)))
        {
            Device->GetContext()->End(Query.Get());
            // Tope de 2 s: una GPU colgada no debe congelar el hilo de la interfaz (ni el lector de
            // pantalla, que espera respuesta de UIA en ese hilo).
            const auto Deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            BOOL bDone = FALSE;
            while (Device->GetContext()->GetData(Query.Get(), &bDone, sizeof(bDone), 0) == S_FALSE)
            {
                if (std::chrono::steady_clock::now() > Deadline)
                {
                    FARO_LOG(LogRenderer, Warning, "La medida de rendimiento se canceló: la GPU tardó más de 2 segundos.");
                    return -1.0;
                }
            }
        }
        const double Total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
        return Total / Frames;
    }
}
