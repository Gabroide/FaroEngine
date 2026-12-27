// Widget.cpp — implementación de UWidget, el tema y las comprobaciones (ver Widget.h).
#include "UI/Widget.h"

#include "UI/PanelWidgets.h"

namespace Faro
{
    FARO_IMPLEMENT_STRUCT(FWidgetPoint);
    FARO_IMPLEMENT_STRUCT(FWidgetSlot);
    FARO_IMPLEMENT_CLASS(UWidget);
    FARO_IMPLEMENT_ENUM(EWidgetRole);
    FARO_IMPLEMENT_ENUM(EWidgetVisibility);
    FARO_IMPLEMENT_ENUM(EWidgetAlign);

    FText GetWidgetRoleName(EWidgetRole Role)
    {
        switch (Role)
        {
        case EWidgetRole::Button: return FARO_TEXT("Widgets", "RolBoton", "botón");
        case EWidgetRole::Text: return FARO_TEXT("Widgets", "RolTexto", "texto");
        case EWidgetRole::Image: return FARO_TEXT("Widgets", "RolImagen", "imagen");
        case EWidgetRole::Slider: return FARO_TEXT("Widgets", "RolDeslizador", "control deslizante");
        case EWidgetRole::CheckBox: return FARO_TEXT("Widgets", "RolCasilla", "casilla");
        case EWidgetRole::ComboBox: return FARO_TEXT("Widgets", "RolLista", "lista desplegable");
        case EWidgetRole::ProgressBar: return FARO_TEXT("Widgets", "RolProgreso", "barra de progreso");
        case EWidgetRole::ScrollArea: return FARO_TEXT("Widgets", "RolDesplazable", "zona desplazable");
        case EWidgetRole::None:
        case EWidgetRole::Panel: break;
        }
        return FText();
    }

    // --- Tema ---------------------------------------------------------------------------------

    FColor FWidgetTheme::GetFocusOutlineColor() const noexcept
    {
        // Contra blanco o contra negro, todo color llega al menos a 4,5:1.
        const FLinearColor Ring = Focus.ToLinear();
        return FLinearColor::ContrastRatio(Ring, FLinearColor::Black) >= FLinearColor::ContrastRatio(Ring, FLinearColor::White) ? FColor::Black
                                                                                                                              : FColor::White;
    }

    FWidgetTheme FWidgetTheme::MakeHighContrast(FColor Window, FColor WindowText, FColor Highlight, FColor HighlightText, FColor GrayText)
    {
        FWidgetTheme Theme;
        Theme.bHighContrast = true;
        Theme.Panel = Window;
        Theme.Fill = Window;
        Theme.FillHovered = Window;
        Theme.FillPressed = Window;
        Theme.Text = WindowText;
        Theme.TextDisabled = GrayText;
        Theme.Border = WindowText;
        Theme.Accent = Highlight;
        Theme.AccentText = HighlightText;
        Theme.Focus = Highlight;
        return Theme;
    }

    Renderer::FUITextStyle FWidgetContext::TextStyle(float Units, bool bBold) const
    {
        Renderer::FUITextStyle Style;
        Style.Size = Px(Units > 0.0f ? Units : Theme.TextSize) * TextScale;
        Style.bBold = bBold;
        return Style;
    }

    FVector2 FWidgetContext::Measure(const FString& Text, const Renderer::FUITextStyle& Style, float MaxWidth) const
    {
        return Measurer.MeasureText(Text.View(), Style, FMath::Max(MaxWidth, 1.0f));
    }

    // --- Accesibilidad ------------------------------------------------------------------------

    FString FWidgetAccessibleInfo::ToSentence() const
    {
        FString Result;
        for (const FString* const Part : {&Name, &RoleName, &State, &Value})
        {
            if (!Part->IsEmpty())
            {
                Result += (Result.IsEmpty() ? FString() : FString(", ")) + *Part;
            }
        }
        if (!Result.IsEmpty() && !Result.EndsWith(".") && !Result.EndsWith("?") && !Result.EndsWith("!"))
        {
            Result += FString(".");
        }
        if (!Description.IsEmpty())
        {
            Result += (Result.IsEmpty() ? FString() : FString(" ")) + Description;
        }
        return Result;
    }

    FWidgetAccessibleInfo UWidget::GetAccessibleInfo() const
    {
        FWidgetAccessibleInfo Info;
        Info.Role = GetRole();
        Info.Name = GetAccessibleName();
        Info.RoleName = GetWidgetRoleName(Info.Role).ToString();
        Info.Description = AccessibleDescription.ToString();
        Info.Value = GetValueText();
        Info.State = GetStateText();
        if (!IsEnabledInTree())
        {
            Info.State += (Info.State.IsEmpty() ? FString() : FString(", ")) + FARO_TEXT("Widgets", "NoDisponible", "no disponible").ToString();
        }
        return Info;
    }

