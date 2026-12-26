// WidgetAccessibilityTests.cpp — los widgets vistos por un lector de pantalla (12B): el árbol que se ofrece, las
// acciones que pide y los avisos de cambio. La última prueba usa un cliente UIA de verdad sobre una ventana oculta.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "AccessibleElements.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"
#include "WidgetAccessibility.h"

// Después de los widgets: las cabeceras de UIA definen GetStateText como macro y les cambiarían el nombre.
#include <windows.h>

#include <ole2.h>
#include <UIAutomationClient.h>
#include <wrl/client.h>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

using namespace Faro;
using namespace Faro::AccessibilityKit;
using Microsoft::WRL::ComPtr;

namespace
{
    class FFixedMeasurer final : public Renderer::IUITextMeasurer
    {
    public:
        FVector2 MeasureText(std::string_view Text, const Renderer::FUITextStyle& Style, float MaxWidth) override
        {
            return Text.empty() ? FVector2() : FVector2(std::min(static_cast<float>(Text.size()) * Style.Size * 0.5f, MaxWidth), Style.Size);
        }
    };

    FText Plain(const char* Text) { return FText::AsCultureInvariant(Text); }

    // Menú con un widget de cada tipo que importa. La vista está en el punto (1000, 500) de la pantalla.
    struct FMenu
    {
        UCanvasPanel* Root = NewObject<UCanvasPanel>();
        UVerticalBox* Box = Root->Add<UVerticalBox>();
        UScrollBox* Scroll = Box->Add<UScrollBox>();
        UHorizontalBox* Row = Scroll->Add<UHorizontalBox>(); // sin nombre: solo coloca
        UTextBlock* Title = Row->Add<UTextBlock>();
        UImage* Ornament = Row->Add<UImage>();
        UButton* Play = Scroll->Add<UButton>();
        UCheckBox* Sound = Scroll->Add<UCheckBox>();
        USlider* Size = Scroll->Add<USlider>();
        UComboBox* Color = Scroll->Add<UComboBox>();
        UProgressBar* Progress = Scroll->Add<UProgressBar>();
        UButton* Quit = Scroll->Add<UButton>();
        FWidgetNavigator Navigator;
        FWidgetElementSource Source{Navigator};
        FFixedMeasurer Measurer;
        FWidgetTheme Theme;

        explicit FMenu(float Height = 900.0f)
        {
            Root->AddToRoot();
            Box->AccessibleName = Plain("Pausa");
            Box->Slot.Size = FVector2(400.0f, 0.0f);
            Scroll->AccessibleName = Plain("Opciones");
            Scroll->Slot.Fill = 1.0f;
            Title->Text = Plain("Título");
            Ornament->bDecorative = true;
            Play->Label = Plain("Jugar");
            Play->AccessibleDescription = Plain("Sigue la partida.");
            Sound->Label = Plain("Sonido");
            Size->Label = Plain("Grosor");
            Size->MinValue = 3.0f;
            Size->MaxValue = 8.0f;
            Size->StepSize = 1.0f;
            Size->FormatValue = [](float Value) { return FString::Printf("{} píxeles", std::lround(Value)); };
            Size->SetValue(4.0f);
            Color->Label = Plain("Color");
            Color->Options = {Plain("Rojo"), Plain("Verde"), Plain("Azul")};
            Color->SetSelectedIndex(0);
            Progress->Label = Plain("Balizas");
            Progress->Percent = 0.5f;
            Quit->Label = Plain("Salir");
            Source.SetViewOrigin(FVector2(1000.0f, 500.0f));
            Navigator.SetRoot(Root);
            Layout(Height);
        }
        ~FMenu()
        {
            Navigator.SetRoot(nullptr);
            Root->RemoveFromRoot();
            CollectGarbage();
        }
        void Layout(float Height = 900.0f) { Navigator.Layout({Theme, Measurer, FVector2(400.0f, Height), 1.0f, 1.0f}); }

        // El primer elemento con ese nombre, o 0.
        uint64 Find(const char* Name)
        {
            for (const FElementSnapshot::FItem& Item : CaptureElements(Source).Items)
            {
                if (Item.Info.Name == FString(Name))
                {
                    return Item.Id;
                }
            }
            return 0;
        }
        FElementInfo Info(uint64 Id)
        {
            FElementInfo Result;
            FARO_EXPECT(Source.GetElementInfo(Id, Result));
            return Result;
        }
    };
}

