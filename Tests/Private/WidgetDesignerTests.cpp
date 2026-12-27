// WidgetDesignerTests.cpp — el diseñador de interfaces sin ventanas (12C): el asset, las órdenes, el ratón y deshacer.
#include <algorithm>

#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "Widgets/WidgetDesigner.h"

using namespace Faro;
using namespace Faro::Editor;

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

    // Vista del doble de margen justo: una unidad es un píxel y la pantalla empieza en (16, 16).
    struct FDesk
    {
        FFixedMeasurer Measurer;
        FWidgetDesigner Designer;
        FDesk()
        {
            Designer.SetMeasurer(&Measurer);
            Designer.SetViewSize({1280.0f + 32.0f, 720.0f + 32.0f});
            Designer.New();
        }
        ~FDesk()
        {
            Designer.Close();
            CollectGarbage();
        }
        void Drag(FVector2 From, FVector2 To)
        {
            Designer.MouseDown(Designer.ToScreen(From));
            Designer.MouseMove(Designer.ToScreen(To));
            Designer.MouseUp(Designer.ToScreen(To));
        }
        void DropNew(const UClass& Class, FVector2 To)
        {
            Designer.BeginCreate(Class);
            Designer.MouseMove(Designer.ToScreen(To));
            Designer.MouseUp(Designer.ToScreen(To));
        }
        UWidget* Find(const char* Name) { return FindWidgetByName(*Designer.GetRoot(), Name); }
        FWidgetRect Rect(const char* Name) { return Designer.GetDesignRect(*Find(Name)); }
        // «Canvas(CajaVertical(Texto,Boton))»
        static FString Shape(const UWidget& Widget)
        {
            FString Result = Widget.GetName().ToString();
            for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
            {
                Result += FString(Index == 0 ? "(" : ",") + Shape(*Widget.GetChildAt(Index));
            }
            return Widget.GetChildCount() > 0 ? Result + FString(")") : Result;
        }
        FString Shape() { return Shape(*Designer.GetRoot()); }
    };
}

FARO_TEST(WidgetDesigner, AssetKeepsEverything)
{
    FDesk Desk;
    FARO_EXPECT(Desk.Designer.Add(UComboBox::StaticClass()));
    auto* const Combo = Cast<UComboBox>(Desk.Designer.GetSelected());
    Combo->Slot.Anchor = FVector2(0.5f, 1.0f);
    Combo->Slot.HorizontalAlign = EWidgetAlign::Center;
    Combo->Options.push_back(FText::AsCultureInvariant("Ñandú"));
    Combo->SetSelectedIndex(2);
    Desk.Designer.Bind("OnSelectionChanged", "Elegir");
    Desk.Designer.SetGraph(FGuid::NewGuid());
    const std::vector<uint8> Bytes = WriteWidgetPayload(Desk.Designer.GetData());

    FWidgetAssetData Data;
    FString Error;
    FARO_EXPECT(ReadWidgetPayload(Bytes, Data, Error));
    FDesk Other;
    FARO_EXPECT(Other.Designer.Open(Data, Error));
    FARO_EXPECT(!Other.Designer.IsModified());
    FARO_EXPECT(WriteWidgetPayload(Other.Designer.GetData()) == Bytes);
    const auto* const Copy = Cast<UComboBox>(Other.Find("Lista"));
    FARO_EXPECT(Copy != nullptr && Copy->GetSelectedIndex() == 2 && Copy->Options.size() == 3 && Copy->Slot.Anchor.Y == 1.0f);
    FARO_EXPECT(Copy != nullptr && Copy->Slot.HorizontalAlign == EWidgetAlign::Center);
    FARO_EXPECT(Other.Designer.GetGraph() == Desk.Designer.GetGraph());
    FARO_EXPECT(Other.Designer.GetBinding("Lista", "OnSelectionChanged") == FName("Elegir"));
}

