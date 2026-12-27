// ControlWidgets.cpp — implementación de los widgets con contenido (ver ControlWidgets.h).
#include "UI/ControlWidgets.h"

#include <cmath>

namespace Faro
{
    FARO_IMPLEMENT_CLASS(ULabeledWidget);
    FARO_IMPLEMENT_CLASS(UButton);
    FARO_IMPLEMENT_CLASS(UTextBlock);
    FARO_IMPLEMENT_CLASS(UImage);
    FARO_IMPLEMENT_CLASS(USlider);
    FARO_IMPLEMENT_CLASS(UCheckBox);
    FARO_IMPLEMENT_CLASS(UComboBox);
    FARO_IMPLEMENT_CLASS(UProgressBar);

    namespace
    {
        // Medidas en unidades.
        constexpr float InnerPadding = 12.0f;
        constexpr float DefaultWidth = 260.0f;
        constexpr float SmallGap = 4.0f;
        constexpr float BoxSize = 24.0f;
        constexpr float ThumbWidth = 16.0f;
        constexpr float SliderHeight = 32.0f;
        constexpr float ProgressHeight = 20.0f;
        constexpr float ChevronSize = 12.0f;

        FString PercentText(float Fraction)
        {
            return FormatText(FARO_TEXT("Widgets", "Porcentaje", "{} %"), std::lround(FMath::Clamp(Fraction, 0.0f, 1.0f) * 100.0f));
        }

        // Etiqueta a la izquierda y valor a la derecha en la misma línea.
        struct FHeader
        {
            FVector2 LabelSize;
            FVector2 ValueSize;
            [[nodiscard]] float GetHeight() const { return FMath::Max(LabelSize.Y, ValueSize.Y); }
        };

        FHeader MeasureHeader(const FWidgetContext& Context, const FString& Label, const FString& Value, float Width)
        {
            FHeader Header;
            // El valor manda: es corto y es lo que cambia. La etiqueta se parte en el sitio que queda.
            Header.ValueSize = Context.Measure(Value, Context.TextStyle(0.0f, true), Width * 0.6f);
            Header.LabelSize = Context.Measure(Label, Context.TextStyle(), Width - Header.ValueSize.X - Context.Px(InnerPadding));
            return Header;
        }

        void PaintHeader(const FWidgetPaint& Out, const FWidgetRect& Rect, const FString& Label, const FString& Value, FColor Color)
        {
            const FWidgetContext& Context = Out.Context;
            const FHeader Header = MeasureHeader(Context, Label, Value, Rect.Width);
            const float Height = Header.GetHeight();
            Out.List.Text({Rect.X, Rect.Y, Rect.Width - Header.ValueSize.X - Context.Px(InnerPadding), Height}, Label, Context.TextStyle(), Color);
            Out.List.Text({Rect.Right() - Header.ValueSize.X, Rect.Y, Header.ValueSize.X, Height}, Value, Context.TextStyle(0.0f, true), Color,
                          Renderer::EUITextAlign::Right);
        }
    }

    // --- ULabeledWidget -----------------------------------------------------------------------

    FString ULabeledWidget::GetAccessibleName() const
    {
        return AccessibleName.IsEmpty() ? Label.ToString() : AccessibleName.ToString();
    }

    FColor ULabeledWidget::GetTextColor(const FWidgetPaint& Out) const
    {
        return IsEnabledInTree() ? Out.Context.Theme.Text : Out.Context.Theme.TextDisabled;
    }

    void ULabeledWidget::PaintFrame(const FWidgetPaint& Out, const FWidgetRect& Rect) const
    {
        const FWidgetContext& Context = Out.Context;
        const FWidgetTheme& Theme = Context.Theme;
        const float Radius = Context.Px(Theme.CornerRadius);
        const bool bPressed = Out.Pressed == this;
        const bool bHovered = Out.Hovered == this;
        const bool bUsable = IsEnabledInTree();
        Out.List.FillRect(Rect, bPressed ? Theme.FillPressed : bHovered ? Theme.FillHovered : Theme.Fill, Radius);
        Out.List.StrokeRect(Rect, bUsable ? Theme.Border : Theme.TextDisabled, Context.Px(bPressed ? 4.0f : bHovered ? 3.0f : 1.5f), Radius, !bUsable);
    }

    // --- UButton ------------------------------------------------------------------------------

    bool UButton::HandleAction(EWidgetAction Action)
    {
        if (Action != EWidgetAction::Accept)
        {
            return false;
        }
        OnClicked.Broadcast();
        return true;
    }

