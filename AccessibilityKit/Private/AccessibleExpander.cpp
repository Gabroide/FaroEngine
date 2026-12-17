// AccessibleExpander.cpp — cabecera plegable con proveedor UIA ExpandCollapse (ver AccessibleExpander.h).
#include "AccessibleExpander.h"

#include <windows.h>

#include <ole2.h>
#include <uiautomation.h>

#include <atomic>
#include <mutex>
#include <string>

#pragma comment(lib, "uiautomationcore.lib")

namespace Faro::AccessibilityKit
{
    namespace
    {
        constexpr wchar_t ExpanderClassName[] = L"FaroAccessibleExpander";
        // UIA puede pedir el cambio desde otro hilo: la ventana lo aplica en el suyo.
        constexpr UINT WM_FARO_EXPANDER_SET = WM_APP + 0x52;    // WParam: 1 desplegar, 0 plegar
        constexpr UINT WM_FARO_EXPANDER_INVOKE = WM_APP + 0x53; // cambiar el estado

        LRESULT CALLBACK ExpanderWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* Expander = reinterpret_cast<FAccessibleExpander*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            if (Expander != nullptr && Expander->GetHandle() == Window)
            {
                return Expander->HandleMessage(Message, WParam, LParam);
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }

        bool RegisterExpanderClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_HREDRAW | CS_VREDRAW;
                Class.lpfnWndProc = ExpanderWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                Class.lpszClassName = ExpanderClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }
    }

    // Proveedor simple: el anfitrión del HWND aporta posición, foco y navegación; aquí van rol,
    // nombre y estado. El hilo de UIA solo lee Name (inmutable) y el estado (atómico).
    class FExpanderProvider final : public IRawElementProviderSimple, public IExpandCollapseProvider, public IInvokeProvider
    {
    public:
        FExpanderProvider(HWND InHwnd, std::wstring InName, bool bInExpanded)
            : Hwnd(InHwnd), Name(std::move(InName)), bExpanded(bInExpanded)
        {
        }

        void Detach() { Hwnd.store(nullptr); }
        void SetExpanded(bool bNew) { bExpanded.store(bNew); }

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
            }
            else if (Riid == __uuidof(IExpandCollapseProvider))
            {
                *Object = static_cast<IExpandCollapseProvider*>(this);
            }
            else if (Riid == __uuidof(IInvokeProvider))
            {
                *Object = static_cast<IInvokeProvider*>(this);
            }
            else
            {
                *Object = nullptr;
                return E_NOINTERFACE;
            }
            AddRef();
            return S_OK;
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
            *Options = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID Pattern, IUnknown** Out) override
        {
            if (Out == nullptr)
            {
                return E_INVALIDARG;
            }
            *Out = nullptr;
            if (Pattern == UIA_ExpandCollapsePatternId)
            {
                *Out = static_cast<IExpandCollapseProvider*>(this);
                AddRef();
            }
            else if (Pattern == UIA_InvokePatternId)
            {
                *Out = static_cast<IInvokeProvider*>(this);
                AddRef();
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID Property, VARIANT* Out) override
        {
            if (Out == nullptr)
            {
                return E_INVALIDARG;
            }
            VariantInit(Out);
            if (Hwnd.load() == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            switch (Property)
            {
            case UIA_ControlTypePropertyId:
                Out->vt = VT_I4;
                Out->lVal = UIA_ButtonControlTypeId;
                break;
            case UIA_NamePropertyId:
                Out->vt = VT_BSTR;
                Out->bstrVal = SysAllocString(Name.c_str());
                break;
            case UIA_HeadingLevelPropertyId:
                Out->vt = VT_I4;
                Out->lVal = HeadingLevel2;
                break;
            case UIA_IsKeyboardFocusablePropertyId:
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId:
            case UIA_IsExpandCollapsePatternAvailablePropertyId:
            case UIA_IsInvokePatternAvailablePropertyId:
                Out->vt = VT_BOOL;
                Out->boolVal = VARIANT_TRUE;
                break;
            default:
                break;
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** Out) override
        {
            if (Out == nullptr)
            {
                return E_INVALIDARG;
            }
            HWND Window = Hwnd.load();
            if (Window == nullptr)
            {
                *Out = nullptr;
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            return UiaHostProviderFromHwnd(Window, Out);
        }

        // IExpandCollapseProvider
        HRESULT STDMETHODCALLTYPE Expand() override { return Post(WM_FARO_EXPANDER_SET, 1); }
        HRESULT STDMETHODCALLTYPE Collapse() override { return Post(WM_FARO_EXPANDER_SET, 0); }
        HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* Out) override
        {
            if (Out == nullptr)
            {
                return E_INVALIDARG;
            }
            *Out = bExpanded.load() ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
            return S_OK;
        }

        // IInvokeProvider
        HRESULT STDMETHODCALLTYPE Invoke() override { return Post(WM_FARO_EXPANDER_INVOKE, 0); }

    private:
        ~FExpanderProvider() = default;

        HRESULT Post(UINT Message, WPARAM WParam)
        {
            HWND Window = Hwnd.load();
            if (Window == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            PostMessageW(Window, Message, WParam, 0);
            return S_OK;
        }

        std::atomic<HWND> Hwnd;
        std::atomic<ULONG> RefCount{1};
        const std::wstring Name;
        std::atomic<bool> bExpanded;
    };

    bool FAccessibleExpander::Create(void* Parent, int32 ControlId, const FString& InName, bool bInExpanded)
    {
        if (Hwnd != nullptr || !RegisterExpanderClass())
        {
            return false;
        }
        Name = InName;
        bExpanded = bInExpanded;
        const std::wstring Wide = InName.ToWide();
        HWND Window = CreateWindowExW(0, ExpanderClassName, Wide.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0,
                                      static_cast<HWND>(Parent), reinterpret_cast<HMENU>(static_cast<INT_PTR>(ControlId)),
                                      GetModuleHandleW(nullptr), this);
        if (Window == nullptr)
        {
            return false;
        }
        Hwnd = Window;
        Provider = new FExpanderProvider(Window, Wide, bExpanded);
        return true;
    }

    void FAccessibleExpander::Destroy()
    {
        if (Hwnd != nullptr)
        {
            DestroyWindow(static_cast<HWND>(Hwnd)); // WM_DESTROY desconecta el proveedor
        }
        if (Provider != nullptr)
        {
            Provider->Release();
            Provider = nullptr;
        }
    }

    void FAccessibleExpander::SetExpanded(bool bNewExpanded)
    {
        if (bExpanded == bNewExpanded)
        {
            return;
        }
        bExpanded = bNewExpanded;
        if (Provider != nullptr)
        {
            Provider->SetExpanded(bExpanded);
            if (UiaClientsAreListening())
            {
                VARIANT Old;
                VARIANT New;
                VariantInit(&Old);
                VariantInit(&New);
                Old.vt = VT_I4;
                Old.lVal = bExpanded ? ExpandCollapseState_Collapsed : ExpandCollapseState_Expanded;
                New.vt = VT_I4;
                New.lVal = bExpanded ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
                UiaRaiseAutomationPropertyChangedEvent(Provider, UIA_ExpandCollapseExpandCollapseStatePropertyId, Old, New);
            }
        }
        if (Hwnd != nullptr)
        {
            InvalidateRect(static_cast<HWND>(Hwnd), nullptr, FALSE);
        }
    }

    void FAccessibleExpander::RequestToggle(bool bExpand)
    {
        if (bExpand != bExpanded && OnToggleRequested)
        {
            OnToggleRequested(bExpand);
        }
    }

    intptr_t FAccessibleExpander::HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam)
    {
        HWND Window = static_cast<HWND>(Hwnd);
        switch (Message)
        {
        case WM_GETOBJECT:
            if (static_cast<long>(LParam) == UiaRootObjectId && Provider != nullptr)
            {
                return UiaReturnRawElementProvider(Window, WParam, LParam, Provider);
            }
            break;
        case WM_PAINT:
        {
            PAINTSTRUCT Paint;
            HDC Dc = BeginPaint(Window, &Paint);
            RECT Client;
            GetClientRect(Window, &Client);
            if (OnPaint)
            {
                OnPaint({.Dc = Dc, .Width = Client.right, .Height = Client.bottom, .bExpanded = bExpanded,
                         .bFocused = GetFocus() == Window, .bHot = bHot});
            }
            else
            {
                FillRect(Dc, &Client, GetSysColorBrush(COLOR_BTNFACE));
            }
            EndPaint(Window, &Paint);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1; // WM_PAINT pinta todo: evita parpadeo
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(Window, nullptr, FALSE);
            break;
        case WM_GETDLGCODE:
        {
            // Intro también: si no, IsDialogMessage lo convertiría en "aceptar" el diálogo.
            const MSG* Pending = reinterpret_cast<const MSG*>(LParam);
            const bool bReturn = Pending != nullptr && Pending->message == WM_KEYDOWN && Pending->wParam == VK_RETURN;
            return DLGC_WANTARROWS | (bReturn ? DLGC_WANTMESSAGE : 0);
        }
        case WM_MOUSEMOVE:
            if (!bHot)
            {
                bHot = true;
                TRACKMOUSEEVENT Track = {sizeof(Track), TME_LEAVE, Window, 0};
                TrackMouseEvent(&Track);
                InvalidateRect(Window, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSELEAVE:
            bHot = false;
            InvalidateRect(Window, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(Window);
            bPressed = true;
            SetCapture(Window);
            return 0;
        case WM_LBUTTONUP:
        {
            // Como un botón: se puede cancelar soltando fuera.
            const bool bWasPressed = bPressed;
            bPressed = false;
            ReleaseCapture();
            RECT Client;
            GetClientRect(Window, &Client);
            const POINT Point = {static_cast<short>(LOWORD(LParam)), static_cast<short>(HIWORD(LParam))};
            if (bWasPressed && PtInRect(&Client, Point))
            {
                RequestToggle(!bExpanded);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            bPressed = false;
            return 0;
        case WM_KEYDOWN:
        {
            const bool bRepeat = (LParam & (1 << 30)) != 0;
            switch (WParam)
            {
            case VK_RETURN:
            case VK_SPACE:
                if (!bRepeat)
                {
                    RequestToggle(!bExpanded);
                }
                return 0;
            case VK_RIGHT:
                RequestToggle(true);
                return 0;
            case VK_LEFT:
                RequestToggle(false);
                return 0;
            case VK_UP:
            case VK_DOWN:
                if (OnNavigate)
                {
                    OnNavigate(WParam == VK_UP ? -1 : 1);
                }
                return 0;
            default:
                break;
            }
            break;
        }
        case WM_FARO_EXPANDER_SET:
            RequestToggle(WParam != 0);
            return 0;
        case WM_FARO_EXPANDER_INVOKE:
            RequestToggle(!bExpanded);
            return 0;
        case WM_DESTROY:
            if (Provider != nullptr)
            {
                UiaReturnRawElementProvider(Window, 0, 0, nullptr);
                UiaDisconnectProvider(Provider);
                Provider->Detach();
            }
            SetWindowLongPtrW(Window, GWLP_USERDATA, 0);
            Hwnd = nullptr;
            break;
        default:
            break;
        }
        return DefWindowProcW(Window, Message, WParam, LParam);
    }
}