FARO_TEST(WidgetDesigner, DamagedAssetIsRejected)
{
    const auto Opens = [](const char* Text)
    {
        FWidgetAssetData Data;
        FString Error;
        const std::string_view View(Text);
        const bool bRead = ReadWidgetPayload({reinterpret_cast<const uint8*>(View.data()), View.size()}, Data, Error);
        FDesk Desk;
        const bool bOpen = bRead && Desk.Designer.Open(Data, Error);
        FARO_EXPECT(bOpen || (!Error.IsEmpty() && Desk.Shape() == FString("Canvas"))); // si falla, sigue lo de antes
        return bOpen;
    };
    FARO_EXPECT(Opens(R"({"Version":1,"Tree":{"Class":"UCanvasPanel","Name":"A"}})"));
    FARO_EXPECT(!Opens("esto no es JSON"));
    FARO_EXPECT(!Opens(R"({"Version":99,"Tree":{"Class":"UCanvasPanel","Name":"A"}})"));
    FARO_EXPECT(!Opens(R"({"Version":1,"Tree":{"Class":"AActor","Name":"A"}})"));
    FARO_EXPECT(!Opens(R"({"Version":1,"Tree":{"Class":"UButton","Name":"A"}})"));
    FARO_EXPECT(!Opens(R"({"Version":1,"Tree":{"Class":"UCanvasPanel","Name":"A","Children":[{"Class":"UButton","Name":"a"}]}})"));
    FARO_EXPECT(!Opens(R"({"Version":1,"Graph":"nada","Tree":{"Class":"UCanvasPanel","Name":"A"}})"));
}

// El criterio de la etapa: el mismo menú, solo con órdenes de teclado y solo con el ratón.
FARO_TEST(WidgetDesigner, SameMenuWithKeyboardAndWithMouse)
{
    FDesk Keys;
    FWidgetDesigner& K = Keys.Designer;
    FARO_EXPECT(K.Add(UVerticalBox::StaticClass()));
    FARO_EXPECT(K.AnchorTo(0));
    while (Keys.Rect("CajaVertical").X < 400.0f)
    {
        FARO_EXPECT(K.Nudge({FWidgetDesigner::NudgeStep, 0.0f}, true));
    }
    while (Keys.Rect("CajaVertical").Y < 200.0f)
    {
        FARO_EXPECT(K.Nudge({0.0f, FWidgetDesigner::NudgeStep}, true));
    }
    while (Keys.Rect("CajaVertical").Width < 300.0f)
    {
        FARO_EXPECT(K.Resize({FWidgetDesigner::NudgeStep, 0.0f}, true));
    }
    while (Keys.Rect("CajaVertical").Width > 300.0f)
    {
        FARO_EXPECT(K.Resize({-FWidgetDesigner::FineStep, 0.0f}, true));
    }
    FARO_EXPECT(K.Add(UButton::StaticClass()));
    FARO_EXPECT(K.Add(UTextBlock::StaticClass())); // detrás del botón
    FARO_EXPECT(K.Reorder(-1));                    // el título, arriba

    FDesk Mouse;
    Mouse.DropNew(UVerticalBox::StaticClass(), {100.0f, 100.0f});
    const FWidgetRect Box = Mouse.Rect("CajaVertical");
    Mouse.Drag({Box.X + 3.0f, Box.Y + 3.0f}, {403.0f, 203.0f});
    Mouse.Drag({424.0f, 212.0f}, {700.0f, 212.0f}); // el tirador de la derecha
    Mouse.DropNew(UButton::StaticClass(), {410.0f, 210.0f});
    const FWidgetRect Button = Mouse.Rect("Boton");
    Mouse.DropNew(UTextBlock::StaticClass(), {500.0f, Button.Y + 2.0f}); // en la mitad de arriba del botón

    FARO_EXPECT(Keys.Shape() == FString("Canvas(CajaVertical(Texto,Boton))"));
    FARO_EXPECT(Mouse.Shape() == Keys.Shape());
    for (const char* const Name : {"CajaVertical", "Texto", "Boton"})
    {
        const FWidgetRect A = Keys.Rect(Name);
        const FWidgetRect B = Mouse.Rect(Name);
        FARO_EXPECT_NEAR(A.X, B.X, 0.01f);
        FARO_EXPECT_NEAR(A.Y, B.Y, 0.01f);
        FARO_EXPECT_NEAR(A.Width, B.Width, 0.01f);
        FARO_EXPECT_NEAR(A.Height, B.Height, 0.01f);
    }
}

