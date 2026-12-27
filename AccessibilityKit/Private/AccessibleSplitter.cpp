// AccessibleSplitter.cpp — separador con proveedor UIA RangeValue (ver AccessibleSplitter.h).
#include "AccessibleSplitter.h"

#include <windows.h>
#include <windowsx.h>

#include <ole2.h>
#include <uiautomation.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <mutex>
#include <string>

#include "String/Text.h"

#pragma comment(lib, "uiautomationcore.lib")

namespace Faro::AccessibilityKit
{
    namespace
    {
        constexpr wchar_t SplitterClassName[] = L"FaroAccessibleSplitter";
        // Mensaje privado: UIA pide un valor desde su hilo y la ventana lo aplica en el suyo.
        constexpr UINT WM_FARO_SPLITTER_SETVALUE = WM_APP + 0x51;

        LRESULT CALLBACK SplitterWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
            }
            auto* Splitter = reinterpret_cast<FAccessibleSplitter*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            // Durante CreateWindowExW el objeto aún no conoce su HWND: esos primeros mensajes
            // (WM_NCCREATE, WM_CREATE…) van al procedimiento por defecto.
            if (Splitter != nullptr && Splitter->GetHandle() == Window)
            {
                return Splitter->HandleMessage(Message, WParam, LParam);
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }

