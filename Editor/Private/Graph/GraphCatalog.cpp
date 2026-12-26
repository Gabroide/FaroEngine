// GraphCatalog.cpp — ver GraphCatalog.h.
#include "Graph/GraphCatalog.h"

#include <algorithm>

#include "Commands/EditorCommands.h"
#include "Reflection/Registry.h"
#include "Reflection/Struct.h"

namespace Faro::Editor
{
    using namespace Faro::Scripting;

    const FGraphPin* FindPin(const FGraph& Graph, const FGraphPinEnd& End)
    {
        const FGraphNode* const Node = Graph.FindNode(End.Pin.Node);
        return Node == nullptr ? nullptr : End.bOutput ? Node->FindOutput(End.Pin.Pin) : Node->FindInput(End.Pin.Pin);
    }

    bool CanConnectPins(const FGraph& Graph, const FGraphPinEnd& A, const FGraphPinEnd& B, FString* OutError)
    {
        if (A.bOutput == B.bOutput)
        {
            if (OutError != nullptr)
            {
                *OutError = (A.bOutput ? FARO_TEXT("Grafo", "DosSalidas", "Los dos pines son salidas: una salida se conecta con una entrada.")
                                       : FARO_TEXT("Grafo", "DosEntradas", "Los dos pines son entradas: una entrada se conecta con una salida."))
                                .ToString();
            }
            return false;
        }
        return Graph.CanConnect(A.bOutput ? A.Pin : B.Pin, A.bOutput ? B.Pin : A.Pin, OutError);
    }

    bool FindCompatiblePin(const FGraph& Graph, const FGraphPinEnd& From, int32 NodeId, FName& OutPin)
    {
        const FGraphNode* const Node = Graph.FindNode(NodeId);
        if (Node == nullptr)
        {
            return false;
        }
        const auto& Pins = From.bOutput ? Node->Inputs : Node->Outputs;
        const auto Found = std::ranges::find_if(Pins, [&](const FGraphPin& Pin) { return CanConnectPins(Graph, From, {{NodeId, Pin.Name}, !From.bOutput}); });
        if (Found == Pins.end())
        {
            return false;
        }
        OutPin = Found->Name;
        return true;
    }

    int32 CreateGraphNode(FGraph& Graph, const FGraphCatalogEntry& Entry, FString* OutError)
    {
        switch (Entry.Kind)
        {
        case EGraphNodeKind::Event: return Graph.AddEvent(Entry.Event, OutError);
        case EGraphNodeKind::CustomEvent: return Graph.AddCustomEvent(Entry.Member, {}, OutError);
        case EGraphNodeKind::CallFunction: return Graph.AddFunctionCall(Entry.ClassName, Entry.Member, OutError);
        case EGraphNodeKind::CallEvent: return Graph.AddEventCall(Entry.Member, OutError);
        case EGraphNodeKind::GetVariable: return Graph.AddGetVariable(Entry.Member, OutError);
        case EGraphNodeKind::SetVariable: return Graph.AddSetVariable(Entry.Member, OutError);
        case EGraphNodeKind::Branch: return Graph.AddBranch();
        case EGraphNodeKind::Sequence: return Graph.AddSequence(Entry.NumOutputs);
        case EGraphNodeKind::ForLoop: return Graph.AddForLoop();
        case EGraphNodeKind::Delay: return Graph.AddDelay();
        }
        return 0;
    }

    FName MakeFreeGraphName(const FGraph& Graph, std::string_view Base)
    {
        const UClass* const Parent = FReflectionRegistry::FindClass(Graph.GetParentClassName());
        for (int32 Number = 1;; ++Number)
        {
            const FName Name(FString::Printf("{}{}", Base, Number));
            if (Graph.FindVariable(Name) == nullptr && Graph.FindEvent(Name) == nullptr &&
                (Parent == nullptr || (Parent->FindProperty(Name) == nullptr && Parent->FindFunction(Name) == nullptr)))
            {
                return Name;
            }
        }
    }

