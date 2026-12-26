// WidgetNavigation.cpp — implementación de la navegación por foco (ver WidgetNavigation.h).
#include "UI/WidgetNavigation.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "UI/PanelWidgets.h"

FARO_DECLARE_LOG_CATEGORY(LogWidgets);
FARO_DEFINE_LOG_CATEGORY(LogWidgets, Log);

namespace Faro
{
    namespace
    {
        constexpr float StickPress = 0.5f;
        constexpr float StickRelease = 0.35f; // menor que StickPress: una palanca temblorosa no repite pulsaciones
        constexpr float ScrollStickDeadZone = 0.25f;
        constexpr float ScrollStickSpeed = 1200.0f; // píxeles por segundo a fondo
        constexpr float WheelStep = 80.0f;          // píxeles por muesca

        [[nodiscard]] bool Repeats(EWidgetAction Action)
        {
            return Action != EWidgetAction::None && Action != EWidgetAction::Accept && Action != EWidgetAction::Cancel &&
                   Action != EWidgetAction::Home && Action != EWidgetAction::End;
        }

        [[nodiscard]] UScrollBox* GetScrollParent(const UWidget& Widget)
        {
            for (UWidget* Current = Widget.GetParent(); Current != nullptr; Current = Current->GetParent())
            {
                if (UScrollBox* const Box = Cast<UScrollBox>(Current))
                {
                    return Box;
                }
            }
            return nullptr;
        }

        [[nodiscard]] bool IsInside(const UWidget& Widget, const UWidget& Ancestor)
        {
            for (const UWidget* Current = Widget.GetParent(); Current != nullptr; Current = Current->GetParent())
            {
                if (Current == &Ancestor)
                {
                    return true;
                }
            }
            return false;
        }

        // Recorre en el orden del árbol lo visible. Visit devuelve falso para no entrar en los hijos.
        template <typename TVisit>
        void Walk(UWidget& Widget, const TVisit& Visit)
        {
            if (Widget.Visibility != EWidgetVisibility::Visible || !Visit(Widget))
            {
                return;
            }
            for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
            {
                if (UWidget* const Child = Widget.GetChildAt(Index))
                {
                    Walk(*Child, Visit);
                }
            }
        }

        // Separación entre dos tramos; 0 si se solapan.
        [[nodiscard]] float Gap(float StartA, float EndA, float StartB, float EndB)
        {
            return FMath::Max(0.0f, FMath::Max(StartB - EndA, StartA - EndB));
        }
    }

    FWidgetRect FWidgetNavigator::GetVisibleRect(const UWidget& Widget)
    {
        FWidgetRect Rect = Widget.GetGeometry();
        for (const UScrollBox* Box = GetScrollParent(Widget); Box != nullptr; Box = GetScrollParent(*Box))
        {
            Rect = Rect.Intersect(Box->GetGeometry());
        }
        return Rect;
    }

    FWidgetNavigator::FWidgetNavigator()
    {
        constexpr FKey KeyPageUp{0x21};
        constexpr FKey KeyPageDown{0x22};
        constexpr FKey KeyEnd{0x23};
        constexpr FKey KeyHome{0x24};
        Bindings = {
            {EKeys::Tab, EWidgetAction::Next},
            {EKeys::Tab, EWidgetAction::Previous, true},
            {EKeys::Up, EWidgetAction::Up},
            {EKeys::Down, EWidgetAction::Down},
            {EKeys::Left, EWidgetAction::Left},
            {EKeys::Right, EWidgetAction::Right},
            {EKeys::Enter, EWidgetAction::Accept},
            {EKeys::SpaceBar, EWidgetAction::Accept},
            {EKeys::Escape, EWidgetAction::Cancel},
            {KeyHome, EWidgetAction::Home},
            {KeyEnd, EWidgetAction::End},
            {KeyPageUp, EWidgetAction::PageUp},
            {KeyPageDown, EWidgetAction::PageDown},
            {EKeys::GamepadDPadUp, EWidgetAction::Up},
            {EKeys::GamepadDPadDown, EWidgetAction::Down},
            {EKeys::GamepadDPadLeft, EWidgetAction::Left},
            {EKeys::GamepadDPadRight, EWidgetAction::Right},
            {EKeys::GamepadA, EWidgetAction::Accept},
            {EKeys::GamepadB, EWidgetAction::Cancel},
        };
    }

