// WidgetGraphBinding.cpp — ver WidgetGraphBinding.h.
#include "Graph/WidgetGraphBinding.h"

#include <algorithm>
#include <array>

#include "UI/ControlWidgets.h"

namespace Faro::Scripting
{
    TArray<FWidgetEventInfo> GetWidgetEvents(const UWidget& Widget)
    {
        // Una tabla y no la reflexión: los delegados de los widgets son de C++, sin nombre en tiempo de ejecución.
        if (Widget.IsA<UButton>())
        {
            return {{"OnClicked", FARO_TEXT("Widgets", "EventoPulsar", "Al pulsar"), "Pulsado", {}}};
        }
        if (Widget.IsA<USlider>())
        {
            return {{"OnValueChanged", FARO_TEXT("Widgets", "EventoValor", "Al cambiar el valor"), "Cambiado", {{"Valor", EGraphType::Number}}}};
        }
        if (Widget.IsA<UCheckBox>())
        {
            return {{"OnCheckedChanged", FARO_TEXT("Widgets", "EventoMarcar", "Al activar o desactivar"), "Cambiado", {{"Activada", EGraphType::Bool}}}};
        }
        if (Widget.IsA<UComboBox>())
        {
            return {{"OnSelectionChanged", FARO_TEXT("Widgets", "EventoElegir", "Al elegir una opción"), "Elegido", {{"Opcion", EGraphType::Integer}}}};
        }
        return {};
    }

    const FWidgetEventInfo* FindWidgetEvent(const TArray<FWidgetEventInfo>& Events, FName Name)
    {
        const auto Found = std::ranges::find(Events, Name, &FWidgetEventInfo::Name);
        return Found != Events.end() ? &*Found : nullptr;
    }

    bool CanHandleWidgetEvent(const FGraph& Graph, FName GraphEvent, const FWidgetEventInfo& Event, FString* OutError)
    {
        const auto Fail = [OutError](FString Text)
        {
            if (OutError != nullptr)
            {
                *OutError = std::move(Text);
            }
            return false;
        };
        const FGraphNode* const Node = Graph.FindEvent(GraphEvent);
        if (Node == nullptr || Node->Kind != EGraphNodeKind::CustomEvent)
        {
            return Fail(FormatText(FARO_TEXT("Grafo", "SinEvento", "El grafo no tiene un evento personalizado llamado {}."), GraphEvent));
        }
        size_t Parameter = 0;
        for (const FGraphPin& Pin : Node->Outputs)
        {
            if (Pin.Type.IsExec())
            {
                continue;
            }
            if (Parameter >= Event.Parameters.size() || !CanAssign(Event.Parameters[Parameter].Type, Pin.Type))
            {
                return Fail(FormatText(FARO_TEXT("Widgets", "EventoParametros", "El evento {} pide datos que «{}» no da."), GraphEvent, Event.Label));
            }
            ++Parameter;
        }
        return true;
    }

    TArray<FName> GetCompatibleGraphEvents(const FGraph& Graph, const FWidgetEventInfo& Event)
    {
        TArray<FName> Result;
        for (const FGraphNode& Node : Graph.GetNodes())
        {
            if (Node.Kind == EGraphNodeKind::CustomEvent && CanHandleWidgetEvent(Graph, Node.Member, Event))
            {
                Result.push_back(Node.Member);
            }
        }
        return Result;
    }

    FName SuggestGraphEventName(const FGraph& Graph, FName Widget, const FWidgetEventInfo& Event)
    {
        const FString Base = FString::Printf("{}_{}", Widget, Event.Suffix);
        FString Name = Base;
        for (int32 Number = 2; Graph.FindEvent(FName(Name)) != nullptr; ++Number)
        {
            Name = FString::Printf("{}{}", Base, Number);
        }
        return FName(Name);
    }

    TArray<FWidgetBindingProblem> CheckWidgetBindings(UWidget& Root, std::span<const FWidgetEventBinding> Bindings, const FGraph* Graph)
    {
        TArray<FWidgetBindingProblem> Result;
        for (const FWidgetEventBinding& Binding : Bindings)
        {
            const UWidget* const Widget = FindWidgetByName(Root, Binding.Widget);
            if (Widget == nullptr)
            {
                continue; // no se ejecuta nunca
            }
            const TArray<FWidgetEventInfo> Events = GetWidgetEvents(*Widget);
            const FWidgetEventInfo* const Event = FindWidgetEvent(Events, Binding.Event);
            FString Reason;
            if (Event == nullptr)
            {
                Reason = FormatText(FARO_TEXT("Widgets", "EventoNoExiste", "este tipo de widget no tiene el evento {}."), Binding.Event);
            }
            else if (Graph == nullptr)
            {
                Reason = FARO_TEXT("Widgets", "EnlaceSinGrafo", "la interfaz no tiene grafo, o no se puede leer.").ToString();
            }
            else if (CanHandleWidgetEvent(*Graph, Binding.GraphEvent, *Event, &Reason))
            {
                continue;
            }
            Result.push_back({Binding.Widget, FormatText(FARO_TEXT("Widgets", "EnlaceRoto", "{}, evento «{}»: {}"), Binding.Widget,
                                                         Event != nullptr ? Event->Label.ToString() : Binding.Event.ToString(), Reason)});
        }
        return Result;
    }

    int32 ConnectWidgetEvents(UWidget& Root, std::span<const FWidgetEventBinding> Bindings, const FRunGraphEvent& Run)
    {
        int32 Connected = 0;
        for (const FWidgetEventBinding& Binding : Bindings)
        {
            UWidget* const Widget = FindWidgetByName(Root, Binding.Widget);
            const FName Target = Binding.GraphEvent;
            if (auto* const Button = Cast<UButton>(Widget); Button != nullptr && Binding.Event == FName("OnClicked"))
            {
                Button->OnClicked.Add([Run, Target] { Run(Target, {}); });
            }
            else if (auto* const Slider = Cast<USlider>(Widget); Slider != nullptr && Binding.Event == FName("OnValueChanged"))
            {
                Slider->OnValueChanged.Add([Run, Target](float Value) { Run(Target, std::array{FGraphValue(FValue(Value))}); });
            }
            else if (auto* const Box = Cast<UCheckBox>(Widget); Box != nullptr && Binding.Event == FName("OnCheckedChanged"))
            {
                Box->OnCheckedChanged.Add([Run, Target](bool bChecked) { Run(Target, std::array{FGraphValue(FValue(bChecked))}); });
            }
            else if (auto* const Combo = Cast<UComboBox>(Widget); Combo != nullptr && Binding.Event == FName("OnSelectionChanged"))
            {
                Combo->OnSelectionChanged.Add([Run, Target](int32 Index) { Run(Target, std::array{FGraphValue(FValue(Index))}); });
            }
            else
            {
                continue;
            }
            ++Connected;
        }
        return Connected;
    }
}