    void UButton::PointerUp(FVector2 Position, bool bInside)
    {
        static_cast<void>(Position);
        if (bInside)
        {
            OnClicked.Broadcast();
        }
    }

    FVector2 UButton::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Padding = 2.0f * Context.Px(InnerPadding);
        const FVector2 Text = Context.Measure(Label.ToString(), Context.TextStyle(), MaxWidth - Padding);
        return FVector2(Text.X + Padding, FMath::Max(Text.Y + Padding * 0.5f, Context.Px(Context.Theme.MinTargetSize)));
    }

    void UButton::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetContext& Context = Out.Context;
        PaintFrame(Out, GetGeometry());
        FWidgetRect Text = GetGeometry();
        Text.X += Context.Px(InnerPadding);
        Text.Width -= 2.0f * Context.Px(InnerPadding);
        if (Out.Pressed == this)
        {
            Text.Y += Context.Px(2.0f);
        }
        Out.List.Text(Text, Label.ToString(), Context.TextStyle(), GetTextColor(Out), Renderer::EUITextAlign::Center);
    }

    // --- UTextBlock ---------------------------------------------------------------------------

    FString UTextBlock::GetAccessibleName() const
    {
        return AccessibleName.IsEmpty() ? Text.ToString() : AccessibleName.ToString();
    }

    FVector2 UTextBlock::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        return Context.Measure(Text.ToString(), Context.TextStyle(TextSize, bBold), MaxWidth);
    }

    void UTextBlock::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetTheme& Theme = Out.Context.Theme;
        const FColor Normal = bCustomColor && !Theme.bHighContrast ? Color.ToFColor() : Theme.Text;
        Out.List.Text(GetGeometry(), Text.ToString(), Out.Context.TextStyle(TextSize, bBold), IsEnabledInTree() ? Normal : Theme.TextDisabled, Align);
    }

    // --- UImage -------------------------------------------------------------------------------

    FVector2 UImage::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Width = Context.Px(Size.X);
        const float Shrink = Width > MaxWidth ? MaxWidth / Width : 1.0f;
        return FVector2(Width * Shrink, Context.Px(Size.Y) * Shrink);
    }

    void UImage::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetRect& Area = GetGeometry();
        if (Texture == nullptr || !Texture->IsValid() || Area.IsEmpty())
        {
            return;
        }
        const float Width = static_cast<float>(Texture->GetWidth());
        const float Height = static_cast<float>(Texture->GetHeight());
        const float Scale = FMath::Min(Area.Width / Width, Area.Height / Height);
        const FVector2 Center = Area.Center();
        Out.List.Image({Center.X - Width * Scale * 0.5f, Center.Y - Height * Scale * 0.5f, Width * Scale, Height * Scale}, Texture);
    }

    // --- USlider ------------------------------------------------------------------------------

    float USlider::GetFraction() const noexcept
    {
        return MaxValue > MinValue ? FMath::Clamp((Value - MinValue) / (MaxValue - MinValue), 0.0f, 1.0f) : 0.0f;
    }

    void USlider::SetValue(float NewValue)
    {
        if (MaxValue <= MinValue)
        {
            return;
        }
        float Snapped = NewValue;
        if (StepSize > 0.0f)
        {
            Snapped = MinValue + std::round((NewValue - MinValue) / StepSize) * StepSize;
        }
        Snapped = FMath::Clamp(Snapped, MinValue, MaxValue);
        if (Snapped != Value)
        {
            Value = Snapped;
            OnValueChanged.Broadcast(Value);
        }
    }

    FString USlider::GetValueText() const
    {
        return FormatValue ? FormatValue(Value) : PercentText(GetFraction());
    }

    bool USlider::HandleAction(EWidgetAction Action)
    {
        const float Step = StepSize > 0.0f ? StepSize : (MaxValue - MinValue) * 0.05f;
        switch (Action)
        {
        // También en el tope: una pulsación de más no debe mandar el foco a otro sitio.
        case EWidgetAction::Left: SetValue(Value - Step); return true;
        case EWidgetAction::Right: SetValue(Value + Step); return true;
        case EWidgetAction::Home: SetValue(MinValue); return true;
        case EWidgetAction::End: SetValue(MaxValue); return true;
        default: return false;
        }
    }

    void USlider::PointerDown(FVector2 Position)
    {
        // La etiqueta también da el foco, pero solo el carril cambia el valor.
        if (Position.Y >= TrackRect.Y)
        {
            PointerDrag(Position);
        }
    }

    void USlider::PointerDrag(FVector2 Position)
    {
        if (TrackRect.Width > 0.0f)
        {
            SetValue(MinValue + FMath::Clamp((Position.X - TrackRect.X) / TrackRect.Width, 0.0f, 1.0f) * (MaxValue - MinValue));
        }
    }

    FVector2 USlider::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Width = FMath::Min(Context.Px(DefaultWidth), MaxWidth);
        return FVector2(Width, MeasureHeader(Context, Label.ToString(), GetValueText(), MaxWidth).GetHeight() + Context.Px(SmallGap + SliderHeight));
    }

    void USlider::OnArrange(const FWidgetContext& Context)
    {
        const FWidgetRect& Area = GetGeometry();
        const float Thumb = Context.Px(ThumbWidth);
        const float Height = Context.Px(SliderHeight);
        TrackRect = {Area.X + Thumb * 0.5f, Area.Bottom() - Height, FMath::Max(Area.Width - Thumb, 0.0f), Height};
    }

    void USlider::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetContext& Context = Out.Context;
        const FWidgetTheme& Theme = Context.Theme;
        PaintHeader(Out, GetGeometry(), Label.ToString(), GetValueText(), GetTextColor(Out));
        const float Groove = Context.Px(8.0f);
        const FWidgetRect Line{TrackRect.X, TrackRect.Center().Y - Groove * 0.5f, TrackRect.Width, Groove};
        const float X = TrackRect.X + TrackRect.Width * GetFraction();
        Out.List.FillRect(Line, Theme.Fill, Groove * 0.5f);
        Out.List.FillRect({Line.X, Line.Y, X - Line.X, Line.Height}, Theme.Accent, Groove * 0.5f);
        Out.List.StrokeRect(Line, Theme.Border, Context.Px(1.0f), Groove * 0.5f);
        const float Thumb = Context.Px(ThumbWidth);
        PaintFrame(Out, {X - Thumb * 0.5f, TrackRect.Y, Thumb, TrackRect.Height});
    }

    // --- UCheckBox ----------------------------------------------------------------------------

    void UCheckBox::SetChecked(bool bNewChecked)
    {
        if (bChecked != bNewChecked)
        {
            bChecked = bNewChecked;
            OnCheckedChanged.Broadcast(bChecked);
        }
    }

    FString UCheckBox::GetStateText() const
    {
        return (bChecked ? FARO_TEXT("Widgets", "Activada", "activada") : FARO_TEXT("Widgets", "Desactivada", "desactivada")).ToString();
    }

    bool UCheckBox::HandleAction(EWidgetAction Action)
    {
        if (Action != EWidgetAction::Accept)
        {
            return false;
        }
        SetChecked(!bChecked);
        return true;
    }

    void UCheckBox::PointerUp(FVector2 Position, bool bInside)
    {
        static_cast<void>(Position);
        if (bInside)
        {
            SetChecked(!bChecked);
        }
    }

    FVector2 UCheckBox::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Box = Context.Px(BoxSize + InnerPadding);
        const FVector2 Text = Context.Measure(Label.ToString(), Context.TextStyle(), MaxWidth - Box);
        return FVector2(Text.X + Box, FMath::Max(Text.Y, Context.Px(Context.Theme.MinTargetSize)));
    }

    void UCheckBox::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetContext& Context = Out.Context;
        const FWidgetRect& Area = GetGeometry();
        const float Size = Context.Px(BoxSize);
        const FWidgetRect Box{Area.X, Area.Center().Y - Size * 0.5f, Size, Size};
        PaintFrame(Out, Box);
        const FColor Color = GetTextColor(Out);
        if (bChecked)
        {
            const float Pen = Context.Px(3.0f);
            const FVector2 Corner(Box.X + Size * 0.42f, Box.Y + Size * 0.74f);
            Out.List.Line({Box.X + Size * 0.20f, Box.Y + Size * 0.52f}, Corner, Color, Pen);
            Out.List.Line(Corner, {Box.X + Size * 0.80f, Box.Y + Size * 0.26f}, Color, Pen);
        }
        const float Offset = Size + Context.Px(InnerPadding);
        Out.List.Text({Area.X + Offset, Area.Y, Area.Width - Offset, Area.Height}, Label.ToString(), Context.TextStyle(), Color);
    }

    // --- UComboBox ----------------------------------------------------------------------------

    void UComboBox::SetSelectedIndex(int32 Index)
    {
        if (Index != SelectedIndex && Index >= 0 && Index < static_cast<int32>(Options.size()))
        {
            SelectedIndex = Index;
            OnSelectionChanged.Broadcast(Index);
        }
    }

    void UComboBox::ChooseOption(int32 Index)
    {
        bOpen = false;
        SetSelectedIndex(Index);
    }

    FWidgetRect UComboBox::GetOptionRect(int32 Index) const
    {
        const int32 Row = Index - FirstVisible;
        if (!bOpen || Row < 0 || Row >= VisibleRows || Index >= static_cast<int32>(Options.size()))
        {
            return FWidgetRect();
        }
        return {PopupRect.X, PopupRect.Y + static_cast<float>(Row) * RowHeight, PopupRect.Width, RowHeight};
    }

    FString UComboBox::GetValueText() const
    {
        const int32 Index = bOpen ? HighlightedIndex : SelectedIndex;
        const int32 Count = static_cast<int32>(Options.size());
        if (Index < 0 || Index >= Count)
        {
            return FARO_TEXT("Widgets", "SinElegir", "sin elegir").ToString();
        }
        const FString Option = Options[static_cast<size_t>(Index)].ToString();
        // Abierta, la posición dice cuánto queda por recorrer.
        return bOpen ? FormatText(FARO_TEXT("Widgets", "OpcionDe", "{}, {} de {}"), Option, Index + 1, Count) : Option;
    }

    FString UComboBox::GetStateText() const
    {
        return (bOpen ? FARO_TEXT("Widgets", "Desplegada", "desplegada") : FARO_TEXT("Widgets", "Contraida", "contraída")).ToString();
    }

    void UComboBox::Open()
    {
        if (!Options.empty())
        {
            bOpen = true;
            Highlight(FMath::Max(SelectedIndex, 0));
        }
    }

    void UComboBox::Highlight(int32 Index)
    {
        HighlightedIndex = FMath::Clamp(Index, 0, static_cast<int32>(Options.size()) - 1);
        FirstVisible = FMath::Clamp(FirstVisible, HighlightedIndex - VisibleRows + 1, HighlightedIndex);
    }

    bool UComboBox::HandleAction(EWidgetAction Action)
    {
        if (!bOpen)
        {
            if (Action == EWidgetAction::Accept)
            {
                Open();
                return true;
            }
            return false;
        }
        switch (Action)
        {
        case EWidgetAction::Up: Highlight(HighlightedIndex - 1); return true;
        case EWidgetAction::Down: Highlight(HighlightedIndex + 1); return true;
        case EWidgetAction::PageUp: Highlight(HighlightedIndex - VisibleRows); return true;
        case EWidgetAction::PageDown: Highlight(HighlightedIndex + VisibleRows); return true;
        case EWidgetAction::Home: Highlight(0); return true;
        case EWidgetAction::End: Highlight(static_cast<int32>(Options.size()) - 1); return true;
        case EWidgetAction::Left:
        case EWidgetAction::Right: return true; // no hay nada a los lados mientras está abierta
        case EWidgetAction::Accept:
            bOpen = false;
            SetSelectedIndex(HighlightedIndex);
            return true;
        case EWidgetAction::Cancel: bOpen = false; return true;
        default: return false; // Tab: la navegación la cierra y sigue
        }
    }

    void UComboBox::PointerUp(FVector2 Position, bool bInside)
    {
        static_cast<void>(Position);
        if (bInside && !bOpen)
        {
            Open();
        }
    }

    FWidgetRect UComboBox::GetPopupRect() const { return bOpen ? PopupRect : FWidgetRect(); }

    int32 UComboBox::OptionAt(FVector2 Position) const
    {
        const int32 Row = FirstVisible + static_cast<int32>((Position.Y - PopupRect.Y) / FMath::Max(RowHeight, 1.0f));
        return PopupRect.Contains(Position) && !GetArrowsRect().Contains(Position) && Row < static_cast<int32>(Options.size()) ? Row : -1;
    }

    FWidgetRect UComboBox::GetArrowsRect() const
    {
        if (VisibleRows >= static_cast<int32>(Options.size()))
        {
            return FWidgetRect();
        }
        const float Width = FMath::Min(RowHeight, PopupRect.Width * 0.5f);
        return {PopupRect.Right() - Width, PopupRect.Y, Width, PopupRect.Height};
    }

    void UComboBox::PopupPointerMove(FVector2 Position)
    {
        if (const int32 Row = OptionAt(Position); Row >= 0)
        {
            Highlight(Row);
        }
    }

    void UComboBox::PopupPointerUp(FVector2 Position)
    {
        // Las flechas: quien usa un ratón sin rueda también llega a las opciones que no se ven.
        if (const FWidgetRect Arrows = GetArrowsRect(); Arrows.Contains(Position))
        {
            Highlight(Position.Y < Arrows.Center().Y ? FirstVisible - 1 : FirstVisible + VisibleRows);
            return;
        }
        if (const int32 Row = OptionAt(Position); Row >= 0)
        {
            bOpen = false;
            SetSelectedIndex(Row);
        }
    }

    void UComboBox::PopupWheel(float Notches)
    {
        Highlight(HighlightedIndex + (Notches > 0.0f ? -1 : 1));
    }

    FVector2 UComboBox::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const FVector2 Header = Context.Measure(Label.ToString(), Context.TextStyle(), MaxWidth);
        const float Line = Context.Measure("Ág", Context.TextStyle(), MaxWidth).Y;
        RowHeight = FMath::Max(Line + Context.Px(InnerPadding), Context.Px(Context.Theme.MinTargetSize));
        return FVector2(FMath::Min(FMath::Max(Context.Px(DefaultWidth), Header.X), MaxWidth), Header.Y + Context.Px(SmallGap) + RowHeight);
    }

    void UComboBox::OnArrange(const FWidgetContext& Context)
    {
        const FWidgetRect& Area = GetGeometry();
        BoxRect = {Area.X, Area.Bottom() - RowHeight, Area.Width, RowHeight};
        // La lista va debajo; si no cabe entera, donde haya más sitio, y con las filas que quepan.
        const float Below = Context.ViewSize.Y - BoxRect.Bottom();
        const float Above = BoxRect.Y;
        const int32 Count = FMath::Max(static_cast<int32>(Options.size()), 1);
        const bool bBelow = static_cast<float>(Count) * RowHeight <= Below || Below >= Above;
        VisibleRows = FMath::Clamp(static_cast<int32>((bBelow ? Below : Above) / RowHeight), 1, Count);
        const float Height = static_cast<float>(VisibleRows) * RowHeight;
        PopupRect = {BoxRect.X, bBelow ? BoxRect.Bottom() : BoxRect.Y - Height, BoxRect.Width, Height};
        FirstVisible = FMath::Clamp(FirstVisible, 0, Count - VisibleRows);
        if (bOpen)
        {
            Highlight(HighlightedIndex);
        }
    }

    void UComboBox::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetContext& Context = Out.Context;
        const FWidgetRect& Area = GetGeometry();
        const FColor Color = GetTextColor(Out);
        Out.List.Text({Area.X, Area.Y, Area.Width, BoxRect.Y - Area.Y - Context.Px(SmallGap)}, Label.ToString(), Context.TextStyle(), Color);
        PaintFrame(Out, BoxRect);
        const float Padding = Context.Px(InnerPadding);
        const float Chevron = Context.Px(ChevronSize);
        const FString Selected = SelectedIndex >= 0 && SelectedIndex < static_cast<int32>(Options.size())
                                     ? Options[static_cast<size_t>(SelectedIndex)].ToString()
                                     : FARO_TEXT("Widgets", "SinElegir", "sin elegir").ToString();
        Out.List.PushClip(BoxRect);
        Out.List.Text({BoxRect.X + Padding, BoxRect.Y, BoxRect.Width - 3.0f * Padding - Chevron, BoxRect.Height}, Selected, Context.TextStyle(0.0f, true), Color);
        Out.List.PopClip();
        // Flecha hacia abajo; hacia arriba si está abierta.
        const FVector2 Tip(BoxRect.Right() - Padding - Chevron * 0.5f, BoxRect.Center().Y + Chevron * (bOpen ? -0.25f : 0.25f));
        const float Base = Tip.Y + Chevron * (bOpen ? 0.5f : -0.5f);
        Out.List.Line({Tip.X - Chevron * 0.5f, Base}, Tip, Color, Context.Px(2.5f));
        Out.List.Line(Tip, {Tip.X + Chevron * 0.5f, Base}, Color, Context.Px(2.5f));
    }

    void UComboBox::PaintPopup(const FWidgetPaint& Out) const
    {
        if (!bOpen)
        {
            return;
        }
        const FWidgetContext& Context = Out.Context;
        const FWidgetTheme& Theme = Context.Theme;
        const float Padding = Context.Px(InnerPadding);
        const FWidgetRect Arrows = GetArrowsRect();
        Out.List.FillRect(PopupRect, Theme.Panel);
        Out.List.PushClip(PopupRect);
        for (int32 Row = 0; Row < VisibleRows && FirstVisible + Row < static_cast<int32>(Options.size()); ++Row)
        {
            const int32 Index = FirstVisible + Row;
            const FWidgetRect Cell{PopupRect.X, PopupRect.Y + static_cast<float>(Row) * RowHeight, PopupRect.Width - Arrows.Width, RowHeight};
            const bool bCurrent = Index == HighlightedIndex;
            const FColor Color = bCurrent ? Theme.AccentText : Theme.Text;
            if (bCurrent)
            {
                Out.List.FillRect(Cell, Theme.Accent);
                // Además del color, el marco de foco: es donde está el teclado.
                Out.List.StrokeRect(Cell.Inflate(-Context.Px(2.0f)), Theme.AccentText, Context.Px(Theme.GetFocusThickness()));
            }
            // La elegida lleva un punto cuadrado delante.
            const float Mark = Context.Px(8.0f);
            if (Index == SelectedIndex)
            {
                Out.List.FillRect({Cell.X + Padding, Cell.Center().Y - Mark * 0.5f, Mark, Mark}, Color);
            }
            Out.List.Text({Cell.X + 2.0f * Padding + Mark, Cell.Y, Cell.Width - 3.0f * Padding - Mark, Cell.Height}, Options[static_cast<size_t>(Index)].ToString(),
                          Context.TextStyle(0.0f, bCurrent), Color);
        }
        if (!Arrows.IsEmpty())
        {
            // Cada flecha solo se ve si por ese lado quedan opciones: así se sabe que hay más.
            const float Size = FMath::Min(Context.Px(ChevronSize), Arrows.Height * 0.25f);
            const auto Arrow = [&](float CenterY, float Sign)
            {
                const FVector2 Tip(Arrows.Center().X, CenterY + Sign * Size * 0.25f);
                Out.List.Line({Tip.X - Size * 0.5f, Tip.Y - Sign * Size * 0.5f}, Tip, Theme.Text, Context.Px(2.5f));
                Out.List.Line(Tip, {Tip.X + Size * 0.5f, Tip.Y - Sign * Size * 0.5f}, Theme.Text, Context.Px(2.5f));
            };
            if (FirstVisible > 0)
            {
                Arrow(Arrows.Y + Arrows.Height * 0.25f, -1.0f);
            }
            if (FirstVisible + VisibleRows < static_cast<int32>(Options.size()))
            {
                Arrow(Arrows.Y + Arrows.Height * 0.75f, 1.0f);
            }
            Out.List.Line({Arrows.X, Arrows.Y}, {Arrows.X, Arrows.Bottom()}, Theme.Border, Context.Px(1.5f));
        }
        Out.List.PopClip();
        Out.List.StrokeRect(PopupRect, Theme.Border, Context.Px(2.0f));
    }

    // --- UProgressBar -------------------------------------------------------------------------

    FString UProgressBar::GetValueText() const
    {
        return ValueText.IsEmpty() ? PercentText(Percent) : ValueText.ToString();
    }

    FVector2 UProgressBar::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        const float Width = FMath::Min(Context.Px(DefaultWidth), MaxWidth);
        return FVector2(Width, MeasureHeader(Context, Label.ToString(), GetValueText(), MaxWidth).GetHeight() + Context.Px(SmallGap + ProgressHeight));
    }

    void UProgressBar::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetContext& Context = Out.Context;
        const FWidgetTheme& Theme = Context.Theme;
        const FWidgetRect& Area = GetGeometry();
        PaintHeader(Out, Area, Label.ToString(), GetValueText(), GetTextColor(Out));
        const float Height = Context.Px(ProgressHeight);
        const FWidgetRect Bar{Area.X, Area.Bottom() - Height, Area.Width, Height};
        const FWidgetRect Inner = Bar.Inflate(-Context.Px(4.0f));
        Out.List.FillRect(Bar, Theme.Fill);
        Out.List.FillRect({Inner.X, Inner.Y, Inner.Width * FMath::Clamp(Percent, 0.0f, 1.0f), Inner.Height}, Theme.Accent);
        Out.List.StrokeRect(Bar, Theme.Border, Context.Px(1.5f));
    }
}