// Las asas crecen con la pantalla, pero en un widget pequeño el centro sigue moviéndolo.
FARO_TEST(WidgetDesigner, SmallWidgetsCanStillBeMoved)
{
    FDesk Desk;
    Desk.DropNew(UButton::StaticClass(), {300.0f, 300.0f});
    Desk.Designer.SetPixelScale(4.0f);
    const FWidgetRect Before = Desk.Rect("Boton");
    FARO_EXPECT(Before.Height < 2.0f * Desk.Designer.GetHandlePixels());
    Desk.Drag(Before.Center(), Before.Center() + FVector2(50.0f, 40.0f));
    const FWidgetRect After = Desk.Rect("Boton");
    FARO_EXPECT_NEAR(After.Width, Before.Width, 0.01f);
    FARO_EXPECT_NEAR(After.Height, Before.Height, 0.01f);
    FARO_EXPECT(After.X > Before.X && After.Y > Before.Y);
}

FARO_TEST(WidgetDesigner, UndoRestoresSelectionBindingsAndSavedState)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    D.Add(UButton::StaticClass());
    D.Bind("OnClicked", "Jugar");
    D.MarkSaved();
    const FString Before = Desk.Shape();
    FARO_EXPECT(D.Delete());
    FARO_EXPECT(Desk.Shape() == FString("Canvas") && D.GetBindings().empty() && D.IsModified());
    FARO_EXPECT(D.Undo());
    FARO_EXPECT(Desk.Shape() == Before && D.GetSelectedName() == FName("Boton") && D.GetBinding("Boton", "OnClicked") == FName("Jugar"));
    FARO_EXPECT(!D.IsModified());
    FARO_EXPECT(D.Redo() && Desk.Shape() == FString("Canvas"));
    FARO_EXPECT(!D.Redo());
}

FARO_TEST(WidgetDesigner, HeldKeyIsOneUndoStep)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    D.Add(UButton::StaticClass());
    const FWidgetRect Start = Desk.Rect("Boton");
    D.Nudge({10.0f, 0.0f}, false);
    for (int32 Count = 0; Count < 5; ++Count)
    {
        D.Nudge({10.0f, 0.0f}, true);
    }
    FARO_EXPECT_NEAR(Desk.Rect("Boton").X, Start.X + 60.0f, 0.01f);
    D.Undo();
    FARO_EXPECT_NEAR(Desk.Rect("Boton").X, Start.X, 0.01f);
}

FARO_TEST(WidgetDesigner, StaysInsideTheScreen)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    D.Add(UButton::StaticClass());
    int32 Steps = 0;
    while (D.Nudge({-10.0f, 0.0f}, true) && ++Steps < 100)
    {
    }
    FARO_EXPECT(Steps < 100 && !D.GetMessage().IsEmpty());
    FARO_EXPECT_NEAR(Desk.Rect("Boton").X, 0.0f, 0.01f);
    D.Nudge({10.0f, 0.0f}, false); // vuelve al primer toque
    FARO_EXPECT_NEAR(Desk.Rect("Boton").X, 10.0f, 0.01f);
}

