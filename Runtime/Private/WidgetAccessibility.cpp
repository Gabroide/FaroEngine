// WidgetAccessibility.cpp — ver WidgetAccessibility.h.
#include "WidgetAccessibility.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"

namespace Faro
{
    using namespace AccessibilityKit;

    namespace
    {
        constexpr int32 OptionBits = 16;

        [[nodiscard]] EElementRole ToElementRole(EWidgetRole Role)
        {
            switch (Role)
            {
            case EWidgetRole::Button: return EElementRole::Button;
            case EWidgetRole::Text: return EElementRole::Text;
            case EWidgetRole::Image: return EElementRole::Image;
            case EWidgetRole::Slider: return EElementRole::Slider;
            case EWidgetRole::CheckBox: return EElementRole::CheckBox;
            case EWidgetRole::ComboBox: return EElementRole::ComboBox;
            case EWidgetRole::ProgressBar: return EElementRole::ProgressBar;
            case EWidgetRole::ScrollArea: return EElementRole::ScrollArea;
            default: return EElementRole::Group;
            }
        }
    }

    // --- Identificadores ------------------------------------------------------------------------

    uint64 FWidgetElementSource::GetId(UWidget& Widget)
    {
        // Lineal a propósito: una pantalla tiene decenas de widgets.
        for (size_t Index = 0; Index < Known.size(); ++Index)
        {
            if (Known[Index].Get() == &Widget)
            {
                return (static_cast<uint64>(Index) + 1) << OptionBits;
            }
        }
        Known.emplace_back(&Widget);
        return static_cast<uint64>(Known.size()) << OptionBits;
    }

    FWidgetElementSource::FTarget FWidgetElementSource::Resolve(uint64 Id) const
    {
        const uint64 Number = Id >> OptionBits;
        const int32 Option = static_cast<int32>(Id & ((1u << OptionBits) - 1)) - 1;
        UWidget* const Widget = Number > 0 && Number <= Known.size() ? Known[static_cast<size_t>(Number) - 1].Get() : nullptr;
        if (Widget == nullptr || !IsExposed(*Widget) || !Widget->IsVisibleInTree())
        {
            return {};
        }
        const UWidget* Top = Widget;
        while (const UWidget* const Parent = Top->GetParent())
        {
            Top = Parent;
        }
        if (Top != Navigator.GetRoot() && Top != Overlay.Get())
        {
            return {}; // la pantalla está cerrada
        }
        if (Option >= 0)
        {
            const UComboBox* const Combo = Cast<UComboBox>(Widget);
            if (Combo == nullptr || !Combo->IsOpen() || Option >= static_cast<int32>(Combo->Options.size()))
            {
                return {};
            }
        }
        return {Widget, Option};
    }

    // --- Árbol ----------------------------------------------------------------------------------

    bool FWidgetElementSource::IsExposed(const UWidget& Widget)
    {
        if (Widget.bDecorative)
        {
            return false;
        }
        const EWidgetRole Role = Widget.GetRole();
        const bool bOnlyPlaces = Role == EWidgetRole::None || Role == EWidgetRole::Panel || Role == EWidgetRole::Text;
        return !bOnlyPlaces || !Widget.GetAccessibleName().IsEmpty();
    }

    void FWidgetElementSource::AddExposed(UWidget& Widget, TArray<uint64>& Out)
    {
        if (Widget.Visibility != EWidgetVisibility::Visible)
        {
            return;
        }
        if (IsExposed(Widget))
        {
            Out.push_back(GetId(Widget));
            return;
        }
        for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
        {
            if (UWidget* const Child = Widget.GetChildAt(Index))
            {
                AddExposed(*Child, Out);
            }
        }
    }

