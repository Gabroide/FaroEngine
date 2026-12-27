// AnimCanvas.cpp — ver AnimCanvas.h.
#include "Animation/AnimCanvas.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace Faro::Editor
{
    namespace
    {
        constexpr size_t MaxUndoSteps = 100;
        constexpr float MinZoom = 0.25f;
        constexpr float MaxZoom = 3.0f;
        constexpr float RevealMargin = 24.0f;
        constexpr float DragThreshold = 4.0f; // píxeles: un temblor al hacer clic no mueve nada
        constexpr float WireHitDistance = 7.0f;

        [[nodiscard]] float Length(const FVector2& Value) { return std::sqrt(Value.X * Value.X + Value.Y * Value.Y); }

        // Desde un punto de dentro del rectángulo, hasta dónde se llega en una dirección sin salir.
        [[nodiscard]] FVector2 ExitPoint(const FGraphRect& Rect, const FVector2& Inside, const FVector2& Direction)
        {
            float Distance = 1.0e6f;
            const auto Limit = [&Distance](float From, float Speed, float Low, float High)
            {
                if (std::abs(Speed) > 1.0e-4f)
                {
                    Distance = std::min(Distance, ((Speed > 0.0f ? High : Low) - From) / Speed);
                }
            };
            Limit(Inside.X, Direction.X, Rect.X, Rect.Right());
            Limit(Inside.Y, Direction.Y, Rect.Y, Rect.Bottom());
            return Inside + Direction * std::max(Distance, 0.0f);
        }

        [[nodiscard]] float DistanceToSegment(const FVector2& Point, const FVector2& A, const FVector2& B)
        {
            const FVector2 Along = B - A;
            const float Squared = Along.X * Along.X + Along.Y * Along.Y;
            const FVector2 Offset = Point - A;
            const float T = Squared > 0.0f ? std::clamp((Offset.X * Along.X + Offset.Y * Along.Y) / Squared, 0.0f, 1.0f) : 0.0f;
            return Length(Point - (A + Along * T));
        }

        [[nodiscard]] FGraphRect Union(const FGraphRect& A, const FGraphRect& B)
        {
            const float X = std::min(A.X, B.X);
            const float Y = std::min(A.Y, B.Y);
            return {X, Y, std::max(A.Right(), B.Right()) - X, std::max(A.Bottom(), B.Bottom()) - Y};
        }

        bool Fail(FString& OutError, const FText& Text)
        {
            OutError = Text.ToString();
            return false;
        }
    }

    // --- Documento ------------------------------------------------------------------------------------

    void FAnimCanvas::SetMachine(FAnimStateMachine InMachine)
    {
        CancelGesture();
        Machine = std::move(InMachine);
        UndoSteps.clear();
        RedoSteps.clear();
        State = SavedState = ++LastState;
        Selection = {};
        if (Machine.FindState(Machine.EntryState) != nullptr)
        {
            Selection = {EAnimItem::State, Machine.EntryState, {}}; // siempre se está en algún sitio
        }
    }

    void FAnimCanvas::PushStep(FAnimStateMachine Before, const FString& Label)
    {
        UndoSteps.push_back({std::move(Before), State, Label});
        if (UndoSteps.size() > MaxUndoSteps)
        {
            UndoSteps.erase(UndoSteps.begin());
        }
        RedoSteps.clear();
        State = ++LastState;
        SanitizeSelection();
    }

    bool FAnimCanvas::Edit(const FString& Label, const std::function<bool()>& Change, bool bMerge)
    {
        CancelGesture();
        FAnimStateMachine Before = Machine;
        if (!Change())
        {
            Machine = std::move(Before);
            return false;
        }
        // LastId no cuenta: no se ve y no hace distinta a la máquina.
        FAnimStateMachine Compared = Before;
        Compared.LastId = Machine.LastId;
        if (Compared == Machine)
        {
            return true; // aceptar un diálogo sin cambiar nada no deja un paso que no deshace nada
        }
        if (bMerge && RedoSteps.empty() && !UndoSteps.empty() && UndoSteps.back().Label == Label && State != SavedState)
        {
            State = ++LastState;
            return true;
        }
        PushStep(std::move(Before), Label);
        return true;
    }

    bool FAnimCanvas::Step(TArray<FStep>& From, TArray<FStep>& To)
    {
        CancelGesture();
        if (From.empty())
        {
            return false;
        }
        FStep Target = std::move(From.back());
        From.pop_back();
        const int32 LastId = std::max(Machine.LastId, Target.Machine.LastId); // un número no vuelve a usarse
        To.push_back({std::move(Machine), State, Target.Label});
        Machine = std::move(Target.Machine);
        Machine.LastId = LastId;
        State = Target.State;
        SanitizeSelection();
        return true;
    }

    // --- Cambios --------------------------------------------------------------------------------------

    bool FAnimCanvas::SaveState(FAnimState Value, FString& OutError)
    {
        Value.Name = Value.Name.TrimStartAndEnd();
        if (Value.Name.IsEmpty())
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoNombreEstado", "Escribe un nombre para el estado."));
        }
        const FAnimState* const Same = Machine.FindStateByName(Value.Name.View());
        if (Same != nullptr && Same->Id != Value.Id)
        {
            OutError = FormatText(FARO_TEXT("Animacion", "NoEstadoRepetido", "Ya hay un estado llamado {}."), Value.Name);
            return false;
        }
        std::ranges::stable_sort(Value.Samples, {}, &FAnimSample::Position);
        for (size_t Index = 1; Index < Value.Samples.size(); ++Index)
        {
            if (Value.Samples[Index].Position == Value.Samples[Index - 1].Position)
            {
                OutError = FormatText(FARO_TEXT("Animacion", "NoMuestraRepetida", "Hay dos clips en el valor {}. Cada uno necesita el suyo."),
                                      FormatAnimNumber(Value.Samples[Index].Position));
                return false;
            }
        }
        if ((Value.Samples.size() > 1 || Value.bMatchRate) && Machine.FindParameter(Value.Parameter) == nullptr)
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoParametroMezcla", "Elige el parámetro: hace falta para mezclar varios clips y para seguir el ritmo."));
        }
        const bool bNew = Value.Id == 0;
        if (!bNew && Machine.FindState(Value.Id) == nullptr)
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoExiste", "Ya no existe."));
        }
        const FString Label = FormatText(bNew ? FARO_TEXT("Animacion", "PasoAnadirEstado", "Añadir el estado {}") : FARO_TEXT("Animacion", "PasoCambiarEstado", "Cambiar el estado {}"),
                                         Value.Name);
        int32 Id = Value.Id;
        const bool bDone = Edit(Label,
                                [&]
                                {
                                    if (bNew)
                                    {
                                        Id = Value.Id = ++Machine.LastId;
                                        if (Machine.States.empty())
                                        {
                                            Machine.EntryState = Id; // el primero vale como inicial
                                        }
                                        Machine.States.push_back(std::move(Value));
                                    }
                                    else
                                    {
                                        *Machine.FindState(Id) = std::move(Value);
                                    }
                                    return true;
                                });
        Select({EAnimItem::State, Id, {}});
        return bDone;
    }

    bool FAnimCanvas::SaveTransition(FAnimTransition Value, FString& OutError)
    {
        if (Machine.FindState(Value.From) == nullptr || Machine.FindState(Value.To) == nullptr)
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoExtremos", "Elige de qué estado sale y a cuál llega."));
        }
        if (Value.From == Value.To)
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoMismoEstado", "Una transición tiene que llevar a otro estado."));
        }
        for (const FAnimCondition& Condition : Value.Conditions)
        {
            const FAnimParameter* const Parameter = Machine.FindParameter(Condition.Parameter);
            const bool bFlag = Condition.Compare == EAnimCompare::IsTrue || Condition.Compare == EAnimCompare::IsFalse;
            if (Parameter == nullptr || Parameter->bFlag != bFlag)
            {
                return Fail(OutError, FARO_TEXT("Animacion", "NoCondicion", "Hay una condición que no corresponde a su parámetro."));
            }
        }
        const bool bNew = Value.Id == 0;
        if (!bNew && Machine.FindTransition(Value.Id) == nullptr)
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoExiste", "Ya no existe."));
        }
        const FString Label = FormatText(bNew ? FARO_TEXT("Animacion", "PasoAnadirTransicion", "Añadir la transición de {} a {}")
                                              : FARO_TEXT("Animacion", "PasoCambiarTransicion", "Cambiar la transición de {} a {}"),
                                         Machine.FindState(Value.From)->Name, Machine.FindState(Value.To)->Name);
        int32 Id = Value.Id;
        const bool bDone = Edit(Label,
                                [&]
                                {
                                    if (bNew)
                                    {
                                        Id = Value.Id = ++Machine.LastId;
                                        Machine.Transitions.push_back(std::move(Value));
                                    }
                                    else
                                    {
                                        *Machine.FindTransition(Id) = std::move(Value);
                                    }
                                    return true;
                                });
        Select({EAnimItem::Transition, Id, {}});
        return bDone;
    }

    bool FAnimCanvas::SaveNotify(FAnimNotify Value, FString& OutError)
    {
        if (Value.Name.IsNone())
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoNombreAviso", "Escribe un nombre para el aviso. El evento del grafo que se llame igual se ejecuta solo."));
        }
        if (Value.Clip.IsEmpty())
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoClipAviso", "Elige en qué clip ocurre."));
        }
        const bool bNew = Value.Id == 0;
        if (!bNew && Machine.FindNotify(Value.Id) == nullptr)
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoExiste", "Ya no existe."));
        }
        const FString Label =
            FormatText(bNew ? FARO_TEXT("Animacion", "PasoAnadirAviso", "Añadir el aviso {}") : FARO_TEXT("Animacion", "PasoCambiarAviso", "Cambiar el aviso {}"), Value.Name);
        int32 Id = Value.Id;
        const bool bDone = Edit(Label,
                                [&]
                                {
                                    if (bNew)
                                    {
                                        Id = Value.Id = ++Machine.LastId;
                                        Machine.Notifies.push_back(std::move(Value));
                                    }
                                    else
                                    {
                                        *Machine.FindNotify(Id) = std::move(Value);
                                    }
                                    return true;
                                });
        Select({EAnimItem::Notify, Id, {}});
        return bDone;
    }

    bool FAnimCanvas::SaveParameter(FName OldName, FAnimParameter Value, FString& OutError)
    {
        if (Value.Name.IsNone())
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoNombreParametro", "Escribe un nombre para el parámetro."));
        }
        const bool bNew = OldName.IsNone();
        const FAnimParameter* const Old = bNew ? nullptr : Machine.FindParameter(OldName);
        if (!bNew && Old == nullptr)
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoExiste", "Ya no existe."));
        }
        if (Value.Name != OldName && Machine.FindParameter(Value.Name) != nullptr)
        {
            OutError = FormatText(FARO_TEXT("Animacion", "NoParametroRepetido", "Ya hay un parámetro llamado {}."), Value.Name);
            return false;
        }
        const auto IsUsed = [&]
        {
            return std::ranges::any_of(Machine.States, [&](const FAnimState& One) { return One.Parameter == OldName; }) ||
                   std::ranges::any_of(Machine.Transitions, [&](const FAnimTransition& One)
                                       { return std::ranges::find(One.Conditions, OldName, &FAnimCondition::Parameter) != One.Conditions.end(); });
        };
        if (Old != nullptr && Old->bFlag != Value.bFlag && IsUsed())
        {
            return Fail(OutError, FARO_TEXT("Animacion", "NoCambiarTipo", "Hay estados o condiciones que lo usan: su tipo no se puede cambiar."));
        }
        const FString Label = FormatText(bNew ? FARO_TEXT("Animacion", "PasoAnadirParametro", "Añadir el parámetro {}")
                                              : FARO_TEXT("Animacion", "PasoCambiarParametro", "Cambiar el parámetro {}"),
                                         Value.Name);
        const FName NewName = Value.Name;
        const bool bDone = Edit(Label,
                                [&]
                                {
                                    if (bNew)
                                    {
                                        Machine.Parameters.push_back(Value);
                                        return true;
                                    }
                                    *std::ranges::find(Machine.Parameters, OldName, &FAnimParameter::Name) = Value;
                                    for (FAnimState& One : Machine.States)
                                    {
                                        if (One.Parameter == OldName)
                                        {
                                            One.Parameter = NewName;
                                        }
                                    }
                                    for (FAnimTransition& One : Machine.Transitions)
                                    {
                                        for (FAnimCondition& Condition : One.Conditions)
                                        {
                                            if (Condition.Parameter == OldName)
                                            {
                                                Condition.Parameter = NewName;
                                            }
                                        }
                                    }
                                    return true;
                                });
        Select({EAnimItem::Parameter, 0, NewName});
        return bDone;
    }

    bool FAnimCanvas::SetMeshPath(const FString& Path)
    {
        return Edit(FARO_TEXT("Animacion", "PasoMalla", "Elegir la malla").ToString(),
                    [&]
                    {
                        Machine.MeshPath = Path;
                        return true;
                    });
    }

    bool FAnimCanvas::SetEntry(int32 StateId)
    {
        const FAnimState* const Target = Machine.FindState(StateId);
        return Target != nullptr && StateId != Machine.EntryState &&
               Edit(FormatText(FARO_TEXT("Animacion", "PasoInicial", "Empezar por {}"), Target->Name),
                    [&]
                    {
                        Machine.EntryState = StateId;
                        return true;
                    });
    }

    bool FAnimCanvas::DeleteSelection(FString& OutError)
    {
        const FAnimRef Item = Selection;
        const FString Label = FormatText(FARO_TEXT("Animacion", "PasoEliminar", "Eliminar {}"), GetItemName(Item));
        FAnimRef Next;
        switch (Item.Kind)
        {
        case EAnimItem::None: return Fail(OutError, FARO_TEXT("Animacion", "NadaElegido", "No hay nada elegido."));
        case EAnimItem::State:
        {
            const auto Found = std::ranges::find(Machine.States, Item.Id, &FAnimState::Id);
            // El de al lado, para no perder el sitio.
            if (Machine.States.size() > 1)
            {
                Next = {EAnimItem::State, (Found + 1 != Machine.States.end() ? *(Found + 1) : *(Found - 1)).Id, {}};
            }
            const bool bDone = Edit(Label,
                                    [&]
                                    {
                                        std::erase_if(Machine.Transitions, [&](const FAnimTransition& One) { return One.From == Item.Id || One.To == Item.Id; });
                                        std::erase_if(Machine.States, [&](const FAnimState& One) { return One.Id == Item.Id; });
                                        if (Machine.EntryState == Item.Id)
                                        {
                                            Machine.EntryState = Machine.States.empty() ? 0 : Machine.States.front().Id;
                                        }
                                        return true;
                                    });
            Select(Next);
            return bDone;
        }
        case EAnimItem::Transition:
        {
            const int32 From = Machine.FindTransition(Item.Id)->From;
            const bool bDone = Edit(Label, [&] { return std::erase_if(Machine.Transitions, [&](const FAnimTransition& One) { return One.Id == Item.Id; }) > 0; });
            Select({EAnimItem::State, From, {}});
            return bDone;
        }
        case EAnimItem::Notify:
            return Edit(Label, [&] { return std::erase_if(Machine.Notifies, [&](const FAnimNotify& One) { return One.Id == Item.Id; }) > 0; });
        case EAnimItem::Parameter:
            for (const FAnimState& One : Machine.States)
            {
                if (One.Parameter == Item.Name && (One.Samples.size() > 1 || One.bMatchRate))
                {
                    OutError = FormatText(FARO_TEXT("Animacion", "NoEliminarEnEstado", "No se puede eliminar {}: lo usa el estado {}."), Item.Name, One.Name);
                    return false;
                }
            }
            for (const FAnimTransition& One : Machine.Transitions)
            {
                if (std::ranges::find(One.Conditions, Item.Name, &FAnimCondition::Parameter) != One.Conditions.end())
                {
                    OutError = FormatText(FARO_TEXT("Animacion", "NoEliminarEnTransicion", "No se puede eliminar {}: lo usa la transición «{}»."), Item.Name,
                                          GetItemName({EAnimItem::Transition, One.Id, {}}));
                    return false;
                }
            }
            return Edit(Label,
                        [&]
                        {
                            for (FAnimState& One : Machine.States)
                            {
                                if (One.Parameter == Item.Name)
                                {
                                    One.Parameter = {}; // lo tenía puesto sin usarlo
                                }
                            }
                            return std::erase_if(Machine.Parameters, [&](const FAnimParameter& One) { return One.Name == Item.Name; }) > 0;
                        });
        }
        return false;
    }

    TArray<int32> FAnimCanvas::GetTransitionsFrom(int32 StateId) const
    {
        TArray<int32> Result;
        for (const FAnimTransition& One : Machine.Transitions)
        {
            if (One.From == StateId)
            {
                Result.push_back(One.Id);
            }
        }
        return Result;
    }

    int32 FAnimCanvas::GetPriority(int32 TransitionId) const
    {
        const FAnimTransition* const One = Machine.FindTransition(TransitionId);
        if (One == nullptr)
        {
            return 0;
        }
        const TArray<int32> All = GetTransitionsFrom(One->From);
        return static_cast<int32>(std::ranges::find(All, TransitionId) - All.begin()) + 1;
    }

    bool FAnimCanvas::CanMovePriority(int32 Direction) const
    {
        if (Selection.Kind != EAnimItem::Transition)
        {
            return false;
        }
        const int32 Target = GetPriority(Selection.Id) + Direction;
        return Target >= 1 && Target <= static_cast<int32>(GetTransitionsFrom(Machine.FindTransition(Selection.Id)->From).size());
    }

    bool FAnimCanvas::MovePriority(int32 Direction)
    {
        if (!CanMovePriority(Direction))
        {
            return false;
        }
        const int32 Id = Selection.Id;
        const TArray<int32> All = GetTransitionsFrom(Machine.FindTransition(Id)->From);
        const int32 Other = All[static_cast<size_t>(GetPriority(Id) - 1 + Direction)];
        return Edit(FARO_TEXT("Animacion", "PasoPrioridad", "Cambiar la prioridad de una transición").ToString(),
                    [&]
                    {
                        // Se cambian una por otra: entre ellas puede haber transiciones de otros estados.
                        std::swap(*Machine.FindTransition(Id), *Machine.FindTransition(Other));
                        return true;
                    });
    }

    bool FAnimCanvas::MoveSelected(const FVector2& Delta)
    {
        if (Selection.Kind != EAnimItem::State)
        {
            return false;
        }
        const int32 Id = Selection.Id;
        return Edit(FormatText(FARO_TEXT("Animacion", "PasoMover", "Mover el estado {}"), Machine.FindState(Id)->Name),
                    [&]
                    {
                        FAnimState& One = *Machine.FindState(Id);
                        One.Position = One.Position + Delta;
                        return true;
                    },
                    true);
    }

    FString FAnimCanvas::MakeUniqueStateName(const FString& Base) const
    {
        FString Name = Base;
        for (int32 Number = 2; Machine.FindStateByName(Name.View()) != nullptr; ++Number)
        {
            Name = FString::Printf("{} {}", Base, Number);
        }
        return Name;
    }

    FVector2 FAnimCanvas::FindFreePosition() const
    {
        FVector2 Position = ToCanvas(ViewSize * 0.5f) - FVector2{StateWidth * 0.5f, StateHeight * 0.5f};
        if (const FAnimState* const Current = Machine.FindState(GetCurrentState()))
        {
            Position = Current->Position + FVector2{StateWidth + 150.0f, 0.0f}; // a su derecha, con sitio para la flecha
        }
        Position = {std::round(Position.X / MoveStep) * MoveStep, std::round(Position.Y / MoveStep) * MoveStep};
        const auto IsTaken = [&]
        {
            const FGraphRect Rect{Position.X, Position.Y, StateWidth, StateHeight};
            return std::ranges::any_of(Machine.States, [&](const FAnimState& One) { return Rect.Intersects(GetStateRect(One)); });
        };
        while (IsTaken())
        {
            Position.Y += StateHeight + 60.0f;
        }
        return Position;
    }

    FAnimState FAnimCanvas::MakeState(const FString& Clip) const
    {
        FAnimState Result;
        Result.Name = MakeUniqueStateName(!Clip.IsEmpty() ? Clip : FARO_TEXT("Animacion", "EstadoNuevo", "Estado").ToString());
        if (!Clip.IsEmpty())
        {
            Result.Samples.push_back({Clip, 0.0f});
        }
        Result.Position = FindFreePosition();
        return Result;
    }

    FAnimTransition FAnimCanvas::MakeTransition(int32 From, int32 To) const
    {
        FAnimTransition Result;
        Result.From = From;
        Result.To = To;
        return Result;
    }

    FAnimNotify FAnimCanvas::MakeNotify(const FString& Clip) const
    {
        FAnimNotify Result;
        Result.Name = FName(FARO_TEXT("Animacion", "AvisoNuevo", "Paso").ToString().View());
        Result.Clip = Clip;
        return Result;
    }

    FAnimParameter FAnimCanvas::MakeParameter() const
    {
        FAnimParameter Result;
        const FString Base = FARO_TEXT("Animacion", "ParametroNuevo", "Parametro").ToString();
        Result.Name = FName(Base.View());
        for (int32 Number = 2; Machine.FindParameter(Result.Name) != nullptr; ++Number)
        {
            Result.Name = FName(FString::Printf("{}{}", Base, Number).View());
        }
        return Result;
    }

    // --- Selección ------------------------------------------------------------------------------------

    bool FAnimCanvas::Exists(const FAnimRef& Item) const
    {
        switch (Item.Kind)
        {
        case EAnimItem::None: return true;
        case EAnimItem::State: return Machine.FindState(Item.Id) != nullptr;
        case EAnimItem::Transition: return Machine.FindTransition(Item.Id) != nullptr;
        case EAnimItem::Notify: return Machine.FindNotify(Item.Id) != nullptr;
        case EAnimItem::Parameter: return Machine.FindParameter(Item.Name) != nullptr;
        }
        return false;
    }

    void FAnimCanvas::SanitizeSelection()
    {
        if (!Exists(Selection))
        {
            Selection = {};
        }
        if (Machine.FindState(WireFrom) == nullptr)
        {
            WireFrom = 0;
        }
    }

    bool FAnimCanvas::Select(const FAnimRef& Item)
    {
        if (!Exists(Item))
        {
            return false;
        }
        Selection = Item;
        return true;
    }

    int32 FAnimCanvas::GetCurrentState() const
    {
        if (Selection.Kind == EAnimItem::Transition)
        {
            return Machine.FindTransition(Selection.Id)->From;
        }
        return Selection.Kind == EAnimItem::State ? Selection.Id : 0;
    }

    bool FAnimCanvas::StepState(int32 Direction)
    {
        if (Machine.States.empty())
        {
            return false;
        }
        if (Selection.Kind == EAnimItem::Transition)
        {
            const FAnimTransition& One = *Machine.FindTransition(Selection.Id);
            return Select({EAnimItem::State, Direction < 0 ? One.From : One.To, {}});
        }
        const auto Found = std::ranges::find(Machine.States, GetCurrentState(), &FAnimState::Id);
        if (Found == Machine.States.end())
        {
            return Select({EAnimItem::State, (Direction < 0 ? Machine.States.back() : Machine.States.front()).Id, {}});
        }
        const auto Target = (Found - Machine.States.begin()) + Direction;
        return Target >= 0 && Target < std::ssize(Machine.States) && Select({EAnimItem::State, Machine.States[static_cast<size_t>(Target)].Id, {}});
    }

    bool FAnimCanvas::StepTransition(int32 Direction)
    {
        const int32 From = GetCurrentState();
        if (From == 0)
        {
            return StepState(Direction);
        }
        const TArray<int32> All = GetTransitionsFrom(From);
        const int32 Row = (Selection.Kind == EAnimItem::Transition ? GetPriority(Selection.Id) : 0) + Direction; // 0 = el estado
        if (Row < 0 || Row > static_cast<int32>(All.size()))
        {
            return false;
        }
        return Row == 0 ? Select({EAnimItem::State, From, {}}) : Select({EAnimItem::Transition, All[static_cast<size_t>(Row - 1)], {}});
    }

    // --- Con palabras ---------------------------------------------------------------------------------

    FString FAnimCanvas::GetItemName(const FAnimRef& Item) const
    {
        if (!Exists(Item))
        {
            return {};
        }
        switch (Item.Kind)
        {
        case EAnimItem::None: break;
        case EAnimItem::State: return Machine.FindState(Item.Id)->Name;
        case EAnimItem::Transition:
        {
            const FAnimTransition& One = *Machine.FindTransition(Item.Id);
            const FAnimState* const From = Machine.FindState(One.From);
            const FAnimState* const To = Machine.FindState(One.To);
            return FormatText(FARO_TEXT("Animacion", "NombreTransicion", "De {} a {}"), From != nullptr ? From->Name : FString("?"), To != nullptr ? To->Name : FString("?"));
        }
        case EAnimItem::Notify: return Machine.FindNotify(Item.Id)->Name.ToString();
        case EAnimItem::Parameter: return Item.Name.ToString();
        }
        return {};
    }

    FString FAnimCanvas::Describe(const FAnimRef& Item) const
    {
        if (Item.Kind == EAnimItem::None || !Exists(Item))
        {
            return FARO_TEXT("Animacion", "NadaElegido", "No hay nada elegido.").ToString();
        }
        switch (Item.Kind)
        {
        case EAnimItem::None: break;
        case EAnimItem::State:
        {
            const FAnimState& One = *Machine.FindState(Item.Id);
            FString Out;
            FString In;
            const auto Append = [](FString& List, int32 Id, const FAnimStateMachine& All)
            {
                const FAnimState* const Other = All.FindState(Id);
                if (Other != nullptr)
                {
                    List = List.IsEmpty() ? Other->Name : FString::Printf("{}, {}", List, Other->Name);
                }
            };
            for (const FAnimTransition& Transition : Machine.Transitions)
            {
                if (Transition.From == Item.Id)
                {
                    Append(Out, Transition.To, Machine);
                }
                if (Transition.To == Item.Id)
                {
                    Append(In, Transition.From, Machine);
                }
            }
            const FString None = FARO_TEXT("Animacion", "Ninguno", "ninguno").ToString();
            return FormatText(FARO_TEXT("Animacion", "DescEstado", "Estado {}. {} Pasa a: {}. Se llega desde: {}."), One.Name, DescribeAnimState(Machine, One),
                              Out.IsEmpty() ? None : Out, In.IsEmpty() ? None : In);
        }
        case EAnimItem::Transition:
        {
            const FAnimTransition& One = *Machine.FindTransition(Item.Id);
            return FormatText(FARO_TEXT("Animacion", "DescTransicion", "{} Prioridad {} de {}."), DescribeAnimTransition(Machine, One), GetPriority(Item.Id),
                              GetTransitionsFrom(One.From).size());
        }
        case EAnimItem::Notify: return DescribeAnimNotify(*Machine.FindNotify(Item.Id));
        case EAnimItem::Parameter:
        {
            const FAnimParameter& One = *Machine.FindParameter(Item.Name);
            if (One.bFlag)
            {
                return FormatText(One.Default != 0.0f ? FARO_TEXT("Animacion", "DescParametroSi", "{}: sí o no, empieza en sí.")
                                                      : FARO_TEXT("Animacion", "DescParametroNo", "{}: sí o no, empieza en no."),
                                  One.Name);
            }
            return FormatText(FARO_TEXT("Animacion", "DescParametro", "{}: número, empieza en {}."), One.Name, FormatAnimNumber(One.Default));
        }
        }
        return {};
    }

    FString FAnimCanvas::DescribeMachine() const
    {
        return FormatText(FARO_TEXT("Animacion", "DescMaquina", "Estados: {}. Transiciones: {}. Parámetros: {}. Avisos: {}."), Machine.States.size(),
                          Machine.Transitions.size(), Machine.Parameters.size(), Machine.Notifies.size());
    }

    // --- Vista ----------------------------------------------------------------------------------------

    FGraphRect FAnimCanvas::GetStateRect(const FAnimState& Value) { return {Value.Position.X, Value.Position.Y, StateWidth, StateHeight}; }

    // En la esquina inferior derecha, dentro del estado: no lo tapa ninguna flecha.
    FGraphRect FAnimCanvas::GetConnectorRect(const FAnimState& Value)
    {
        return {Value.Position.X + StateWidth - ConnectorSize - 6.0f, Value.Position.Y + StateHeight - ConnectorSize - 6.0f, ConnectorSize, ConnectorSize};
    }

    TArray<FAnimWire> FAnimCanvas::GetWires() const
    {
        TArray<FAnimWire> Result;
        std::map<std::pair<int32, int32>, int32> Repeated; // varias entre los mismos dos estados
        for (const FAnimTransition& One : Machine.Transitions)
        {
            const FAnimState* const From = Machine.FindState(One.From);
            const FAnimState* const To = Machine.FindState(One.To);
            if (From == nullptr || To == nullptr)
            {
                continue;
            }
            const FGraphRect A = GetStateRect(*From);
            const FGraphRect B = GetStateRect(*To);
            FVector2 Direction = B.Center() - A.Center();
            const float Distance = Length(Direction);
            Direction = Distance > 1.0f ? Direction / Distance : FVector2{1.0f, 0.0f};
            // Cada sentido se aparta hacia su lado: la de ida y la de vuelta no se pisan.
            const FVector2 Side{-Direction.Y, Direction.X};
            const float Room = std::abs(Side.Y) * StateHeight * 0.5f + std::abs(Side.X) * StateWidth * 0.5f - 4.0f;
            const float Away = std::min(19.0f + 30.0f * static_cast<float>(Repeated[{One.From, One.To}]++), Room);
            FAnimWire Wire;
            Wire.Id = One.Id;
            Wire.Priority = GetPriority(One.Id);
            Wire.Start = ExitPoint(A, A.Center() + Side * Away, Direction);
            Wire.End = ExitPoint(B, B.Center() + Side * Away, Direction * -1.0f);
            const FVector2 Middle = (Wire.Start + Wire.End) * 0.5f;
            Wire.Label = {Middle.X - LabelWidth * 0.5f, Middle.Y - LabelHeight * 0.5f, LabelWidth, LabelHeight};
            Result.push_back(Wire);
        }
        return Result;
    }

    void FAnimCanvas::SetZoom(float NewZoom, const FVector2& Anchor)
    {
        const FVector2 Fixed = ToCanvas(Anchor);
        Zoom = std::clamp(NewZoom, MinZoom, MaxZoom);
        Origin = Fixed - Anchor / GetScale();
    }

    void FAnimCanvas::Frame()
    {
        std::optional<FGraphRect> Bounds;
        for (const FAnimState& One : Machine.States)
        {
            Bounds = Bounds ? Union(*Bounds, GetStateRect(One)) : GetStateRect(One);
        }
        if (!Bounds)
        {
            Zoom = 1.0f;
            Origin = {-40.0f, -40.0f};
            return;
        }
        const float Margin = RevealMargin * 2.0f;
        Zoom = std::clamp(std::min(ViewSize.X / (Bounds->Width + Margin), ViewSize.Y / (Bounds->Height + Margin)) / BaseScale, MinZoom, 1.0f);
        Origin = Bounds->Center() - ViewSize / (GetScale() * 2.0f);
    }

    void FAnimCanvas::RevealSelection()
    {
        std::optional<FGraphRect> Rect;
        if (Selection.Kind == EAnimItem::State)
        {
            Rect = GetStateRect(*Machine.FindState(Selection.Id));
        }
        else if (Selection.Kind == EAnimItem::Transition)
        {
            for (const FAnimWire& Wire : GetWires())
            {
                if (Wire.Id == Selection.Id)
                {
                    Rect = Wire.Label;
                }
            }
        }
        if (!Rect)
        {
            return;
        }
        const FVector2 Visible = ViewSize / GetScale();
        const auto Adjust = [](float& Start, float Size, float Low, float High)
        {
            if (High + RevealMargin > Start + Size)
            {
                Start = High + RevealMargin - Size;
            }
            if (Low - RevealMargin < Start) // si no cabe entero, se ve el principio
            {
                Start = Low - RevealMargin;
            }
        };
        Adjust(Origin.X, Visible.X, Rect->X, Rect->Right());
        Adjust(Origin.Y, Visible.Y, Rect->Y, Rect->Bottom());
    }

    // --- Ratón ----------------------------------------------------------------------------------------

    int32 FAnimCanvas::HitConnector(const FVector2& Point) const
    {
        for (auto One = Machine.States.rbegin(); One != Machine.States.rend(); ++One)
        {
            if (GetStateRect(*One).Contains(Point))
            {
                return GetConnectorRect(*One).Contains(Point) ? One->Id : 0;
            }
        }
        return 0;
    }

    FAnimRef FAnimCanvas::HitTest(const FVector2& Point) const
    {
        const TArray<FAnimWire> Wires = GetWires();
        for (const FAnimWire& Wire : Wires)
        {
            if (Wire.Label.Contains(Point))
            {
                return {EAnimItem::Transition, Wire.Id, {}};
            }
        }
        for (auto One = Machine.States.rbegin(); One != Machine.States.rend(); ++One) // el último se dibuja encima
        {
            if (GetStateRect(*One).Contains(Point))
            {
                return {EAnimItem::State, One->Id, {}};
            }
        }
        for (const FAnimWire& Wire : Wires)
        {
            if (DistanceToSegment(Point, Wire.Start, Wire.End) <= WireHitDistance)
            {
                return {EAnimItem::Transition, Wire.Id, {}};
            }
        }
        return {};
    }

    bool FAnimCanvas::SelectUnderMouse(const FVector2& Screen)
    {
        const FAnimRef Item = HitTest(ToCanvas(Screen));
        if (Item.Kind != EAnimItem::None)
        {
            Selection = Item;
        }
        return Item.Kind != EAnimItem::None;
    }

    FAnimGestureResult FAnimCanvas::MouseDown(const FVector2& Screen, bool bSelectOnly)
    {
        PressedAt = Screen;
        Mouse = ToCanvas(Screen);
        const FAnimRef Item = HitTest(Mouse);
        if (WireFrom != 0)
        {
            const int32 From = std::exchange(WireFrom, 0);
            if (Item.Kind == EAnimItem::State && Item.Id != From)
            {
                return {EAnimGesture::Connect, From, Item.Id};
            }
            return {EAnimGesture::WireCancelled};
        }
        if (bSelectOnly && Item.Kind != EAnimItem::None)
        {
            Selection = Item;
            return {EAnimGesture::Selected};
        }
        if (const int32 Connector = Item.Kind == EAnimItem::State ? HitConnector(Mouse) : 0; Connector != 0)
        {
            Selection = Item;
            WireFrom = Connector;
            bWirePressed = true;
            return {EAnimGesture::WireStarted, Connector};
        }
        if (Item.Kind == EAnimItem::None)
        {
            bPanning = true; // y si no se mueve, al soltar no habrá pasado nada
            return {};
        }
        Selection = Item;
        if (Item.Kind == EAnimItem::State)
        {
            DragState = Item.Id;
            bMoved = false;
            BeforeDrag = Machine;
            GrabOffset = Mouse - Machine.FindState(Item.Id)->Position;
        }
        return {EAnimGesture::Selected};
    }

    bool FAnimCanvas::MouseMove(const FVector2& Screen)
    {
        if (bPanning)
        {
            Pan(Screen - PressedAt);
            PressedAt = Screen;
            return true;
        }
        Mouse = ToCanvas(Screen);
        if (DragState != 0)
        {
            bMoved = bMoved || Length(Screen - PressedAt) >= DragThreshold;
            if (bMoved)
            {
                const FVector2 Target = Mouse - GrabOffset;
                Machine.FindState(DragState)->Position = {std::round(Target.X), std::round(Target.Y)};
            }
            return bMoved;
        }
        return WireFrom != 0;
    }

    FAnimGestureResult FAnimCanvas::MouseUp(const FVector2& Screen)
    {
        MouseMove(Screen);
        if (std::exchange(bPanning, false))
        {
            return {};
        }
        if (const int32 Dragged = std::exchange(DragState, 0); Dragged != 0)
        {
            if (!bMoved)
            {
                return {};
            }
            PushStep(std::move(BeforeDrag), FormatText(FARO_TEXT("Animacion", "PasoMover", "Mover el estado {}"), Machine.FindState(Dragged)->Name));
            return {EAnimGesture::Moved, Dragged};
        }
        if (std::exchange(bWirePressed, false) && WireFrom != 0)
        {
            const FAnimRef Item = HitTest(Mouse);
            if (Item.Kind == EAnimItem::State && Item.Id != WireFrom)
            {
                return {EAnimGesture::Connect, std::exchange(WireFrom, 0), Item.Id};
            }
            if (Item.Kind != EAnimItem::State)
            {
                WireFrom = 0; // arrastrado hasta ninguna parte
                return {EAnimGesture::WireCancelled};
            }
            // Un clic en el conector: la flecha queda enganchada al ratón.
        }
        return {};
    }

    FAnimGestureResult FAnimCanvas::DoubleClick(const FVector2& Screen)
    {
        CancelGesture();
        return SelectUnderMouse(Screen) ? FAnimGestureResult{EAnimGesture::Edit} : FAnimGestureResult{};
    }

    bool FAnimCanvas::CancelGesture()
    {
        const bool bActive = WireFrom != 0 || DragState != 0 || bPanning;
        if (DragState != 0 && bMoved)
        {
            Machine = std::move(BeforeDrag);
        }
        WireFrom = 0;
        bWirePressed = false;
        DragState = 0;
        bMoved = false;
        bPanning = false;
        return bActive;
    }
}
