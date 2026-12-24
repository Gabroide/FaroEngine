// AccessibleSceneTests.cpp — etapa 06C: el proveedor UIA de la escena visto por un cliente UIA
// de verdad (IUIAutomation, lo mismo que usan NVDA, JAWS y Narrador). Una ventana oculta con
// FAccessibleScene y una fuente falsa de tres objetos; un hilo cliente pide los hijos de la
// ventana, sus nombres, tipo, posición en el conjunto y selección, y selecciona uno con el
// patrón SelectionItem. El hilo de la ventana atiende los mensajes mientras tanto (UIA llama
// al proveedor en ese hilo). También el paneo de igual potencia de las señales de audio.
#include <windows.h>

#include <ole2.h>
#include <UIAutomationClient.h>

#include <atomic>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

#include "AccessibleScene.h"
#include "AudioSpatial.h"
#include "TestFramework.h"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

using namespace Faro;
using namespace Faro::AccessibilityKit;

namespace
{
    class FFakeScene final : public ISceneItemSource
    {
    public:
        struct FItem
        {
            uint64 Id;
            FString Name;
            bool bSelected;
        };
        std::vector<FItem> Items = {{11, FString("Faro_1"), false}, {12, FString("Faro_2"), true}, {13, FString("Faro_3"), false}};

        int32 GetSceneItemCount() override { return static_cast<int32>(Items.size()); }
        uint64 GetSceneItemId(int32 Index) override { return Items[static_cast<size_t>(Index)].Id; }
        bool GetSceneItemInfo(uint64 Id, FSceneItemInfo& OutInfo) override
        {
            for (const FItem& Item : Items)
            {
                if (Item.Id == Id)
                {
                    OutInfo.Name = Item.Name;
                    OutInfo.TypeName = FString("actor");
                    OutInfo.HelpText = FString("3 metros delante.");
                    OutInfo.bSelected = Item.bSelected;
                    return true;
                }
            }
            return false;
        }
        void SelectSceneItem(uint64 Id, ESceneSelectOp Op) override
        {
            for (FItem& Item : Items)
            {
                if (Op == ESceneSelectOp::Replace)
                {
                    Item.bSelected = Item.Id == Id;
                }
                else if (Item.Id == Id)
                {
                    Item.bSelected = Op == ESceneSelectOp::Add;
                }
            }
        }
    };

    LRESULT CALLBACK SceneWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        auto* Scene = reinterpret_cast<FAccessibleScene*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
        intptr_t Result = 0;
        if (Scene != nullptr && Scene->HandleMessage(Message, WParam, LParam, Result))
        {
            return Result;
        }
        return DefWindowProcW(Window, Message, WParam, LParam);
    }

    std::wstring ReadBstr(IUIAutomationElement* Element, PROPERTYID Property)
    {
        VARIANT Value;
        VariantInit(&Value);
        std::wstring Text;
        if (SUCCEEDED(Element->GetCurrentPropertyValue(Property, &Value)) && Value.vt == VT_BSTR && Value.bstrVal != nullptr)
        {
            Text = Value.bstrVal;
        }
        VariantClear(&Value);
        return Text;
    }

    int ReadInt(IUIAutomationElement* Element, PROPERTYID Property)
    {
        VARIANT Value;
        VariantInit(&Value);
        int Number = -1;
        if (SUCCEEDED(Element->GetCurrentPropertyValue(Property, &Value)) && Value.vt == VT_I4)
        {
            Number = Value.lVal;
        }
        VariantClear(&Value);
        return Number;
    }

    // Lo que ve el cliente, recogido en su hilo y comprobado después en el principal.
    struct FClientResult
    {
        bool bConnected = false;
        std::vector<std::wstring> Names;
        std::wstring TypeName;
        std::wstring HelpText;
        int ControlType = -1;
        int PositionOfSecond = -1;
        int SizeOfSet = -1;
        int SelectedCount = -1;
        std::wstring SelectedName;
        bool bSelectCalled = false;
    };

    void RunClient(HWND Window, FClientResult& Out)
    {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        {
            return;
        }
        IUIAutomation* Automation = nullptr;
        if (SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation),
                                       reinterpret_cast<void**>(&Automation))))
        {
            IUIAutomationElement* Root = nullptr;
            IUIAutomationCondition* All = nullptr;
            IUIAutomationElementArray* Children = nullptr;
            if (SUCCEEDED(Automation->ElementFromHandle(Window, &Root)) && Root != nullptr &&
                SUCCEEDED(Automation->CreateTrueCondition(&All)) && SUCCEEDED(Root->FindAll(TreeScope_Children, All, &Children)) &&
                Children != nullptr)
            {
                Out.bConnected = true;
                int Count = 0;
                Children->get_Length(&Count);
                for (int Index = 0; Index < Count; ++Index)
                {
                    IUIAutomationElement* Child = nullptr;
                    if (SUCCEEDED(Children->GetElement(Index, &Child)) && Child != nullptr)
                    {
                        Out.Names.push_back(ReadBstr(Child, UIA_NamePropertyId));
                        if (Index == 1)
                        {
                            Out.TypeName = ReadBstr(Child, UIA_LocalizedControlTypePropertyId);
                            Out.HelpText = ReadBstr(Child, UIA_HelpTextPropertyId);
                            Out.ControlType = ReadInt(Child, UIA_ControlTypePropertyId);
                            Out.PositionOfSecond = ReadInt(Child, UIA_PositionInSetPropertyId);
                            Out.SizeOfSet = ReadInt(Child, UIA_SizeOfSetPropertyId);
                        }
                        if (Index == 2)
                        {
                            // Seleccionar el tercero como lo haría un lector.
                            IUIAutomationSelectionItemPattern* Item = nullptr;
                            if (SUCCEEDED(Child->GetCurrentPatternAs(UIA_SelectionItemPatternId, __uuidof(IUIAutomationSelectionItemPattern),
                                                                     reinterpret_cast<void**>(&Item))) &&
                                Item != nullptr)
                            {
                                Out.bSelectCalled = SUCCEEDED(Item->Select());
                                Item->Release();
                            }
                        }
                        Child->Release();
                    }
                }
                // La selección vista desde el contenedor (patrón Selection).
                IUIAutomationSelectionPattern* Selection = nullptr;
                if (SUCCEEDED(Root->GetCurrentPatternAs(UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern),
                                                        reinterpret_cast<void**>(&Selection))) &&
                    Selection != nullptr)
                {
                    IUIAutomationElementArray* Selected = nullptr;
                    if (SUCCEEDED(Selection->GetCurrentSelection(&Selected)) && Selected != nullptr)
                    {
                        Selected->get_Length(&Out.SelectedCount);
                        IUIAutomationElement* First = nullptr;
                        if (Out.SelectedCount > 0 && SUCCEEDED(Selected->GetElement(0, &First)) && First != nullptr)
                        {
                            Out.SelectedName = ReadBstr(First, UIA_NamePropertyId);
                            First->Release();
                        }
                        Selected->Release();
                    }
                    Selection->Release();
                }
            }
            if (Children != nullptr)
            {
                Children->Release();
            }
            if (All != nullptr)
            {
                All->Release();
            }
            if (Root != nullptr)
            {
                Root->Release();
            }
            Automation->Release();
        }
        CoUninitialize();
    }
}