FARO_TEST(WidgetAccessibility, ArbolSinPanelesMudosNiAdornos)
{
    FMenu Menu;
    std::vector<FString> Names;
    for (const FElementSnapshot::FItem& Item : CaptureElements(Menu.Source).Items)
    {
        Names.push_back(Item.Info.Name);
    }
    FARO_EXPECT(Names == std::vector<FString>({"Pausa", "Opciones", "Título", "Jugar", "Sonido", "Grosor", "Color", "Balizas", "Salir"}));
    // El título cuelga de la zona desplazable, no de la fila sin nombre que lo coloca.
    FARO_EXPECT(Menu.Source.GetElementParent(Menu.Find("Título")) == Menu.Find("Opciones"));
    FARO_EXPECT(Menu.Source.GetElementParent(Menu.Find("Pausa")) == 0);
    FARO_EXPECT(Menu.Source.GetFocusedElement() == Menu.Find("Jugar"));

    // Lo oculto desaparece; al cerrar la pantalla, todo, y lo que guardara el lector deja de existir.
    Menu.Sound->Visibility = EWidgetVisibility::Collapsed;
    FARO_EXPECT(Menu.Find("Sonido") == 0);
    const uint64 Play = Menu.Find("Jugar");
    Menu.Navigator.SetRoot(nullptr);
    FElementInfo Info;
    FARO_EXPECT(!Menu.Source.GetElementInfo(Play, Info));
    FARO_EXPECT(Menu.Source.GetElementChildren(0).empty() && Menu.Source.GetFocusedElement() == 0);
    FARO_EXPECT(!Menu.Source.InvokeElement(Play));
    // Y al volver a abrirla son los mismos.
    Menu.Navigator.SetRoot(Menu.Root);
    FARO_EXPECT(Menu.Find("Jugar") == Play);
}

FARO_TEST(WidgetAccessibility, DatosDeCadaControl)
{
    FMenu Menu;
    const FElementInfo Play = Menu.Info(Menu.Find("Jugar"));
    FARO_EXPECT(Play.Role == EElementRole::Button && Play.Description == FString("Sigue la partida.") && Play.bFocusable && Play.bOnScreen);
    FARO_EXPECT_NEAR(static_cast<float>(Play.Left), 1000.0f + Menu.Play->GetGeometry().X, 0.01f);
    FARO_EXPECT_NEAR(static_cast<float>(Play.Top), 500.0f + Menu.Play->GetGeometry().Y, 0.01f);

    const FElementInfo Size = Menu.Info(Menu.Find("Grosor"));
    FARO_EXPECT(Size.Value == FString("4 píxeles") && Size.bHasRange && Size.Minimum == 3.0 && Size.Maximum == 8.0 && Size.Current == 4.0);
    const FElementInfo Color = Menu.Info(Menu.Find("Color"));
    FARO_EXPECT(Color.Role == EElementRole::ComboBox && Color.Value == FString("Rojo") && !Color.bExpanded);

    // Con texto propio, la barra no da el número: el lector diría «50 %» en vez de «1 de 2».
    FARO_EXPECT(Menu.Info(Menu.Find("Balizas")).bHasRange && Menu.Info(Menu.Find("Balizas")).bReadOnly);
    Menu.Progress->ValueText = Plain("1 de 2");
    FARO_EXPECT(!Menu.Info(Menu.Find("Balizas")).bHasRange && Menu.Info(Menu.Find("Balizas")).Value == FString("1 de 2"));

    Menu.Quit->bEnabled = false;
    FARO_EXPECT(!Menu.Info(Menu.Find("Salir")).bEnabled && !Menu.Info(Menu.Find("Salir")).bFocusable);
}

