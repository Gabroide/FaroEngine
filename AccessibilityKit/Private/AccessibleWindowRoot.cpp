// AccessibleWindowRoot.cpp — proveedor UIA raíz de una ventana (ver AccessibleWindowRoot.h).
#include "AccessibleWindowRoot.h"

#include <windows.h>

#include <ole2.h>
#include <uiautomation.h>

#include <atomic>
#include <mutex>
#include <string>

#pragma comment(lib, "uiautomationcore.lib")
#pragma comment(lib, "oleaut32.lib")

namespace Faro::AccessibilityKit
{
    // Proveedor "simple" (IRawElementProviderSimple): solo responde a propiedades. El proveedor
    // anfitrión de la ventana (UiaHostProviderFromHwnd) aporta el resto: posición, foco, rol de
    // ventana. UIA combina ambos; las propiedades que damos aquí tienen prioridad.
    class FWindowProvider final : public IRawElementProviderSimple
    {
    public:
        explicit FWindowProvider(HWND InHwnd) : Hwnd(InHwnd) {}

        void SetName(std::wstring InName)
        {
            std::lock_guard Lock(Mutex);
            Name = std::move(InName);
        }

        void SetDescription(std::wstring InDescription)
        {
            std::lock_guard Lock(Mutex);
            Description = std::move(InDescription);
        }

        // Tras WM_DESTROY la ventana ya no existe: el proveedor deja de responder.
        void Detach() { Hwnd.store(nullptr); }

        // IUnknown
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Riid, void** Object) override
        {
            if (Object == nullptr)
            {
                return E_POINTER;
            }
            if (Riid == __uuidof(IUnknown) || Riid == __uuidof(IRawElementProviderSimple))
            {
                *Object = static_cast<IRawElementProviderSimple*>(this);
                AddRef();
                return S_OK;
            }
            *Object = nullptr;
            return E_NOINTERFACE;
        }

        ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }

        ULONG STDMETHODCALLTYPE Release() override
        {
            const ULONG Count = --RefCount;
            if (Count == 0)
            {
                delete this;
            }
            return Count;
        }

        // IRawElementProviderSimple
        HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* Options) override
        {
            if (Options == nullptr)
            {
                return E_INVALIDARG;
            }
            *Options = ProviderOptions_ServerSideProvider;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** Provider) override
        {
            if (Provider == nullptr)
            {
                return E_INVALIDARG;
            }
            *Provider = nullptr; // sin patrones: es un contenedor que se lee, no se manipula
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID Property, VARIANT* Value) override
        {
            if (Value == nullptr)
            {
                return E_INVALIDARG;
            }
            VariantInit(Value);
            if (Hwnd.load() == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }

            std::lock_guard Lock(Mutex);
            switch (Property)
            {
            case UIA_NamePropertyId:
                if (!Name.empty())
                {
                    Value->vt = VT_BSTR;
                    Value->bstrVal = SysAllocString(Name.c_str());
                }
                break;
            case UIA_HelpTextPropertyId:
            case UIA_FullDescriptionPropertyId:
                if (!Description.empty())
                {
                    Value->vt = VT_BSTR;
                    Value->bstrVal = SysAllocString(Description.c_str());
                }
                break;
            default:
                break; // VT_EMPTY: UIA usa el valor del proveedor anfitrión
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** Provider) override
        {
            if (Provider == nullptr)
            {
                return E_INVALIDARG;
            }
            HWND Window = Hwnd.load();
            if (Window == nullptr)
            {
                *Provider = nullptr;
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            return UiaHostProviderFromHwnd(Window, Provider);
        }

    private:
        ~FWindowProvider() = default;

        std::atomic<HWND> Hwnd;
        std::atomic<ULONG> RefCount{1};
        std::mutex Mutex; // UIA puede consultar desde otro hilo mientras el motor actualiza el texto
        std::wstring Name;
        std::wstring Description;
    };

    FAccessibleWindowRoot::FAccessibleWindowRoot(void* WindowHandle)
        : Hwnd(WindowHandle), Provider(new FWindowProvider(static_cast<HWND>(WindowHandle)))
    {
    }

    FAccessibleWindowRoot::~FAccessibleWindowRoot()
    {
        Disconnect();
        Provider->Release();
    }

    void FAccessibleWindowRoot::SetName(const FString& Name)
    {
        Provider->SetName(Name.ToWide());
    }

    void FAccessibleWindowRoot::SetDescription(const FString& Description)
    {
        Provider->SetDescription(Description.ToWide());
    }

    void FAccessibleWindowRoot::Announce(const FString& Text, EAnnouncePriority Priority, const char* ActivityId)
    {
        // Sin clientes UIA escuchando (ningún lector activo) no se hace trabajo inútil.
        if (Hwnd == nullptr || Text.IsEmpty() || !UiaClientsAreListening())
        {
            return;
        }
        BSTR Display = SysAllocString(Text.ToWide().c_str());
        BSTR Activity = SysAllocString(FString(ActivityId).ToWide().c_str());
        const NotificationProcessing Processing = Priority == EAnnouncePriority::MostRecent
                                                      ? NotificationProcessing_MostRecent
                                                      : NotificationProcessing_All;
        UiaRaiseNotificationEvent(Provider, NotificationKind_Other, Processing, Display, Activity);
        SysFreeString(Activity);
        SysFreeString(Display);
    }

    bool FAccessibleWindowRoot::HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult)
    {
        if (Message == WM_GETOBJECT && static_cast<long>(LParam) == UiaRootObjectId && Hwnd != nullptr)
        {
            OutResult = UiaReturnRawElementProvider(static_cast<HWND>(Hwnd), WParam, LParam, Provider);
            return true;
        }
        if (Message == WM_DESTROY)
        {
            Disconnect(); // no se consume: la ventana sigue procesando su WM_DESTROY
        }
        return false;
    }

    void FAccessibleWindowRoot::Disconnect()
    {
        if (Hwnd == nullptr)
        {
            return;
        }
        // Libera las referencias que UIA guarda de esta ventana y avisa a los clientes.
        UiaReturnRawElementProvider(static_cast<HWND>(Hwnd), 0, 0, nullptr);
        UiaDisconnectProvider(Provider);
        Provider->Detach();
        Hwnd = nullptr;
    }
}