FARO_TEST(AccessibleScene, ClienteUiaListaYSeleccionaActores)
{
    WNDCLASSEXW Class = {};
    Class.cbSize = sizeof(Class);
    Class.lpfnWndProc = SceneWindowProc;
    Class.hInstance = GetModuleHandleW(nullptr);
    Class.lpszClassName = L"FaroTestsAccessibleScene";
    RegisterClassExW(&Class);
    // Sin marco (como la superficie del viewport): una ventana con título tendría además como
    // hijos UIA la barra de título y el menú del sistema, que aportaría el proveedor anfitrión.
    HWND Window = CreateWindowExW(0, Class.lpszClassName, L"Escena de prueba", WS_POPUP, 0, 0, 200, 200, nullptr, nullptr,
                                  Class.hInstance, nullptr);
    FARO_EXPECT(Window != nullptr);
    if (Window == nullptr)
    {
        return;
    }
    FFakeScene Source;
    {
        FAccessibleScene Scene(Window, Source);
        Scene.SetName(FString("Vista de la escena"));
        SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&Scene));

        FClientResult Result;
        std::atomic<bool> bDone = false;
        std::thread Client([&] {
            RunClient(Window, Result);
            bDone = true;
        });
        // El proveedor responde en este hilo: se atienden mensajes hasta que el cliente acabe.
        const ULONGLONG Deadline = GetTickCount64() + 15000;
        while (!bDone && GetTickCount64() < Deadline)
        {
            MSG Message;
            while (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
            MsgWaitForMultipleObjectsEx(0, nullptr, 10, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        if (!bDone)
        {
            // No debería pasar; si pasa, el hilo cliente sigue colgado y no se puede esperar.
            Client.detach();
            FARO_EXPECT(bDone.load());
            SetWindowLongPtrW(Window, GWLP_USERDATA, 0);
            return;
        }
        Client.join();
        SetWindowLongPtrW(Window, GWLP_USERDATA, 0);

        FARO_EXPECT(Result.bConnected);
        FARO_EXPECT(Result.Names == std::vector<std::wstring>({L"Faro_1", L"Faro_2", L"Faro_3"}));
        FARO_EXPECT(Result.TypeName == L"actor");
        FARO_EXPECT(Result.HelpText == L"3 metros delante.");
        FARO_EXPECT(Result.ControlType == UIA_ListItemControlTypeId);
        FARO_EXPECT(Result.PositionOfSecond == 2 && Result.SizeOfSet == 3);
        FARO_EXPECT(Result.bSelectCalled);
        // Tras Select() sobre el tercero, solo él está seleccionado.
        FARO_EXPECT(Result.SelectedCount == 1 && Result.SelectedName == L"Faro_3");
        FARO_EXPECT(Source.Items[2].bSelected && !Source.Items[1].bSelected);
    }
    DestroyWindow(Window);
    UnregisterClassW(Class.lpszClassName, Class.hInstance);
}

FARO_TEST(AccessibleScene, PaneoDeIgualPotencia)
{
    float Left = 0.0f;
    float Right = 0.0f;
    Audio::ComputePanGains(-1.0f, Left, Right);
    FARO_EXPECT_NEAR(Left, 1.0f, 1.e-4f);
    FARO_EXPECT_NEAR(Right, 0.0f, 1.e-4f);
    Audio::ComputePanGains(0.0f, Left, Right);
    FARO_EXPECT_NEAR(Left * Left + Right * Right, 1.0f, 1.e-4f); // misma potencia en el centro
    FARO_EXPECT_NEAR(Left, Right, 1.e-4f);
    Audio::ComputePanGains(5.0f, Left, Right); // fuera de rango: se limita
    FARO_EXPECT_NEAR(Right, 1.0f, 1.e-4f);
}