    FString GetWidgetAccessibilityProblem(const UWidget& Root)
    {
        const EWidgetRole Role = Root.GetRole();
        // Un panel sin nombre es normal: solo coloca. Lo que se usa o se mira, no.
        // Y un texto vacío no enseña nada: no hay nada que decir.
        const bool bNeedsName = Root.IsFocusable() || (Role != EWidgetRole::None && Role != EWidgetRole::Panel && Role != EWidgetRole::ScrollArea &&
                                                       Role != EWidgetRole::Text);
        if (bNeedsName && !Root.bDecorative && Root.GetAccessibleName().IsEmpty())
        {
            return FormatText(FARO_TEXT("Widgets", "SinNombre", "El widget {} ({}) no tiene nombre accesible: un lector no sabría decir qué es."),
                                             Root.GetName().ToString(), GetWidgetRoleName(Role));
        }
        if (Root.bDecorative && Root.IsFocusable())
        {
            return FormatText(FARO_TEXT("Widgets", "AdornoEnfocable", "El widget {} está marcado como adorno, pero recibe el foco."),
                              Root.GetName().ToString());
        }
        return FString();
    }

    void FindWidgetAccessibilityProblems(const UWidget& Root, TArray<FString>& OutProblems)
    {
        if (FString Problem = GetWidgetAccessibilityProblem(Root); !Problem.IsEmpty())
        {
            OutProblems.push_back(std::move(Problem));
        }
        for (int32 Index = 0; Index < Root.GetChildCount(); ++Index)
        {
            if (const UWidget* const Child = Root.GetChildAt(Index))
            {
                FindWidgetAccessibilityProblems(*Child, OutProblems);
            }
        }
    }

    // --- UWidget ------------------------------------------------------------------------------

    UPanelWidget* UWidget::GetParent() const { return static_cast<UPanelWidget*>(Parent.Get()); }

    UWidget* UWidget::GetChildAt(int32 Index) const
    {
        static_cast<void>(Index);
        return nullptr;
    }

    bool UWidget::IsVisibleInTree() const
    {
        for (const UWidget* Current = this; Current != nullptr; Current = Current->GetParent())
        {
            if (Current->Visibility != EWidgetVisibility::Visible)
            {
                return false;
            }
        }
        return true;
    }

    bool UWidget::IsEnabledInTree() const
    {
        for (const UWidget* Current = this; Current != nullptr; Current = Current->GetParent())
        {
            if (!Current->bEnabled)
            {
                return false;
            }
        }
        return true;
    }

    bool UWidget::HandleAction(EWidgetAction Action)
    {
        static_cast<void>(Action);
        return false;
    }

    void UWidget::PointerDown(FVector2 Position) { static_cast<void>(Position); }
    void UWidget::PointerDrag(FVector2 Position) { static_cast<void>(Position); }
    void UWidget::PointerUp(FVector2 Position, bool bInside)
    {
        static_cast<void>(Position);
        static_cast<void>(bInside);
    }
    void UWidget::PopupPointerMove(FVector2 Position) { static_cast<void>(Position); }
    void UWidget::PopupPointerUp(FVector2 Position) { static_cast<void>(Position); }
    void UWidget::PopupWheel(float Notches) { static_cast<void>(Notches); }

    FVector2 UWidget::Measure(const FWidgetContext& Context, float MaxWidth)
    {
        DesiredSize = Visibility == EWidgetVisibility::Collapsed ? FVector2() : OnMeasure(Context, FMath::Max(MaxWidth, 1.0f));
        return DesiredSize;
    }

    void UWidget::Arrange(const FWidgetContext& Context, const FWidgetRect& Rect)
    {
        Geometry = Rect;
        OnArrange(Context);
    }

    void UWidget::Paint(const FWidgetPaint& Out) const
    {
        if (Visibility == EWidgetVisibility::Visible)
        {
            OnPaint(Out);
        }
    }

    void UWidget::PaintPopup(const FWidgetPaint& Out) const { static_cast<void>(Out); }

    FVector2 UWidget::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        static_cast<void>(Context);
        static_cast<void>(MaxWidth);
        return FVector2();
    }

    void UWidget::OnArrange(const FWidgetContext& Context) { static_cast<void>(Context); }
    void UWidget::OnPaint(const FWidgetPaint& Out) const { static_cast<void>(Out); }
}
