// AccessibleControls.cpp — anotación dinámica de controles Win32 (ver AccessibleControls.h).
#include "AccessibleControls.h"

#include <windows.h>

// initguid: define aquí (con selectany) los PROPID_ACC_* que declara oleacc.h.
#include <initguid.h>
#include <oleacc.h>
#include <wrl/client.h>

#pragma comment(lib, "oleacc.lib")

namespace Faro::AccessibilityKit
{
    namespace
    {
        // OBJID_CLIENT es un LONG negativo (-4), pero la API lo pide como DWORD.
        constexpr DWORD ClientObjectId = static_cast<DWORD>(OBJID_CLIENT);

        // Un servicio por hilo: los objetos COM de apartamento no se comparten entre hilos.
        Microsoft::WRL::ComPtr<IAccPropServices>& GetServicesSlot()
        {
            thread_local Microsoft::WRL::ComPtr<IAccPropServices> Services;
            return Services;
        }

        IAccPropServices* GetServices()
        {
            Microsoft::WRL::ComPtr<IAccPropServices>& Services = GetServicesSlot();
            if (!Services)
            {
                CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Services));
            }
            return Services.Get();
        }

        bool SetStringProperty(void* Hwnd, const MSAAPROPID& Property, const FString& Value, DWORD ChildId = CHILDID_SELF)
        {
            IAccPropServices* Services = GetServices();
            if (Services == nullptr || Hwnd == nullptr)
            {
                return false;
            }
            HWND Window = static_cast<HWND>(Hwnd);
            if (Value.IsEmpty())
            {
                MSAAPROPID Props[] = {Property};
                return SUCCEEDED(Services->ClearHwndProps(Window, ClientObjectId, ChildId, Props, 1));
            }
            const std::wstring Wide = Value.ToWide();
            return SUCCEEDED(Services->SetHwndPropStr(Window, ClientObjectId, ChildId, Property, Wide.c_str()));
        }
    }

    bool SetAccessibleName(void* Hwnd, const FString& Name)
    {
        return SetStringProperty(Hwnd, PROPID_ACC_NAME, Name);
    }

    bool SetAccessibleHelpText(void* Hwnd, const FString& HelpText, int32 ChildId)
    {
        // Se fija como descripción y como ayuda: cada lector consulta una distinta.
        const DWORD Child = static_cast<DWORD>(ChildId);
        const bool bDescription = SetStringProperty(Hwnd, PROPID_ACC_DESCRIPTION, HelpText, Child);
        const bool bHelp = SetStringProperty(Hwnd, PROPID_ACC_HELP, HelpText, Child);
        return bDescription && bHelp;
    }

    void ClearAccessibleProperties(void* Hwnd)
    {
        IAccPropServices* Services = GetServices();
        if (Services == nullptr || Hwnd == nullptr)
        {
            return;
        }
        MSAAPROPID Props[] = {PROPID_ACC_NAME, PROPID_ACC_DESCRIPTION, PROPID_ACC_HELP};
        Services->ClearHwndProps(static_cast<HWND>(Hwnd), ClientObjectId, CHILDID_SELF, Props, 3);
    }

    void ShutdownAccessibleControls()
    {
        GetServicesSlot().Reset();
    }
}
