// AccessibleScene.cpp — fragmento raíz UIA con un hijo por objeto de la escena (ver AccessibleScene.h).
//
// Piezas:
//   FSceneProvider — la ventana. Proveedor simple + fragmento + fragmento raíz + patrón Selection.
//                    Junto al proveedor anfitrión (UiaHostProviderFromHwnd) forma el elemento de
//                    la ventana: el anfitrión aporta posición, foco y padre; nosotros, los hijos.
//   FItemProvider  — un objeto. Proveedor simple + fragmento + patrón SelectionItem. No guarda
//                    datos: solo el identificador; cada consulta pregunta a la fuente, así nunca
//                    dice algo viejo (un actor movido o borrado).
#include "AccessibleScene.h"

#include <windows.h>

#include <ole2.h>
#include <uiautomation.h>

#include <atomic>
#include <string>
#include <vector>

#include "NotificationPriority.h"

#pragma comment(lib, "uiautomationcore.lib")
#pragma comment(lib, "oleaut32.lib")

namespace Faro::AccessibilityKit
{
    namespace
    {
        BSTR ToBstr(const FString& Text)
        {
            return SysAllocString(Text.ToWide().c_str());
        }

        void SetBstr(VARIANT* Value, const FString& Text)
        {
            if (!Text.IsEmpty())
            {
                Value->vt = VT_BSTR;
                Value->bstrVal = ToBstr(Text);
            }
        }

        void SetInt(VARIANT* Value, int32 Number)
        {
            Value->vt = VT_I4;
            Value->lVal = Number;
        }

        void SetBool(VARIANT* Value, bool bFlag)
        {
            Value->vt = VT_BOOL;
            Value->boolVal = bFlag ? VARIANT_TRUE : VARIANT_FALSE;
        }
    }

    class FItemProvider;