FARO_TEST(WidgetDesigner, ResizeKeepsTheCornerWithAnyAnchor)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    D.Add(UButton::StaticClass());
    for (int32 Preset = 0; Preset < 9; ++Preset)
    {
        D.AnchorTo(Preset);
        D.Nudge({Preset % 3 == 2 ? -100.0f : 0.0f, Preset / 3 == 2 ? -100.0f : 0.0f}, false);
        const FWidgetRect Before = Desk.Rect("Boton");
        FARO_EXPECT(D.Resize({20.0f, 20.0f}, false));
        const FWidgetRect After = Desk.Rect("Boton");
        FARO_EXPECT_NEAR(After.X, Before.X, 0.01f);
        FARO_EXPECT_NEAR(After.Y, Before.Y, 0.01f);
        FARO_EXPECT_NEAR(After.Width, Before.Width + 20.0f, 0.01f);
    }
}

FARO_TEST(WidgetDesigner, HierarchyRules)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    FARO_EXPECT(!D.Delete() && !D.Duplicate() && !D.MoveOut()); // el de fuera es fijo
    D.Add(UVerticalBox::StaticClass());
    D.Add(UHorizontalBox::StaticClass());
    D.Add(UButton::StaticClass());
    FARO_EXPECT(Desk.Shape() == FString("Canvas(CajaVertical(CajaHorizontal(Boton)))"));
    D.Select("CajaVertical");
    FARO_EXPECT(!D.MoveNextTo("CajaHorizontal")); // dentro de sí misma
    FARO_EXPECT(D.GetPanelsForMove().empty());
    D.Select("Boton");
    FARO_EXPECT(D.GetPanelsForMove() == (TArray<FName>{"Canvas", "CajaVertical"}));
    FARO_EXPECT(D.MoveOut());
    FARO_EXPECT(Desk.Shape() == FString("Canvas(CajaVertical(CajaHorizontal,Boton))"));
    FARO_EXPECT(!D.Nudge({10.0f, 0.0f}, false)); // en una caja vertical, a los lados no
    FARO_EXPECT(D.Nudge({0.0f, -10.0f}, false));
    FARO_EXPECT(Desk.Shape() == FString("Canvas(CajaVertical(Boton,CajaHorizontal))"));
    FARO_EXPECT(!D.Resize({10.0f, 0.0f}, false));
    FARO_EXPECT(!D.GetMessage().IsEmpty());
}

FARO_TEST(WidgetDesigner, DuplicateAndRenameKeepBindings)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    D.Add(UButton::StaticClass());
    D.Bind("OnClicked", "Jugar");
    FARO_EXPECT(D.Duplicate());
    FARO_EXPECT(Desk.Shape() == FString("Canvas(Boton,Boton2)") && D.GetBinding("Boton2", "OnClicked") == FName("Jugar"));
    FARO_EXPECT(!D.Rename("Boton") && !D.Rename("  "));
    FARO_EXPECT(D.Rename("BotonSalir"));
    FARO_EXPECT(D.GetSelectedName() == FName("BotonSalir") && D.GetBinding("BotonSalir", "OnClicked") == FName("Jugar"));
    FARO_EXPECT(D.GetBinding("Boton2", "OnClicked").IsNone());
    FARO_EXPECT(D.Undo() && Desk.Find("Boton2") != nullptr);
}

FARO_TEST(WidgetDesigner, ClickSelectsAndCancelKeeps)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    Desk.DropNew(UVerticalBox::StaticClass(), {200.0f, 200.0f});
    Desk.DropNew(UButton::StaticClass(), {205.0f, 205.0f});
    const FVector2 Inside = Desk.Rect("Boton").Center();
    D.Select("CajaVertical");
    Desk.Drag(Inside, Inside + FVector2(50.0f, 0.0f)); // arrastra la caja elegida, no el botón
    FARO_EXPECT(Desk.Shape() == FString("Canvas(CajaVertical(Boton))"));
    FARO_EXPECT_NEAR(Desk.Rect("Boton").Center().X, Inside.X + 50.0f, 3.0f);
    D.MouseDown(D.ToScreen(Desk.Rect("Boton").Center()));
    D.MouseUp(D.ToScreen(Desk.Rect("Boton").Center()));
    FARO_EXPECT(D.GetSelectedName() == FName("Boton"));

    const uint64 State = D.GetState();
    D.MouseDown(D.ToScreen(Desk.Rect("Boton").Center()));
    D.MouseMove(D.ToScreen(FVector2(900.0f, 600.0f)));
    FARO_EXPECT(D.IsDragging() && D.GetDrop().has_value() && !D.CanUndo());
    FARO_EXPECT(D.CancelGesture() && D.GetState() == State);
    Desk.Drag(Desk.Rect("Boton").Center(), {2000.0f, 600.0f}); // fuera de la pantalla
    FARO_EXPECT(D.GetState() == State);
    Desk.Drag(Desk.Rect("Boton").Center(), {900.0f, 600.0f});
    FARO_EXPECT(Desk.Shape() == FString("Canvas(CajaVertical,Boton)"));
}