    void FWidgetNavigator::SetRoot(UWidget* NewRoot)
    {
        if (UWidget* const Old = Focus.Get())
        {
            Old->ClosePopup();
        }
        Root = NewRoot;
        Focus = nullptr;
        Hovered = nullptr;
        Pressed = nullptr;
        bPopupPressed = false;
        HeldKey = FKey();
        HeldAction = EWidgetAction::None;
        StickAction = EWidgetAction::None;
        bStickReady = false;
        if (NewRoot != nullptr)
        {
            TArray<FString> Problems;
            FindWidgetAccessibilityProblems(*NewRoot, Problems);
            for (const FString& Problem : Problems)
            {
                FARO_LOG(LogWidgets, Warning, "{}", Problem);
            }
            FocusFirst();
        }
    }

    // --- Foco ---------------------------------------------------------------------------------

    TArray<UWidget*> FWidgetNavigator::GatherFocusable() const
    {
        TArray<UWidget*> Result;
        if (UWidget* const Top = Root.Get())
        {
            Walk(*Top,
                 [&Result](UWidget& Widget)
                 {
                     if (Widget.CanTakeFocus())
                     {
                         Result.push_back(&Widget);
                     }
                     return true;
                 });
        }
        return Result;
    }

    bool FWidgetNavigator::SetFocus(UWidget* Widget)
    {
        if (Widget == nullptr || !Widget->CanTakeFocus())
        {
            return false;
        }
        UWidget* const Old = Focus.Get();
        if (Old == Widget)
        {
            return true;
        }
        if (Old != nullptr)
        {
            Old->ClosePopup();
        }
        Focus = Widget;
        bScrollPending = true;
        RememberValue();
        OnFocusChanged.Broadcast(Widget);
        return true;
    }

    void FWidgetNavigator::FocusFirst()
    {
        const TArray<UWidget*> All = GatherFocusable();
        if (!All.empty())
        {
            SetFocus(All.front());
        }
    }

    void FWidgetNavigator::ValidateFocus()
    {
        UWidget* const Current = Focus.Get();
        if (Current != nullptr && Current->CanTakeFocus())
        {
            return;
        }
        // Se ha ocultado o desactivado: al siguiente en el orden de lectura, no de vuelta al principio.
        UWidget* Next = nullptr;
        bool bPassed = Current == nullptr;
        if (UWidget* const Top = Root.Get())
        {
            const auto Visit = [&](const auto& Self, UWidget& Widget) -> void
            {
                if (&Widget == Current)
                {
                    bPassed = true;
                }
                else if (bPassed && Next == nullptr && Widget.CanTakeFocus())
                {
                    Next = &Widget;
                }
                for (int32 Index = 0; Index < Widget.GetChildCount(); ++Index)
                {
                    if (UWidget* const Child = Widget.GetChildAt(Index))
                    {
                        Self(Self, *Child);
                    }
                }
            };
            Visit(Visit, *Top);
        }
        if (Current != nullptr)
        {
            Current->ClosePopup();
        }
        Focus = nullptr;
        if (Next != nullptr)
        {
            SetFocus(Next);
        }
        else
        {
            FocusFirst();
        }
    }

    bool FWidgetNavigator::IsFocusInView() const
    {
        const UWidget* const Current = Focus.Get();
        const UScrollBox* const Box = Current != nullptr ? GetScrollParent(*Current) : nullptr;
        if (Box == nullptr || Current->GetGeometry().IsEmpty())
        {
            return true; // sin desplazamiento, o aún sin colocar
        }
        const float Needed = 0.5f * FMath::Min(Current->GetGeometry().Height, Box->GetGeometry().Height);
        return GetVisibleRect(*Current).Height >= Needed;
    }

    bool FWidgetNavigator::MoveSequential(int32 Direction)
    {
        const TArray<UWidget*> All = GatherFocusable();
        if (All.empty())
        {
            return false;
        }
        const int32 Count = static_cast<int32>(All.size());
        const auto Found = std::ranges::find(All, Focus.Get());
        const int32 Index = Found == All.end() ? (Direction > 0 ? -1 : 0) : static_cast<int32>(Found - All.begin());
        return SetFocus(All[static_cast<size_t>((Index + Direction + Count) % Count)]);
    }

