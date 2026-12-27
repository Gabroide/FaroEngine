// RenderDevice.h — dispositivo Direct3D 11 del motor.
//
// Por qué una clase propia y no usar ID3D11Device a pelo en todas partes:
//   - Centraliza la creación con respaldos (sin capa de depuración si no está instalada; WARP,
//     el rasterizador por software de Windows, si no hay GPU utilizable).
//   - Centraliza la PÉRDIDA DE DISPOSITIVO (controlador actualizado o colgado, GPU extraída…):
//     quien tenga recursos de GPU se suscribe a OnDeviceLost/OnDeviceRestored, los suelta y los
//     vuelve a crear. Ningún objeto D3D sobrevive a su dispositivo.
//   - Con la capa de depuración, vuelca sus mensajes al registro del motor (Output Log) y cuenta
//     los objetos COM que siguen vivos: así una fuga se ve en texto, no solo en el depurador.
#pragma once

#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include "CoreTypes.h"
#include "Delegate.h"
#include "FaroBuild.h"
#include "String/FaroString.h"

namespace Faro::Renderer
{
    // Puntero inteligente COM (AddRef/Release automáticos). Alias con el prefijo T del motor.
    template <typename T>
    using TComPtr = Microsoft::WRL::ComPtr<T>;

    struct FRenderDeviceDesc
    {
        // Capa de depuración de D3D11 (requiere "Herramientas de gráficos" de Windows instaladas;
        // si falta, se crea el dispositivo sin ella y se avisa en el registro).
        bool bDebugLayer = FARO_DEBUG != 0;
        // Fuerza WARP (software). Lo usan las pruebas: resultado idéntico en cualquier máquina.
        bool bUseWarp = false;
    };

    class FRenderDevice
    {
    public:
        FRenderDevice() = default;
        ~FRenderDevice();
        FRenderDevice(const FRenderDevice&) = delete;
        FRenderDevice& operator=(const FRenderDevice&) = delete;

        bool Initialize(const FRenderDeviceDesc& InDesc = {});
        void Shutdown();

        [[nodiscard]] bool IsValid() const noexcept { return Device != nullptr; }
        [[nodiscard]] ID3D11Device* GetDevice() const noexcept { return Device.Get(); }
        [[nodiscard]] ID3D11DeviceContext* GetContext() const noexcept { return Context.Get(); }
        [[nodiscard]] IDXGIFactory2* GetFactory() const noexcept { return Factory.Get(); }
        [[nodiscard]] bool HasDebugLayer() const noexcept { return InfoQueue != nullptr; }
        [[nodiscard]] bool IsWarp() const noexcept { return bWarp; }
        [[nodiscard]] const FString& GetAdapterName() const noexcept { return AdapterName; }
        // Cuenta las recreaciones: útil para saber si un recurso es de un dispositivo anterior.
        [[nodiscard]] uint32 GetGeneration() const noexcept { return Generation; }

        // ¿Este HRESULT (de Present o de una creación) significa que el dispositivo se perdió?
        [[nodiscard]] static bool IsDeviceLostError(HRESULT Result) noexcept;

        // Avisa a los suscriptores, recrea el dispositivo y vuelve a avisar. Devuelve si lo logró.
        bool HandleDeviceLost();
        // Recorre el mismo camino sin pérdida real: así se prueba la recuperación (pruebas y
        // depuración), ya que provocar un TDR de verdad no es algo automatizable.
        bool SimulateDeviceLost() { return HandleDeviceLost(); }

        // Pasa al registro los avisos y errores acumulados por la capa de depuración.
        void FlushDebugMessages();
        // Cuántos ha habido desde el principio, sumando los dispositivos perdidos. Y los objetos que quedaban vivos al
        // cerrar (-1 si no hay capa de depuración). Los dos siguen valiendo después de Shutdown.
        [[nodiscard]] int32 GetDebugProblemCount() const noexcept { return DebugProblemCount; }
        [[nodiscard]] int32 GetLeakedObjectCount() const noexcept { return LeakedObjectCount; }
        // Número de objetos D3D creados por nosotros que siguen vivos (sin contar el dispositivo y
        // su contexto). -1 si no hay capa de depuración. Con bLog, cada uno se escribe en el registro.
        int32 ReportLiveObjects(bool bLog);

        // Se emiten durante HandleDeviceLost: primero Lost (soltar todo), luego Restored (recrear).
        TMulticastDelegate<> OnDeviceLost;
        TMulticastDelegate<> OnDeviceRestored;

    private:
        bool CreateDevice();
        void ReleaseDevice();

        FRenderDeviceDesc Desc;
        TComPtr<ID3D11Device> Device;
        TComPtr<ID3D11DeviceContext> Context;
        TComPtr<IDXGIFactory2> Factory;
        TComPtr<ID3D11InfoQueue> InfoQueue;
        FString AdapterName;
        bool bWarp = false;
        uint32 Generation = 0;
        int32 DebugProblemCount = 0;
        int32 LeakedObjectCount = -1;
    };
}