FARO_TEST(WidgetDesigner, EveryPaletteTypeIsAccessibleFromTheStart)
{
    FDesk Desk;
    for (const UClass* const Class : FWidgetDesigner::GetPalette())
    {
        Desk.Designer.Select("Canvas");
        FARO_EXPECT(Desk.Designer.Add(*Class));
        // La imagen es la excepción: solo quien diseña sabe qué representa, y se le avisa.
        FARO_EXPECT(GetWidgetAccessibilityProblem(*Desk.Designer.GetSelected()).IsEmpty() || Class == &UImage::StaticClass());
        FARO_EXPECT(!Desk.Designer.Describe(*Desk.Designer.GetSelected()).IsEmpty());
    }
}

FARO_TEST(WidgetDesigner, SuspendSurvivesCollection)
{
    FDesk Desk;
    Desk.Designer.Add(UButton::StaticClass());
    const FString Before = Desk.Shape();
    Desk.Designer.Suspend();
    FARO_EXPECT(!Desk.Designer.IsOpen());
    CollectGarbage();
    FString Error;
    FARO_EXPECT(Desk.Designer.Resume(Error) && Desk.Shape() == Before && Desk.Designer.GetSelectedName() == FName("Boton"));
    FARO_EXPECT(Desk.Designer.CanUndo());
}

FARO_TEST(WidgetDesigner, ZoomKeepsThePointUnderTheMouse)
{
    FDesk Desk;
    FWidgetDesigner& D = Desk.Designer;
    const FVector2 Mouse{700.0f, 400.0f};
    const FVector2 Before = D.ToDesign(Mouse);
    D.SetZoom(2.0f, Mouse);
    FARO_EXPECT_NEAR(D.ToDesign(Mouse).X, Before.X, 0.1f);
    FARO_EXPECT_NEAR(D.ToDesign(Mouse).Y, Before.Y, 0.1f);
    D.Add(UButton::StaticClass());
    D.AnchorTo(8);
    D.RevealSelection();
    const FWidgetRect Rect = D.ToScreen(Desk.Rect("Boton"));
    FARO_EXPECT(Rect.X >= 0.0f && Rect.Right() <= D.GetViewSize().X && Rect.Bottom() <= D.GetViewSize().Y);
}

// Una imagen nace sin nombre: hay que decirlo al añadirla y al duplicarla, no solo señalarlo en el lienzo.
FARO_TEST(WidgetDesigner, TellsWhenSomethingHasNoName)
{
    FDesk Desk;
    FARO_EXPECT(Desk.Designer.Add(UImage::StaticClass()));
    const FString Problem = GetWidgetAccessibilityProblem(*Desk.Designer.GetSelected());
    FARO_EXPECT(!Problem.IsEmpty() && Desk.Designer.GetMessage().View().ends_with(Problem.View()));
    FARO_EXPECT(Desk.Designer.Duplicate());
    FARO_EXPECT(Desk.Designer.GetMessage().View().ends_with(GetWidgetAccessibilityProblem(*Desk.Designer.GetSelected()).View()));
}