    TArray<uint64> FWidgetElementSource::GetElementChildren(uint64 Parent)
    {
        TArray<uint64> Result;
        if (Parent == 0)
        {
            if (UWidget* const Root = Navigator.GetRoot())
            {
                AddExposed(*Root, Result);
            }
            if (UWidget* const Loose = Overlay.Get())
            {
                AddExposed(*Loose, Result);
            }
            return Result;
        }
        const FTarget Target = Resolve(Parent);
        if (Target.Widget == nullptr || Target.Option >= 0)
        {
            return Result;
        }
        if (const UComboBox* const Combo = Cast<UComboBox>(Target.Widget))
        {
            for (size_t Index = 0; Combo->IsOpen() && Index < Combo->Options.size(); ++Index)
            {
                Result.push_back(Parent + Index + 1);
            }
            return Result;
        }
        for (int32 Index = 0; Index < Target.Widget->GetChildCount(); ++Index)
        {
            if (UWidget* const Child = Target.Widget->GetChildAt(Index))
            {
                AddExposed(*Child, Result);
            }
        }
        return Result;
    }

    uint64 FWidgetElementSource::GetElementParent(uint64 Id)
    {
        const FTarget Target = Resolve(Id);
        if (Target.Widget == nullptr)
        {
            return 0;
        }
        if (Target.Option >= 0)
        {
            return GetId(*Target.Widget);
        }
        for (UWidget* Parent = Target.Widget->GetParent(); Parent != nullptr; Parent = Parent->GetParent())
        {
            if (IsExposed(*Parent))
            {
                return GetId(*Parent);
            }
        }
        return 0;
    }

    void FWidgetElementSource::SetRect(const FWidgetRect& Full, const FWidgetRect& Visible, FElementInfo& Out) const
    {
        const auto ToScreen = [this](const FWidgetRect& Rect)
        { return FWidgetRect{Origin.X + Rect.X * Scale, Origin.Y + Rect.Y * Scale, Rect.Width * Scale, Rect.Height * Scale}; };
        const FWidgetRect Seen = Clip ? ToScreen(Visible).Intersect(*Clip) : ToScreen(Visible);
        Out.bOnScreen = !Visible.IsEmpty() && !Seen.IsEmpty();
        const FWidgetRect Rect = Out.bOnScreen ? Seen : ToScreen(Full);
        Out.Left = static_cast<double>(Rect.X);
        Out.Top = static_cast<double>(Rect.Y);
        Out.Width = static_cast<double>(Rect.Width);
        Out.Height = static_cast<double>(Rect.Height);
    }

    bool FWidgetElementSource::GetElementInfo(uint64 Id, FElementInfo& OutInfo)
    {
        const FTarget Target = Resolve(Id);
        if (Target.Widget == nullptr)
        {
            return false;
        }
        OutInfo = FElementInfo();
        UWidget& Widget = *Target.Widget;
        const UComboBox* const Combo = Cast<UComboBox>(&Widget);
        OutInfo.bEnabled = Widget.IsEnabledInTree();
        if (Target.Option >= 0)
        {
            OutInfo.Role = EElementRole::ListItem;
            OutInfo.Name = Combo->Options[static_cast<size_t>(Target.Option)].ToString();
            OutInfo.bFocusable = true;
            OutInfo.bSelected = Target.Option == Combo->GetSelectedIndex();
            OutInfo.Position = Target.Option + 1;
            OutInfo.SetSize = static_cast<int32>(Combo->Options.size());
            const FWidgetRect Rect = Combo->GetOptionRect(Target.Option);
            SetRect(Rect, Rect, OutInfo);
            return true;
        }

        OutInfo.Role = ToElementRole(Widget.GetRole());
        OutInfo.Name = Widget.GetAccessibleName();
        OutInfo.Description = Widget.AccessibleDescription.ToString();
        OutInfo.Value = Widget.GetValueText();
        OutInfo.bFocusable = Widget.CanTakeFocus();
        SetRect(Widget.GetGeometry(), FWidgetNavigator::GetVisibleRect(Widget), OutInfo);
        if (Combo != nullptr)
        {
            // Abierta, su texto sigue a la opción resaltada; aquí esa ya es un elemento con el foco.
            const int32 Selected = Combo->GetSelectedIndex();
            OutInfo.bExpanded = Combo->IsOpen();
            if (OutInfo.bExpanded && Selected >= 0 && Selected < static_cast<int32>(Combo->Options.size()))
            {
                OutInfo.Value = Combo->Options[static_cast<size_t>(Selected)].ToString();
            }
        }
        else if (const USlider* const Slider = Cast<USlider>(&Widget))
        {
            OutInfo.bHasRange = true;
            OutInfo.Minimum = static_cast<double>(Slider->MinValue);
            OutInfo.Maximum = static_cast<double>(Slider->MaxValue);
            OutInfo.Current = static_cast<double>(Slider->GetValue());
            OutInfo.Step = static_cast<double>(Slider->StepSize);
        }
        else if (const UProgressBar* const Bar = Cast<UProgressBar>(&Widget))
        {
            OutInfo.bReadOnly = true;
            OutInfo.bHasRange = Bar->ValueText.IsEmpty();
            OutInfo.Maximum = 100.0;
            OutInfo.Current = static_cast<double>(Bar->Percent) * 100.0;
        }
        else if (const UCheckBox* const Check = Cast<UCheckBox>(&Widget))
        {
            OutInfo.bChecked = Check->IsChecked();
        }
        else if (const UScrollBox* const Scroll = Cast<UScrollBox>(&Widget))
        {
            OutInfo.bScrollable = Scroll->CanScroll();
            OutInfo.ViewPercent = static_cast<double>(Scroll->GetViewFraction()) * 100.0;
            OutInfo.ScrollPercent = OutInfo.bScrollable ? static_cast<double>(Scroll->GetOffset() / Scroll->GetMaxOffset()) * 100.0 : 0.0;
        }
        return true;
    }

