// RenderDevice.cpp — creación, pérdida y diagnóstico del dispositivo D3D11 (ver RenderDevice.h).
#include "RenderDevice.h"

#include <d3d11sdklayers.h>

#include <cstring>
#include <vector>

#include "Log.h"
#include "RendererModule.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")

namespace Faro::Renderer
{
    namespace
    {
        [[nodiscard]] uint32 ToCode(HRESULT Result) noexcept
        {
            return static_cast<uint32>(Result);
        }
    }

    FRenderDevice::~FRenderDevice()
    {
        Shutdown();
    }

    bool FRenderDevice::Initialize(const FRenderDeviceDesc& InDesc)
    {
        Shutdown();
        Desc = InDesc;
        return CreateDevice();
    }

    void FRenderDevice::Shutdown()
    {
        if (Device == nullptr)
        {
            return;
        }
        // En depuración, lo que quede vivo aquí es una fuga de quien usó el dispositivo.
        const int32 Live = ReportLiveObjects(true);
        LeakedObjectCount = Live;
        if (Live > 0)
        {
            FARO_LOG(LogRenderer, Warning, "Al cerrar el dispositivo quedan {} objetos de Direct3D vivos: hay una fuga.", Live);
        }
        else if (Live == 0)
        {
            FARO_LOG(LogRenderer, Log, "Dispositivo cerrado sin objetos de Direct3D vivos.");
        }
        ReleaseDevice();
    }

