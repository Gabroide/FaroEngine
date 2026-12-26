// AccessibleElements.cpp — proveedores UIA de una interfaz dibujada por el motor (ver AccessibleElements.h).
//
//   FElementRootProvider — la ventana: fragmento raíz. El anfitrión (UiaHostProviderFromHwnd) aporta lo demás.
//                          Con Owner es el lienzo: no tiene hijos, pero encuentra los de Owner bajo un punto.
//   FElementProvider     — un elemento. Una sola clase con todos los patrones: GetPatternProvider solo entrega los
//                          de su rol, que es por donde preguntan los clientes.
#include "AccessibleElements.h"

#include <windows.h>

#include <commctrl.h>
#include <ole2.h>
#include <uiautomation.h>

#include <algorithm>
#include <atomic>
#include <string>
#include <unordered_map>
#include <utility>

#include "NotificationPriority.h"

#pragma comment(lib, "uiautomationcore.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "comctl32.lib")

namespace Faro::AccessibilityKit
{
    // --- Comparación ----------------------------------------------------------------------------

    namespace
    {
        void Capture(IElementTreeSource& Source, uint64 Parent, FElementSnapshot& Out)
        {
            for (const uint64 Id : Source.GetElementChildren(Parent))
            {
                FElementSnapshot::FItem Item{Id, Parent, {}};
                if (Source.GetElementInfo(Id, Item.Info))
                {
                    Out.Items.push_back(std::move(Item));
                    Capture(Source, Id, Out);
                }
            }
        }
    }

    FElementSnapshot CaptureElements(IElementTreeSource& Source)
    {
        FElementSnapshot Result;
        Capture(Source, 0, Result);
        Result.Focus = Source.GetFocusedElement();
        return Result;
    }

    FElementChanges CompareElements(const FElementSnapshot& Old, const FElementSnapshot& New)
    {
        FElementChanges Result;
        Result.bFocus = Old.Focus != New.Focus;
        Result.bStructure = !std::ranges::equal(Old.Items, New.Items, [](const FElementSnapshot::FItem& A, const FElementSnapshot::FItem& B)
                                                { return A.Id == B.Id && A.Parent == B.Parent; });
        std::unordered_map<uint64, const FElementInfo*> Before;
        for (const FElementSnapshot::FItem& Item : Old.Items)
        {
            Before.emplace(Item.Id, &Item.Info);
        }
        for (const FElementSnapshot::FItem& Item : New.Items)
        {
            const auto Found = Before.find(Item.Id);
            if (Found == Before.end())
            {
                continue; // nuevo: lo cuenta el cambio de estructura
            }
            const FElementInfo& A = *Found->second;
            const FElementInfo& B = Item.Info;
            const FElementChange Change{Item.Id,
                                        A.Name != B.Name,
                                        A.Value != B.Value,
                                        B.bHasRange && A.Current != B.Current,
                                        A.bChecked != B.bChecked,
                                        A.bExpanded != B.bExpanded,
                                        A.bEnabled != B.bEnabled};
            if (Change.bName || Change.bValue || Change.bNumber || Change.bChecked || Change.bExpanded || Change.bEnabled)
            {
                Result.Items.push_back(Change);
            }
        }
        return Result;
    }

    // --- Proveedores ----------------------------------------------------------------------------

    namespace
    {
        BSTR ToBstr(const FString& Text) { return SysAllocString(Text.ToWide().c_str()); }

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

        void SetDouble(VARIANT* Value, double Number)
        {
            Value->vt = VT_R8;
            Value->dblVal = Number;
        }