    uint64 FWidgetElementSource::GetFocusedElement()
    {
        UWidget* const Focus = Navigator.GetFocus();
        if (Focus == nullptr)
        {
            return 0;
        }
        const uint64 Id = GetId(*Focus);
        const UComboBox* const Combo = Cast<UComboBox>(Focus);
        const uint64 Option = Combo != nullptr ? static_cast<uint64>(Combo->GetHighlightedIndex() + 1) : 0;
        return Resolve(Id + Option).Widget != nullptr ? Id + Option : 0;
    }

    uint64 FWidgetElementSource::FindElementAt(double ScreenX, double ScreenY)
    {
        const FVector2 Point((static_cast<float>(ScreenX) - Origin.X) / Scale, (static_cast<float>(ScreenY) - Origin.Y) / Scale);
        // La lista desplegada está encima de todo.
        if (UComboBox* const Combo = Cast<UComboBox>(Navigator.GetFocus()); Combo != nullptr && Combo->GetPopupRect().Contains(Point))
        {
            for (int32 Index = 0; Index < static_cast<int32>(Combo->Options.size()); ++Index)
            {
                if (Combo->GetOptionRect(Index).Contains(Point))
                {
                    return GetId(*Combo) + static_cast<uint64>(Index) + 1;
                }
            }
        }
        const auto Find = [&](const auto& Self, uint64 Parent) -> uint64
        {
            TArray<uint64> Children = GetElementChildren(Parent);
            if (UWidget* const Loose = Overlay.Get(); Loose != nullptr && Parent == 0)
            {
                // Los subtítulos se pintan debajo del menú: donde se pisan, gana el menú.
                TArray<uint64> Under;
                AddExposed(*Loose, Under);
                std::rotate(Children.begin(), Children.end() - static_cast<std::ptrdiff_t>(Under.size()), Children.end());
            }
            for (auto It = Children.rbegin(); It != Children.rend(); ++It) // el último se pinta encima
            {
                const FTarget Target = Resolve(*It);
                if (Target.Widget != nullptr && Target.Option < 0 && FWidgetNavigator::GetVisibleRect(*Target.Widget).Contains(Point))
                {
                    const uint64 Inside = Self(Self, *It);
                    return Inside != 0 ? Inside : *It;
                }
            }
            return 0;
        };
        return Find(Find, 0);
    }

    // --- Acciones -------------------------------------------------------------------------------

    bool FWidgetElementSource::FocusElement(uint64 Id)
    {
        const FTarget Target = Resolve(Id);
        return Target.Widget != nullptr && Navigator.SetFocus(Target.Widget);
    }