    TArray<FGraphCatalogEntry> MakeGraphCatalog(const FGraph& Graph, const FGraphPinEnd* From)
    {
        TArray<FGraphCatalogEntry> Result;
        FGraph Trial = Graph;
        const auto Offer = [&](FGraphCatalogEntry Entry, const FString& Category)
        {
            const int32 Node = CreateGraphNode(Trial, Entry);
            if (Node == 0)
            {
                return; // Un evento que ya está, una propiedad de un tipo que el grafo no maneja...
            }
            FName Pin;
            if (From == nullptr || FindCompatiblePin(Trial, *From, Node, Pin))
            {
                Entry.Name = Entry.Kind == EGraphNodeKind::CustomEvent ? FARO_TEXT("Grafo", "Cat.EventoNuevo", "Evento personalizado nuevo").ToString()
                             : Entry.Kind == EGraphNodeKind::Sequence
                                 ? FormatText(FARO_TEXT("Grafo", "Cat.Secuencia", "Secuencia de {} pasos"), Entry.NumOutputs)
                                 : Trial.DescribeNode(Node);
                Entry.Category = Category;
                Result.push_back(std::move(Entry));
            }
            Trial.RemoveNode(Node);
        };

        const FString Logic = FARO_TEXT("Grafo", "Cat.Logica", "Lógica").ToString();
        Offer({.Kind = EGraphNodeKind::Branch}, Logic);
        for (const int32 Steps : {2, 3, 4})
        {
            Offer({.Kind = EGraphNodeKind::Sequence, .NumOutputs = Steps}, Logic);
        }
        Offer({.Kind = EGraphNodeKind::ForLoop}, Logic);
        Offer({.Kind = EGraphNodeKind::Delay}, Logic);

        const FString Events = FARO_TEXT("Grafo", "Cat.Eventos", "Eventos").ToString();
        for (const EGraphEvent Event : {EGraphEvent::BeginPlay, EGraphEvent::Tick, EGraphEvent::EndPlay, EGraphEvent::BeginOverlap, EGraphEvent::EndOverlap,
                                        EGraphEvent::Hit})
        {
            Offer({.Kind = EGraphNodeKind::Event, .Event = Event}, Events);
        }
        Offer({.Kind = EGraphNodeKind::CustomEvent, .Member = MakeFreeGraphName(Graph, "MiEvento")}, Events);
        for (const FGraphNode& Node : Graph.GetNodes())
        {
            if (Node.Kind == EGraphNodeKind::CustomEvent)
            {
                Offer({.Kind = EGraphNodeKind::CallEvent, .Member = Node.Member}, Events);
            }
        }

        const UClass* const Parent = FReflectionRegistry::FindClass(Graph.GetParentClassName());
        const auto OfferVariable = [&](FName Name, const FString& Category)
        {
            Offer({.Kind = EGraphNodeKind::GetVariable, .Member = Name}, Category);
            Offer({.Kind = EGraphNodeKind::SetVariable, .Member = Name}, Category);
        };
        for (const FGraphVariable& Variable : Graph.GetVariables())
        {
            OfferVariable(Variable.Name, FARO_TEXT("Grafo", "Cat.Variables", "Variables del grafo").ToString());
        }
        const auto OfferFunctions = [&](const UStruct& Class)
        {
            for (const FFunction& Function : Class.GetOwnFunctions())
            {
                Offer({.Kind = EGraphNodeKind::CallFunction, .ClassName = Class.GetName(), .Member = Function.GetName()}, Class.GetDisplayName().ToString());
            }
        };
        // De la clase del grafo hacia sus bases: lo propio del juego interesa antes que lo general.
        for (const UStruct* Class = Parent; Class != nullptr; Class = Class->GetSuperStruct())
        {
            OfferFunctions(*Class);
            for (const FProperty& Property : Class->GetOwnProperties())
            {
                OfferVariable(Property.GetName(), Class->GetDisplayName().ToString());
            }
        }
        for (const UClass* const Class : FReflectionRegistry::GetAllClasses())
        {
            if (Parent == nullptr || !Parent->IsChildOf(*Class))
            {
                OfferFunctions(*Class);
            }
        }
        return Result;
    }

    TArray<int32> SearchGraphCatalog(const TArray<FGraphCatalogEntry>& Entries, std::string_view Query)
    {
        struct FMatch
        {
            int32 Index;
            int32 Score;
        };
        TArray<FMatch> Matches;
        for (size_t Index = 0; Index < Entries.size(); ++Index)
        {
            const FGraphCatalogEntry& Entry = Entries[Index];
            // El nombre pesa más que la categoría, pero «puerta abrir» también debe encontrar.
            const int32 NameScore = Query.empty() ? 0 : FuzzyMatchScore(Query, Entry.Name.View());
            const int32 FullScore = Query.empty() ? 0 : FuzzyMatchScore(Query, FString::Printf("{} {}", Entry.Name, Entry.Category).View());
            const int32 Score = NameScore >= 0 ? NameScore * 2 + 1 : FullScore;
            if (Score >= 0)
            {
                Matches.push_back({static_cast<int32>(Index), Score});
            }
        }
        std::ranges::stable_sort(Matches, std::ranges::greater{}, &FMatch::Score);
        TArray<int32> Result;
        Result.reserve(Matches.size());
        for (const FMatch& Match : Matches)
        {
            Result.push_back(Match.Index);
        }
        return Result;
    }
}