    class FSceneProvider final : public IRawElementProviderSimple,
                                 public IRawElementProviderFragment,
                                 public IRawElementProviderFragmentRoot,
                                 public ISelectionProvider
    {
    public:
        FSceneProvider(HWND InHwnd, ISceneItemSource* InSource) : Hwnd(InHwnd), Source(InSource) {}

        void SetName(std::wstring InName) { Name = std::move(InName); }
        void SetDescription(std::wstring InDescription) { Description = std::move(InDescription); }
        void SetLocalizedType(std::wstring InType) { LocalizedType = std::move(InType); }
        void Detach()
        {
            Hwnd = nullptr;
            Source = nullptr;
        }

        [[nodiscard]] HWND GetHwnd() const noexcept { return Hwnd; }
        [[nodiscard]] ISceneItemSource* GetSource() const noexcept { return Hwnd != nullptr ? Source : nullptr; }

        // Posición de un identificador en el orden actual, o -1 si ya no está.
        [[nodiscard]] int32 IndexOf(uint64 Id) const
        {
            ISceneItemSource* Items = GetSource();
            if (Items == nullptr)
            {
                return -1;
            }
            return Items->FindSceneItemIndex(Id);
        }

        // El objeto que tiene el foco de verdad, o 0.
        [[nodiscard]] uint64 GetFocusedItem() const
        {
            ISceneItemSource* Items = GetSource();
            return Items != nullptr && Items->CanSceneItemsHaveFocus() && ::GetFocus() == Hwnd ? Items->GetFocusedSceneItem() : 0;
        }

        // Hijo en Index como proveedor (con una referencia para quien lo recibe), o nulo.
        IRawElementProviderFragment* MakeItem(int32 Index);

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
            else if (Riid == __uuidof(IRawElementProviderFragment))
            {
                *Object = static_cast<IRawElementProviderFragment*>(this);
            }
            else if (Riid == __uuidof(IRawElementProviderFragmentRoot))
            {
                *Object = static_cast<IRawElementProviderFragmentRoot*>(this);
            }
            else if (Riid == __uuidof(ISelectionProvider))
            {
                *Object = static_cast<ISelectionProvider*>(this);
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
            *Options = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID Pattern, IUnknown** Provider) override
        {
            if (Provider == nullptr)
            {
                return E_INVALIDARG;
            }
            *Provider = nullptr;
            if (Pattern == UIA_SelectionPatternId && Hwnd != nullptr)
            {
                *Provider = static_cast<ISelectionProvider*>(this);
                AddRef();
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID Property, VARIANT* Value) override
        {
            if (Value == nullptr)
            {
                return E_INVALIDARG;
            }
            VariantInit(Value);
            if (Hwnd == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            switch (Property)
            {
            case UIA_NamePropertyId:
                SetBstr(Value, FString::FromWide(Name));
                break;
            case UIA_HelpTextPropertyId:
            case UIA_FullDescriptionPropertyId:
                SetBstr(Value, FString::FromWide(Description));
                break;
            case UIA_ControlTypePropertyId:
                // Lista: los hijos son elementos de lista y el lector dice "N elementos" y "2 de 5".
                SetInt(Value, UIA_ListControlTypeId);
                break;
            case UIA_LocalizedControlTypePropertyId:
                SetBstr(Value, FString::FromWide(LocalizedType));
                break;
            case UIA_IsKeyboardFocusablePropertyId:
                // El anfitrión contesta que no para una clase de ventana que no conoce, y el lector no podría llevar el foco.
                if ((GetWindowLongPtrW(Hwnd, GWL_STYLE) & WS_TABSTOP) != 0)
                {
                    SetBool(Value, IsWindowEnabled(Hwnd) != FALSE);
                }
                break;
            default:
                break; // el anfitrión aporta el resto (foco, posición, padre)
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** Provider) override
        {
            if (Provider == nullptr)
            {
                return E_INVALIDARG;
            }
            if (Hwnd == nullptr)
            {
                *Provider = nullptr;
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            return UiaHostProviderFromHwnd(Hwnd, Provider);
        }

        // IRawElementProviderFragment (de la raíz: padre y hermanos los da el anfitrión)
        HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection Direction, IRawElementProviderFragment** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            ISceneItemSource* Items = GetSource();
            if (Items == nullptr)
            {
                return S_OK;
            }
            if (Direction == NavigateDirection_FirstChild)
            {
                *Result = MakeItem(0);
            }
            else if (Direction == NavigateDirection_LastChild)
            {
                *Result = MakeItem(Items->GetSceneItemCount() - 1);
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr; // la raíz de una ventana: lo da el anfitrión
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = {}; // vacío: lo da el anfitrión (el rectángulo de la ventana)
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE SetFocus() override
        {
            if (Hwnd != nullptr)
            {
                ::SetFocus(Hwnd);
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = static_cast<IRawElementProviderFragmentRoot*>(this);
            AddRef();
            return S_OK;
        }

        // IRawElementProviderFragmentRoot
        HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double X, double Y, IRawElementProviderFragment** Result) override;

        HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            // Nulo = la raíz: no hay objeto actual o esta escena no les da el foco.
            *Result = MakeItem(IndexOf(GetFocusedItem()));
            return S_OK;
        }

        // ISelectionProvider
        HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** Result) override;

        HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            ISceneItemSource* const Items = GetSource();
            *Result = Items == nullptr || Items->CanSelectManySceneItems();
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = FALSE;
            return S_OK;
        }

    private:
        ~FSceneProvider() = default;

        HWND Hwnd = nullptr;
        ISceneItemSource* Source = nullptr;
        std::atomic<ULONG> RefCount{1};
        std::wstring Name;
        std::wstring Description;
        std::wstring LocalizedType;
    };

    class FItemProvider final : public IRawElementProviderSimple, public IRawElementProviderFragment, public ISelectionItemProvider, public IInvokeProvider, public IToggleProvider
    {
    public:
        FItemProvider(FSceneProvider* InRoot, uint64 InId) : Root(InRoot), Id(InId) { Root->AddRef(); }

        // Datos actuales; false si el objeto o la ventana ya no existen.
        bool Read(FSceneItemInfo& OutInfo) const
        {
            ISceneItemSource* Items = Root->GetSource();
            return Items != nullptr && Items->GetSceneItemInfo(Id, OutInfo);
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
            else if (Riid == __uuidof(IRawElementProviderFragment))
            {
                *Object = static_cast<IRawElementProviderFragment*>(this);
            }
            else if (Riid == __uuidof(ISelectionItemProvider))
            {
                *Object = static_cast<ISelectionItemProvider*>(this);
            }
            else if (Riid == __uuidof(IInvokeProvider))
            {
                *Object = static_cast<IInvokeProvider*>(this);
            }
            else if (Riid == __uuidof(IToggleProvider))
            {
                *Object = static_cast<IToggleProvider*>(this);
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
            *Options = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID Pattern, IUnknown** Provider) override
        {
            if (Provider == nullptr)
            {
                return E_INVALIDARG;
            }
            *Provider = nullptr;
            if (Pattern == UIA_SelectionItemPatternId)
            {
                *Provider = static_cast<ISelectionItemProvider*>(this);
                AddRef();
            }
            FSceneItemInfo Info;
            if (Pattern == UIA_InvokePatternId && Read(Info) && Info.bCanInvoke)
            {
                *Provider = static_cast<IInvokeProvider*>(this);
                AddRef();
            }
            else if (Pattern == UIA_TogglePatternId && Read(Info) && Info.bCanToggle)
            {
                *Provider = static_cast<IToggleProvider*>(this);
                AddRef();
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID Property, VARIANT* Value) override
        {
            if (Value == nullptr)
            {
                return E_INVALIDARG;
            }
            VariantInit(Value);
            FSceneItemInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            switch (Property)
            {
            case UIA_NamePropertyId:
                SetBstr(Value, Info.Name);
                break;
            case UIA_AutomationIdPropertyId:
                // Estable y único (el nombre puede repetirse o cambiar).
                SetBstr(Value, FString::Printf("Faro.Actor.{}", Id));
                break;
            case UIA_ControlTypePropertyId:
                // Elemento de lista: los lectores ya saben leer "elemento 2 de 5, seleccionado".
                SetInt(Value, UIA_ListItemControlTypeId);
                break;
            case UIA_LocalizedControlTypePropertyId:
                SetBstr(Value, Info.TypeName);
                break;
            case UIA_HelpTextPropertyId:
            case UIA_FullDescriptionPropertyId:
                SetBstr(Value, Info.HelpText);
                break;
            case UIA_IsOffscreenPropertyId:
                SetBool(Value, !Info.bOnScreen);
                break;
            // Si la escena no les da el foco, se queda en la vista; la selección dice cuál se edita.
            case UIA_IsKeyboardFocusablePropertyId:
                SetBool(Value, Root->GetSource()->CanSceneItemsHaveFocus());
                break;
            case UIA_HasKeyboardFocusPropertyId:
                SetBool(Value, Root->GetFocusedItem() == Id);
                break;
            case UIA_IsEnabledPropertyId:
            case UIA_IsContentElementPropertyId:
            case UIA_IsControlElementPropertyId:
                SetBool(Value, true);
                break;
            case UIA_SelectionItemIsSelectedPropertyId:
                SetBool(Value, Info.bSelected);
                break;
            case UIA_LevelPropertyId:
                if (Info.Level > 0)
                {
                    SetInt(Value, Info.Level);
                }
                break;
            case UIA_PositionInSetPropertyId:
            {
                if (Info.Position > 0)
                {
                    SetInt(Value, Info.Position);
                    break;
                }
                const int32 Index = Root->IndexOf(Id);
                if (Index >= 0)
                {
                    SetInt(Value, Index + 1);
                }
                break;
            }
            case UIA_SizeOfSetPropertyId:
                if (Info.SetSize > 0)
                {
                    SetInt(Value, Info.SetSize);
                }
                else if (ISceneItemSource* Items = Root->GetSource())
                {
                    SetInt(Value, Items->GetSceneItemCount());
                }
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
            *Provider = nullptr; // no es una ventana
            return S_OK;
        }

        // IRawElementProviderFragment
        HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection Direction, IRawElementProviderFragment** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            if (Root->GetSource() == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            switch (Direction)
            {
            case NavigateDirection_Parent:
                *Result = static_cast<IRawElementProviderFragment*>(Root);
                Root->AddRef();
                break;
            case NavigateDirection_NextSibling:
            case NavigateDirection_PreviousSibling:
            {
                const int32 Index = Root->IndexOf(Id);
                if (Index >= 0)
                {
                    *Result = Root->MakeItem(Direction == NavigateDirection_NextSibling ? Index + 1 : Index - 1);
                }
                break;
            }
            default:
                break; // sin hijos
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            // UiaAppendRuntimeId: UIA antepone el identificador de la ventana, así dos vistas
            // con el mismo número de actor no se confunden.
            const int Parts[3] = {UiaAppendRuntimeId, static_cast<int>(Id & 0x7fffffffu), static_cast<int>((Id >> 31) & 0x7fffffffu)};
            SAFEARRAY* Array = SafeArrayCreateVector(VT_I4, 0, 3);
            if (Array == nullptr)
            {
                return E_OUTOFMEMORY;
            }
            for (LONG Index = 0; Index < 3; ++Index)
            {
                SafeArrayPutElement(Array, &Index, const_cast<int*>(&Parts[Index]));
            }
            *Result = Array;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = {};
            FSceneItemInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            if (Info.bOnScreen)
            {
                *Result = {static_cast<double>(Info.Left), static_cast<double>(Info.Top), static_cast<double>(Info.Width),
                           static_cast<double>(Info.Height)};
            }
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE SetFocus() override
        {
            // Los actores no reciben el foco del teclado: "enfocar" uno es llevar el foco a la
            // vista y seleccionarlo, que es lo que esperaría quien lo pide desde un lector.
            if (HWND Window = Root->GetHwnd())
            {
                ::SetFocus(Window);
            }
            return Select();
        }

        HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = static_cast<IRawElementProviderFragmentRoot*>(Root);
            Root->AddRef();
            return S_OK;
        }

        // ISelectionItemProvider
        HRESULT STDMETHODCALLTYPE Select() override { return Apply(ESceneSelectOp::Replace); }
        HRESULT STDMETHODCALLTYPE AddToSelection() override { return Apply(ESceneSelectOp::Add); }
        HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return Apply(ESceneSelectOp::Remove); }

        HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            FSceneItemInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            *Result = Info.bSelected ? TRUE : FALSE;
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = static_cast<IRawElementProviderSimple*>(Root);
            Root->AddRef();
            return S_OK;
        }

        // IInvokeProvider, IToggleProvider
        HRESULT STDMETHODCALLTYPE Invoke() override
        {
            FSceneItemInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            Root->GetSource()->InvokeSceneItem(Id);
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE Toggle() override
        {
            FSceneItemInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            Root->GetSource()->ToggleSceneItem(Id);
            return S_OK;
        }

        HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            FSceneItemInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            *Result = Info.bToggled ? ToggleState_On : ToggleState_Off;
            return S_OK;
        }

    private:
        ~FItemProvider() { Root->Release(); }

        HRESULT Apply(ESceneSelectOp Op)
        {
            ISceneItemSource* Items = Root->GetSource();
            FSceneItemInfo Info;
            if (Items == nullptr || !Items->GetSceneItemInfo(Id, Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            Items->SelectSceneItem(Id, Op);
            return S_OK;
        }

        FSceneProvider* Root;
        uint64 Id;
        std::atomic<ULONG> RefCount{1};
    };

    IRawElementProviderFragment* FSceneProvider::MakeItem(int32 Index)
    {
        ISceneItemSource* Items = GetSource();
        if (Items == nullptr || Index < 0 || Index >= Items->GetSceneItemCount())
        {
            return nullptr;
        }
        // Nace con una referencia: la que se lleva quien lo pidió.
        return new FItemProvider(this, Items->GetSceneItemId(Index));
    }

    HRESULT FSceneProvider::ElementProviderFromPoint(double X, double Y, IRawElementProviderFragment** Result)
    {
        if (Result == nullptr)
        {
            return E_INVALIDARG;
        }
        *Result = nullptr;
        ISceneItemSource* Items = GetSource();
        if (Items == nullptr)
        {
            return S_OK;
        }
        // El objeto más pequeño cuyo rectángulo contiene el punto: con objetos uno delante de
        // otro, el pequeño suele ser el lejano, que de otro modo nunca se podría alcanzar.
        int32 Best = -1;
        double BestArea = 0.0;
        const int32 Count = Items->GetSceneItemCount();
        for (int32 Index = 0; Index < Count; ++Index)
        {
            FSceneItemInfo Info;
            if (!Items->GetSceneItemInfo(Items->GetSceneItemId(Index), Info) || !Info.bOnScreen)
            {
                continue;
            }
            if (X >= Info.Left && X < Info.Left + Info.Width && Y >= Info.Top && Y < Info.Top + Info.Height)
            {
                const double Area = static_cast<double>(Info.Width) * Info.Height;
                if (Best < 0 || Area < BestArea)
                {
                    Best = Index;
                    BestArea = Area;
                }
            }
        }
        *Result = MakeItem(Best); // nulo: el punto cae en la propia ventana
        return S_OK;
    }

    HRESULT FSceneProvider::GetSelection(SAFEARRAY** Result)
    {
        if (Result == nullptr)
        {
            return E_INVALIDARG;
        }
        *Result = nullptr;
        ISceneItemSource* Items = GetSource();
        if (Items == nullptr)
        {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        std::vector<uint64> Selected;
        const int32 Count = Items->GetSceneItemCount();
        for (int32 Index = 0; Index < Count; ++Index)
        {
            const uint64 ItemId = Items->GetSceneItemId(Index);
            FSceneItemInfo Info;
            if (Items->GetSceneItemInfo(ItemId, Info) && Info.bSelected)
            {
                Selected.push_back(ItemId);
            }
        }
        SAFEARRAY* Array = SafeArrayCreateVector(VT_UNKNOWN, 0, static_cast<ULONG>(Selected.size()));
        if (Array == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        for (LONG Index = 0; Index < static_cast<LONG>(Selected.size()); ++Index)
        {
            auto* Item = new FItemProvider(this, Selected[static_cast<size_t>(Index)]);
            // SafeArrayPutElement hace su propio AddRef: se suelta la referencia de nacimiento.
            SafeArrayPutElement(Array, &Index, static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(Item)));
            Item->Release();
        }
        *Result = Array;
        return S_OK;
    }

    // --- FAccessibleScene --------------------------------------------------------------------

    FAccessibleScene::FAccessibleScene(void* WindowHandle, ISceneItemSource& Source)
        : Hwnd(WindowHandle), Provider(new FSceneProvider(static_cast<HWND>(WindowHandle), &Source))
    {
    }

    FAccessibleScene::~FAccessibleScene()
    {
        Disconnect();
        Provider->Release();
    }

    void FAccessibleScene::SetName(const FString& Name)
    {
        Provider->SetName(Name.ToWide());
    }

    void FAccessibleScene::SetDescription(const FString& Description)
    {
        Provider->SetDescription(Description.ToWide());
    }

    void FAccessibleScene::SetLocalizedType(const FString& TypeName)
    {
        Provider->SetLocalizedType(TypeName.ToWide());
    }

    void FAccessibleScene::Announce(const FString& Text, EAnnouncePriority Priority, const char* ActivityId)
    {
        if (Hwnd == nullptr || Text.IsEmpty() || !UiaClientsAreListening())
        {
            return;
        }
        BSTR Display = ToBstr(Text);
        BSTR Activity = ToBstr(FString(ActivityId));
        const NotificationProcessing Processing =
            ToNotificationProcessing(Priority);
        UiaRaiseNotificationEvent(static_cast<IRawElementProviderSimple*>(Provider), NotificationKind_Other, Processing, Display,
                                  Activity);
        SysFreeString(Activity);
        SysFreeString(Display);
    }

    void FAccessibleScene::NotifyStructureChanged()
    {
        if (Hwnd != nullptr && UiaClientsAreListening())
        {
            UiaRaiseStructureChangedEvent(static_cast<IRawElementProviderSimple*>(Provider), StructureChangeType_ChildrenInvalidated,
                                          nullptr, 0);
        }
    }

    void FAccessibleScene::NotifySelectionChanged()
    {
        if (Hwnd != nullptr && UiaClientsAreListening())
        {
            UiaRaiseAutomationEvent(static_cast<IRawElementProviderSimple*>(Provider), UIA_Selection_InvalidatedEventId);
        }
    }

    void FAccessibleScene::NotifyItemChanged(uint64 Id, bool bSelectionChanged, bool bMoved, bool bNameChanged)
    {
        ISceneItemSource* Items = Provider->GetSource();
        FSceneItemInfo Info;
        if (Hwnd == nullptr || Items == nullptr || !UiaClientsAreListening() || !Items->GetSceneItemInfo(Id, Info))
        {
            return;
        }
        auto* Item = new FItemProvider(Provider, Id);
        auto* Simple = static_cast<IRawElementProviderSimple*>(Item);
        VARIANT OldValue;
        VARIANT NewValue;
        VariantInit(&OldValue); // valor anterior desconocido: VT_EMPTY es válido
        if (bSelectionChanged)
        {
            VariantInit(&NewValue);
            SetBool(&NewValue, Info.bSelected);
            UiaRaiseAutomationPropertyChangedEvent(Simple, UIA_SelectionItemIsSelectedPropertyId, OldValue, NewValue);
            UiaRaiseAutomationEvent(Simple, Info.bSelected ? UIA_SelectionItem_ElementAddedToSelectionEventId
                                                           : UIA_SelectionItem_ElementRemovedFromSelectionEventId);
        }
        if (bNameChanged)
        {
            VariantInit(&NewValue);
            SetBstr(&NewValue, Info.Name);
            UiaRaiseAutomationPropertyChangedEvent(Simple, UIA_NamePropertyId, OldValue, NewValue);
            VariantClear(&NewValue);
        }
        if (bMoved)
        {
            VariantInit(&NewValue);
            SetBstr(&NewValue, Info.HelpText);
            UiaRaiseAutomationPropertyChangedEvent(Simple, UIA_HelpTextPropertyId, OldValue, NewValue);
            VariantClear(&NewValue);
        }
        Item->Release();
    }

    bool FAccessibleScene::NotifyFocusChanged()
    {
        if (Hwnd == nullptr || !UiaClientsAreListening())
        {
            return false;
        }
        const uint64 Focused = Provider->GetFocusedItem();
        if (Focused == 0 || Provider->IndexOf(Focused) < 0)
        {
            // Se ha borrado el objeto que lo tenía: el lector vuelve a la ventana, no a algo que ya no existe.
            if (Provider->GetSource()->CanSceneItemsHaveFocus() && ::GetFocus() == Hwnd)
            {
                UiaRaiseAutomationEvent(static_cast<IRawElementProviderSimple*>(Provider), UIA_AutomationFocusChangedEventId);
            }
            return false;
        }
        auto* Item = new FItemProvider(Provider, Focused);
        UiaRaiseAutomationEvent(static_cast<IRawElementProviderSimple*>(Item), UIA_AutomationFocusChangedEventId);
        Item->Release();
        return true;
    }

    bool FAccessibleScene::HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult)
    {
        if (Message == WM_GETOBJECT && static_cast<long>(LParam) == UiaRootObjectId && Hwnd != nullptr)
        {
            OutResult = UiaReturnRawElementProvider(static_cast<HWND>(Hwnd), WParam, LParam,
                                                    static_cast<IRawElementProviderSimple*>(Provider));
            return true;
        }
        if (Message == WM_DESTROY)
        {
            Disconnect();
        }
        return false;
    }

    void FAccessibleScene::Disconnect()
    {
        if (Hwnd == nullptr)
        {
            return;
        }
        UiaReturnRawElementProvider(static_cast<HWND>(Hwnd), 0, 0, nullptr);
        UiaDisconnectProvider(static_cast<IRawElementProviderSimple*>(Provider));
        Provider->Detach(); // los hijos que guarde un lector dirán "no disponible"
        Hwnd = nullptr;
    }
}