    bool FWidgetElementSource::InvokeElement(uint64 Id)
    {
        const FTarget Target = Resolve(Id);
        const EWidgetRole Role = Target.Widget != nullptr ? Target.Widget->GetRole() : EWidgetRole::None;
        return (Role == EWidgetRole::Button || Role == EWidgetRole::CheckBox) &&
               Navigator.PerformOn(*Target.Widget, [&Target] { Target.Widget->HandleAction(EWidgetAction::Accept); });
    }

    bool FWidgetElementSource::SetElementNumber(uint64 Id, double Value)
    {
        USlider* const Slider = Cast<USlider>(Resolve(Id).Widget);
        return Slider != nullptr && Navigator.PerformOn(*Slider, [=] { Slider->SetValue(static_cast<float>(Value)); });
    }

    bool FWidgetElementSource::SetElementText(uint64 Id, const FString& Value)
    {
        UWidget* const Widget = Resolve(Id).Widget;
        if (UComboBox* const Combo = Cast<UComboBox>(Widget))
        {
            for (int32 Index = 0; Index < static_cast<int32>(Combo->Options.size()); ++Index)
            {
                if (Combo->Options[static_cast<size_t>(Index)].ToString() == Value)
                {
                    return Navigator.PerformOn(*Combo, [=] { Combo->ChooseOption(Index); });
                }
            }
            return false;
        }
        const USlider* const Slider = Cast<USlider>(Widget);
        if (Slider == nullptr)
        {
            return false;
        }
        const std::string Text(Value.View());
        char* End = nullptr;
        double Number = std::strtod(Text.c_str(), &End); // «4 píxeles»: basta con el número del principio
        if (End == Text.c_str())
        {
            return false;
        }
        const double Minimum = static_cast<double>(Slider->MinValue);
        const double Maximum = static_cast<double>(Slider->MaxValue);
        if (!Slider->FormatValue)
        {
            Number = Minimum + (Maximum - Minimum) * Number / 100.0; // se enseña como porcentaje del recorrido
        }
        return Number >= Minimum && Number <= Maximum && SetElementNumber(Id, Number);
    }

    bool FWidgetElementSource::SetElementExpanded(uint64 Id, bool bExpanded)
    {
        const FTarget Target = Resolve(Id);
        UComboBox* const Combo = Cast<UComboBox>(Target.Widget);
        if (Combo == nullptr || Target.Option >= 0)
        {
            return false;
        }
        return Combo->IsOpen() == bExpanded ||
               Navigator.PerformOn(*Combo, [=] { Combo->HandleAction(bExpanded ? EWidgetAction::Accept : EWidgetAction::Cancel); });
    }

    bool FWidgetElementSource::SelectElement(uint64 Id)
    {
        const FTarget Target = Resolve(Id);
        UComboBox* const Combo = Cast<UComboBox>(Target.Widget);
        return Combo != nullptr && Target.Option >= 0 && Navigator.PerformOn(*Combo, [&] { Combo->ChooseOption(Target.Option); });
    }

    bool FWidgetElementSource::ScrollElementTo(uint64 Id, double Percent)
    {
        UScrollBox* const Box = Cast<UScrollBox>(Resolve(Id).Widget);
        if (Box == nullptr || !Box->CanScroll())
        {
            return false;
        }
        Box->ScrollBy(static_cast<float>(Percent / 100.0) * Box->GetMaxOffset() - Box->GetOffset());
        return true;
    }

    bool FWidgetElementSource::ScrollElementIntoView(uint64 Id)
    {
        const UWidget* Target = Resolve(Id).Widget;
        bool bFound = false;
        for (UWidget* Parent = Target != nullptr ? Target->GetParent() : nullptr; Parent != nullptr; Parent = Parent->GetParent())
        {
            if (UScrollBox* const Box = Cast<UScrollBox>(Parent))
            {
                Box->ScrollIntoView(Target->GetGeometry(), 0.0f);
                Target = Box; // un ScrollBox dentro de otro: el de fuera enseña al de dentro
                bFound = true;
            }
        }
        return bFound;
    }
}