    UWidget* FWidgetNavigator::FindInDirection(EWidgetAction Direction) const
    {
        const UWidget* const From = Focus.Get();
        if (From == nullptr)
        {
            return nullptr;
        }
        const bool bVertical = Direction == EWidgetAction::Up || Direction == EWidgetAction::Down;
        const bool bForward = Direction == EWidgetAction::Down || Direction == EWidgetAction::Right;
        const TArray<UWidget*> All = GatherFocusable();
        const auto Best = [&](const FWidgetRect& Origin, const auto& GetRect) -> UWidget*
        {
            UWidget* Result = nullptr;
            float BestScore = std::numeric_limits<float>::max();
            for (UWidget* const Candidate : All)
            {
                const FWidgetRect Rect = Candidate == From ? FWidgetRect() : GetRect(*Candidate);
                if (Rect.IsEmpty())
                {
                    continue;
                }
                const FVector2 Delta = Rect.Center() - Origin.Center();
                const float Along = (bVertical ? Delta.Y : Delta.X) * (bForward ? 1.0f : -1.0f);
                const float Across = bVertical ? Gap(Origin.X, Origin.Right(), Rect.X, Rect.Right()) : Gap(Origin.Y, Origin.Bottom(), Rect.Y, Rect.Bottom());
                // A los lados solo cuenta lo que está en la misma fila: ir a otra sorprendería. Dos filas pegadas
                // se tocan sin solaparse, y no son la misma.
                const bool bSameRow = Rect.Y < Origin.Bottom() - 1.0f && Rect.Bottom() > Origin.Y + 1.0f;
                if (Along <= 1.0f || (!bVertical && !bSameRow))
                {
                    continue;
                }
                const float Score = Along + 2.0f * Across;
                if (Score < BestScore)
                {
                    BestScore = Score;
                    Result = Candidate;
                }
            }
            return Result;
        };
        // Primero dentro del mismo ScrollBox, también lo que ahora no se ve: si no, desde la última fila visible
        // se saltaría a los botones de debajo sin pasar por las filas ocultas.
        const UScrollBox* const Box = GetScrollParent(*From);
        if (Box != nullptr)
        {
            UWidget* const Inside =
                Best(From->GetGeometry(), [Box](const UWidget& Widget) { return IsInside(Widget, *Box) ? Widget.GetGeometry() : FWidgetRect(); });
            if (Inside != nullptr)
            {
                return Inside;
            }
        }
        return Best(GetVisibleRect(*From),
                    [Box](const UWidget& Widget) { return Box != nullptr && IsInside(Widget, *Box) ? FWidgetRect() : GetVisibleRect(Widget); });
    }

    // --- Acciones -----------------------------------------------------------------------------

    bool FWidgetNavigator::DoAction(EWidgetAction Action)
    {
        ValidateFocus();
        RememberValue(); // otro pudo cambiar el valor desde la última vez: se compara con lo que hay ahora
        UWidget* const Current = Focus.Get();
        const bool bInView = IsFocusInView();
        const bool bActs = Action == EWidgetAction::Accept || Action == EWidgetAction::Left || Action == EWidgetAction::Right;
        if (Current != nullptr && !bInView && bActs && Current->GetPopupRect().IsEmpty())
        {
            // La rueda se llevó el foco fuera de la vista: pulsar a ciegas podría salir del juego. Primero se enseña.
            bScrollPending = true;
            OnFocusChanged.Broadcast(Current);
            return true;
        }
        if (Current != nullptr && Current->HandleAction(Action))
        {
            bScrollPending = bScrollPending || (!bInView && Focus.Get() == Current && Cast<UScrollBox>(Current) == nullptr);
            ReportValueChange();
            return true;
        }
        switch (Action)
        {
        case EWidgetAction::Next: return MoveSequential(1);
        case EWidgetAction::Previous: return MoveSequential(-1);
        case EWidgetAction::Up:
        case EWidgetAction::Down:
            if (UWidget* const Target = FindInDirection(Action))
            {
                return SetFocus(Target);
            }
            return MoveSequential(Action == EWidgetAction::Down ? 1 : -1);
        case EWidgetAction::Left:
        case EWidgetAction::Right: return SetFocus(FindInDirection(Action));
        case EWidgetAction::Home:
            FocusFirst();
            return true;
        case EWidgetAction::End:
        {
            const TArray<UWidget*> All = GatherFocusable();
            return !All.empty() && SetFocus(All.back());
        }
        case EWidgetAction::PageUp:
        case EWidgetAction::PageDown:
            if (UScrollBox* const Box = GetActiveScrollBox())
            {
                Box->ScrollPage(Action == EWidgetAction::PageDown ? 1 : -1);
                ReportValueChange();
                return true;
            }
            return false;
        case EWidgetAction::Cancel:
            OnCancel.Broadcast();
            return true;
        case EWidgetAction::Accept:
        case EWidgetAction::None: break;
        }
        return false;
    }

