// AnimTree.cpp — ver AnimTree.h.
#include "Animation/AnimTree.h"

#include <algorithm>

namespace Faro::Editor
{
    FString DescribeAnimMarks(const FAnimMarks& Marks, const FAnimRef& Ref)
    {
        FString Text;
        if (Ref.Kind == EAnimItem::State && Marks.Running == Ref.Id && Ref.Id != 0)
        {
            Text = FARO_TEXT("Animacion", "MarcaEnMarcha", "en marcha").ToString();
        }
        if (Ref.Id != 0 && Marks.Faulty.contains(Ref.Id))
        {
            const FString Faulty = FARO_TEXT("Animacion", "MarcaProblema", "con problemas").ToString();
            Text = Text.IsEmpty() ? Faulty : FString::Printf("{}, {}", Text, Faulty);
        }
        return Text;
    }

    TArray<FAnimTreeRow> BuildAnimTree(const FAnimCanvas& Canvas, const FAnimMarks& Marks)
    {
        const FAnimStateMachine& Machine = Canvas.GetMachine();
        TArray<FAnimTreeRow> Rows;
        const auto AddItem = [&](const FAnimRef& Ref, int32 Depth, const FString& Name, const FString& Text)
        {
            // La marca, justo detrás del nombre: al recorrer deprisa se oye sin esperar a toda la fila.
            const FString Marked = DescribeAnimMarks(Marks, Ref);
            Rows.push_back({EAnimRow::Item, Ref, Depth, FString::Printf("{}{}", Marked.IsEmpty() ? Name : FString::Printf("{}, {}", Name, Marked), Text)});
        };
        Rows.push_back({EAnimRow::Mesh, {}, 0,
                        Machine.MeshPath.IsEmpty() ? FARO_TEXT("Animacion", "FilaSinMalla", "Malla: sin elegir").ToString()
                                                   : FormatText(FARO_TEXT("Animacion", "FilaMalla", "Malla: {}"), Machine.MeshPath)});
        Rows.push_back({EAnimRow::States, {}, 0, FormatText(FARO_TEXT("Animacion", "FilaEstados", "Estados: {}"), Machine.States.size())});
        for (const FAnimState& One : Machine.States)
        {
            AddItem({EAnimItem::State, One.Id, {}}, 1, One.Name, FString::Printf(". {}", DescribeAnimState(Machine, One)));
            for (const int32 Id : Canvas.GetTransitionsFrom(One.Id))
            {
                const FAnimTransition& Transition = *Machine.FindTransition(Id);
                const FAnimState* const To = Machine.FindState(Transition.To);
                AddItem({EAnimItem::Transition, Id, {}}, 2,
                        FormatText(FARO_TEXT("Animacion", "FilaTransicion", "{}. A {}"), Canvas.GetPriority(Id), To != nullptr ? To->Name : FString("?")),
                        FString::Printf(", {}", DescribeAnimConditions(Transition)));
            }
        }
        Rows.push_back({EAnimRow::Parameters, {}, 0, FormatText(FARO_TEXT("Animacion", "FilaParametros", "Parámetros: {}"), Machine.Parameters.size())});
        for (const FAnimParameter& One : Machine.Parameters)
        {
            const FAnimRef Ref{EAnimItem::Parameter, 0, One.Name};
            AddItem(Ref, 1, Canvas.Describe(Ref), FString());
        }
        Rows.push_back({EAnimRow::Notifies, {}, 0, FormatText(FARO_TEXT("Animacion", "FilaAvisos", "Avisos: {}"), Machine.Notifies.size())});
        for (const FAnimNotify& One : Machine.Notifies)
        {
            AddItem({EAnimItem::Notify, One.Id, {}}, 1, DescribeAnimNotify(One), FString());
        }
        return Rows;
    }

    int32 FindAnimRow(const TArray<FAnimTreeRow>& Rows, const FAnimRef& Ref)
    {
        const auto Found = std::ranges::find_if(Rows, [&](const FAnimTreeRow& Row) { return Row.Kind == EAnimRow::Item && Row.Ref == Ref; });
        return Ref.Kind != EAnimItem::None && Found != Rows.end() ? static_cast<int32>(Found - Rows.begin()) : INDEX_NONE;
    }
}