        [[nodiscard]] int32 ToControlType(EElementRole Role)
        {
            switch (Role)
            {
            case EElementRole::Button: return UIA_ButtonControlTypeId;
            case EElementRole::Text: return UIA_TextControlTypeId;
            case EElementRole::Image: return UIA_ImageControlTypeId;
            case EElementRole::Slider: return UIA_SliderControlTypeId;
            case EElementRole::CheckBox: return UIA_CheckBoxControlTypeId;
            case EElementRole::ComboBox: return UIA_ComboBoxControlTypeId;
            case EElementRole::ListItem: return UIA_ListItemControlTypeId;
            case EElementRole::ProgressBar: return UIA_ProgressBarControlTypeId;
            case EElementRole::ScrollArea: return UIA_PaneControlTypeId;
            case EElementRole::Group: break;
            }
            return UIA_GroupControlTypeId;
        }

        [[nodiscard]] bool HasPattern(const FElementInfo& Info, PATTERNID Pattern)
        {
            switch (Pattern)
            {
            case UIA_InvokePatternId: return Info.Role == EElementRole::Button;
            case UIA_TogglePatternId: return Info.Role == EElementRole::CheckBox;
            case UIA_RangeValuePatternId: return Info.bHasRange;
            case UIA_ValuePatternId:
                return Info.Role == EElementRole::Slider || Info.Role == EElementRole::ComboBox || Info.Role == EElementRole::ProgressBar;
            case UIA_ExpandCollapsePatternId:
            case UIA_SelectionPatternId: return Info.Role == EElementRole::ComboBox;
            case UIA_SelectionItemPatternId: return Info.Role == EElementRole::ListItem;
            case UIA_ScrollPatternId: return Info.Role == EElementRole::ScrollArea && Info.bScrollable;
            case UIA_ScrollItemPatternId: return true;
            default: return false;
            }
        }
    }

