// WidgetDesigner.cpp — ver WidgetDesigner.h.
#include "Widgets/WidgetDesigner.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graph/WidgetGraphBinding.h"
#include "Reflection/Registry.h"
#include "UI/WidgetNavigation.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr size_t MaxSteps = 200;
        constexpr float MinVisible = 24.0f; // un panel vacío mide cero: así se ve y se puede pulsar
        constexpr float ViewMargin = 16.0f; // píxeles alrededor de la pantalla del juego
        constexpr float DragThreshold = 4.0f;

        [[nodiscard]] FString TypeName(const UWidget& Widget) { return Widget.GetClass().GetDisplayName().ToString(); }

        [[nodiscard]] bool IsInside(const UWidget& Widget, const UWidget& Container)
        {
            for (const UWidget* Current = &Widget; Current != nullptr; Current = Current->GetParent())
            {
                if (Current == &Container)
                {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] int32 GetDepth(const UWidget& Widget)
        {
            int32 Depth = 0;
            for (const UWidget* Current = Widget.GetParent(); Current != nullptr; Current = Current->GetParent())
            {
                ++Depth;
            }
            return Depth;
        }

        [[nodiscard]] int32 GetHeight(const UWidget& Widget)
        {
            int32 Height = 0;
            for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
            {
                if (const UWidget* const Child = Widget.GetChildAt(Index))
                {
                    Height = std::max(Height, GetHeight(*Child) + 1);
                }
            }
            return Height;
        }

        // Nombre de partida según el tipo. Sin tildes ni espacios: también se usa dentro de los grafos.
        [[nodiscard]] FString GetBaseName(const UClass& Class)
        {
            struct FBase
            {
                const UClass& Class;
                const char* Name;
            };
            const FBase Bases[] = {{UButton::StaticClass(), "Boton"},          {UTextBlock::StaticClass(), "Texto"},
                                   {UImage::StaticClass(), "Imagen"},          {USlider::StaticClass(), "Deslizador"},
                                   {UCheckBox::StaticClass(), "Casilla"},      {UComboBox::StaticClass(), "Lista"},
                                   {UProgressBar::StaticClass(), "Progreso"},  {UCanvasPanel::StaticClass(), "Canvas"},
                                   {UVerticalBox::StaticClass(), "CajaVertical"}, {UHorizontalBox::StaticClass(), "CajaHorizontal"},
                                   {UScrollBox::StaticClass(), "Desplazable"}};
            for (const FBase& Base : Bases)
            {
                if (&Base.Class == &Class)
                {
                    return Base.Name;
                }
            }
            const FString Name = Class.GetName().ToString();
            return Name.View().size() > 1 && Name.View().front() == 'U' ? FString(std::string(Name.View().substr(1))) : Name;
        }

        // Todo lo que se añade se ve y tiene nombre desde el principio, salvo la imagen: nadie más que quien diseña sabe qué
        // enseña, y un nombre inventado escondería el problema. Al añadirla se avisa (AddProblem).
        void FillSample(UWidget& Widget)
        {
            const FText Label = FText::AsCultureInvariant(TypeName(Widget).ToStdString());
            if (auto* const Labeled = Cast<ULabeledWidget>(&Widget))
            {
                FString Text = Label.ToString();
                std::wstring Wide = Text.ToWide();
                if (!Wide.empty())
                {
                    CharUpperBuffW(Wide.data(), 1);
                }
                Labeled->Label = FText::AsCultureInvariant(FString::FromWide(Wide));
            }
            if (auto* const Text = Cast<UTextBlock>(&Widget))
            {
                Text->Text = FText::AsCultureInvariant(FARO_TEXT("Editor", "DisMuestraTexto", "Texto").ToString());
            }
            if (auto* const Combo = Cast<UComboBox>(&Widget))
            {
                for (int32 Number = 1; Number <= 2; ++Number)
                {
                    Combo->Options.push_back(FText::AsCultureInvariant(FormatText(FARO_TEXT("Editor", "DisMuestraOpcion", "Opción {}"), Number)));
                }
                Combo->SetSelectedIndex(0);
            }
            if (Widget.IsA<UPanelWidget>())
            {
                // Los controles se separan entre sí desde el principio; el panel, pegado a su sitio.
                return;
            }
            Widget.Slot.Padding = 4.0f;
        }

        [[nodiscard]] FString AddProblem(const FString& Text, const UWidget& Widget)
        {
            const FString Problem = GetWidgetAccessibilityProblem(Widget);
            return Problem.IsEmpty() ? Text : FString::Printf("{} {}", Text, Problem);
        }

        [[nodiscard]] float Snap(float Value, float Step) { return std::round(Value / Step) * Step; }

        [[nodiscard]] FString Round(float Value) { return FString::Printf("{}", std::lround(Value)); }
    }

    // --- Documento --------------------------------------------------------------------------------

    void FWidgetDesigner::SetRoot(UPanelWidget* NewRoot)
    {
        if (Root != nullptr)
        {
            // Detalles y el lector guardan referencias débiles: así dejan de valer ya, sin esperar a la recolección.
            ForEachWidget(*Root, [](UWidget& Widget) { Widget.MarkPendingKill(); });
            Root->RemoveFromRoot();
        }
        Root = NewRoot;
        if (Root != nullptr)
        {
            Root->AddToRoot();
        }
        LayoutState = 0;
        Gesture = {};
        Drop.reset();
        ResizeGhost.reset();
    }

    void FWidgetDesigner::New()
    {
        Close();
        SetRoot(NewObject<UCanvasPanel>(nullptr, "Canvas"));
        Selected = Root->GetName();
        State = ++LastState;
    }

    bool FWidgetDesigner::Open(const FWidgetAssetData& Data, FString& OutError)
    {
        UWidget* const Tree = ReadWidgetTree(Data.Tree, OutError);
        if (Tree == nullptr)
        {
            return false;
        }
        auto* const Panel = Cast<UPanelWidget>(Tree);
        if (Panel == nullptr)
        {
            OutError = FARO_TEXT("Editor", "DisRaizNoPanel", "El widget de fuera de la interfaz no es un panel.").ToString();
            return false;
        }
        Close();
        SetRoot(Panel);
        Graph = Data.Graph;
        Bindings = Data.Bindings;
        Selected = Root->GetName();
        State = ++LastState;
        SavedState = State;
        RefreshTextures();
        return true;
    }

    void FWidgetDesigner::Close()
    {
        SetRoot(nullptr);
        Graph = {};
        Bindings.clear();
        Selected = {};
        UndoSteps.clear();
        RedoSteps.clear();
        Pending.reset();
        Suspended.reset();
        State = SavedState = 0;
        Zoom = 1.0f;
        PanOffset = {};
    }

    FWidgetAssetData FWidgetDesigner::GetData() const
    {
        FWidgetAssetData Data;
        if (Root != nullptr)
        {
            Data.Tree = WriteWidgetTree(*Root);
        }
        Data.Graph = Graph;
        Data.Bindings = Bindings;
        return Data;
    }

    TArray<FString> FWidgetDesigner::GetTexturePaths() const
    {
        TArray<FString> Result;
        if (Root != nullptr)
        {
            ForEachWidget(*Root,
                          [&Result](UWidget& Widget)
                          {
                              const auto* const Image = Cast<UImage>(&Widget);
                              if (Image != nullptr && !Image->TexturePath.IsEmpty() && std::ranges::find(Result, Image->TexturePath) == Result.end())
                              {
                                  Result.push_back(Image->TexturePath);
                              }
                          });
        }
        return Result;
    }

    void FWidgetDesigner::RefreshTextures()
    {
        if (Root != nullptr && TextureLoader)
        {
            LoadWidgetTextures(*Root, TextureLoader);
        }
    }

    FWidgetDesigner::FSnapshot FWidgetDesigner::Capture() const { return {WriteWidgetPayload(GetData()), Selected, State}; }

    bool FWidgetDesigner::Restore(const FSnapshot& Snapshot, FString& OutError)
    {
        FWidgetAssetData Data;
        if (!ReadWidgetPayload(Snapshot.Bytes, Data, OutError))
        {
            return false;
        }
        auto* const Tree = Cast<UPanelWidget>(ReadWidgetTree(Data.Tree, OutError));
        if (Tree == nullptr)
        {
            return false;
        }
        SetRoot(Tree);
        Graph = Data.Graph;
        Bindings = std::move(Data.Bindings);
        Selected = FindWidgetByName(*Root, Snapshot.Selected) != nullptr ? Snapshot.Selected : Root->GetName();
        State = Snapshot.State;
        RefreshTextures();
        return true;
    }

    void FWidgetDesigner::Suspend()
    {
        if (Root != nullptr)
        {
            Pending.reset();
            Suspended = Capture();
            SetRoot(nullptr);
        }
    }

    bool FWidgetDesigner::Resume(FString& OutError)
    {
        if (!Suspended)
        {
            return true;
        }
        const FSnapshot Snapshot = *Suspended;
        if (!Restore(Snapshot, OutError))
        {
            return false;
        }
        Suspended.reset();
        return true;
    }

    // --- Cambios y deshacer -----------------------------------------------------------------------

    void FWidgetDesigner::BeginChange(const FString& Label, bool bMerge)
    {
        if (Root != nullptr)
        {
            Pending = FStep{Label, Capture()};
            bPendingMerge = bMerge;
        }
    }

    bool FWidgetDesigner::EndChange()
    {
        if (!Pending || Root == nullptr)
        {
            Pending.reset();
            return false;
        }
        FStep Step = std::move(*Pending);
        Pending.reset();
        if (WriteWidgetPayload(GetData()) == Step.Before.Bytes)
        {
            return false;
        }
        const bool bExtends = bPendingMerge && RedoSteps.empty() && !UndoSteps.empty() && UndoSteps.back().Label == Step.Label && MergeWidget == Selected;
        if (!bExtends)
        {
            UndoSteps.push_back(std::move(Step));
            if (UndoSteps.size() > MaxSteps)
            {
                UndoSteps.erase(UndoSteps.begin());
            }
        }
        RedoSteps.clear();
        MergeWidget = Selected;
        State = ++LastState;
        RefreshTextures();
        return true;
    }

    bool FWidgetDesigner::Travel(TArray<FStep>& From, TArray<FStep>& To)
    {
        if (Root == nullptr || From.empty() || IsGesturing())
        {
            return false;
        }
        FSnapshot Now = Capture();
        FString Error;
        if (!Restore(From.back().Before, Error))
        {
            Message = Error;
            return false;
        }
        To.push_back({From.back().Label, std::move(Now)});
        From.pop_back();
        MergeWidget = {};
        return true;
    }

    bool FWidgetDesigner::Fail(const FText& Reason)
    {
        Message = Reason.ToString();
        return false;
    }

    // --- Selección --------------------------------------------------------------------------------

    UWidget* FWidgetDesigner::GetSelected() const { return Root != nullptr ? FindWidgetByName(*Root, Selected) : nullptr; }

    bool FWidgetDesigner::Select(FName Name)
    {
        if (Root == nullptr || Name == Selected || FindWidgetByName(*Root, Name) == nullptr)
        {
            return false;
        }
        Selected = Name;
        MergeWidget = {};
        Message = DescribeShort(*GetSelected());
        return true;
    }

    bool FWidgetDesigner::Step(int32 Direction)
    {
        const TArray<FDesignRow> Rows = GetRows();
        const auto Found = std::ranges::find(Rows, Selected, &FDesignRow::Name);
        const auto Index = static_cast<int32>(Found - Rows.begin()) + Direction;
        return Found != Rows.end() && Index >= 0 && Index < static_cast<int32>(Rows.size()) && Select(Rows[static_cast<size_t>(Index)].Name);
    }

    bool FWidgetDesigner::SelectParent()
    {
        const UWidget* const Widget = GetSelected();
        return Widget != nullptr && Widget->GetParent() != nullptr && Select(Widget->GetParent()->GetName());
    }

    TArray<FDesignRow> FWidgetDesigner::GetRows() const
    {
        TArray<FDesignRow> Rows;
        if (Root != nullptr)
        {
            ForEachWidget(*Root, [&Rows](UWidget& Widget) { Rows.push_back({Widget.GetName(), GetDepth(Widget), DescribeShort(Widget)}); });
        }
        return Rows;
    }

    // --- Crear, quitar y ordenar ------------------------------------------------------------------

    TArray<const UClass*> FWidgetDesigner::GetPalette()
    {
        TArray<const UClass*> Result{&UButton::StaticClass(),    &UTextBlock::StaticClass(),   &UImage::StaticClass(),      &UCheckBox::StaticClass(),
                                     &USlider::StaticClass(),    &UComboBox::StaticClass(),    &UProgressBar::StaticClass(), &UVerticalBox::StaticClass(),
                                     &UHorizontalBox::StaticClass(), &UScrollBox::StaticClass(), &UCanvasPanel::StaticClass()};
        for (const UClass* const Class : FReflectionRegistry::GetDerivedClasses(UWidget::StaticClass()))
        {
            // Las bases se pueden crear, pero no son nada por sí solas.
            const bool bBase = Class == &ULabeledWidget::StaticClass() || Class == &UPanelWidget::StaticClass();
            if (!bBase && Class->CanConstruct() && std::ranges::find(Result, Class) == Result.end())
            {
                Result.push_back(Class); // las del juego
            }
        }
        return Result;
    }

    FName FWidgetDesigner::MakeUniqueName(const FString& Base, const TArray<FName>& Reserved) const
    {
        const auto IsUsed = [&](const FString& Name)
        { return FindWidgetByName(*Root, FName(Name)) != nullptr || std::ranges::find(Reserved, FName(Name)) != Reserved.end(); };
        FString Name = Base;
        for (int32 Number = 2; IsUsed(Name); ++Number)
        {
            Name = FString::Printf("{}{}", Base, Number);
        }
        return FName(Name);
    }

    bool FWidgetDesigner::HasRoomFor(const UPanelWidget& Panel, UWidget* Existing)
    {
        // Lo mismo que se comprueba al leer: nunca se guarda algo que después no se pueda abrir.
        int32 Count = 0;
        ForEachWidget(*Root, [&Count](UWidget&) { ++Count; });
        const int32 Height = Existing != nullptr ? GetHeight(*Existing) : 0;
        if (Count >= MaxWidgets || GetDepth(Panel) + 1 + Height >= MaxWidgetDepth)
        {
            return Fail(FARO_TEXT("Editor", "DisDemasiados", "No cabe: la interfaz ya tiene demasiados widgets o demasiados paneles unos dentro de otros."));
        }
        return true;
    }

    bool FWidgetDesigner::Insert(const UClass& Class, UPanelWidget& Panel, int32 Index, const std::optional<FVector2>& TopLeft)
    {
        if (!HasRoomFor(Panel, nullptr))
        {
            return false;
        }
        auto* const Widget = Cast<UWidget>(NewObject(Class, nullptr, MakeUniqueName(GetBaseName(Class))));
        if (Widget == nullptr)
        {
            return Fail(FARO_TEXT("Editor", "DisNoCreado", "No se puede crear un widget de ese tipo."));
        }
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoAnadir", "Añadir {}"), Widget->GetName()));
        FillSample(*Widget);
        const bool bCanvas = Panel.IsA<UCanvasPanel>();
        const FVector2 Spot = !bCanvas ? FVector2() : TopLeft ? *TopLeft : FindFreeSpot(Panel, nullptr);
        Panel.InsertChild(Widget, Index);
        if (bCanvas)
        {
            Widget->Slot.Position = Spot;
        }
        Selected = Widget->GetName();
        EndChange();
        Message = AddProblem(FormatText(FARO_TEXT("Editor", "DisAnadido", "Añadido {}, {}"), DescribeShort(*Widget), DescribePlace(*Widget)), *Widget);
        return true;
    }

    bool FWidgetDesigner::Add(const UClass& Class)
    {
        UWidget* const Current = GetSelected();
        if (Current == nullptr)
        {
            return false;
        }
        auto* const Inside = Cast<UPanelWidget>(Current);
        UPanelWidget* const Panel = Inside != nullptr ? Inside : Current->GetParent();
        return Insert(Class, *Panel, Inside != nullptr ? Panel->GetChildCount() : Panel->GetChildIndex(Current) + 1, std::nullopt);
    }

    bool FWidgetDesigner::Delete()
    {
        UWidget* const Widget = GetSelected();
        if (Widget == nullptr || Widget == Root)
        {
            return Fail(FARO_TEXT("Editor", "DisRaizFija", "El panel de fuera no se puede quitar, mover ni duplicar: contiene toda la interfaz."));
        }
        const FString Name = Widget->GetName().ToString();
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoEliminar", "Eliminar {}"), Name));
        UPanelWidget* const Panel = Widget->GetParent();
        const int32 Index = Panel->GetChildIndex(Widget);
        ForEachWidget(*Widget,
                      [this](UWidget& Gone)
                      {
                          std::erase_if(Bindings, [&Gone](const FWidgetEventBinding& Binding) { return Binding.Widget == Gone.GetName(); });
                          Gone.MarkPendingKill();
                      });
        Panel->RemoveChild(Widget);
        // Se queda cerca: el siguiente hermano, el anterior o el panel.
        const UWidget* const Next = Panel->GetChildCount() > 0 ? Panel->GetChildAt(std::min(Index, Panel->GetChildCount() - 1)) : Panel;
        Selected = Next->GetName();
        EndChange();
        Message = FormatText(FARO_TEXT("Editor", "DisEliminado", "Eliminado {}. Ahora está elegido {}."), Name, Selected);
        return true;
    }

    bool FWidgetDesigner::Duplicate()
    {
        UWidget* const Widget = GetSelected();
        if (Widget == nullptr || Widget == Root)
        {
            return Fail(FARO_TEXT("Editor", "DisRaizFija", "El panel de fuera no se puede quitar, mover ni duplicar: contiene toda la interfaz."));
        }
        int32 Count = 0;
        ForEachWidget(*Root, [&Count](UWidget&) { ++Count; });
        ForEachWidget(*Widget, [&Count](UWidget&) { ++Count; });
        if (Count > MaxWidgets)
        {
            return Fail(FARO_TEXT("Editor", "DisDemasiados", "No cabe: la interfaz ya tiene demasiados widgets o demasiados paneles unos dentro de otros."));
        }
        TArray<FName> Names;
        TArray<FWidgetEventBinding> Copies;
        const FJsonValue Tree = WriteWidgetTree(*Widget,
                                                [&](const UWidget& Source)
                                                {
                                                    // «Boton2» da «Boton3», no «Boton22».
                                                    std::string Base(Source.GetName().ToString().View());
                                                    while (Base.size() > 1 && Base.back() >= '0' && Base.back() <= '9')
                                                    {
                                                        Base.pop_back();
                                                    }
                                                    const FName Name = MakeUniqueName(FString(Base), Names);
                                                    Names.push_back(Name);
                                                    for (const FWidgetEventBinding& Binding : Bindings)
                                                    {
                                                        if (Binding.Widget == Source.GetName())
                                                        {
                                                            Copies.push_back({Name, Binding.Event, Binding.GraphEvent});
                                                        }
                                                    }
                                                    return Name;
                                                });
        FString Error;
        UWidget* const Copy = ReadWidgetTree(Tree, Error);
        if (Copy == nullptr)
        {
            Message = Error;
            return false;
        }
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoDuplicar", "Duplicar {}"), Widget->GetName()));
        UPanelWidget* const Panel = Widget->GetParent();
        if (Panel->IsA<UCanvasPanel>())
        {
            const FWidgetRect Rect = GetDesignRect(*Widget);
            const FWidgetRect Area = GetContentRect(*Panel);
            // Justo debajo si cabe; si no, un poco desplazada.
            const FVector2 Below{Rect.X - Area.X, Rect.Bottom() - Area.Y + NudgeStep};
            const FVector2 Aside{Rect.X - Area.X + 2.0f * NudgeStep, Rect.Y - Area.Y + 2.0f * NudgeStep};
            PlaceInCanvas(*Copy, *Panel, Below.Y + Rect.Height <= Area.Height ? Below : Aside, {Rect.Width, Rect.Height});
        }
        Panel->InsertChild(Copy, Panel->GetChildIndex(Widget) + 1);
        Bindings.insert(Bindings.end(), Copies.begin(), Copies.end());
        Selected = Copy->GetName();
        EndChange();
        Message = AddProblem(FormatText(FARO_TEXT("Editor", "DisDuplicado", "Duplicado: {}, {}"), DescribeShort(*GetSelected()), DescribePlace(*GetSelected())), *GetSelected());
        return true;
    }

    bool FWidgetDesigner::Rename(const FString& NewName)
    {
        const UWidget* const Widget = GetSelected();
        const FString Name = NewName.TrimStartAndEnd();
        if (Widget == nullptr)
        {
            return false;
        }
        if (Name.IsEmpty() || Name.View().size() > 64)
        {
            return Fail(FARO_TEXT("Editor", "DisNombreVacio", "Escribe un nombre de 64 letras como mucho."));
        }
        const FName Wanted(Name);
        const FName Old = Widget->GetName();
        if (Wanted == Old)
        {
            return Fail(FARO_TEXT("Editor", "DisNombreIgual", "Ya se llama así."));
        }
        if (FindWidgetByName(*Root, Wanted) != nullptr)
        {
            Message = FormatText(FARO_TEXT("Widgets", "NombreRepetido", "Hay dos widgets llamados {}."), Name);
            return false;
        }
        // Un objeto no cambia de nombre: se rehace el árbol con el nuevo.
        FString Error;
        auto* const Tree = Cast<UPanelWidget>(
            ReadWidgetTree(WriteWidgetTree(*Root, [&](const UWidget& Each) { return Each.GetName() == Old ? Wanted : Each.GetName(); }), Error));
        if (Tree == nullptr)
        {
            Message = Error;
            return false;
        }
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoRenombrar", "Cambiar el nombre de {}"), Old));
        SetRoot(Tree);
        for (FWidgetEventBinding& Binding : Bindings)
        {
            Binding.Widget = Binding.Widget == Old ? Wanted : Binding.Widget;
        }
        Selected = Wanted;
        EndChange();
        Message = FormatText(FARO_TEXT("Editor", "DisRenombrado", "{} se llama ahora {}."), Old, Wanted);
        return true;
    }

    bool FWidgetDesigner::MoveTo(UWidget& Widget, UPanelWidget& Panel, int32 Index, const std::optional<FVector2>& TopLeft)
    {
        if (&Widget == Root)
        {
            return Fail(FARO_TEXT("Editor", "DisRaizFija", "El panel de fuera no se puede quitar, mover ni duplicar: contiene toda la interfaz."));
        }
        if (IsInside(Panel, Widget))
        {
            return Fail(FARO_TEXT("Editor", "DisDentroDeSi", "Un panel no se puede meter dentro de sí mismo."));
        }
        if (Widget.GetParent() != &Panel && !HasRoomFor(Panel, &Widget))
        {
            return false;
        }
        const FWidgetRect Rect = GetDesignRect(Widget);
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoMover", "Mover {}"), Widget.GetName()));
        const bool bNewCanvas = Panel.IsA<UCanvasPanel>() && Widget.GetParent() != &Panel;
        if (Panel.IsA<UCanvasPanel>() && (TopLeft || bNewCanvas))
        {
            if (bNewCanvas)
            {
                Widget.Slot.Anchor = FVector2();
                Widget.Slot.Alignment = FVector2();
            }
            PlaceInCanvas(Widget, Panel, TopLeft ? *TopLeft : FindFreeSpot(Panel, &Widget), {Rect.Width, Rect.Height});
        }
        Panel.InsertChild(&Widget, Index);
        const bool bChanged = EndChange();
        Message = bChanged ? FString::Printf("{}: {}", Widget.GetName(), DescribePlace(Widget))
                           : FormatText(FARO_TEXT("Editor", "DisMismoSitio", "{} se queda donde estaba."), Widget.GetName());
        return bChanged;
    }

    bool FWidgetDesigner::Reorder(int32 Direction)
    {
        UWidget* const Widget = GetSelected();
        if (Widget == nullptr || Widget == Root)
        {
            return Fail(FARO_TEXT("Editor", "DisRaizFija", "El panel de fuera no se puede quitar, mover ni duplicar: contiene toda la interfaz."));
        }
        UPanelWidget* const Panel = Widget->GetParent();
        const int32 Index = Panel->GetChildIndex(Widget) + Direction;
        if (Index < 0 || Index >= Panel->GetChildCount())
        {
            return Fail(Direction < 0 ? FARO_TEXT("Editor", "DisYaPrimero", "Ya es el primero de su panel.")
                                      : FARO_TEXT("Editor", "DisYaUltimo", "Ya es el último de su panel."));
        }
        return MoveTo(*Widget, *Panel, Direction > 0 ? Index + 1 : Index, std::nullopt); // InsertChild cuenta antes de quitarlo
    }

    bool FWidgetDesigner::MoveNextTo(FName Target)
    {
        UWidget* const Widget = GetSelected();
        UWidget* const Place = Root != nullptr ? FindWidgetByName(*Root, Target) : nullptr;
        if (Widget == nullptr || Place == nullptr || Widget == Place)
        {
            return false;
        }
        if (auto* const Panel = Cast<UPanelWidget>(Place))
        {
            return MoveTo(*Widget, *Panel, Panel->GetChildCount(), std::nullopt);
        }
        return MoveTo(*Widget, *Place->GetParent(), Place->GetParent()->GetChildIndex(Place) + 1, std::nullopt);
    }

    bool FWidgetDesigner::MoveOut()
    {
        UWidget* const Widget = GetSelected();
        UPanelWidget* const Panel = Widget != nullptr ? Widget->GetParent() : nullptr;
        if (Panel == nullptr || Panel->GetParent() == nullptr)
        {
            return Fail(FARO_TEXT("Editor", "DisYaFuera", "Ya está en el panel de fuera."));
        }
        return MoveTo(*Widget, *Panel->GetParent(), Panel->GetParent()->GetChildIndex(Panel) + 1, std::nullopt);
    }

    TArray<FName> FWidgetDesigner::GetPanelsForMove() const
    {
        TArray<FName> Result;
        const UWidget* const Widget = GetSelected();
        if (Widget != nullptr && Widget != Root)
        {
            ForEachWidget(*Root,
                          [&](UWidget& Each)
                          {
                              if (Each.IsA<UPanelWidget>() && !IsInside(Each, *Widget) && &Each != Widget->GetParent())
                              {
                                  Result.push_back(Each.GetName());
                              }
                          });
        }
        return Result;
    }

    // --- Colocar ----------------------------------------------------------------------------------

    FWidgetRect FWidgetDesigner::GetContentRect(const UPanelWidget& Panel) const
    {
        FWidgetRect Rect = Panel.GetGeometry().Inflate(-Panel.ContentPadding);
        Rect.Width = std::max(Rect.Width, 0.0f);
        Rect.Height = std::max(Rect.Height, 0.0f);
        return Rect;
    }

    void FWidgetDesigner::PlaceInCanvas(UWidget& Widget, const UPanelWidget& Canvas, FVector2 TopLeft, FVector2 Size)
    {
        const FWidgetRect Area = GetContentRect(Canvas);
        // El Canvas no deja salir a nadie: guardar más allá haría que las flechas no movieran nada al volver.
        const FVector2 Kept{std::clamp(TopLeft.X, 0.0f, std::max(Area.Width - Size.X, 0.0f)), std::clamp(TopLeft.Y, 0.0f, std::max(Area.Height - Size.Y, 0.0f))};
        Widget.Slot.Position = Kept - FVector2(Area.Width, Area.Height) * FVector2(Widget.Slot.Anchor) + Size * FVector2(Widget.Slot.Alignment);
    }

    FVector2 FWidgetDesigner::FindFreeSpot(const UPanelWidget& Canvas, const UWidget* Ignore)
    {
        Layout();
        const FWidgetRect Area = GetContentRect(Canvas);
        float Bottom = 0.0f;
        for (int32 Index = 0; Index < Canvas.GetChildCount(); ++Index)
        {
            if (const UWidget* const Child = Canvas.GetChildAt(Index); Child != nullptr && Child != Ignore)
            {
                Bottom = std::max(Bottom, GetDesignRect(*Child).Bottom() - Area.Y);
            }
        }
        // Debajo de todo; si ya no cabe, en cascada desde arriba.
        const float Top = Snap(Bottom + 2.0f * NudgeStep, NudgeStep);
        const float Cascade = static_cast<float>(Canvas.GetChildCount() % 10) * 2.0f * NudgeStep;
        return Top + 40.0f <= Area.Height ? FVector2(4.0f * NudgeStep, Top) : FVector2(4.0f * NudgeStep + Cascade, 2.0f * NudgeStep + Cascade);
    }

    bool FWidgetDesigner::CanMoveFreely() const
    {
        const UWidget* const Widget = GetSelected();
        return Widget != nullptr && Widget->GetParent() != nullptr && Widget->GetParent()->IsA<UCanvasPanel>();
    }

    bool FWidgetDesigner::CanResize() const
    {
        const UWidget* const Widget = GetSelected();
        return CanMoveFreely() || (Widget != nullptr && Widget != Root && Widget->IsA<UImage>());
    }

    bool FWidgetDesigner::Nudge(FVector2 Delta, bool bMerge)
    {
        UWidget* const Widget = GetSelected();
        if (Widget == nullptr || Widget == Root)
        {
            return Fail(FARO_TEXT("Editor", "DisRaizFija", "El panel de fuera no se puede quitar, mover ni duplicar: contiene toda la interfaz."));
        }
        UPanelWidget* const Panel = Widget->GetParent();
        if (!Panel->IsA<UCanvasPanel>())
        {
            const bool bHorizontal = Panel->IsA<UHorizontalBox>();
            const float Along = bHorizontal ? Delta.X : Delta.Y;
            if (Along == 0.0f)
            {
                return Fail(bHorizontal ? FARO_TEXT("Editor", "DisCajaHorizontal", "Está en una caja horizontal: solo se mueve a izquierda y derecha, cambiando el orden.")
                                        : FARO_TEXT("Editor", "DisCajaVertical", "Está en una caja vertical: solo se mueve arriba y abajo, cambiando el orden."));
            }
            return Reorder(Along > 0.0f ? 1 : -1);
        }
        const FWidgetRect Rect = GetDesignRect(*Widget);
        const FWidgetRect Area = GetContentRect(*Panel);
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoMover", "Mover {}"), Widget->GetName()), bMerge);
        PlaceInCanvas(*Widget, *Panel, FVector2(Rect.X - Area.X, Rect.Y - Area.Y) + Delta, {Widget->GetGeometry().Width, Widget->GetGeometry().Height});
        if (!EndChange())
        {
            return Fail(FARO_TEXT("Editor", "DisBorde", "Ya está en el borde."));
        }
        Message = DescribePlace(*Widget);
        return true;
    }

    bool FWidgetDesigner::ApplySize(FVector2 Size, const FString& Label, bool bMerge)
    {
        UWidget* const Widget = GetSelected();
        const FWidgetRect Rect = GetDesignRect(*Widget);
        const FVector2 Before{Widget->GetGeometry().Width, Widget->GetGeometry().Height};
        const FVector2 Wanted{std::max(Size.X, MinSize), std::max(Size.Y, MinSize)};
        BeginChange(Label, bMerge);
        if (CanMoveFreely())
        {
            // Solo el eje que cambia: el otro puede seguir ajustándose a su contenido.
            Widget->Slot.Size.X = std::fabs(Wanted.X - Before.X) > 0.5f ? Wanted.X : Widget->Slot.Size.X;
            Widget->Slot.Size.Y = std::fabs(Wanted.Y - Before.Y) > 0.5f ? Wanted.Y : Widget->Slot.Size.Y;
            const FWidgetRect Area = GetContentRect(*Widget->GetParent());
            PlaceInCanvas(*Widget, *Widget->GetParent(), {Rect.X - Area.X, Rect.Y - Area.Y}, Wanted);
        }
        else if (auto* const Image = Cast<UImage>(Widget))
        {
            Image->Size = Wanted;
        }
        if (!EndChange())
        {
            return Fail(FARO_TEXT("Editor", "DisMismoTamano", "Ya no puede cambiar más en ese sentido."));
        }
        const FWidgetRect After = GetDesignRect(*Widget);
        Message = FormatText(FARO_TEXT("Editor", "DisTamano", "{} de ancho por {} de alto."), Round(After.Width), Round(After.Height));
        return true;
    }

    bool FWidgetDesigner::Resize(FVector2 Delta, bool bMerge)
    {
        if (!CanResize())
        {
            return Fail(FARO_TEXT("Editor", "DisSinTamano", "Su tamaño lo decide la caja que lo contiene. En Detalles se puede cambiar cómo se ajusta: alineación, relleno y parte del espacio sobrante."));
        }
        UWidget* const Widget = GetSelected();
        Layout();
        const FVector2 Size = Widget->IsA<UImage>() && !CanMoveFreely() ? FVector2(Cast<UImage>(Widget)->Size)
                                                                       : FVector2(Widget->GetGeometry().Width, Widget->GetGeometry().Height);
        return ApplySize(Size + Delta, FormatText(FARO_TEXT("Editor", "DisPasoTamano", "Cambiar el tamaño de {}"), Widget->GetName()), bMerge);
    }

    TArray<FText> FWidgetDesigner::GetAnchorNames()
    {
        return {FARO_TEXT("Editor", "DisAncla0", "Arriba a la izquierda"), FARO_TEXT("Editor", "DisAncla1", "Arriba en el centro"),
                FARO_TEXT("Editor", "DisAncla2", "Arriba a la derecha"),   FARO_TEXT("Editor", "DisAncla3", "A la izquierda, a media altura"),
                FARO_TEXT("Editor", "DisAncla4", "En el centro"),          FARO_TEXT("Editor", "DisAncla5", "A la derecha, a media altura"),
                FARO_TEXT("Editor", "DisAncla6", "Abajo a la izquierda"),  FARO_TEXT("Editor", "DisAncla7", "Abajo en el centro"),
                FARO_TEXT("Editor", "DisAncla8", "Abajo a la derecha")};
    }

    bool FWidgetDesigner::AnchorTo(int32 Preset)
    {
        UWidget* const Widget = GetSelected();
        if (!CanMoveFreely() || Preset < 0 || Preset > 8)
        {
            return Fail(FARO_TEXT("Editor", "DisSinAncla", "Solo se ancla lo que está directamente en un Canvas."));
        }
        const FVector2 Point{static_cast<float>(Preset % 3) * 0.5f, static_cast<float>(Preset / 3) * 0.5f};
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoAnclar", "Anclar {}"), Widget->GetName()));
        Widget->Slot.Anchor = Point;
        Widget->Slot.Alignment = Point;
        Widget->Slot.Position = FVector2();
        EndChange();
        Message = FString::Printf("{}: {}. {}", Widget->GetName(), GetAnchorNames()[static_cast<size_t>(Preset)], DescribePlace(*Widget));
        return true;
    }

    // --- Eventos ----------------------------------------------------------------------------------

    FName FWidgetDesigner::GetBinding(FName Widget, FName Event) const
    {
        const auto Found = std::ranges::find_if(Bindings, [&](const FWidgetEventBinding& Each) { return Each.Widget == Widget && Each.Event == Event; });
        return Found != Bindings.end() ? Found->GraphEvent : FName();
    }

    bool FWidgetDesigner::Bind(FName Event, FName GraphEvent)
    {
        if (GetSelected() == nullptr)
        {
            return false;
        }
        BeginChange(FormatText(FARO_TEXT("Editor", "DisPasoEvento", "Enlazar un evento de {}"), Selected));
        std::erase_if(Bindings, [&](const FWidgetEventBinding& Each) { return Each.Widget == Selected && Each.Event == Event; });
        if (!GraphEvent.IsNone())
        {
            Bindings.push_back({Selected, Event, GraphEvent});
        }
        return EndChange();
    }

    void FWidgetDesigner::SetGraph(const FGuid& NewGraph)
    {
        BeginChange(FARO_TEXT("Editor", "DisPasoGrafo", "Elegir el grafo").ToString());
        Graph = NewGraph;
        EndChange();
    }

    // --- Vista ------------------------------------------------------------------------------------

    void FWidgetDesigner::SetTheme(const FWidgetTheme& NewTheme)
    {
        Theme = NewTheme;
        LayoutState = 0;
    }

    void FWidgetDesigner::SetScreenSize(FVector2 Size)
    {
        ScreenSize = Size;
        Zoom = 1.0f;
        PanOffset = {};
        LayoutState = 0;
    }

    void FWidgetDesigner::SetViewSize(FVector2 Pixels) { ViewSize = Pixels; }

    float FWidgetDesigner::GetScale() const
    {
        const float Fit = std::min((ViewSize.X - 2.0f * ViewMargin) / ScreenSize.X, (ViewSize.Y - 2.0f * ViewMargin) / ScreenSize.Y);
        return std::max(Fit, 0.05f) * Zoom;
    }

    FVector2 FWidgetDesigner::ToScreen(FVector2 Point) const
    {
        const float Scale = GetScale();
        return (ViewSize - ScreenSize * Scale) * 0.5f + PanOffset + Point * Scale;
    }

    FWidgetRect FWidgetDesigner::ToScreen(const FWidgetRect& Rect) const
    {
        const FVector2 Corner = ToScreen(FVector2(Rect.X, Rect.Y));
        return {Corner.X, Corner.Y, Rect.Width * GetScale(), Rect.Height * GetScale()};
    }

    FVector2 FWidgetDesigner::ToDesign(FVector2 Pixels) const { return (Pixels - ToScreen(FVector2())) / GetScale(); }

    void FWidgetDesigner::SetZoom(float NewZoom, FVector2 AnchorPixels)
    {
        const FVector2 Fixed = ToDesign(AnchorPixels);
        Zoom = std::clamp(NewZoom, 1.0f, 8.0f);
        PanOffset += AnchorPixels - ToScreen(Fixed);
        Pan({});
    }

    void FWidgetDesigner::Pan(FVector2 Pixels)
    {
        // Nunca se pierde de vista: como mucho, hasta que el borde de la pantalla llegue al centro.
        const FVector2 Limit = ScreenSize * GetScale() * 0.5f;
        PanOffset += Pixels;
        PanOffset.X = Zoom <= 1.0f ? 0.0f : std::clamp(PanOffset.X, -Limit.X, Limit.X);
        PanOffset.Y = Zoom <= 1.0f ? 0.0f : std::clamp(PanOffset.Y, -Limit.Y, Limit.Y);
    }

    void FWidgetDesigner::RevealSelection()
    {
        UWidget* const Widget = GetSelected();
        if (Widget == nullptr || ViewSize.X <= 0.0f)
        {
            return;
        }
        Layout();
        const UWidget* Target = Widget;
        for (UPanelWidget* Panel = Widget->GetParent(); Panel != nullptr; Panel = Panel->GetParent())
        {
            if (auto* const Box = Cast<UScrollBox>(Panel))
            {
                Box->ScrollIntoView(Target->GetGeometry(), 8.0f);
                Target = Box;
                LayoutState = 0;
                Layout();
            }
        }
        if (Zoom > 1.0f)
        {
            const FWidgetRect Rect = ToScreen(GetDesignRect(*Widget));
            const auto Shift = [](float Start, float Length, float View)
            {
                if (Start < ViewMargin || Length > View - 2.0f * ViewMargin)
                {
                    return ViewMargin - Start;
                }
                return std::min(View - ViewMargin - (Start + Length), 0.0f);
            };
            Pan({Shift(Rect.X, Rect.Width, ViewSize.X), Shift(Rect.Y, Rect.Height, ViewSize.Y)});
        }
    }

    void FWidgetDesigner::Layout()
    {
        if (Root == nullptr || Measurer == nullptr || LayoutState == State)
        {
            return;
        }
        LayoutState = State;
        const FWidgetContext Context{Theme, *Measurer, ScreenSize, 1.0f, 1.0f};
        Root->Measure(Context, ScreenSize.X);
        Root->Arrange(Context, {0.0f, 0.0f, ScreenSize.X, ScreenSize.Y});
    }

    void FWidgetDesigner::Paint(Renderer::FUIDrawList& Out)
    {
        if (Root == nullptr || Measurer == nullptr)
        {
            return;
        }
        Layout();
        const FWidgetContext Context{Theme, *Measurer, ScreenSize, 1.0f, 1.0f};
        Root->Paint({Context, Out});
    }

    FWidgetRect FWidgetDesigner::GetDesignRect(const UWidget& Widget)
    {
        Layout();
        for (const UWidget* Current = &Widget; Current != nullptr; Current = Current->GetParent())
        {
            if (Current->Visibility == EWidgetVisibility::Collapsed)
            {
                return {};
            }
        }
        FWidgetRect Rect = FWidgetNavigator::GetVisibleRect(Widget);
        const FWidgetRect Full = Widget.GetGeometry();
        if (Rect.IsEmpty() && !Full.IsEmpty())
        {
            return {}; // desplazado fuera de su ScrollBox
        }
        Rect = Rect.IsEmpty() ? Full : Rect;
        Rect.Width = std::max(Rect.Width, MinVisible);
        Rect.Height = std::max(Rect.Height, MinVisible);
        return Rect;
    }

    UWidget* FWidgetDesigner::HitTest(FVector2 Point)
    {
        if (Root == nullptr || Point.X < 0.0f || Point.Y < 0.0f || Point.X >= ScreenSize.X || Point.Y >= ScreenSize.Y)
        {
            return nullptr;
        }
        // En orden de lectura, el último que lo contiene es el más interior y el que se pinta encima.
        UWidget* Found = Root;
        ForEachWidget(*Root,
                      [&](UWidget& Widget)
                      {
                          if (Widget.GetParent() != nullptr && GetDesignRect(Widget).Contains(Point))
                          {
                              Found = &Widget;
                          }
                      });
        return Found;
    }

    // --- Ratón ------------------------------------------------------------------------------------

    EDesignHandle FWidgetDesigner::HitHandle(FVector2 Pixels)
    {
        const UWidget* const Widget = GetSelected();
        if (Widget == nullptr || !CanResize())
        {
            return EDesignHandle::None;
        }
        const FWidgetRect Rect = ToScreen(GetDesignRect(*Widget));
        // La más cercana de las que alcanza: en un control bajo, sus zonas se pisan y ninguna debe tapar a otra.
        // Hacia dentro llegan como mucho a un tercio del widget: por pequeño que sea, el centro siempre lo mueve.
        const float Reach = GetHandlePixels();
        const float InsideX = std::min(Reach, Rect.Width / 3.0f);
        const float InsideY = std::min(Reach, Rect.Height / 3.0f);
        struct FHandleZone
        {
            FVector2 Point;
            EDesignHandle Handle;
            float InsideX;
            float InsideY;
        };
        const FHandleZone Handles[] = {{{Rect.Right(), Rect.Bottom()}, EDesignHandle::Corner, InsideX, InsideY},
                                       {{Rect.Right(), Rect.Center().Y}, EDesignHandle::Right, InsideX, Reach},
                                       {{Rect.Center().X, Rect.Bottom()}, EDesignHandle::Bottom, Reach, InsideY}};
        EDesignHandle Best = EDesignHandle::None;
        float BestDistance = 0.0f;
        for (const FHandleZone& Zone : Handles)
        {
            const float X = Pixels.X - Zone.Point.X;
            const float Y = Pixels.Y - Zone.Point.Y;
            const float Distance = std::abs(X) + std::abs(Y);
            if (X >= -Zone.InsideX && X <= Reach && Y >= -Zone.InsideY && Y <= Reach && (Best == EDesignHandle::None || Distance < BestDistance))
            {
                Best = Zone.Handle;
                BestDistance = Distance;
            }
        }
        return Best;
    }

    void FWidgetDesigner::MouseDown(FVector2 Pixels)
    {
        CancelGesture();
        Message = FString();
        if (Root == nullptr)
        {
            return;
        }
        Gesture.Handle = HitHandle(Pixels);
        Gesture.Start = ToDesign(Pixels);
        if (Gesture.Handle == EDesignHandle::None)
        {
            UWidget* const Hit = HitTest(Gesture.Start);
            const UWidget* const Current = GetSelected();
            if (Hit == nullptr)
            {
                return;
            }
            // Con un panel elegido, arrastrar desde uno de sus hijos arrastra el panel. Un clic sin mover elige al hijo.
            const bool bKeep = Current != nullptr && Current != Root && Current != Hit && IsInside(*Hit, *Current);
            Gesture.ClickSelect = Hit->GetName();
            if (!bKeep)
            {
                Select(Hit->GetName());
            }
        }
        Gesture.Kind = EGesture::Press;
        Gesture.Rect = GetDesignRect(*GetSelected());
        Gesture.Grab = Gesture.Start - FVector2(Gesture.Rect.X, Gesture.Rect.Y);
    }

    void FWidgetDesigner::BeginCreate(const UClass& Class)
    {
        CancelGesture();
        Message = FString();
        if (Root != nullptr)
        {
            Gesture.Kind = EGesture::Create;
            Gesture.Class = &Class;
            Gesture.Rect = {0.0f, 0.0f, 120.0f, Theme.MinTargetSize};
        }
    }

    std::optional<FDesignDrop> FWidgetDesigner::FindDrop(FVector2 Point)
    {
        UWidget* const Moving = Gesture.Kind == EGesture::Move ? GetSelected() : nullptr;
        UPanelWidget* Panel = nullptr;
        if (Point.X < 0.0f || Point.Y < 0.0f || Point.X >= ScreenSize.X || Point.Y >= ScreenSize.Y)
        {
            return std::nullopt;
        }
        ForEachWidget(*Root,
                      [&](UWidget& Widget)
                      {
                          auto* const Candidate = Cast<UPanelWidget>(&Widget);
                          if (Candidate != nullptr && (Moving == nullptr || !IsInside(Widget, *Moving)) && GetDesignRect(Widget).Contains(Point))
                          {
                              Panel = Candidate;
                          }
                      });
        if (Panel == nullptr)
        {
            return std::nullopt;
        }
        FDesignDrop Result;
        Result.Panel = Panel->GetName();
        Result.bCanvas = Panel->IsA<UCanvasPanel>();
        const FWidgetRect Area = GetContentRect(*Panel);
        if (Result.bCanvas)
        {
            const FVector2 Raw = Point - Gesture.Grab - FVector2(Area.X, Area.Y);
            Result.TopLeft = {std::clamp(Snap(Raw.X, SnapStep), 0.0f, std::max(Area.Width - Gesture.Rect.Width, 0.0f)),
                              std::clamp(Snap(Raw.Y, SnapStep), 0.0f, std::max(Area.Height - Gesture.Rect.Height, 0.0f))};
            Result.Marker = {Area.X + Result.TopLeft.X, Area.Y + Result.TopLeft.Y, Gesture.Rect.Width, Gesture.Rect.Height};
            // Dentro del mismo Canvas conserva su puesto: el orden de lectura no cambia por moverlo.
            Result.Index = Moving != nullptr && Moving->GetParent() == Panel ? Panel->GetChildIndex(Moving) : Panel->GetChildCount();
            return Result;
        }
        const bool bHorizontal = Panel->IsA<UHorizontalBox>();
        Result.Index = Panel->GetChildCount();
        float Line = bHorizontal ? Area.X : Area.Y;
        for (int32 Index = 0; Index < Panel->GetChildCount(); ++Index)
        {
            const UWidget* const Child = Panel->GetChildAt(Index);
            if (Child == nullptr || Child == Moving)
            {
                continue;
            }
            const FWidgetRect Rect = GetDesignRect(*Child);
            if (Rect.IsEmpty())
            {
                continue;
            }
            if (bHorizontal ? Point.X < Rect.Center().X : Point.Y < Rect.Center().Y)
            {
                Result.Index = Index;
                Line = bHorizontal ? Rect.X : Rect.Y;
                break;
            }
            Line = bHorizontal ? Rect.Right() : Rect.Bottom();
        }
        Result.Marker = bHorizontal ? FWidgetRect{Line - 2.0f, Area.Y, 4.0f, std::max(Area.Height, MinVisible)}
                                    : FWidgetRect{Area.X, Line - 2.0f, std::max(Area.Width, MinVisible), 4.0f};
        return Result;
    }

    bool FWidgetDesigner::MouseMove(FVector2 Pixels)
    {
        const FVector2 Point = ToDesign(Pixels);
        if (Gesture.Kind == EGesture::Press)
        {
            const FVector2 Moved = (Point - Gesture.Start) * GetScale();
            if (std::max(std::fabs(Moved.X), std::fabs(Moved.Y)) < DragThreshold || (Gesture.Handle == EDesignHandle::None && GetSelected() == Root))
            {
                return false;
            }
            Gesture.Kind = Gesture.Handle != EDesignHandle::None ? EGesture::Resize : EGesture::Move;
        }
        if (Gesture.Kind == EGesture::Resize)
        {
            FWidgetRect Ghost = Gesture.Rect;
            if (Gesture.Handle != EDesignHandle::Bottom)
            {
                Ghost.Width = std::max(Snap(Gesture.Rect.Width + Point.X - Gesture.Start.X, SnapStep), MinSize);
            }
            if (Gesture.Handle != EDesignHandle::Right)
            {
                Ghost.Height = std::max(Snap(Gesture.Rect.Height + Point.Y - Gesture.Start.Y, SnapStep), MinSize);
            }
            ResizeGhost = Ghost;
            return true;
        }
        if (Gesture.Kind == EGesture::Move || Gesture.Kind == EGesture::Create)
        {
            Drop = FindDrop(Point);
            return true;
        }
        return false;
    }

    bool FWidgetDesigner::MouseUp(FVector2 Pixels)
    {
        MouseMove(Pixels);
        const FGesture Done = std::exchange(Gesture, {});
        const std::optional<FDesignDrop> Place = std::exchange(Drop, std::nullopt);
        const std::optional<FWidgetRect> Ghost = std::exchange(ResizeGhost, std::nullopt);
        switch (Done.Kind)
        {
        case EGesture::None: return false;
        case EGesture::Press:
            if (!Done.ClickSelect.IsNone())
            {
                Select(Done.ClickSelect);
            }
            if (Message.IsEmpty() && GetSelected() != nullptr)
            {
                Message = DescribeShort(*GetSelected()); // clic en lo que ya estaba elegido
            }
            return true;
        case EGesture::Resize:
        {
            if (!Ghost)
            {
                return false;
            }
            // El eje que no se arrastra se queda con su medida exacta, sin ajustarla a la rejilla.
            const UWidget* const Widget = GetSelected();
            const auto* const Image = CanMoveFreely() ? nullptr : dynamic_cast<const UImage*>(Widget);
            FVector2 Size = Image != nullptr ? FVector2(Image->Size) : FVector2(Widget->GetGeometry().Width, Widget->GetGeometry().Height);
            Size.X = Done.Handle != EDesignHandle::Bottom ? Ghost->Width : Size.X;
            Size.Y = Done.Handle != EDesignHandle::Right ? Ghost->Height : Size.Y;
            ApplySize(Size, FormatText(FARO_TEXT("Editor", "DisPasoTamano", "Cambiar el tamaño de {}"), Selected), false);
            return true;
        }
        case EGesture::Move:
        case EGesture::Create:
        {
            auto* const Panel = Place ? Cast<UPanelWidget>(FindWidgetByName(*Root, Place->Panel)) : nullptr;
            if (Panel == nullptr)
            {
                Message = FARO_TEXT("Editor", "DisSoltarFuera", "Se ha soltado fuera de la pantalla del juego: no ha cambiado nada.").ToString();
                return true;
            }
            const std::optional<FVector2> Corner = Place->bCanvas ? std::optional(Place->TopLeft) : std::nullopt;
            Done.Kind == EGesture::Create ? Insert(*Done.Class, *Panel, Place->Index, Corner) : MoveTo(*GetSelected(), *Panel, Place->Index, Corner);
            return true;
        }
        }
        return false;
    }

    bool FWidgetDesigner::CancelGesture()
    {
        const bool bDragging = IsDragging();
        Gesture = {};
        Drop.reset();
        ResizeGhost.reset();
        return bDragging;
    }

    // --- Descripción ------------------------------------------------------------------------------

    FString FWidgetDesigner::DescribeShort(const UWidget& Widget)
    {
        FString Result = FString::Printf("{}, {}", Widget.GetName(), TypeName(Widget));
        if (const FString Name = Widget.GetAccessibleName(); !Name.IsEmpty())
        {
            Result += FString::Printf(", «{}»", Name);
        }
        if (Widget.Visibility != EWidgetVisibility::Visible)
        {
            Result += FString(", ") + FARO_TEXT("Editor", "DisOculto", "oculto").ToString();
        }
        if (!Widget.bEnabled)
        {
            Result += FString(", ") + FARO_TEXT("Widgets", "NoDisponible", "no disponible").ToString();
        }
        return Result;
    }

    FString FWidgetDesigner::DescribePlace(const UWidget& Widget)
    {
        const UPanelWidget* const Panel = Widget.GetParent();
        if (Panel == nullptr)
        {
            return FARO_TEXT("Editor", "DisEsRaiz", "el panel de fuera, que ocupa toda la pantalla.").ToString();
        }
        FString Result = FormatText(FARO_TEXT("Editor", "DisLugar", "en {}, {} de {}."), Panel->GetName(), Panel->GetChildIndex(&Widget) + 1, Panel->GetChildCount());
        const FWidgetRect Rect = GetDesignRect(Widget);
        if (Rect.IsEmpty())
        {
            return Result + FString(" ") + FARO_TEXT("Editor", "DisNoSeVe", "Ahora no se ve en el lienzo.").ToString();
        }
        if (Panel->IsA<UCanvasPanel>())
        {
            const FWidgetRect Area = GetContentRect(*Panel);
            Result += FString(" ") + FormatText(FARO_TEXT("Editor", "DisPosicion", "A {} del borde izquierdo y {} del de arriba."), Round(Rect.X - Area.X), Round(Rect.Y - Area.Y));
        }
        return Result;
    }

    FString FWidgetDesigner::Describe(const UWidget& Widget) { return FString::Printf("{}, {}", DescribeShort(Widget), DescribeDetails(Widget)); }

    FString FWidgetDesigner::DescribeDetails(const UWidget& Widget)
    {
        FString Result = DescribePlace(Widget);
        if (const FWidgetRect Rect = GetDesignRect(Widget); !Rect.IsEmpty())
        {
            Result += FString(" ") + FormatText(FARO_TEXT("Editor", "DisTamano", "{} de ancho por {} de alto."), Round(Widget.GetGeometry().Width), Round(Widget.GetGeometry().Height));
        }
        for (const Scripting::FWidgetEventInfo& Event : Scripting::GetWidgetEvents(Widget))
        {
            const FName Target = GetBinding(Widget.GetName(), Event.Name);
            Result += FString(" ") + (Target.IsNone() ? FormatText(FARO_TEXT("Editor", "DisEventoLibre", "{}: nada."), Event.Label)
                                                      : FormatText(FARO_TEXT("Editor", "DisEventoEnlazado", "{}: evento {} del grafo."), Event.Label, Target));
        }
        if (const FString Problem = GetWidgetAccessibilityProblem(Widget); !Problem.IsEmpty())
        {
            Result += FString(" ") + Problem;
        }
        return Result;
    }

    FString FWidgetDesigner::DescribeDocument() const
    {
        const auto Count = static_cast<int32>(GetRows().size());
        return Count == 1 ? FARO_TEXT("Editor", "DisVacia", "Interfaz vacía: solo tiene el Canvas.").ToString()
                          : FormatText(FARO_TEXT("Editor", "DisCuenta", "Interfaz con {} widgets. Elegido: {}."), Count,
                                       GetSelected() != nullptr ? DescribeShort(*GetSelected()) : FString());
    }
}