    bool FRenderDevice::CreateDevice()
    {
        // 11_1 primero; los entornos que no lo conocen devuelven E_INVALIDARG y se reintenta con 11_0.
        const D3D_FEATURE_LEVEL Levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        auto TryCreate = [&](D3D_DRIVER_TYPE Driver, UINT Flags) {
            HRESULT Result = D3D11CreateDevice(nullptr, Driver, nullptr, Flags, Levels, 2, D3D11_SDK_VERSION, &Device, nullptr, &Context);
            if (Result == E_INVALIDARG)
            {
                Result = D3D11CreateDevice(nullptr, Driver, nullptr, Flags, Levels + 1, 1, D3D11_SDK_VERSION, &Device, nullptr, &Context);
            }
            return Result;
        };

        // BGRA: lo necesitará Direct2D para dibujar texto sobre superficies D3D.
        UINT Flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        if (Desc.bDebugLayer)
        {
            Flags |= D3D11_CREATE_DEVICE_DEBUG;
        }
        D3D_DRIVER_TYPE Driver = Desc.bUseWarp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
        HRESULT Result = TryCreate(Driver, Flags);
        if (FAILED(Result) && (Flags & D3D11_CREATE_DEVICE_DEBUG) != 0)
        {
            FARO_LOG(LogRenderer, Warning,
                     "La capa de depuración de Direct3D no está disponible (instala la característica opcional "
                     "\"Herramientas de gráficos\"). Se sigue sin ella.");
            Flags &= ~static_cast<UINT>(D3D11_CREATE_DEVICE_DEBUG);
            Result = TryCreate(Driver, Flags);
        }
        if (FAILED(Result) && Driver == D3D_DRIVER_TYPE_HARDWARE)
        {
            FARO_LOG(LogRenderer, Warning, "No hay GPU compatible con Direct3D 11 (código {:#010x}). Se usa WARP, por software.",
                     ToCode(Result));
            Driver = D3D_DRIVER_TYPE_WARP;
            Result = TryCreate(Driver, Flags);
        }
        if (FAILED(Result))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo crear el dispositivo de Direct3D 11 (código {:#010x}).", ToCode(Result));
            ReleaseDevice();
            return false;
        }
        bWarp = Driver == D3D_DRIVER_TYPE_WARP;

        // La fábrica DXGI debe ser la del adaptador del dispositivo (no una nueva): si no, la
        // swap chain podría crearse en otra GPU.
        TComPtr<IDXGIDevice> DxgiDevice;
        TComPtr<IDXGIAdapter> Adapter;
        if (FAILED(Device.As(&DxgiDevice)) || FAILED(DxgiDevice->GetAdapter(&Adapter)) ||
            FAILED(Adapter->GetParent(IID_PPV_ARGS(&Factory))))
        {
            FARO_LOG(LogRenderer, Error, "No se pudo obtener la fábrica DXGI del dispositivo.");
            ReleaseDevice();
            return false;
        }
        DXGI_ADAPTER_DESC AdapterDesc = {};
        Adapter->GetDesc(&AdapterDesc);
        AdapterName = FString::FromWide(AdapterDesc.Description);

        if ((Flags & D3D11_CREATE_DEVICE_DEBUG) != 0 && SUCCEEDED(Device.As(&InfoQueue)))
        {
            // Detenerse en errores solo con depurador: sin él, DebugBreak cerraría el programa.
            if (IsDebuggerPresent())
            {
                InfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_CORRUPTION, TRUE);
                InfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, TRUE);
            }
        }
        FARO_LOG(LogRenderer, Log, "Direct3D 11 listo en {}{}{}.", AdapterName, bWarp ? " (WARP, por software)" : "",
                 InfoQueue != nullptr ? ", con capa de depuración" : "");
        return true;
    }

    void FRenderDevice::ReleaseDevice()
    {
        if (Context != nullptr)
        {
            // Desvincula todo y vacía la cola: el contexto no debe retener recursos ya soltados.
            Context->ClearState();
            Context->Flush();
        }
        InfoQueue.Reset();
        Factory.Reset();
        Context.Reset();
        Device.Reset();
        AdapterName = FString();
    }

    bool FRenderDevice::IsDeviceLostError(HRESULT Result) noexcept
    {
        return Result == DXGI_ERROR_DEVICE_REMOVED || Result == DXGI_ERROR_DEVICE_RESET || Result == DXGI_ERROR_DEVICE_HUNG ||
               Result == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
    }

    bool FRenderDevice::HandleDeviceLost()
    {
        const HRESULT Reason = Device != nullptr ? Device->GetDeviceRemovedReason() : S_OK;
        FARO_LOG(LogRenderer, Warning, "Se perdió el dispositivo de Direct3D (motivo {:#010x}). Recreando…", ToCode(Reason));
        OnDeviceLost.Broadcast();
        FlushDebugMessages();
        ReleaseDevice();
        ++Generation;
        if (!CreateDevice())
        {
            return false;
        }
        OnDeviceRestored.Broadcast();
        FARO_LOG(LogRenderer, Log, "Dispositivo de Direct3D recuperado.");
        return true;
    }

    void FRenderDevice::FlushDebugMessages()
    {
        if (InfoQueue == nullptr)
        {
            return;
        }
        const UINT64 Count = InfoQueue->GetNumStoredMessages();
        std::vector<uint8> Storage;
        for (UINT64 Index = 0; Index < Count; ++Index)
        {
            SIZE_T Length = 0;
            if (FAILED(InfoQueue->GetMessage(Index, nullptr, &Length)) || Length == 0)
            {
                continue;
            }
            Storage.resize(Length);
            auto* Message = reinterpret_cast<D3D11_MESSAGE*>(Storage.data());
            if (FAILED(InfoQueue->GetMessage(Index, Message, &Length)))
            {
                continue;
            }
            switch (Message->Severity)
            {
            case D3D11_MESSAGE_SEVERITY_CORRUPTION:
            case D3D11_MESSAGE_SEVERITY_ERROR:
                ++DebugProblemCount;
                FARO_LOG(LogRenderer, Error, "Direct3D: {}", Message->pDescription);
                break;
            case D3D11_MESSAGE_SEVERITY_WARNING:
                ++DebugProblemCount;
                FARO_LOG(LogRenderer, Warning, "Direct3D: {}", Message->pDescription);
                break;
            default:
                break; // los informativos (creación de objetos…) solo serían ruido
            }
        }
        InfoQueue->ClearStoredMessages();
    }

    int32 FRenderDevice::ReportLiveObjects(bool bLog)
    {
        if (InfoQueue == nullptr || Device == nullptr)
        {
            return -1;
        }
        FlushDebugMessages();
        // Lo que el contexto tenga enlazado cuenta como vivo: se suelta antes de contar.
        Context->ClearState();
        Context->Flush();

        TComPtr<ID3D11Debug> Debug;
        if (FAILED(Device.As(&Debug)))
        {
            return -1;
        }
        Debug->ReportLiveDeviceObjects(D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL);

        // Cada objeto vivo llega como un mensaje "Live <Tipo> at 0x…". El dispositivo y su contexto
        // siempre aparecen (los tenemos nosotros): no son fugas.
        int32 Live = 0;
        const UINT64 Count = InfoQueue->GetNumStoredMessages();
        std::vector<uint8> Storage;
        for (UINT64 Index = 0; Index < Count; ++Index)
        {
            SIZE_T Length = 0;
            if (FAILED(InfoQueue->GetMessage(Index, nullptr, &Length)) || Length == 0)
            {
                continue;
            }
            Storage.resize(Length);
            auto* Message = reinterpret_cast<D3D11_MESSAGE*>(Storage.data());
            if (FAILED(InfoQueue->GetMessage(Index, Message, &Length)) || Message->pDescription == nullptr)
            {
                continue;
            }
            // Los detalles llegan sangrados con un tabulador: se salta el espacio inicial.
            const char* Text = Message->pDescription;
            while (*Text == ' ' || *Text == '\t')
            {
                ++Text;
            }
            if (Message->Category != D3D11_MESSAGE_CATEGORY_STATE_CREATION || std::strncmp(Text, "Live ", 5) != 0 ||
                Message->ID == D3D11_MESSAGE_ID_LIVE_DEVICE || Message->ID == D3D11_MESSAGE_ID_LIVE_CONTEXT ||
                Message->ID == D3D11_MESSAGE_ID_LIVE_OBJECT_SUMMARY)
            {
                continue;
            }
            ++Live;
            if (bLog)
            {
                FARO_LOG(LogRenderer, Warning, "Objeto de Direct3D vivo: {}", Text);
            }
        }
        InfoQueue->ClearStoredMessages();
        return Live;
    }
}
