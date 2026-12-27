// GpuProfiler.cpp — ver GpuProfiler.h.
#include "GpuProfiler.h"

#include "RendererModule.h"

namespace Faro::Renderer
{
    bool FGpuProfiler::Initialize(ID3D11Device* Device)
    {
        Release();
        const D3D11_QUERY_DESC DisjointDesc = {D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
        const D3D11_QUERY_DESC StampDesc = {D3D11_QUERY_TIMESTAMP, 0};
        for (FFrame& Frame : Frames)
        {
            bool bCreated = SUCCEEDED(Device->CreateQuery(&DisjointDesc, &Frame.Disjoint));
            for (TComPtr<ID3D11Query>& Stamp : Frame.Stamps)
            {
                bCreated = bCreated && SUCCEEDED(Device->CreateQuery(&StampDesc, &Stamp));
            }
            if (!bCreated)
            {
                FARO_LOG(LogRenderer, Warning, "La GPU no permite medir tiempos: el panel Rendimiento solo tendrá los de la CPU.");
                Release();
                return false;
            }
        }
        bReady = true;
        return true;
    }

    void FGpuProfiler::Release()
    {
        Frames = {};
        WriteIndex = 0;
        ReadIndex = 0;
        bReady = false;
        bMeasuring = false;
    }

    void FGpuProfiler::Begin(ID3D11DeviceContext* Context)
    {
        bMeasuring = false;
        if (!bReady)
        {
            return;
        }
        Collect(Context);
        FFrame& Frame = Frames[WriteIndex];
        if (!FProfiler::Get().IsEnabled() || Frame.bPending)
        {
            return; // la GPU va muy atrasada: mejor saltarse una medida que esperar
        }
        Frame.PassesUsed = 0;
        Context->Begin(Frame.Disjoint.Get());
        Context->End(Frame.Stamps[0].Get());
        bMeasuring = true;
    }

    void FGpuProfiler::Mark(ID3D11DeviceContext* Context, EProfileTrack FinishedPass)
    {
        FFrame& Frame = Frames[WriteIndex];
        if (!bMeasuring || Frame.PassesUsed >= PassCount)
        {
            return;
        }
        Frame.Passes[Frame.PassesUsed++] = FinishedPass;
        Context->End(Frame.Stamps[Frame.PassesUsed].Get());
    }

    void FGpuProfiler::End(ID3D11DeviceContext* Context)
    {
        if (!bMeasuring)
        {
            return;
        }
        bMeasuring = false;
        FFrame& Frame = Frames[WriteIndex];
        Context->End(Frame.Disjoint.Get());
        Frame.bPending = true;
        WriteIndex = (WriteIndex + 1) % FrameCount;
    }

    void FGpuProfiler::Collect(ID3D11DeviceContext* Context)
    {
        while (Frames[ReadIndex].bPending)
        {
            FFrame& Frame = Frames[ReadIndex];
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT Clock = {};
            const HRESULT Result = Context->GetData(Frame.Disjoint.Get(), &Clock, sizeof(Clock), D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if (Result == S_FALSE)
            {
                return; // aún no: los siguientes, menos
            }
            bool bValid = Result == S_OK && !Clock.Disjoint && Clock.Frequency > 0;
            FProfileTimes Times{};
            UINT64 Previous = 0;
            bValid = bValid && Context->GetData(Frame.Stamps[0].Get(), &Previous, sizeof(Previous), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
            for (size_t Index = 0; bValid && Index < Frame.PassesUsed; ++Index)
            {
                UINT64 Stamp = 0;
                bValid = Context->GetData(Frame.Stamps[Index + 1].Get(), &Stamp, sizeof(Stamp), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && Stamp >= Previous;
                if (bValid)
                {
                    Times[static_cast<size_t>(Frame.Passes[Index])] += static_cast<float>(1000.0 * static_cast<double>(Stamp - Previous) / static_cast<double>(Clock.Frequency));
                    Previous = Stamp;
                }
            }
            if (bValid)
            {
                FProfiler::Get().AddGpuFrame(Times);
            }
            Frame.bPending = false;
            ReadIndex = (ReadIndex + 1) % FrameCount;
        }
    }
}