    bool FWidgetNavigator::PerformOn(UWidget& Widget, const std::function<void()>& Change)
    {
        if (!SetFocus(&Widget))
        {
            return false;
        }
        RememberValue();
        Change();
        ReportValueChange(); // si se ha cerrado la pantalla no hay foco, y no dice nada
        return true;
    }

    void FWidgetNavigator::RememberValue()
    {
        const UWidget* const Current = Focus.Get();
        LastValue = Current != nullptr ? Current->GetValueText() : FString();
        LastState = Current != nullptr ? Current->GetStateText() : FString();
    }

    void FWidgetNavigator::ReportValueChange()
    {
        const UWidget* const Current = Focus.Get();
        if (Current == nullptr)
        {
            return;
        }
        const FString OldValue = LastValue;
        const FString OldState = LastState;
        RememberValue();
        FString Message = LastState != OldState ? LastState : FString();
        if (LastValue != OldValue || (!Message.IsEmpty() && !LastValue.IsEmpty()))
        {
            Message += (Message.IsEmpty() ? FString() : FString(", ")) + LastValue;
        }
        if (!Message.IsEmpty())
        {
            OnFocusedValueChanged.Broadcast(Message);
        }
    }

    UScrollBox* FWidgetNavigator::GetActiveScrollBox() const
    {
        if (UWidget* const Current = Focus.Get())
        {
            if (UScrollBox* const Self = Cast<UScrollBox>(Current))
            {
                return Self;
            }
            for (UScrollBox* Box = GetScrollParent(*Current); Box != nullptr; Box = GetScrollParent(*Box))
            {
                if (Box->CanScroll())
                {
                    return Box;
                }
            }
        }
        UScrollBox* Result = nullptr;
        if (UWidget* const Top = Root.Get())
        {
            Walk(*Top,
                 [&Result](UWidget& Widget)
                 {
                     UScrollBox* const Box = Cast<UScrollBox>(&Widget);
                     if (Result == nullptr && Box != nullptr && Box->CanScroll())
                     {
                         Result = Box;
                     }
                     return true;
                 });
        }
        return Result;
    }

    // --- Ratón --------------------------------------------------------------------------------

    UWidget* FWidgetNavigator::HitTest(FVector2 Position) const
    {
        UWidget* Result = nullptr;
        if (UWidget* const Top = Root.Get())
        {
            Walk(*Top,
                 [&](UWidget& Widget)
                 {
                     UScrollBox* const Box = Cast<UScrollBox>(&Widget);
                     if (Box != nullptr && !Box->GetGeometry().Contains(Position))
                     {
                         return false; // lo recortado no se puede pulsar
                     }
                     // El último gana: es el que se pinta encima.
                     const bool bBar = Box != nullptr && Box->GetBarRect().Contains(Position);
                     if (bBar || (Widget.CanTakeFocus() && Widget.GetGeometry().Contains(Position)))
                     {
                         Result = &Widget;
                     }
                     return true;
                 });
        }
        return Result;
    }

    UScrollBox* FWidgetNavigator::FindScrollBoxAt(FVector2 Position) const
    {
        UScrollBox* Result = nullptr;
        if (UWidget* const Top = Root.Get())
        {
            Walk(*Top,
                 [&](UWidget& Widget)
                 {
                     UScrollBox* const Box = Cast<UScrollBox>(&Widget);
                     if (Box == nullptr)
                     {
                         return true;
                     }
                     if (!Box->GetGeometry().Contains(Position))
                     {
                         return false;
                     }
                     if (Box->CanScroll())
                     {
                         Result = Box;
                     }
                     return true;
                 });
        }
        return Result;
    }