    class FElementRootProvider final : public IRawElementProviderSimple,
                                       public IRawElementProviderFragment,
                                       public IRawElementProviderFragmentRoot
    {
    public:
        FElementRootProvider(HWND InHwnd, IElementTreeSource* InSource, FElementRootProvider* InOwner = nullptr)
            : Hwnd(InHwnd), Source(InSource), Owner(InOwner)
        {
            if (Owner != nullptr)
            {
                Owner->AddRef();
            }
        }

        FString Name;
        FString Description;

        void Detach()
        {
            Hwnd = nullptr;
            Source = nullptr;
        }
        [[nodiscard]] HWND GetHwnd() const noexcept { return Hwnd; }
        [[nodiscard]] IElementTreeSource* GetSource() const noexcept { return Source; }
        // El elemento que tiene el foco de verdad, o 0.
        [[nodiscard]] uint64 GetFocused() const { return Source != nullptr && ::GetFocus() == Hwnd ? Source->GetFocusedElement() : 0; }
        // Con una referencia para quien lo recibe. Nulo si Id es 0.
        IRawElementProviderFragment* Make(uint64 Id);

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

        HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* Options) override
        {
            if (Options == nullptr)
            {
                return E_INVALIDARG;
            }
            *Options = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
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
            if (Property == UIA_NamePropertyId)
            {
                SetBstr(Value, Name);
            }
            else if (Property == UIA_HelpTextPropertyId || Property == UIA_FullDescriptionPropertyId)
            {
                SetBstr(Value, Description);
            }
            return S_OK; // lo demás, vacío: lo da el anfitrión
        }
        HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            return Hwnd != nullptr ? UiaHostProviderFromHwnd(Hwnd, Result) : static_cast<HRESULT>(UIA_E_ELEMENTNOTAVAILABLE);
        }

        HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection Direction, IRawElementProviderFragment** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr; // padre y hermanos los da el anfitrión
            if (Source != nullptr && (Direction == NavigateDirection_FirstChild || Direction == NavigateDirection_LastChild))
            {
                const TArray<uint64> Children = Source->GetElementChildren(0);
                if (!Children.empty())
                {
                    *Result = Make(Direction == NavigateDirection_FirstChild ? Children.front() : Children.back());
                }
            }
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** Result) override { return ReturnNull(Result); }
        HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** Result) override { return ReturnNull(Result); }
        HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = {};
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
        HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double X, double Y, IRawElementProviderFragment** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            FElementRootProvider& Target = Owner != nullptr ? *Owner : *this;
            *Result = Target.Source != nullptr ? Target.Make(Target.Source->FindElementAt(X, Y)) : nullptr;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = Make(GetFocused());
            return S_OK;
        }

    private:
        ~FElementRootProvider()
        {
            if (Owner != nullptr)
            {
                Owner->Release();
            }
        }
        static HRESULT ReturnNull(SAFEARRAY** Result)
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            return S_OK;
        }

        HWND Hwnd = nullptr;
        IElementTreeSource* Source = nullptr;
        FElementRootProvider* const Owner;
        std::atomic<ULONG> RefCount{1};
    };

    class FElementProvider final : public IRawElementProviderSimple,
                                   public IRawElementProviderFragment,
                                   public IInvokeProvider,
                                   public IToggleProvider,
                                   public IRangeValueProvider,
                                   public IValueProvider,
                                   public IExpandCollapseProvider,
                                   public ISelectionProvider,
                                   public ISelectionItemProvider,
                                   public IScrollProvider,
                                   public IScrollItemProvider
    {
    public:
        FElementProvider(FElementRootProvider* InRoot, uint64 InId) : Root(InRoot), Id(InId) { Root->AddRef(); }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Riid, void** Object) override
        {
            if (Object == nullptr)
            {
                return E_POINTER;
            }
            *Object = nullptr;
            if (Riid == __uuidof(IUnknown))
            {
                *Object = static_cast<IRawElementProviderSimple*>(this);
            }
            const auto Try = [&]<typename T>(T* Self)
            {
                if (*Object == nullptr && Riid == __uuidof(T))
                {
                    *Object = Self;
                }
            };
            Try(static_cast<IRawElementProviderSimple*>(this));
            Try(static_cast<IRawElementProviderFragment*>(this));
            Try(static_cast<IInvokeProvider*>(this));
            Try(static_cast<IToggleProvider*>(this));
            Try(static_cast<IRangeValueProvider*>(this));
            Try(static_cast<IValueProvider*>(this));
            Try(static_cast<IExpandCollapseProvider*>(this));
            Try(static_cast<ISelectionProvider*>(this));
            Try(static_cast<ISelectionItemProvider*>(this));
            Try(static_cast<IScrollProvider*>(this));
            Try(static_cast<IScrollItemProvider*>(this));
            if (*Object == nullptr)
            {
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

        // --- IRawElementProviderSimple ---
        HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* Options) override
        {
            if (Options == nullptr)
            {
                return E_INVALIDARG;
            }
            *Options = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID Pattern, IUnknown** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            FElementInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            if (!HasPattern(Info, Pattern))
            {
                return S_OK;
            }
            switch (Pattern)
            {
            case UIA_InvokePatternId: *Result = static_cast<IInvokeProvider*>(this); break;
            case UIA_TogglePatternId: *Result = static_cast<IToggleProvider*>(this); break;
            case UIA_RangeValuePatternId: *Result = static_cast<IRangeValueProvider*>(this); break;
            case UIA_ValuePatternId: *Result = static_cast<IValueProvider*>(this); break;
            case UIA_ExpandCollapsePatternId: *Result = static_cast<IExpandCollapseProvider*>(this); break;
            case UIA_SelectionPatternId: *Result = static_cast<ISelectionProvider*>(this); break;
            case UIA_SelectionItemPatternId: *Result = static_cast<ISelectionItemProvider*>(this); break;
            case UIA_ScrollPatternId: *Result = static_cast<IScrollProvider*>(this); break;
            default: *Result = static_cast<IScrollItemProvider*>(this); break;
            }
            AddRef();
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID Property, VARIANT* Value) override
        {
            if (Value == nullptr)
            {
                return E_INVALIDARG;
            }
            VariantInit(Value);
            FElementInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            switch (Property)
            {
            case UIA_NamePropertyId: SetBstr(Value, Info.Name); break;
            case UIA_HelpTextPropertyId:
            case UIA_FullDescriptionPropertyId: SetBstr(Value, Info.Description); break;
            case UIA_AutomationIdPropertyId: SetBstr(Value, FString::Printf("Faro.Widget.{}", Id)); break;
            case UIA_ControlTypePropertyId: SetInt(Value, ToControlType(Info.Role)); break;
            case UIA_IsEnabledPropertyId: SetBool(Value, Info.bEnabled); break;
            case UIA_IsKeyboardFocusablePropertyId: SetBool(Value, Info.bFocusable); break;
            case UIA_HasKeyboardFocusPropertyId: SetBool(Value, Root->GetFocused() == Id); break;
            case UIA_IsOffscreenPropertyId: SetBool(Value, !Info.bOnScreen); break;
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId: SetBool(Value, true); break;
            case UIA_PositionInSetPropertyId:
                if (Info.Position > 0)
                {
                    SetInt(Value, Info.Position);
                }
                break;
            case UIA_SizeOfSetPropertyId:
                if (Info.SetSize > 0)
                {
                    SetInt(Value, Info.SetSize);
                }
                break;
            default: break;
            }
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr; // no tiene ventana propia
            return S_OK;
        }

        // --- IRawElementProviderFragment ---
        HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection Direction, IRawElementProviderFragment** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            FElementInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            IElementTreeSource& Source = *Root->GetSource();
            if (Direction == NavigateDirection_FirstChild || Direction == NavigateDirection_LastChild)
            {
                const TArray<uint64> Children = Source.GetElementChildren(Id);
                if (!Children.empty())
                {
                    *Result = Root->Make(Direction == NavigateDirection_FirstChild ? Children.front() : Children.back());
                }
                return S_OK;
            }
            const uint64 Parent = Source.GetElementParent(Id);
            if (Direction == NavigateDirection_Parent)
            {
                if (Parent != 0)
                {
                    *Result = Root->Make(Parent);
                }
                else
                {
                    *Result = static_cast<IRawElementProviderFragment*>(Root);
                    Root->AddRef();
                }
                return S_OK;
            }
            const TArray<uint64> Siblings = Source.GetElementChildren(Parent);
            const auto Found = std::ranges::find(Siblings, Id);
            if (Direction == NavigateDirection_NextSibling && Found != Siblings.end() && Found + 1 != Siblings.end())
            {
                *Result = Root->Make(*(Found + 1));
            }
            else if (Direction == NavigateDirection_PreviousSibling && Found != Siblings.end() && Found != Siblings.begin())
            {
                *Result = Root->Make(*(Found - 1));
            }
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            int Parts[] = {UiaAppendRuntimeId, static_cast<int>(Id & 0xFFFFFFFFu), static_cast<int>(Id >> 32)};
            *Result = SafeArrayCreateVector(VT_I4, 0, 3);
            if (*Result == nullptr)
            {
                return E_OUTOFMEMORY;
            }
            for (LONG Index = 0; Index < 3; ++Index)
            {
                SafeArrayPutElement(*Result, &Index, &Parts[Index]);
            }
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = {};
            FElementInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            *Result = {Info.Left, Info.Top, Info.Width, Info.Height};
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
            return Act(
                [this](IElementTreeSource& Source)
                {
                    ::SetFocus(Root->GetHwnd());
                    return Source.FocusElement(Id);
                });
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

        // --- Invoke y Toggle ---
        HRESULT STDMETHODCALLTYPE Invoke() override
        {
            return Act([this](IElementTreeSource& Source) { return Source.InvokeElement(Id); });
        }
        HRESULT STDMETHODCALLTYPE Toggle() override { return Invoke(); }
        HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.bChecked ? ToggleState_On : ToggleState_Off; });
        }

        // --- RangeValue y Value (comparten get_IsReadOnly) ---
        HRESULT STDMETHODCALLTYPE SetValue(double Number) override
        {
            FElementInfo Info;
            if (Read(Info) && (Number < Info.Minimum || Number > Info.Maximum))
            {
                return E_INVALIDARG;
            }
            return Act([&](IElementTreeSource& Source) { return Source.SetElementNumber(Id, Number); });
        }
        HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR Text) override
        {
            if (Text == nullptr)
            {
                return E_INVALIDARG;
            }
            const FString Value = FString::FromWide(Text);
            const HRESULT Code = Act([&](IElementTreeSource& Source) { return Source.SetElementText(Id, Value); });
            return Code == static_cast<HRESULT>(UIA_E_INVALIDOPERATION) ? E_INVALIDARG : Code;
        }
        HRESULT STDMETHODCALLTYPE get_Value(double* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.Current; });
        }
        HRESULT STDMETHODCALLTYPE get_Value(BSTR* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return ToBstr(Info.Value); });
        }
        HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.bReadOnly ? TRUE : FALSE; });
        }
        HRESULT STDMETHODCALLTYPE get_Maximum(double* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.Maximum; });
        }
        HRESULT STDMETHODCALLTYPE get_Minimum(double* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.Minimum; });
        }
        HRESULT STDMETHODCALLTYPE get_SmallChange(double* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.Step; });
        }
        HRESULT STDMETHODCALLTYPE get_LargeChange(double* Result) override { return get_SmallChange(Result); }

        // --- ExpandCollapse ---
        HRESULT STDMETHODCALLTYPE Expand() override
        {
            return Act([this](IElementTreeSource& Source) { return Source.SetElementExpanded(Id, true); });
        }
        HRESULT STDMETHODCALLTYPE Collapse() override
        {
            return Act([this](IElementTreeSource& Source) { return Source.SetElementExpanded(Id, false); });
        }
        HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.bExpanded ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed; });
        }

        // --- Selection (la lista) y SelectionItem (la opción) ---
        HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            IElementTreeSource* const Source = Root->GetSource();
            if (Source == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            // Contraída no tiene opciones en el árbol: lo elegido lo dice Value.
            uint64 Selected = 0;
            for (const uint64 Child : Source->GetElementChildren(Id))
            {
                FElementInfo Info;
                if (Source->GetElementInfo(Child, Info) && Info.bSelected)
                {
                    Selected = Child;
                }
            }
            *Result = SafeArrayCreateVector(VT_UNKNOWN, 0, Selected != 0 ? 1u : 0u);
            if (*Result == nullptr)
            {
                return E_OUTOFMEMORY;
            }
            if (Selected != 0)
            {
                auto* const Item = new FElementProvider(Root, Selected);
                LONG Index = 0;
                SafeArrayPutElement(*Result, &Index, static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(Item)));
                Item->Release(); // SafeArrayPutElement ya tiene la suya
            }
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* Result) override
        {
            return Get(Result, [](const FElementInfo&) { return FALSE; });
        }
        HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* Result) override
        {
            return Get(Result, [](const FElementInfo&) { return TRUE; });
        }
        HRESULT STDMETHODCALLTYPE Select() override
        {
            return Act([this](IElementTreeSource& Source) { return Source.SelectElement(Id); });
        }
        HRESULT STDMETHODCALLTYPE AddToSelection() override { return Select(); }
        HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return static_cast<HRESULT>(UIA_E_INVALIDOPERATION); }
        HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.bSelected ? TRUE : FALSE; });
        }
        HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** Result) override
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            *Result = nullptr;
            IElementTreeSource* const Source = Root->GetSource();
            const uint64 Parent = Source != nullptr ? Source->GetElementParent(Id) : 0;
            if (Parent == 0)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            *Result = static_cast<IRawElementProviderSimple*>(new FElementProvider(Root, Parent));
            return S_OK;
        }

        // --- Scroll y ScrollItem: solo en vertical ---
        HRESULT STDMETHODCALLTYPE Scroll(ScrollAmount Horizontal, ScrollAmount Vertical) override
        {
            if (Horizontal != ScrollAmount_NoAmount)
            {
                return static_cast<HRESULT>(UIA_E_INVALIDOPERATION);
            }
            FElementInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            // Una página en porcentaje del recorrido, que es lo que no se ve.
            const double Page = 100.0 * Info.ViewPercent / std::max(100.0 - Info.ViewPercent, 1.0);
            double Percent = Info.ScrollPercent;
            switch (Vertical)
            {
            case ScrollAmount_LargeDecrement: Percent -= Page * 0.85; break;
            case ScrollAmount_SmallDecrement: Percent -= Page * 0.1; break;
            case ScrollAmount_LargeIncrement: Percent += Page * 0.85; break;
            case ScrollAmount_SmallIncrement: Percent += Page * 0.1; break;
            case ScrollAmount_NoAmount: return S_OK;
            }
            Percent = std::clamp(Percent, 0.0, 100.0);
            return Act([&](IElementTreeSource& Source) { return Source.ScrollElementTo(Id, Percent); });
        }
        HRESULT STDMETHODCALLTYPE SetScrollPercent(double Horizontal, double Vertical) override
        {
            if (Horizontal != UIA_ScrollPatternNoScroll)
            {
                return static_cast<HRESULT>(UIA_E_INVALIDOPERATION);
            }
            if (Vertical == UIA_ScrollPatternNoScroll)
            {
                return S_OK;
            }
            if (Vertical < 0.0 || Vertical > 100.0)
            {
                return E_INVALIDARG;
            }
            return Act([&](IElementTreeSource& Source) { return Source.ScrollElementTo(Id, Vertical); });
        }
        HRESULT STDMETHODCALLTYPE get_HorizontalScrollPercent(double* Result) override
        {
            return Get(Result, [](const FElementInfo&) { return static_cast<double>(UIA_ScrollPatternNoScroll); });
        }
        HRESULT STDMETHODCALLTYPE get_VerticalScrollPercent(double* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.ScrollPercent; });
        }
        HRESULT STDMETHODCALLTYPE get_HorizontalViewSize(double* Result) override
        {
            return Get(Result, [](const FElementInfo&) { return 100.0; });
        }
        HRESULT STDMETHODCALLTYPE get_VerticalViewSize(double* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.ViewPercent; });
        }
        HRESULT STDMETHODCALLTYPE get_HorizontallyScrollable(BOOL* Result) override
        {
            return Get(Result, [](const FElementInfo&) { return FALSE; });
        }
        HRESULT STDMETHODCALLTYPE get_VerticallyScrollable(BOOL* Result) override
        {
            return Get(Result, [](const FElementInfo& Info) { return Info.bScrollable ? TRUE : FALSE; });
        }
        HRESULT STDMETHODCALLTYPE ScrollIntoView() override
        {
            IElementTreeSource* const Source = Root->GetSource();
            if (Source == nullptr)
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            Source->ScrollElementIntoView(Id); // también sirve para leer algo desactivado
            return S_OK;
        }

    private:
        ~FElementProvider() { Root->Release(); }

        [[nodiscard]] bool Read(FElementInfo& OutInfo) const
        {
            IElementTreeSource* const Source = Root->GetSource();
            return Source != nullptr && Source->GetElementInfo(Id, OutInfo);
        }

        template <typename T, typename TRead>
        HRESULT Get(T* Result, const TRead& ReadValue) const
        {
            if (Result == nullptr)
            {
                return E_INVALIDARG;
            }
            FElementInfo Info;
            if (!Read(Info))
            {
                *Result = T();
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            *Result = ReadValue(Info);
            return S_OK;
        }

        template <typename TAction>
        HRESULT Act(const TAction& Action) const
        {
            FElementInfo Info;
            if (!Read(Info))
            {
                return UIA_E_ELEMENTNOTAVAILABLE;
            }
            if (!Info.bEnabled)
            {
                return UIA_E_ELEMENTNOTENABLED;
            }
            return Action(*Root->GetSource()) ? S_OK : static_cast<HRESULT>(UIA_E_INVALIDOPERATION);
        }

        FElementRootProvider* Root;
        const uint64 Id;
        std::atomic<ULONG> RefCount{1};
    };

    IRawElementProviderFragment* FElementRootProvider::Make(uint64 Id)
    {
        return Id != 0 && Source != nullptr ? static_cast<IRawElementProviderFragment*>(new FElementProvider(this, Id)) : nullptr;
    }

    // --- FAccessibleElements --------------------------------------------------------------------

    FAccessibleElements::FAccessibleElements(void* WindowHandle, IElementTreeSource& Source)
        : Hwnd(WindowHandle), Provider(new FElementRootProvider(static_cast<HWND>(WindowHandle), &Source))
    {
    }

    FAccessibleElements::~FAccessibleElements()
    {
        DetachCanvas();
        Disconnect();
        Provider->Release();
    }

    void FAccessibleElements::SetName(const FString& Name) { Provider->Name = Name; }
    void FAccessibleElements::SetDescription(const FString& Description) { Provider->Description = Description; }

    void FAccessibleElements::Announce(const FString& Text, EAnnouncePriority Priority, const char* ActivityId)
    {
        if (Hwnd == nullptr || Text.IsEmpty() || !UiaClientsAreListening())
        {
            return;
        }
        BSTR Display = ToBstr(Text);
        BSTR Activity = ToBstr(FString(ActivityId));
        UiaRaiseNotificationEvent(static_cast<IRawElementProviderSimple*>(Provider), NotificationKind_Other,
                                  ToNotificationProcessing(Priority),
                                  Display, Activity);
        SysFreeString(Activity);
        SysFreeString(Display);
    }

    namespace
    {
        LRESULT CALLBACK CanvasProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR, DWORD_PTR Data)
        {
            if (Message == WM_GETOBJECT && static_cast<long>(LParam) == UiaRootObjectId)
            {
                return UiaReturnRawElementProvider(Window, WParam, LParam,
                                                   static_cast<IRawElementProviderSimple*>(reinterpret_cast<FElementRootProvider*>(Data)));
            }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }
    }

    void FAccessibleElements::AttachCanvas(void* ChildWindow, const FString& Name)
    {
        DetachCanvas();
        if (ChildWindow == nullptr)
        {
            return;
        }
        CanvasHwnd = ChildWindow;
        Canvas = new FElementRootProvider(static_cast<HWND>(ChildWindow), nullptr, Provider);
        Canvas->Name = Name;
        SetWindowSubclass(static_cast<HWND>(ChildWindow), CanvasProc, 1, reinterpret_cast<DWORD_PTR>(Canvas));
    }

    void FAccessibleElements::DetachCanvas()
    {
        if (Canvas == nullptr)
        {
            return;
        }
        RemoveWindowSubclass(static_cast<HWND>(CanvasHwnd), CanvasProc, 1); // si ya no existe, no hace nada
        UiaDisconnectProvider(static_cast<IRawElementProviderSimple*>(Canvas));
        Canvas->Detach();
        Canvas->Release();
        Canvas = nullptr;
        CanvasHwnd = nullptr;
    }

    bool FAccessibleElements::IsReaderListening() { return UiaClientsAreListening() != FALSE; }

    void FAccessibleElements::Sync()
    {
        if (Hwnd == nullptr)
        {
            return;
        }
        if (!UiaClientsAreListening())
        {
            Last = {}; // si llega un lector más tarde, lo recibirá todo como nuevo
            return;
        }
        FElementSnapshot Now = CaptureElements(*Provider->GetSource());
        const FElementChanges Changes = CompareElements(Last, Now);
        const bool bFocus = (Changes.bFocus || bRepeatFocus) && ::GetFocus() == static_cast<HWND>(Hwnd);
        // Antes de avisar: los avisos pueden atender llamadas del lector, y una de ellas acabar otra vez aquí.
        const FElementSnapshot Old = std::exchange(Last, std::move(Now));
        const uint64 Focus = Last.Focus;
        bRepeatFocus = false;

        auto* const RootSimple = static_cast<IRawElementProviderSimple*>(Provider);
        if (Changes.bStructure)
        {
            UiaRaiseStructureChangedEvent(RootSimple, StructureChangeType_ChildrenInvalidated, nullptr, 0);
        }
        // Los valores antes que el foco: si el foco llega a algo que acaba de cambiar, se oye una vez y no dos.
        for (const FElementChange& Change : Changes.Items)
        {
            FElementInfo Info;
            IElementTreeSource* const Source = Provider->GetSource();
            if (Source == nullptr || !Source->GetElementInfo(Change.Id, Info))
            {
                continue;
            }
            auto* const Item = new FElementProvider(Provider, Change.Id);
            const auto Raise = [Item](bool bChanged, PROPERTYID Property, const auto& Fill)
            {
                if (bChanged)
                {
                    VARIANT Before; // el valor anterior no hace falta: VT_EMPTY es válido
                    VARIANT After;
                    VariantInit(&Before);
                    VariantInit(&After);
                    Fill(&After);
                    UiaRaiseAutomationPropertyChangedEvent(static_cast<IRawElementProviderSimple*>(Item), Property, Before, After);
                    VariantClear(&After);
                }
            };
            Raise(Change.bName, UIA_NamePropertyId, [&](VARIANT* Out) { SetBstr(Out, Info.Name); });
            Raise(Change.bEnabled, UIA_IsEnabledPropertyId, [&](VARIANT* Out) { SetBool(Out, Info.bEnabled); });
            Raise(Change.bChecked, UIA_ToggleToggleStatePropertyId, [&](VARIANT* Out) { SetInt(Out, Info.bChecked ? ToggleState_On : ToggleState_Off); });
            Raise(Change.bExpanded, UIA_ExpandCollapseExpandCollapseStatePropertyId,
                  [&](VARIANT* Out) { SetInt(Out, Info.bExpanded ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed); });
            // Con texto y número, los dos: cada lector escucha el suyo, y NVDA no repite un valor que ya ha dicho.
            Raise(Change.bValue && HasPattern(Info, UIA_ValuePatternId), UIA_ValueValuePropertyId, [&](VARIANT* Out) { SetBstr(Out, Info.Value); });
            Raise(Change.bNumber, UIA_RangeValueValuePropertyId, [&](VARIANT* Out) { SetDouble(Out, Info.Current); });
            Item->Release();
        }
        if (bFocus)
        {
            if (IRawElementProviderFragment* const Fragment = Provider->Make(Focus))
            {
                UiaRaiseAutomationEvent(static_cast<IRawElementProviderSimple*>(static_cast<FElementProvider*>(Fragment)),
                                        UIA_AutomationFocusChangedEventId);
                Fragment->Release();
            }
            else if (Old.Focus != 0)
            {
                // Se ha cerrado la interfaz: el lector vuelve a la ventana, no a un botón que ya no existe.
                UiaRaiseAutomationEvent(RootSimple, UIA_AutomationFocusChangedEventId);
            }
        }
    }

    bool FAccessibleElements::HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult)
    {
        if (Message == WM_GETOBJECT && static_cast<long>(LParam) == UiaRootObjectId && Hwnd != nullptr)
        {
            OutResult = UiaReturnRawElementProvider(static_cast<HWND>(Hwnd), WParam, LParam, static_cast<IRawElementProviderSimple*>(Provider));
            return true;
        }
        if (Message == WM_SETFOCUS)
        {
            bRepeatFocus = true;
        }
        else if (Message == WM_DESTROY)
        {
            Disconnect();
        }
        return false;
    }

    void FAccessibleElements::Disconnect()
    {
        if (Hwnd == nullptr)
        {
            return;
        }
        UiaReturnRawElementProvider(static_cast<HWND>(Hwnd), 0, 0, nullptr);
        UiaDisconnectProvider(static_cast<IRawElementProviderSimple*>(Provider));
        Provider->Detach(); // los elementos que guarde un lector dirán "no disponible"
        DetachCanvas(); // las ventanas hijas se destruyen justo después
        Hwnd = nullptr;
    }
}
