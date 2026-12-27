// PanelWidgets.cpp — implementación de los paneles (ver PanelWidgets.h).
#include "UI/PanelWidgets.h"

#include <algorithm>
#include <cmath>

namespace Faro
{
    FARO_IMPLEMENT_CLASS(UPanelWidget);
    FARO_IMPLEMENT_CLASS(UCanvasPanel);
    FARO_IMPLEMENT_CLASS(UVerticalBox);
    FARO_IMPLEMENT_CLASS(UHorizontalBox);
    FARO_IMPLEMENT_CLASS(UScrollBox);

    namespace
    {
        constexpr float ScrollBarWidth = 16.0f;
        constexpr float ScrollLine = 48.0f; // lo que baja una flecha en un ScrollBox con el foco

        // Coloca algo de tamaño Desired en un tramo [Start, Start + Available].
        void AlignAxis(EWidgetAlign Align, float Available, float Desired, float& InOutStart, float& OutSize)
        {
            OutSize = Align == EWidgetAlign::Fill ? FMath::Max(Available, 0.0f) : FMath::Clamp(Desired, 0.0f, FMath::Max(Available, 0.0f));
            if (Align == EWidgetAlign::Center)
            {
                InOutStart += (Available - OutSize) * 0.5f;
            }
            else if (Align == EWidgetAlign::End)
            {
                InOutStart += Available - OutSize;
            }
        }

        // Coloca al hijo en su celda según su relleno y su alineación.
        void ArrangeInCell(const FWidgetContext& Context, UWidget& Child, const FWidgetRect& Cell)
        {
            const FWidgetRect Inner = Cell.Inflate(-Context.Px(Child.Slot.Padding));
            FWidgetRect Rect = Inner;
            AlignAxis(Child.Slot.HorizontalAlign, Inner.Width, Child.GetDesiredSize().X, Rect.X, Rect.Width);
            AlignAxis(Child.Slot.VerticalAlign, Inner.Height, Child.GetDesiredSize().Y, Rect.Y, Rect.Height);
            Child.Arrange(Context, Rect);
        }

        // Mide una columna y devuelve su tamaño, rellenos incluidos.
        FVector2 MeasureColumn(const FWidgetContext& Context, const TArray<UWidget*>& Children, float MaxWidth)
        {
            FVector2 Total;
            for (UWidget* const Child : Children)
            {
                const float Padding = 2.0f * Context.Px(Child->Slot.Padding);
                const FVector2 Size = Child->Measure(Context, MaxWidth - Padding);
                Total.X = FMath::Max(Total.X, Size.X + Padding);
                Total.Y += Size.Y + Padding;
            }
            return Total;
        }
    }

    // --- UPanelWidget -------------------------------------------------------------------------

    void UPanelWidget::InsertChild(UWidget* Child, int32 Index)
    {
        if (Child == nullptr)
        {
            return;
        }
        for (const UWidget* Current = this; Current != nullptr; Current = Current->GetParent())
        {
            if (Current == Child)
            {
                ensure(false && "Un widget no puede contenerse a sí mismo");
                return;
            }
        }
        if (Index < 0 || Index > GetChildCount())
        {
            Index = GetChildCount();
        }
        if (UPanelWidget* const Old = Child->GetParent())
        {
            if (Old == this && GetChildIndex(Child) < Index)
            {
                --Index; // al quitarlo, los de detrás se adelantan uno
            }
            Old->RemoveChild(Child);
        }
        Child->Parent = this;
        Children.insert(Children.begin() + Index, Child);
    }

    int32 UPanelWidget::GetChildIndex(const UWidget* Child) const
    {
        const auto Found = std::ranges::find(Children, Child);
        return Found != Children.end() ? static_cast<int32>(Found - Children.begin()) : -1;
    }

    void UPanelWidget::RemoveChild(UWidget* Child)
    {
        const auto Found = std::ranges::find(Children, Child);
        if (Child != nullptr && Found != Children.end())
        {
            Child->Parent = nullptr;
            Children.erase(Found);
        }
    }

    void UPanelWidget::ClearChildren()
    {
        for (UWidget* const Child : Children)
        {
            if (Child != nullptr)
            {
                Child->Parent = nullptr;
            }
        }
        Children.clear();
    }

    UWidget* UPanelWidget::GetChildAt(int32 Index) const
    {
        return Index >= 0 && Index < GetChildCount() ? Children[static_cast<size_t>(Index)] : nullptr;
    }