    void FWidgetNavigator::PointerMove(FVector2 Position)
    {
        LastPointer = Position;
        if (UWidget* const Active = Pressed.Get())
        {
            Active->PointerDrag(Position);
            ReportValueChange();
            return;
        }
        UWidget* const Current = Focus.Get();
        if (Current != nullptr && Current->GetPopupRect().Contains(Position))
        {
            Hovered = nullptr;
            Current->PopupPointerMove(Position);
            ReportValueChange();
            return;
        }
        Hovered = HitTest(Position);
    }

    void FWidgetNavigator::PointerDown(FVector2 Position)
    {
        ValidateFocus();
        LastPointer = Position;
        UWidget* const Current = Focus.Get();
        if (Current != nullptr && !Current->GetPopupRect().IsEmpty())
        {
            if (Current->GetPopupRect().Contains(Position))
            {
                bPopupPressed = true;
            }
            else
            {
                // Pulsar fuera solo cierra la lista: que además active lo de debajo sería una sorpresa.
                Current->ClosePopup();
                ReportValueChange();
            }
            return;
        }
        UWidget* const Target = HitTest(Position);
        if (Target == nullptr)
        {
            return;
        }
        SetFocus(Target); // la barra de un ScrollBox con enfocables dentro no lo toma, y es lo correcto
        bScrollPending = false; // ya está bajo el ratón: moverlo ahora haría fallar el clic
        Pressed = Target;
        Target->PointerDown(Position);
        ReportValueChange();
    }

    void FWidgetNavigator::PointerUp(FVector2 Position)
    {
        LastPointer = Position;
        if (bPopupPressed)
        {
            bPopupPressed = false;
            if (UWidget* const Current = Focus.Get())
            {
                Current->PopupPointerUp(Position);
                ReportValueChange();
            }
            return;
        }
        UWidget* const Target = Pressed.Get();
        Pressed = nullptr;
        if (Target != nullptr && Target->IsVisibleInTree() && Target->IsEnabledInTree())
        {
            // PointerUp puede cerrar la pantalla entera: después no se toca Target.
            Target->PointerUp(Position, HitTest(Position) == Target);
            ReportValueChange();
        }
    }

    void FWidgetNavigator::Wheel(FVector2 Position, float Notches)
    {
        UWidget* const Current = Focus.Get();
        if (Current != nullptr && !Current->GetPopupRect().IsEmpty())
        {
            Current->PopupWheel(Notches);
            ReportValueChange();
        }
        else if (UScrollBox* const Box = FindScrollBoxAt(Position))
        {
            Box->ScrollBy(-Notches * WheelStep);
            ReportValueChange();
        }
    }

    // --- Entrada ------------------------------------------------------------------------------