        bool RegisterSplitterClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_HREDRAW | CS_VREDRAW;
                Class.lpfnWndProc = SplitterWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = nullptr; // lo fija WM_SETCURSOR según la orientación
                Class.lpszClassName = SplitterClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }

        BSTR MakeBstr(const std::wstring& Text) { return SysAllocString(Text.c_str()); }
    }

    // Proveedor simple + RangeValue. Igual que FWindowProvider, el proveedor anfitrión del HWND
    // aporta posición, foco y navegación; aquí van rol, nombre y valor.
    class FSplitterProvider final : public IRawElementProviderSimple, public IRangeValueProvider
    {
    public:
        FSplitterProvider(HWND InHwnd, bool bInVertical) : Hwnd(InHwnd), bVertical(bInVertical) {}

        void Detach() { Hwnd.store(nullptr); }

        void SetName(std::wstring InName)
        {
            std::lock_guard Lock(Mutex);
            Name = std::move(InName);
        }
        void SetHelp(std::wstring InHelp)
        {
            std::lock_guard Lock(Mutex);
            Help = std::move(InHelp);
        }
        void SetRange(double InMin, double InMax, double InValue)
        {
            std::lock_guard Lock(Mutex);
            Min = InMin;
            Max = InMax;
            Value = InValue;
        }
        void SetSteps(double InSmall, double InLarge)
        {
            std::lock_guard Lock(Mutex);
            Small = InSmall;
            Large = InLarge;
        }
        double GetValue()
        {
            std::lock_guard Lock(Mutex);
            return Value;
        }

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
            else if (Riid == __uuidof(IRangeValueProvider))
            {
                *Object = static_cast<IRangeValueProvider*>(this);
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

        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID Pattern, IUnknown** Provider) override
        {
            if (Provider == nullptr)
            {
                return E_INVALIDARG;
            }
            *Provider = nullptr;
            if (Pattern == UIA_RangeValuePatternId)
            {
                *Provider = static_cast<IRangeValueProvider*>(this);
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
            std::lock_guard Lock(Mutex);
            switch (Property)
            {
            case UIA_ControlTypePropertyId:
                // UIA no tiene rol "separador ajustable"; el control deslizante es el más cercano
                // y los lectores ya saben que se maneja con flechas.
                Out->vt = VT_I4;
                Out->lVal = UIA_SliderControlTypeId;
                break;
            case UIA_LocalizedControlTypePropertyId:
                Out->vt = VT_BSTR;
                Out->bstrVal = MakeBstr(FARO_TEXT("Accesibilidad", "RolSeparador", "separador ajustable").ToString().ToWide());
                break;
            case UIA_NamePropertyId:
                Out->vt = VT_BSTR;
                Out->bstrVal = MakeBstr(Name);
                break;
            case UIA_HelpTextPropertyId:
            case UIA_FullDescriptionPropertyId:
                if (!Help.empty())
                {
                    Out->vt = VT_BSTR;
                    Out->bstrVal = MakeBstr(Help);
                }
                break;
            case UIA_IsKeyboardFocusablePropertyId:
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId:
            case UIA_IsRangeValuePatternAvailablePropertyId:
                Out->vt = VT_BOOL;
                Out->boolVal = VARIANT_TRUE;
                break;
            case UIA_OrientationPropertyId:
                // Una franja vertical se desplaza en horizontal: es un deslizante horizontal.
                Out->vt = VT_I4;
                Out->lVal = bVertical ? OrientationType_Horizontal : OrientationType_Vertical;
                break;
            default:
                break;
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

        // IRangeValueProvider
        HRESULT STDMETHODCALLTYPE SetValue(double NewValue) override
        {
            HWND Window = Hwnd.load();
            if (Window == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            {
                std::lock_guard Lock(Mutex);
                if (NewValue < Min || NewValue > Max)
                {
                    return E_INVALIDARG; // lo que pide la especificación de RangeValue
                }
            }
            const float AsFloat = static_cast<float>(NewValue);
            PostMessageW(Window, WM_FARO_SPLITTER_SETVALUE, 0, static_cast<LPARAM>(std::bit_cast<uint32>(AsFloat)));
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE get_Value(double* Out) override { return Read(Out, Value); }
        HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* Out) override
        {
            if (Out == nullptr)
            {
                return E_INVALIDARG;
            }
            *Out = FALSE;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE get_Maximum(double* Out) override { return Read(Out, Max); }
        HRESULT STDMETHODCALLTYPE get_Minimum(double* Out) override { return Read(Out, Min); }
        HRESULT STDMETHODCALLTYPE get_LargeChange(double* Out) override { return Read(Out, Large); }
        HRESULT STDMETHODCALLTYPE get_SmallChange(double* Out) override { return Read(Out, Small); }

    private:
        ~FSplitterProvider() = default;

        HRESULT Read(double* Out, const double& Field)
        {
            if (Out == nullptr)
            {
                return E_INVALIDARG;
            }
            if (Hwnd.load() == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            std::lock_guard Lock(Mutex);
            *Out = Field;
            return S_OK;
        }

        std::atomic<HWND> Hwnd;
        std::atomic<ULONG> RefCount{1};
        bool bVertical;
        std::mutex Mutex;
        std::wstring Name;
        std::wstring Help;
        double Min = 0.0;
        double Max = 0.0;
        double Value = 0.0;
        double Small = 16.0;
        double Large = 64.0;
    };

    FAccessibleSplitter::~FAccessibleSplitter()
    {
        Destroy();
    }

    bool FAccessibleSplitter::Create(const FSplitterDesc& Desc)
    {
        if (Hwnd != nullptr || !RegisterSplitterClass())
        {
            return false;
        }
        Orientation = Desc.Orientation;
        HWND Window = CreateWindowExW(0, SplitterClassName, Desc.Name.ToWide().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                      0, 0, 0, 0, static_cast<HWND>(Desc.Parent),
                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(Desc.ControlId)),
                                      GetModuleHandleW(nullptr), this);
        if (Window == nullptr)
        {
            return false;
        }
        Hwnd = Window;
        Provider = new FSplitterProvider(Window, Orientation == ESplitterOrientation::Vertical);
        Provider->SetName(Desc.Name.ToWide());
        Provider->SetHelp(Desc.HelpText.ToWide());
        return true;
    }

    void FAccessibleSplitter::Destroy()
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

    void FAccessibleSplitter::SetName(const FString& Name)
    {
        if (Provider == nullptr)
        {
            return;
        }
        const std::wstring NewName = Name.ToWide();
        wchar_t Old[256] = {};
        GetWindowTextW(static_cast<HWND>(Hwnd), Old, 256);
        if (NewName == Old)
        {
            return;
        }
        Provider->SetName(NewName);
        SetWindowTextW(static_cast<HWND>(Hwnd), NewName.c_str());
        // Los lectores guardan el nombre en caché: si cambia ("Ancho de Detalles" al cambiar de
        // pestaña) hay que avisarles.
        if (UiaClientsAreListening())
        {
            VARIANT OldVar;
            VARIANT NewVar;
            VariantInit(&OldVar);
            VariantInit(&NewVar);
            OldVar.vt = VT_BSTR;
            OldVar.bstrVal = SysAllocString(Old);
            NewVar.vt = VT_BSTR;
            NewVar.bstrVal = SysAllocString(NewName.c_str());
            UiaRaiseAutomationPropertyChangedEvent(Provider, UIA_NamePropertyId, OldVar, NewVar);
            VariantClear(&OldVar);
            VariantClear(&NewVar);
        }
    }

    void FAccessibleSplitter::SetHelpText(const FString& HelpText)
    {
        if (Provider != nullptr)
        {
            Provider->SetHelp(HelpText.ToWide());
        }
    }

    void FAccessibleSplitter::SetSteps(float SmallStepDip, float LargeStepDip) noexcept
    {
        if (Provider != nullptr)
        {
            Provider->SetSteps(SmallStepDip, LargeStepDip);
        }
    }

    void FAccessibleSplitter::SetRange(float MinValue, float MaxValue, float Value)
    {
        if (Provider == nullptr)
        {
            return;
        }
        const double Old = Provider->GetValue();
        Provider->SetRange(MinValue, MaxValue, Value);
        // El lector solo se entera del cambio si se notifica; se redondea para no avisar por
        // diferencias de medio píxel al cambiar de DPI.
        if (std::lround(Old) != std::lround(Value) && UiaClientsAreListening())
        {
            VARIANT OldVar;
            VARIANT NewVar;
            VariantInit(&OldVar);
            VariantInit(&NewVar);
            OldVar.vt = VT_R8;
            OldVar.dblVal = Old;
            NewVar.vt = VT_R8;
            NewVar.dblVal = Value;
            UiaRaiseAutomationPropertyChangedEvent(Provider, UIA_RangeValueValuePropertyId, OldVar, NewVar);
        }
    }

    float FAccessibleSplitter::GetValue() const noexcept
    {
        return Provider != nullptr ? static_cast<float>(Provider->GetValue()) : 0.0f;
    }

    float FAccessibleSplitter::GetDpiScale() const
    {
        const UINT Dpi = GetDpiForWindow(static_cast<HWND>(Hwnd));
        return Dpi > 0 ? static_cast<float>(Dpi) / 96.0f : 1.0f;
    }

    void FAccessibleSplitter::RequestValue(float Value)
    {
        if (Provider == nullptr || !OnValueRequested)
        {
            return;
        }
        // Todo camino (ratón, teclado, UIA) pasa por los mismos límites: al arrastrar fuera del
        // rango el valor guardado no se sale y la franja vuelve a seguir al cursor al regresar.
        double Min = 0.0;
        double Max = 0.0;
        Provider->get_Minimum(&Min);
        Provider->get_Maximum(&Max);
        OnValueRequested(std::clamp(Value, static_cast<float>(Min), static_cast<float>(std::max(Min, Max))));
    }

    void FAccessibleSplitter::Paint()
    {
        HWND Window = static_cast<HWND>(Hwnd);
        PAINTSTRUCT Paint;
        HDC Dc = BeginPaint(Window, &Paint);
        RECT Client;
        GetClientRect(Window, &Client);

        // Colores de sistema: en alto contraste Windows los sustituye por los del tema elegido.
        // Con foco, la franja entera se pinta con el color de resaltado: indicador de ≥ 3 px.
        const bool bFocused = GetFocus() == Window;
        const int Fill = bFocused ? COLOR_HIGHLIGHT : (bHot || bDragging) ? COLOR_BTNSHADOW : COLOR_BTNFACE;
        FillRect(Dc, &Client, GetSysColorBrush(Fill));

        // Bordes que separan visualmente la franja de los paneles.
        HBRUSH Edge = GetSysColorBrush(COLOR_BTNSHADOW);
        const bool bVertical = Orientation == ESplitterOrientation::Vertical;
        RECT First = Client;
        RECT Last = Client;
        if (bVertical)
        {
            First.right = First.left + 1;
            Last.left = Last.right - 1;
        }
        else
        {
            First.bottom = First.top + 1;
            Last.top = Last.bottom - 1;
        }
        FillRect(Dc, &First, Edge);
        FillRect(Dc, &Last, Edge);

        // Agarradera: tres puntos en el centro, con el color de texto para que contraste.
        const int Dot = std::max(2, static_cast<int>(std::lround(2.0f * GetDpiScale())));
        HBRUSH DotBrush = GetSysColorBrush(bFocused ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT);
        const int CenterX = (Client.left + Client.right) / 2;
        const int CenterY = (Client.top + Client.bottom) / 2;
        for (int Index = -1; Index <= 1; ++Index)
        {
            const int Offset = Index * Dot * 3;
            RECT DotRect;
            DotRect.left = (bVertical ? CenterX : CenterX + Offset) - Dot / 2;
            DotRect.top = (bVertical ? CenterY + Offset : CenterY) - Dot / 2;
            DotRect.right = DotRect.left + Dot;
            DotRect.bottom = DotRect.top + Dot;
            FillRect(Dc, &DotRect, DotBrush);
        }
        EndPaint(Window, &Paint);
    }

    intptr_t FAccessibleSplitter::HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam)
    {
        HWND Window = static_cast<HWND>(Hwnd);
        if (Window == nullptr)
        {
            return DefWindowProcW(nullptr, Message, WParam, LParam);
        }
        const bool bVertical = Orientation == ESplitterOrientation::Vertical;
        const float Sign = bIsInverted ? -1.0f : 1.0f;

        switch (Message)
        {
        case WM_GETOBJECT:
            if (static_cast<long>(LParam) == UiaRootObjectId && Provider != nullptr)
            {
                return UiaReturnRawElementProvider(Window, WParam, LParam, Provider);
            }
            break;
        case WM_PAINT:
            Paint();
            return 0;
        case WM_ERASEBKGND:
            return 1; // WM_PAINT pinta todo: evita parpadeo
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(Window, nullptr, FALSE);
            break;
        case WM_GETDLGCODE:
            return DLGC_WANTARROWS; // las flechas mueven el separador en vez de cambiar de control
        case WM_SETCURSOR:
            if (LOWORD(LParam) == HTCLIENT)
            {
                SetCursor(LoadCursorW(nullptr, bVertical ? IDC_SIZEWE : IDC_SIZENS));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE:
        {
            if (!bHot)
            {
                bHot = true;
                TRACKMOUSEEVENT Track = {sizeof(Track), TME_LEAVE, Window, 0};
                TrackMouseEvent(&Track);
                InvalidateRect(Window, nullptr, FALSE);
            }
            if (bDragging)
            {
                POINT Cursor;
                GetCursorPos(&Cursor); // en pantalla: no cambia aunque la franja se mueva al arrastrar
                const int32 Now = bVertical ? Cursor.x : Cursor.y;
                const float DeltaDip = static_cast<float>(Now - DragStartScreen) / GetDpiScale();
                RequestValue(DragStartValue + Sign * DeltaDip);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            bHot = false;
            InvalidateRect(Window, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
        {
            // No se roba el foco: quien arrastra con el ratón sigue trabajando en su panel.
            POINT Cursor;
            GetCursorPos(&Cursor);
            DragStartScreen = bVertical ? Cursor.x : Cursor.y;
            DragStartValue = GetValue();
            bDragging = true;
            SetCapture(Window);
            InvalidateRect(Window, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONUP:
            if (bDragging)
            {
                ReleaseCapture(); // WM_CAPTURECHANGED termina el arrastre
            }
            return 0;
        case WM_CAPTURECHANGED:
            bDragging = false;
            InvalidateRect(Window, nullptr, FALSE);
            return 0;
        case WM_KEYDOWN:
        {
            float SmallStep = 16.0f;
            float LargeStep = 64.0f;
            if (Provider != nullptr)
            {
                double Small = 0.0;
                double Large = 0.0;
                Provider->get_SmallChange(&Small);
                Provider->get_LargeChange(&Large);
                SmallStep = static_cast<float>(Small);
                LargeStep = static_cast<float>(Large);
            }
            double Min = 0.0;
            double Max = 0.0;
            if (Provider != nullptr)
            {
                Provider->get_Minimum(&Min);
                Provider->get_Maximum(&Max);
            }
            const float Current = GetValue();
            switch (WParam)
            {
            case VK_ESCAPE:
                if (bDragging)
                {
                    RequestValue(DragStartValue);
                    ReleaseCapture();
                }
                return 0;
            // Las flechas mueven la franja en la dirección pulsada (lo que se ve); el valor
            // sube o baja según qué zona dimensione.
            case VK_LEFT:
            case VK_UP:
                RequestValue(std::clamp(Current - Sign * SmallStep, static_cast<float>(Min), static_cast<float>(Max)));
                return 0;
            case VK_RIGHT:
            case VK_DOWN:
                RequestValue(std::clamp(Current + Sign * SmallStep, static_cast<float>(Min), static_cast<float>(Max)));
                return 0;
            case VK_PRIOR:
                RequestValue(std::clamp(Current - Sign * LargeStep, static_cast<float>(Min), static_cast<float>(Max)));
                return 0;
            case VK_NEXT:
                RequestValue(std::clamp(Current + Sign * LargeStep, static_cast<float>(Min), static_cast<float>(Max)));
                return 0;
            case VK_HOME:
                RequestValue(static_cast<float>(Min));
                return 0;
            case VK_END:
                RequestValue(static_cast<float>(Max));
                return 0;
            default:
                break;
            }
            break;
        }
        case WM_CONTEXTMENU:
        {
            // Lo mismo que arrastrar, con clics sueltos: hay quien no puede mantener un botón pulsado (WCAG 2.5.7).
            if (Provider == nullptr)
            {
                break;
            }
            double Min = 0.0;
            double Max = 0.0;
            double Large = 0.0;
            Provider->get_Minimum(&Min);
            Provider->get_Maximum(&Max);
            Provider->get_LargeChange(&Large);
            const float Current = GetValue();
            const float Values[4] = {Current + static_cast<float>(Large), Current - static_cast<float>(Large), static_cast<float>(Max), static_cast<float>(Min)};
            const FText Labels[4] = {
                FARO_TEXT("Accesibilidad", "SeparadorMas", "&Aumentar el tamaño"),
                FARO_TEXT("Accesibilidad", "SeparadorMenos", "&Reducir el tamaño"),
                FARO_TEXT("Accesibilidad", "SeparadorMaximo", "Tamaño má&ximo"),
                FARO_TEXT("Accesibilidad", "SeparadorMinimo", "Tamaño mí&nimo"),
            };
            POINT Screen = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
            if (LParam == -1)
            {
                // Con el teclado, en el centro de la franja.
                RECT Rect = {};
                GetWindowRect(Window, &Rect);
                Screen = {(Rect.left + Rect.right) / 2, (Rect.top + Rect.bottom) / 2};
            }
            HMENU Menu = CreatePopupMenu();
            for (UINT Index = 0; Index < 4; ++Index)
            {
                const bool bUp = Index % 2 == 0;
                const bool bUseful = bUp ? Current < static_cast<float>(Max) : Current > static_cast<float>(Min);
                AppendMenuW(Menu, MF_STRING | (bUseful ? 0u : static_cast<UINT>(MF_GRAYED)), Index + 1, Labels[Index].ToString().ToWide().c_str());
            }
            const int Chosen = TrackPopupMenu(Menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, Screen.x, Screen.y, 0, Window, nullptr);
            DestroyMenu(Menu);
            if (Chosen > 0 && Hwnd != nullptr)
            {
                RequestValue(Values[Chosen - 1]);
            }
            return 0;
        }
        case WM_FARO_SPLITTER_SETVALUE:
            RequestValue(std::bit_cast<float>(static_cast<uint32>(LParam)));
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