FARO_TEST(WidgetAccessibility, AccionesDelLector)
{
    FMenu Menu;
    int32 Clicks = 0;
    std::vector<FString> Values;
    Menu.Play->OnClicked.Add([&Clicks] { ++Clicks; });
    Menu.Navigator.OnFocusedValueChanged.Add([&Values](const FString& Value) { Values.push_back(Value); });

    FARO_EXPECT(Menu.Source.InvokeElement(Menu.Find("Jugar")) && Clicks == 1);
    FARO_EXPECT(Menu.Source.InvokeElement(Menu.Find("Sonido")) && Menu.Sound->IsChecked());
    FARO_EXPECT(Menu.Navigator.GetFocus() == Menu.Sound && Values.size() == 1); // como un clic: el foco va detrás
    FARO_EXPECT(!Menu.Source.InvokeElement(Menu.Find("Título")));

    FARO_EXPECT(Menu.Source.SetElementNumber(Menu.Find("Grosor"), 6.0) && Menu.Size->GetValue() == 6.0f);
    FARO_EXPECT(Menu.Source.SetElementText(Menu.Find("Grosor"), "7 píxeles") && Menu.Size->GetValue() == 7.0f);
    FARO_EXPECT(!Menu.Source.SetElementText(Menu.Find("Grosor"), "mucho") && !Menu.Source.SetElementText(Menu.Find("Grosor"), "99"));

    Menu.Quit->bEnabled = false;
    FARO_EXPECT(!Menu.Source.InvokeElement(Menu.Find("Salir")) && !Menu.Source.FocusElement(Menu.Find("Salir")));
    FARO_EXPECT(Menu.Source.FocusElement(Menu.Find("Jugar")) && Menu.Navigator.GetFocus() == Menu.Play);

    // Un botón que cierra su propia pantalla.
    Menu.Play->OnClicked.Add([&Menu] { Menu.Navigator.SetRoot(nullptr); });
    FARO_EXPECT(Menu.Source.InvokeElement(Menu.Find("Jugar")) && Clicks == 2);
}

FARO_TEST(WidgetAccessibility, OpcionesDeLaListaDesplegable)
{
    FMenu Menu;
    const uint64 Color = Menu.Find("Color");
    FARO_EXPECT(Menu.Source.GetElementChildren(Color).empty());
    FARO_EXPECT(Menu.Source.SetElementExpanded(Color, true) && Menu.Color->IsOpen());
    Menu.Layout();
    FARO_EXPECT(Menu.Source.GetElementChildren(Color).size() == 3);
    FARO_EXPECT(Menu.Info(Color).bExpanded);

    // La resaltada tiene el foco; la elegida está seleccionada.
    Menu.Navigator.DoAction(EWidgetAction::Down);
    const uint64 Green = Menu.Find("Verde");
    const FElementInfo Info = Menu.Info(Green);
    FARO_EXPECT(Menu.Source.GetFocusedElement() == Green && Menu.Source.GetElementParent(Green) == Color);
    FARO_EXPECT(Info.Role == EElementRole::ListItem && Info.Position == 2 && Info.SetSize == 3 && !Info.bSelected && Info.bOnScreen);
    FARO_EXPECT(Menu.Info(Menu.Find("Rojo")).bSelected && Menu.Info(Color).Value == FString("Rojo"));
    // Bajo el ratón está la opción, no lo que tapa.
    FARO_EXPECT(Menu.Source.FindElementAt(Info.Left + 5.0, Info.Top + 5.0) == Green);

    const uint64 Blue = Menu.Find("Azul");
    FARO_EXPECT(Menu.Source.SelectElement(Blue));
    FARO_EXPECT(!Menu.Color->IsOpen() && Menu.Color->GetSelectedIndex() == 2 && Menu.Source.GetFocusedElement() == Color);
    FARO_EXPECT(!Menu.Source.SelectElement(Blue)); // cerrada, ya no existe
    FARO_EXPECT(Menu.Source.SetElementText(Color, "Rojo") && Menu.Color->GetSelectedIndex() == 0);
}

FARO_TEST(WidgetAccessibility, ZonaDesplazable)
{
    FMenu Menu(200.0f);
    const uint64 Scroll = Menu.Find("Opciones");
    const uint64 Quit = Menu.Find("Salir");
    FARO_EXPECT(Menu.Info(Scroll).bScrollable && Menu.Info(Scroll).ViewPercent < 100.0);
    FARO_EXPECT(!Menu.Info(Quit).bOnScreen);
    FARO_EXPECT(Menu.Source.ScrollElementTo(Scroll, 100.0));
    Menu.Layout(200.0f);
    FARO_EXPECT_NEAR(static_cast<float>(Menu.Info(Scroll).ScrollPercent), 100.0f, 0.01f);
    FARO_EXPECT(Menu.Info(Quit).bOnScreen && !Menu.Info(Menu.Find("Jugar")).bOnScreen);
    FARO_EXPECT(Menu.Source.ScrollElementIntoView(Menu.Find("Jugar")));
    Menu.Layout(200.0f);
    FARO_EXPECT(Menu.Info(Menu.Find("Jugar")).bOnScreen);
    // Lo recortado no está bajo el ratón.
    const FElementInfo Hidden = Menu.Info(Quit);
    FARO_EXPECT(Menu.Source.FindElementAt(Hidden.Left + 5.0, Hidden.Top + 5.0) != Quit);
}