    EWidgetAction FWidgetNavigator::ReadStick(const FInputState& State)
    {
        const float X = State.GetValue(EKeys::GamepadLeftX);
        const float Y = State.GetValue(EKeys::GamepadLeftY);
        const float Threshold = StickAction == EWidgetAction::None ? StickPress : StickRelease;
        if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) < Threshold)
        {
            return EWidgetAction::None;
        }
        // Con histéresis también entre ejes: en diagonal se queda en la dirección que ya tenía.
        const bool bWasHorizontal = StickAction == EWidgetAction::Left || StickAction == EWidgetAction::Right;
        const bool bWasVertical = StickAction == EWidgetAction::Up || StickAction == EWidgetAction::Down;
        const float Bias = bWasHorizontal ? 0.2f : bWasVertical ? -0.2f : 0.0f;
        if (FMath::Abs(X) + Bias > FMath::Abs(Y))
        {
            return X > 0.0f ? EWidgetAction::Right : EWidgetAction::Left;
        }
        return Y > 0.0f ? EWidgetAction::Up : EWidgetAction::Down;
    }

    void FWidgetNavigator::Update(const FInputState& State, const FWidgetPointer& Pointer, double Now, const FInputAccessibilityOptions& Options)
    {
        const TWeakObjectPtr<UWidget> StartRoot = Root;
        // Cualquier acción puede cerrar o cambiar la pantalla; lo que quede de entrada era para la anterior.
        const auto IsStale = [&] { return Root.Get() == nullptr || Root.Get() != StartRoot.Get(); };
        const double Delta = FMath::Clamp(Now - LastUpdate, 0.0, 0.1);
        LastUpdate = Now;
        if (IsStale())
        {
            return;
        }
        ValidateFocus();
        RememberValue(); // lo que cambió fuera de la interfaz ya lo ha dicho quien lo cambió

        // Solo si se mueve: si no, un ratón quieto robaría la opción resaltada a quien usa el teclado.
        if (Pointer.Position != LastPointer)
        {
            PointerMove(Pointer.Position);
        }
        if (!Pointer.bInside && Pressed.Get() == nullptr)
        {
            Hovered = nullptr;
        }

        const bool bAlt = State.IsDown(FKey(0x12)) || State.IsDown(FKey(0xA4)) || State.IsDown(FKey(0xA5));
        const bool bShift = State.IsDown(FKey(0x10)) || State.IsDown(EKeys::LeftShift) || State.IsDown(EKeys::RightShift);
        for (const FKeyEvent& Event : State.GetEvents())
        {
            if (Event.Key == EKeys::MouseLeft)
            {
                if (Event.bPressed && Pointer.bInside)
                {
                    PointerDown(Pointer.Position);
                }
                else if (!Event.bPressed)
                {
                    // Fuera de la ventana, o si la ha perdido con el botón pulsado, soltar cancela.
                    PointerUp(Pointer.bInside ? Pointer.Position : FVector2(-1.0e6f, -1.0e6f));
                }
            }
            else if (!Event.bPressed)
            {
                if (Event.Key == HeldKey)
                {
                    HeldKey = FKey();
                    HeldAction = EWidgetAction::None;
                }
            }
            // Alt+Intro, Alt+Espacio y Alt+Tab son de la ventana.
            else if (const bool bKeyboard = Event.Key.GetDevice() == EKeyDevice::Keyboard; !bKeyboard || !bAlt)
            {
                const auto Binding = std::ranges::find_if(
                    Bindings, [&](const FWidgetKeyBinding& Item)
                    { return Item.Key == Event.Key && (Event.Key != EKeys::Tab || Item.bShift == bShift); });
                if (Binding != Bindings.end())
                {
                    const EWidgetAction Action = Binding->Action;
                    HeldKey = Repeats(Action) ? Event.Key : FKey();
                    HeldAction = Repeats(Action) ? Action : EWidgetAction::None;
                    NextRepeat = Now + Options.RepeatDelay;
                    DoAction(Action);
                }
            }
            if (IsStale())
            {
                return;
            }
        }

        if (HeldAction != EWidgetAction::None && !State.IsDown(HeldKey))
        {
            HeldAction = EWidgetAction::None; // se soltó al perder la ventana el foco
        }
        if (HeldAction != EWidgetAction::None && Now >= NextRepeat)
        {
            NextRepeat = Now + Options.RepeatInterval;
            DoAction(HeldAction);
        }
        if (IsStale())
        {
            return;
        }

        // Quien abre el menú mientras camina tiene la palanca inclinada: eso no es elegir nada.
        bStickReady = bStickReady ||
                      FMath::Max(FMath::Abs(State.GetValue(EKeys::GamepadLeftX)), FMath::Abs(State.GetValue(EKeys::GamepadLeftY))) < StickRelease;
        const EWidgetAction Stick = bStickReady ? ReadStick(State) : EWidgetAction::None;
        if (Stick != StickAction)
        {
            StickAction = Stick;
            NextStickRepeat = Now + Options.RepeatDelay;
            if (Stick != EWidgetAction::None)
            {
                DoAction(Stick);
            }
        }
        else if (Stick != EWidgetAction::None && Now >= NextStickRepeat)
        {
            NextStickRepeat = Now + Options.RepeatInterval;
            DoAction(Stick);
        }
        if (IsStale())
        {
            return;
        }

        if (const float Notches = State.GetValue(EKeys::MouseWheelAxis); Notches != 0.0f && Pointer.bInside)
        {
            Wheel(Pointer.Position, Notches);
        }
        if (const float Scroll = State.GetValue(EKeys::GamepadRightY); FMath::Abs(Scroll) > ScrollStickDeadZone)
        {
            // Con una lista desplegada no: se iría de la vista con su dueño.
            const UWidget* const Current = Focus.Get();
            const bool bPopup = Current != nullptr && !Current->GetPopupRect().IsEmpty();
            if (UScrollBox* const Box = bPopup ? nullptr : GetActiveScrollBox())
            {
                Box->ScrollBy(-Scroll * ScrollStickSpeed * static_cast<float>(Delta));
            }
        }
    }

    // --- Colocación y dibujo ------------------------------------------------------------------

    void FWidgetNavigator::Layout(const FWidgetContext& Context)
    {
        UWidget* const Top = Root.Get();
        if (Top == nullptr)
        {
            return;
        }
        // Al cambiar el tamaño de la vista o de la letra, el foco podría quedar fuera de lo visible.
        const float TextSize = Context.TextStyle().Size;
        if (Context.ViewSize != LastViewSize || TextSize != LastTextSize)
        {
            LastViewSize = Context.ViewSize;
            LastTextSize = TextSize;
            bScrollPending = true;
        }
        const auto Arrange = [&]
        {
            Top->Measure(Context, Context.ViewSize.X);
            Top->Arrange(Context, {0.0f, 0.0f, Context.ViewSize.X, Context.ViewSize.Y});
        };
        Arrange();
        // Lo mismo si su ScrollBox cambia de alto, por ejemplo al aparecer un aviso debajo.
        if (const UWidget* const Current = Focus.Get())
        {
            UScrollBox* const Box = GetScrollParent(*Current);
            const float Height = Box != nullptr ? Box->GetGeometry().Height : 0.0f;
            bScrollPending = bScrollPending || (Box != nullptr && Box == LastScrollBox.Get() && FMath::Abs(Height - LastScrollHeight) > 0.5f);
            LastScrollBox = Box;
            LastScrollHeight = Height;
        }
        if (!bScrollPending)
        {
            return;
        }
        bScrollPending = false;
        const UWidget* const Current = Focus.Get();
        if (Current == nullptr)
        {
            return;
        }
        // Un ScrollBox dentro de otro: de dentro afuera, y cada uno enseña al anterior.
        const UWidget* Target = Current;
        for (UScrollBox* Box = GetScrollParent(*Current); Box != nullptr; Box = GetScrollParent(*Box))
        {
            Box->ScrollIntoView(Target->GetGeometry(), Context.Px(Context.Theme.GetFocusExtent()));
            Target = Box;
        }
        Arrange();
    }

    void FWidgetNavigator::Paint(const FWidgetContext& Context, Renderer::FUIDrawList& Out) const
    {
        const UWidget* const Top = Root.Get();
        if (Top == nullptr)
        {
            return;
        }
        const UWidget* const Current = Focus.Get();
        const FWidgetPaint Paint{Context, Out, Current, Hovered.Get(), Pressed.Get()};
        Top->Paint(Paint);
        if (Current == nullptr || !Current->IsVisibleInTree())
        {
            return;
        }
        // El foco se pinta después de todo: ningún vecino puede taparlo. Solo lo recorta su ScrollBox.
        const UScrollBox* const Box = GetScrollParent(*Current);
        if (Box != nullptr)
        {
            Out.PushClip(Box->GetGeometry());
        }
        const FWidgetTheme& Theme = Context.Theme;
        const float Outline = Context.Px(FWidgetTheme::FocusOutline);
        const float Thickness = Context.Px(Theme.GetFocusThickness());
        const float Radius = Context.Px(Theme.CornerRadius);
        const FWidgetRect Ring = Current->GetGeometry().Inflate(Context.Px(Theme.GetFocusExtent()));
        Out.StrokeRect(Ring, Theme.GetFocusOutlineColor(), Thickness + 2.0f * Outline, Radius);
        Out.StrokeRect(Ring.Inflate(-Outline), Theme.Focus, Thickness, Radius);
        if (Box != nullptr)
        {
            Out.PopClip();
        }
        Current->PaintPopup(Paint);
    }
}