    void UPanelWidget::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObjects(Children);
    }

    TArray<UWidget*> UPanelWidget::GetLayoutChildren() const
    {
        TArray<UWidget*> Result;
        Result.reserve(Children.size());
        for (UWidget* const Child : Children)
        {
            if (Child != nullptr && Child->Visibility != EWidgetVisibility::Collapsed)
            {
                Result.push_back(Child);
            }
        }
        return Result;
    }

    FWidgetRect UPanelWidget::GetContentRect(const FWidgetContext& Context) const
    {
        FWidgetRect Rect = GetGeometry().Inflate(-Context.Px(ContentPadding));
        Rect.Width = FMath::Max(Rect.Width, 0.0f);
        Rect.Height = FMath::Max(Rect.Height, 0.0f);
        return Rect;
    }

    void UPanelWidget::PaintBackground(const FWidgetPaint& Out) const
    {
        if (bDrawBackground)
        {
            const FWidgetContext& Context = Out.Context;
            const float Radius = Context.Px(Context.Theme.CornerRadius);
            const bool bCustom = bCustomBackground && !Context.Theme.bHighContrast;
            Out.List.FillRect(GetGeometry(), bCustom ? BackgroundColor.ToFColor() : Context.Theme.Panel, Radius);
            Out.List.StrokeRect(GetGeometry(), Context.Theme.Border, Context.Px(2.0f), Radius);
        }
    }

    void UPanelWidget::OnPaint(const FWidgetPaint& Out) const
    {
        PaintBackground(Out);
        for (const UWidget* const Child : Children)
        {
            if (Child != nullptr)
            {
                Child->Paint(Out);
            }
        }
    }

    // --- UCanvasPanel -------------------------------------------------------------------------

    FVector2 UCanvasPanel::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        FVector2 Extent;
        for (UWidget* const Child : GetLayoutChildren())
        {
            const FWidgetSlot& ChildSlot = Child->Slot;
            const float Width = ChildSlot.Size.X > 0.0f ? FMath::Min(Context.Px(ChildSlot.Size.X), MaxWidth) : MaxWidth;
            const FVector2 Size = Child->Measure(Context, Width);
            Extent.X = FMath::Max(Extent.X, ChildSlot.Size.X > 0.0f ? Width : Size.X);
            Extent.Y = FMath::Max(Extent.Y, ChildSlot.Size.Y > 0.0f ? Context.Px(ChildSlot.Size.Y) : Size.Y);
        }
        return Extent;
    }

    void UCanvasPanel::OnArrange(const FWidgetContext& Context)
    {
        const FWidgetRect Area = GetContentRect(Context);
        for (UWidget* const Child : GetLayoutChildren())
        {
            const FWidgetSlot& ChildSlot = Child->Slot;
            FWidgetRect Rect;
            Rect.Width = FMath::Min(ChildSlot.Size.X > 0.0f ? Context.Px(ChildSlot.Size.X) : Child->GetDesiredSize().X, Area.Width);
            Rect.Height = FMath::Min(ChildSlot.Size.Y > 0.0f ? Context.Px(ChildSlot.Size.Y) : Child->GetDesiredSize().Y, Area.Height);
            const float Left = Area.Width * ChildSlot.Anchor.X + Context.Px(ChildSlot.Position.X) - Rect.Width * ChildSlot.Alignment.X;
            const float Top = Area.Height * ChildSlot.Anchor.Y + Context.Px(ChildSlot.Position.Y) - Rect.Height * ChildSlot.Alignment.Y;
            Rect.X = Area.X + FMath::Clamp(Left, 0.0f, Area.Width - Rect.Width);
            Rect.Y = Area.Y + FMath::Clamp(Top, 0.0f, Area.Height - Rect.Height);
            Child->Arrange(Context, Rect);
        }
    }

    // --- UVerticalBox -------------------------------------------------------------------------

    FVector2 UVerticalBox::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Padding = 2.0f * Context.Px(ContentPadding);
        return MeasureColumn(Context, GetLayoutChildren(), MaxWidth - Padding) + FVector2(Padding);
    }

    void UVerticalBox::OnArrange(const FWidgetContext& Context)
    {
        const TArray<UWidget*> Items = GetLayoutChildren();
        const FWidgetRect Area = GetContentRect(Context);
        // El ancho real puede ser menor que el de la medida: se repite para que el texto se parta bien.
        MeasureColumn(Context, Items, Area.Width);
        float Free = Area.Height;
        float TotalFill = 0.0f;
        for (const UWidget* const Child : Items)
        {
            TotalFill += FMath::Max(Child->Slot.Fill, 0.0f);
            if (Child->Slot.Fill <= 0.0f)
            {
                Free -= Child->GetDesiredSize().Y + 2.0f * Context.Px(Child->Slot.Padding);
            }
        }
        FWidgetRect Cell = Area;
        for (UWidget* const Child : Items)
        {
            Cell.Height = Child->Slot.Fill > 0.0f ? FMath::Max(Free, 0.0f) * Child->Slot.Fill / TotalFill
                                                  : Child->GetDesiredSize().Y + 2.0f * Context.Px(Child->Slot.Padding);
            ArrangeInCell(Context, *Child, Cell);
            Cell.Y += Cell.Height;
        }
    }

    // --- UHorizontalBox -----------------------------------------------------------------------

    namespace
    {
        // Mide una fila en Width y deja en OutWidths el ancho de cada celda. Primero los de ancho propio; lo que
        // sobra se reparte. Medir dos veces es barato: los textos ya medidos están en la caché.
        FVector2 MeasureRow(const FWidgetContext& Context, const TArray<UWidget*>& Items, float Width, TArray<float>& OutWidths)
        {
            OutWidths.assign(Items.size(), 0.0f);
            float Free = Width;
            float TotalFill = 0.0f;
            FVector2 Total;
            for (size_t Index = 0; Index < Items.size(); ++Index)
            {
                UWidget& Child = *Items[Index];
                const float Padding = 2.0f * Context.Px(Child.Slot.Padding);
                if (Child.Slot.Fill > 0.0f)
                {
                    TotalFill += Child.Slot.Fill;
                    continue;
                }
                const FVector2 Size = Child.Measure(Context, Free - Padding);
                OutWidths[Index] = Size.X + Padding;
                Free -= OutWidths[Index];
                Total.Y = FMath::Max(Total.Y, Size.Y + Padding);
                Total.X += OutWidths[Index];
            }
            for (size_t Index = 0; Index < Items.size(); ++Index)
            {
                UWidget& Child = *Items[Index];
                if (Child.Slot.Fill > 0.0f)
                {
                    const float Padding = 2.0f * Context.Px(Child.Slot.Padding);
                    OutWidths[Index] = FMath::Max(Free, 0.0f) * Child.Slot.Fill / TotalFill;
                    const FVector2 Size = Child.Measure(Context, OutWidths[Index] - Padding);
                    Total.Y = FMath::Max(Total.Y, Size.Y + Padding);
                    Total.X += Size.X + Padding;
                }
            }
            return Total;
        }
    }

    FVector2 UHorizontalBox::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Padding = 2.0f * Context.Px(ContentPadding);
        TArray<float> Widths;
        return MeasureRow(Context, GetLayoutChildren(), MaxWidth - Padding, Widths) + FVector2(Padding);
    }

    void UHorizontalBox::OnArrange(const FWidgetContext& Context)
    {
        const TArray<UWidget*> Items = GetLayoutChildren();
        const FWidgetRect Area = GetContentRect(Context);
        TArray<float> Widths;
        MeasureRow(Context, Items, Area.Width, Widths);
        FWidgetRect Cell = Area;
        for (size_t Index = 0; Index < Items.size(); ++Index)
        {
            Cell.Width = Widths[Index];
            ArrangeInCell(Context, *Items[Index], Cell);
            Cell.X += Cell.Width;
        }
    }

    // --- UScrollBox ---------------------------------------------------------------------------

    FString UScrollBox::GetValueText() const
    {
        if (!CanScroll())
        {
            return FString();
        }
        return FormatText(FARO_TEXT("Widgets", "Porcentaje", "{} %"), std::lround(Offset / GetMaxOffset() * 100.0f));
    }

    bool UScrollBox::IsFocusable() const
    {
        if (!CanScroll())
        {
            return false;
        }
        // ¿Hay algo enfocable dentro? Entonces el foco ya recorre el contenido.
        const auto HasFocusable = [](const auto& Self, const UWidget& Widget) -> bool
        {
            for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
            {
                const UWidget* const Child = Widget.GetChildAt(Index);
                if (Child != nullptr && Child->Visibility == EWidgetVisibility::Visible && Child->bEnabled &&
                    (Child->IsFocusable() || Self(Self, *Child)))
                {
                    return true;
                }
            }
            return false;
        };
        return !HasFocusable(HasFocusable, *this);
    }

    bool UScrollBox::HandleAction(EWidgetAction Action)
    {
        switch (Action)
        {
        // En el tope devuelven falso: la flecha pasa entonces al widget siguiente y no hay trampa.
        case EWidgetAction::Up: return ScrollBy(-ScrollLine);
        case EWidgetAction::Down: return ScrollBy(ScrollLine);
        case EWidgetAction::Home: ScrollBy(-GetMaxOffset()); return true;
        case EWidgetAction::End: ScrollBy(GetMaxOffset()); return true;
        default: return false;
        }
    }

    bool UScrollBox::ScrollBy(float Pixels)
    {
        const float Old = Offset;
        Offset = FMath::Clamp(Offset + Pixels, 0.0f, GetMaxOffset());
        return Offset != Old;
    }

    void UScrollBox::ScrollIntoView(const FWidgetRect& Target, float Margin)
    {
        const FWidgetRect& View = GetGeometry();
        const float Top = Target.Y - Margin - View.Y + ArrangedOffset;
        const float Bottom = Target.Bottom() + Margin - View.Y + ArrangedOffset;
        if (Bottom > Offset + ViewHeight)
        {
            Offset = Bottom - ViewHeight;
        }
        // Después, para que en lo que es más alto que la vista gane el principio.
        if (Top < Offset)
        {
            Offset = Top;
        }
        Offset = FMath::Clamp(Offset, 0.0f, GetMaxOffset());
    }

    FVector2 UScrollBox::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Padding = 2.0f * Context.Px(ContentPadding);
        const float Bar = Context.Px(ScrollBarWidth);
        return MeasureColumn(Context, GetLayoutChildren(), MaxWidth - Padding - Bar) + FVector2(Padding + Bar, Padding);
    }

    void UScrollBox::OnArrange(const FWidgetContext& Context)
    {
        const TArray<UWidget*> Items = GetLayoutChildren();
        const FWidgetRect& View = GetGeometry();
        const float Padding = Context.Px(ContentPadding);
        const float Bar = Context.Px(ScrollBarWidth);
        MinThumb = Context.Px(24.0f);
        // El sitio de la barra se reserva siempre: que aparezca no debe recolocar los textos.
        const float Width = FMath::Max(View.Width - 2.0f * Padding - Bar, 0.0f);
        ContentHeight = MeasureColumn(Context, Items, Width).Y + 2.0f * Padding;
        ViewHeight = View.Height;
        Offset = FMath::Clamp(Offset, 0.0f, GetMaxOffset());
        ArrangedOffset = Offset;
        BarRect = CanScroll() ? FWidgetRect{View.Right() - Bar, View.Y, Bar, View.Height} : FWidgetRect();
        FWidgetRect Cell{View.X + Padding, View.Y + Padding - Offset, Width, 0.0f};
        for (UWidget* const Child : Items)
        {
            Cell.Height = Child->GetDesiredSize().Y + 2.0f * Context.Px(Child->Slot.Padding);
            ArrangeInCell(Context, *Child, Cell);
            Cell.Y += Cell.Height;
        }
    }

    FWidgetRect UScrollBox::GetThumbRect() const
    {
        const float Height = FMath::Clamp(BarRect.Height * ViewHeight / FMath::Max(ContentHeight, 1.0f), FMath::Min(MinThumb, BarRect.Height), BarRect.Height);
        const float Fraction = GetMaxOffset() > 0.0f ? Offset / GetMaxOffset() : 0.0f;
        return {BarRect.X, BarRect.Y + (BarRect.Height - Height) * Fraction, BarRect.Width, Height};
    }

    void UScrollBox::PointerDown(FVector2 Position)
    {
        if (!BarRect.Contains(Position))
        {
            return;
        }
        const FWidgetRect Thumb = GetThumbRect();
        // Fuera del tirador, salta hasta allí; dentro, se agarra por donde se pulsó.
        DragOffset = Thumb.Contains(Position) ? Position.Y - Thumb.Y : Thumb.Height * 0.5f;
        PointerDrag(Position);
    }

    void UScrollBox::PointerDrag(FVector2 Position)
    {
        const float Travel = BarRect.Height - GetThumbRect().Height;
        if (Travel > 0.0f)
        {
            Offset = FMath::Clamp((Position.Y - DragOffset - BarRect.Y) / Travel, 0.0f, 1.0f) * GetMaxOffset();
        }
    }

    void UScrollBox::OnPaint(const FWidgetPaint& Out) const
    {
        PaintBackground(Out);
        Out.List.PushClip(GetGeometry());
        for (const UWidget* const Child : GetLayoutChildren())
        {
            // Lo que cae fuera no se manda a dibujar: una lista larga cuesta lo que se ve.
            if (!Child->GetGeometry().Intersect(GetGeometry()).IsEmpty())
            {
                Child->Paint(Out);
            }
        }
        Out.List.PopClip();
        if (!BarRect.IsEmpty())
        {
            const FWidgetContext& Context = Out.Context;
            const FWidgetTheme& Theme = Context.Theme;
            const float Radius = Context.Px(Theme.CornerRadius);
            Out.List.StrokeRect(BarRect, Theme.Border, Context.Px(1.0f), Radius);
            const bool bActive = Out.Hovered == this || Out.Pressed == this;
            Out.List.FillRect(GetThumbRect().Inflate(-Context.Px(bActive ? 1.0f : 3.0f)), Theme.Text, Radius);
        }
    }
}