FARO_TEST(WidgetAccessibility, SoloSeAvisaDeLoQueCambia)
{
    FMenu Menu;
    const FElementSnapshot First = CaptureElements(Menu.Source);
    const FElementChanges Opened = CompareElements({}, First);
    FARO_EXPECT(Opened.bStructure && Opened.bFocus && Opened.Items.empty()); // lo nuevo no «cambia»
    const FElementChanges None = CompareElements(First, CaptureElements(Menu.Source));
    FARO_EXPECT(!None.bStructure && !None.bFocus && None.Items.empty());

    Menu.Size->SetValue(5.0f);
    Menu.Sound->SetChecked(true);
    const FElementSnapshot Second = CaptureElements(Menu.Source);
    const FElementChanges Changed = CompareElements(First, Second);
    FARO_EXPECT(!Changed.bStructure && !Changed.bFocus && Changed.Items.size() == 2);
    if (Changed.Items.size() == 2)
    {
        FARO_EXPECT(Changed.Items[0].Id == Menu.Find("Sonido") && Changed.Items[0].bChecked && !Changed.Items[0].bNumber);
        FARO_EXPECT(Changed.Items[1].Id == Menu.Find("Grosor") && Changed.Items[1].bValue && Changed.Items[1].bNumber);
    }
    Menu.Navigator.DoAction(EWidgetAction::Next);
    Menu.Quit->Visibility = EWidgetVisibility::Hidden;
    const FElementChanges Moved = CompareElements(Second, CaptureElements(Menu.Source));
    FARO_EXPECT(Moved.bFocus && Moved.bStructure && Moved.Items.empty());
}

// --- Con un cliente UIA de verdad ---------------------------------------------------------------

