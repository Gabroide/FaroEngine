// WidgetGraphTests.cpp — los eventos de una interfaz lanzando eventos de un grafo (12C).
#include "Graph/GraphSession.h"
#include "Graph/WidgetGraphBinding.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "UI/ControlWidgets.h"

using namespace Faro;
using namespace Faro::Editor;
using namespace Faro::Scripting;

namespace
{
    struct FScreen
    {
        UCanvasPanel* Root = NewObject<UCanvasPanel>(nullptr, "Raiz");
        UButton* Button = Root->Add<UButton>("Boton");
        USlider* Slider = Root->Add<USlider>("Volumen");
        UCheckBox* Check = Root->Add<UCheckBox>("Musica");
        FScreen() { Root->AddToRoot(); }
        ~FScreen()
        {
            Root->RemoveFromRoot();
            CollectGarbage();
        }
    };

    // Evento con un parámetro que se guarda en una variable.
    void AddStoringEvent(FGraph& Graph, FName Event, FName Variable, EGraphType Type)
    {
        Graph.AddVariable(Variable, Type);
        const int32 Start = Graph.AddCustomEvent(Event, {{"Nuevo", Type}});
        const int32 Store = Graph.AddSetVariable(Variable);
        FARO_EXPECT(Start != 0 && Store != 0);
        const FGraphNode* const From = Graph.FindNode(Start);
        const FGraphNode* const To = Graph.FindNode(Store);
        FARO_EXPECT(Graph.Connect({Start, From->Outputs[0].Name}, {Store, To->Inputs[0].Name}));
        FARO_EXPECT(Graph.Connect({Start, From->Outputs[1].Name}, {Store, To->Inputs[1].Name}));
    }

    FString GetVariable(const FGraphSession& Session, const char* Name)
    {
        for (const FGraphWatchRow& Row : Session.GetVariables())
        {
            if (Row.Name == FString(Name))
            {
                return Row.Value;
            }
        }
        return FString();
    }
}

FARO_TEST(WidgetGraph, EventsReachTheGraphWithTheirValue)
{
    FScreen Screen;
    FGraph Graph;
    AddStoringEvent(Graph, "AlCambiarVolumen", "Nivel", EGraphType::Number);
    AddStoringEvent(Graph, "AlCambiarMusica", "Suena", EGraphType::Bool);
    FARO_EXPECT(Graph.AddCustomEvent("AlPulsar") != 0);
    const TArray<FWidgetEventBinding> Bindings{{"Boton", "OnClicked", "AlPulsar"},
                                               {"Volumen", "OnValueChanged", "AlCambiarVolumen"},
                                               {"Musica", "OnCheckedChanged", "AlCambiarMusica"},
                                               {"NoExiste", "OnClicked", "AlPulsar"}};
    FARO_EXPECT(CheckWidgetBindings(*Screen.Root, Bindings, &Graph).empty());
    FGraphSession Session;
    FString Error;
    FARO_EXPECT(Session.Start(Graph, Error));
    int32 Runs = 0;
    const int32 Connected = ConnectWidgetEvents(*Screen.Root, Bindings,
                                                [&](FName Event, std::span<const FGraphValue> Arguments)
                                                {
                                                    FARO_EXPECT(Session.RunEvent(Event, Arguments));
                                                    ++Runs;
                                                });
    FARO_EXPECT(Connected == 3);
    const FString Off = GetVariable(Session, "Suena");
    Screen.Slider->SetValue(0.5f);
    Screen.Check->SetChecked(true);
    Screen.Button->HandleAction(EWidgetAction::Accept);
    FARO_EXPECT(Runs == 3);
    FARO_EXPECT(GetVariable(Session, "Nivel").Contains("5"));
    FARO_EXPECT(GetVariable(Session, "Suena") != Off);
}

FARO_TEST(WidgetGraph, OnlyCompatibleEventsAreOffered)
{
    FScreen Screen;
    FGraph Graph;
    Graph.AddCustomEvent("SinDatos");
    Graph.AddCustomEvent("ConNumero", {{"Valor", EGraphType::Number}});
    Graph.AddCustomEvent("ConTexto", {{"Valor", EGraphType::Vector}});
    const FWidgetEventInfo Click = GetWidgetEvents(*Screen.Button).front();
    const FWidgetEventInfo Change = GetWidgetEvents(*Screen.Slider).front();
    FARO_EXPECT(GetCompatibleGraphEvents(Graph, Click) == (TArray<FName>{"SinDatos"}));
    FARO_EXPECT(GetCompatibleGraphEvents(Graph, Change) == (TArray<FName>{"SinDatos", "ConNumero"}));
    FARO_EXPECT(GetWidgetEvents(*Screen.Root).empty());

    const FName Suggested = SuggestGraphEventName(Graph, "Boton", Click);
    FARO_EXPECT(Graph.AddCustomEvent(Suggested) != 0);
    FARO_EXPECT(SuggestGraphEventName(Graph, "Boton", Click) != Suggested);

    const TArray<FWidgetEventBinding> Wrong{{"Boton", "OnClicked", "ConNumero"}, {"Boton", "OnClicked", "Falta"}, {"Boton", "OnValueChanged", "SinDatos"}};
    FARO_EXPECT(CheckWidgetBindings(*Screen.Root, Wrong, &Graph).size() == 3);
    FARO_EXPECT(CheckWidgetBindings(*Screen.Root, Wrong, nullptr).size() == 3);
}