namespace
{
    LRESULT CALLBACK ElementsWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        auto* const Elements = reinterpret_cast<FAccessibleElements*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
        intptr_t Result = 0;
        if (Elements != nullptr && Elements->HandleMessage(Message, WParam, LParam, Result))
        {
            return Result;
        }
        return DefWindowProcW(Window, Message, WParam, LParam);
    }

    struct FClientResult
    {
        std::wstring Tree; // "tipo:nombre" de cada elemento, en orden
        std::wstring SliderText;
        double SliderNumber = 0.0;
        bool bToggled = false;
        bool bInvoked = false;
        bool bSelected = false;
        bool bDisabledRefused = false;
        std::wstring UnderPoint; // lo que hay bajo el centro de «Jugar»
    };

    template <typename T>
    ComPtr<T> GetPattern(IUIAutomationElement* Element, PATTERNID Id)
    {
        ComPtr<T> Result;
        if (Element != nullptr)
        {
            Element->GetCurrentPatternAs(Id, IID_PPV_ARGS(&Result));
        }
        return Result;
    }

    void RunClient(HWND Window, FClientResult& Out)
    {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        {
            return;
        }
        {
            ComPtr<IUIAutomation> Automation;
            ComPtr<IUIAutomationElement> Root;
            ComPtr<IUIAutomationCondition> All;
            if (SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Automation))) &&
                SUCCEEDED(Automation->ElementFromHandle(Window, &Root)) && Root != nullptr && SUCCEEDED(Automation->CreateTrueCondition(&All)))
            {
                const auto Find = [&](const wchar_t* Name)
                {
                    ComPtr<IUIAutomationElement> Found;
                    ComPtr<IUIAutomationCondition> Condition;
                    VARIANT Value;
                    Value.vt = VT_BSTR;
                    Value.bstrVal = SysAllocString(Name);
                    Automation->CreatePropertyCondition(UIA_NamePropertyId, Value, &Condition);
                    VariantClear(&Value);
                    Root->FindFirst(TreeScope_Descendants, Condition.Get(), &Found);
                    return Found;
                };
                ComPtr<IUIAutomationElement> Under;
                RECT Rect = {};
                if (const ComPtr<IUIAutomationElement> Play = Find(L"Jugar"); Play != nullptr && SUCCEEDED(Play->get_CurrentBoundingRectangle(&Rect)))
                {
                    BSTR Name = nullptr;
                    if (SUCCEEDED(Automation->ElementFromPoint({(Rect.left + Rect.right) / 2, (Rect.top + Rect.bottom) / 2}, &Under)) && Under != nullptr)
                    {
                        Under->get_CurrentName(&Name);
                    }
                    Out.UnderPoint = Name != nullptr ? Name : L"";
                    SysFreeString(Name);
                }
                ComPtr<IUIAutomationElementArray> Elements;
                int Count = 0;
                if (SUCCEEDED(Root->FindAll(TreeScope_Descendants, All.Get(), &Elements)) && Elements != nullptr)
                {
                    Elements->get_Length(&Count);
                }
                for (int Index = 0; Index < Count; ++Index)
                {
                    ComPtr<IUIAutomationElement> Element;
                    Elements->GetElement(Index, &Element);
                    BSTR Name = nullptr;
                    CONTROLTYPEID Type = 0;
                    Element->get_CurrentName(&Name);
                    Element->get_CurrentControlType(&Type);
                    Out.Tree += std::to_wstring(Type - UIA_ButtonControlTypeId) + L":" + (Name != nullptr ? Name : L"") + L" ";
                    SysFreeString(Name);
                }
                const ComPtr<IUIAutomationElement> Slider = Find(L"Grosor");
                if (const auto Range = GetPattern<IUIAutomationRangeValuePattern>(Slider.Get(), UIA_RangeValuePatternId))
                {
                    Range->SetValue(6.0);
                    Range->get_CurrentValue(&Out.SliderNumber);
                }
                if (const auto Value = GetPattern<IUIAutomationValuePattern>(Slider.Get(), UIA_ValuePatternId))
                {
                    BSTR Text = nullptr;
                    Value->get_CurrentValue(&Text);
                    Out.SliderText = Text != nullptr ? Text : L"";
                    SysFreeString(Text);
                }
                if (const auto Toggle = GetPattern<IUIAutomationTogglePattern>(Find(L"Sonido").Get(), UIA_TogglePatternId))
                {
                    ToggleState State = ToggleState_Off;
                    Toggle->Toggle();
                    Toggle->get_CurrentToggleState(&State);
                    Out.bToggled = State == ToggleState_On;
                }
                if (const auto Expand = GetPattern<IUIAutomationExpandCollapsePattern>(Find(L"Color").Get(), UIA_ExpandCollapsePatternId))
                {
                    Expand->Expand();
                    const auto Item = GetPattern<IUIAutomationSelectionItemPattern>(Find(L"Azul").Get(), UIA_SelectionItemPatternId);
                    Out.bSelected = Item != nullptr && SUCCEEDED(Item->Select());
                }
                if (const auto Invoke = GetPattern<IUIAutomationInvokePattern>(Find(L"Salir").Get(), UIA_InvokePatternId))
                {
                    Out.bDisabledRefused = FAILED(Invoke->Invoke());
                }
                if (const auto Invoke = GetPattern<IUIAutomationInvokePattern>(Find(L"Jugar").Get(), UIA_InvokePatternId))
                {
                    Out.bInvoked = SUCCEEDED(Invoke->Invoke());
                }
            }
        }
        CoUninitialize();
    }
}

FARO_TEST(WidgetAccessibility, ClienteUiaRecorreYManejaElMenu)
{
    FMenu Menu;
    int32 Clicks = 0;
    Menu.Quit->bEnabled = false;
    Menu.Play->OnClicked.Add([&Clicks] { ++Clicks; });

    WNDCLASSEXW Class = {};
    Class.cbSize = sizeof(Class);
    Class.lpfnWndProc = ElementsWindowProc;
    Class.hInstance = GetModuleHandleW(nullptr);
    Class.lpszClassName = L"FaroTestsAccessibleElements";
    RegisterClassExW(&Class);
    const HWND Window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, Class.lpszClassName, L"Menú de prueba", WS_POPUP, 0, 0, 400, 900,
                                        nullptr, nullptr, Class.hInstance, nullptr);
    FARO_EXPECT(Window != nullptr);
    if (Window == nullptr)
    {
        return;
    }
    {
        // Como en el Runtime: la interfaz se dibuja en una ventana hija. Se enseña un instante, sin tomar el foco, porque
        // las ventanas ocultas no están bajo ningún punto.
        const HWND Canvas = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 400, 900, Window, nullptr, Class.hInstance, nullptr);
        Menu.Source.SetViewOrigin(FVector2());
        FAccessibleElements Elements(Window, Menu.Source);
        Elements.AttachCanvas(Canvas, "Lienzo");
        ShowWindow(Window, SW_SHOWNOACTIVATE);
        SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&Elements));
        // En el montón: si el cliente se colgara, seguiría usándolo.
        const auto Result = std::make_shared<FClientResult>();
        const auto bDone = std::make_shared<std::atomic<bool>>(false);
        std::thread Client(
            [Window, Result, bDone]
            {
                RunClient(Window, *Result);
                *bDone = true;
            });
        const ULONGLONG Deadline = GetTickCount64() + 15000;
        while (!*bDone && GetTickCount64() < Deadline)
        {
            MSG Message;
            while (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
            Elements.Sync(); // los avisos, con el cliente preguntando a la vez
            MsgWaitForMultipleObjectsEx(0, nullptr, 10, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        FARO_EXPECT(bDone->load());
        bDone->load() ? Client.join() : Client.detach();
        SetWindowLongPtrW(Window, GWLP_USERDATA, 0);

        // 26 grupo, 33 panel, 20 texto, 0 botón, 2 casilla, 15 deslizador, 3 lista, 12 barra (menos el id del botón).
        // La ventana hija también sale, antes o después según el anfitrión.
        FARO_EXPECT(Result->Tree.find(L"26:Pausa 33:Opciones 20:Título 0:Jugar 2:Sonido 15:Grosor 3:Color 12:Balizas 0:Salir ") != std::wstring::npos);
        FARO_EXPECT(Result->Tree.find(L":Lienzo ") != std::wstring::npos);
        FARO_EXPECT(Result->UnderPoint == L"Jugar"); // y no el lienzo, que es la ventana que hay ahí
        FARO_EXPECT(Result->SliderNumber == 6.0 && Result->SliderText == L"6 píxeles" && Menu.Size->GetValue() == 6.0f);
        FARO_EXPECT(Result->bToggled && Menu.Sound->IsChecked());
        FARO_EXPECT(Result->bSelected && Menu.Color->GetSelectedIndex() == 2);
        FARO_EXPECT(Result->bDisabledRefused);
        FARO_EXPECT(Result->bInvoked && Clicks == 1);
    }
    DestroyWindow(Window);
    UnregisterClassW(Class.lpszClassName, Class.hInstance);
}

// 12C: al probar en el editor la vista está reducida y puede salirse del lienzo.
FARO_TEST(WidgetAccessibility, ScaledView)
{
    FMenu Menu;
    const uint64 Play = Menu.Find("Jugar");
    FElementInfo Full;
    FElementInfo Half;
    FARO_EXPECT(Menu.Source.GetElementInfo(Play, Full));
    Menu.Source.SetView(FVector2(1000.0f, 500.0f), 0.5f, {1000.0f, 500.0f, 640.0f, 360.0f});
    FARO_EXPECT(Menu.Source.GetElementInfo(Play, Half));
    FARO_EXPECT(std::abs((Half.Left - 1000.0) - (Full.Left - 1000.0) * 0.5) < 0.01);
    FARO_EXPECT(std::abs(Half.Width - Full.Width * 0.5) < 0.01);
    FARO_EXPECT(Half.bOnScreen && Menu.Source.FindElementAt(Half.Left + Half.Width * 0.5, Half.Top + Half.Height * 0.5) == Play);
    Menu.Source.SetView(FVector2(1000.0f, 500.0f), 0.5f, {3000.0f, 500.0f, 10.0f, 10.0f});
    FARO_EXPECT(Menu.Source.GetElementInfo(Play, Half) && !Half.bOnScreen);
}
