// AnimStateMachine.cpp — ver AnimStateMachine.h.
#include "Animation/AnimStateMachine.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <set>

#include "Math/MathUtility.h"

namespace Faro
{
    namespace
    {
        constexpr int32 PayloadVersion = 1;
        // Un archivo dañado no debe agotar la memoria.
        constexpr int32 MaxItems = 5000;
        // Fuera de estos límites el movimiento se ve ridículo antes que patinar un poco.
        constexpr float MinMatchRate = 0.3f;
        constexpr float MaxMatchRate = 2.0f;
        // Lo que tarda el valor del blend space en recorrer dos tercios del cambio.
        constexpr float SmoothTime = 0.08f;

        template <typename T>
        auto* FindById(T& Items, int32 Id) noexcept
        {
            const auto It = std::ranges::find_if(Items, [Id](const auto& Item) { return Item.Id == Id; });
            return It != Items.end() && Id != 0 ? &*It : nullptr;
        }

        [[nodiscard]] FString GetStateName(const FAnimStateMachine& Machine, int32 Id)
        {
            const FAnimState* const State = Machine.FindState(Id);
            return State != nullptr ? State->Name : FARO_TEXT("Animacion", "EstadoPerdido", "un estado que no existe").ToString();
        }

        [[nodiscard]] FString GetClipLabel(const FString& Clip)
        {
            return Clip.IsEmpty() ? FARO_TEXT("Animacion", "SinClip", "ningún clip").ToString() : Clip;
        }

        [[nodiscard]] const char* GetCompareName(EAnimCompare Compare) noexcept
        {
            switch (Compare)
            {
            case EAnimCompare::Less: return "Less";
            case EAnimCompare::IsTrue: return "IsTrue";
            case EAnimCompare::IsFalse: return "IsFalse";
            case EAnimCompare::Greater: break;
            }
            return "Greater";
        }

        [[nodiscard]] EAnimCompare ParseCompare(std::string_view Name) noexcept
        {
            for (const EAnimCompare Compare : {EAnimCompare::Less, EAnimCompare::IsTrue, EAnimCompare::IsFalse})
            {
                if (Name == GetCompareName(Compare))
                {
                    return Compare;
                }
            }
            return EAnimCompare::Greater;
        }

        // Lectura tolerante: lo que falta toma su valor de serie, y un número absurdo no entra en el juego.
        struct FFields
        {
            const FJsonValue& Json;

            [[nodiscard]] FString Text(std::string_view Key) const
            {
                const FJsonValue* const Value = Json.Find(Key);
                return Value != nullptr ? Value->AsString() : FString();
            }
            [[nodiscard]] float Number(std::string_view Key, float Default) const
            {
                const FJsonValue* const Value = Json.Find(Key);
                const float Result = Value != nullptr ? static_cast<float>(Value->AsNumber(Default)) : Default;
                return std::isfinite(Result) ? Result : Default;
            }
            [[nodiscard]] int32 Id(std::string_view Key) const
            {
                const FJsonValue* const Value = Json.Find(Key);
                const double Result = Value != nullptr ? Value->AsNumber() : 0.0;
                return Result >= 1.0 && Result <= 1e9 ? static_cast<int32>(Result) : 0;
            }
            [[nodiscard]] bool Flag(std::string_view Key, bool bDefault) const
            {
                const FJsonValue* const Value = Json.Find(Key);
                return Value != nullptr ? Value->AsBool(bDefault) : bDefault;
            }
            template <typename TVisit>
            bool ForEach(std::string_view Key, const TVisit& Visit) const
            {
                const FJsonValue* const List = Json.Find(Key);
                if (List != nullptr && (!List->IsArray() || List->Num() > MaxItems))
                {
                    return false;
                }
                for (int32 Index = 0; List != nullptr && Index < List->Num(); ++Index)
                {
                    Visit(FFields{List->GetChild(Index)});
                }
                return true;
            }
        };

        void SortSamples(TArray<FAnimSample>& Samples)
        {
            std::ranges::stable_sort(Samples, {}, &FAnimSample::Position);
        }
    }

    // --- Datos ------------------------------------------------------------------------------------

    const FAnimState* FAnimStateMachine::FindState(int32 Id) const noexcept { return FindById(States, Id); }
    FAnimState* FAnimStateMachine::FindState(int32 Id) noexcept { return FindById(States, Id); }
    const FAnimTransition* FAnimStateMachine::FindTransition(int32 Id) const noexcept { return FindById(Transitions, Id); }
    FAnimTransition* FAnimStateMachine::FindTransition(int32 Id) noexcept { return FindById(Transitions, Id); }
    const FAnimNotify* FAnimStateMachine::FindNotify(int32 Id) const noexcept { return FindById(Notifies, Id); }
    FAnimNotify* FAnimStateMachine::FindNotify(int32 Id) noexcept { return FindById(Notifies, Id); }

    const FAnimState* FAnimStateMachine::FindStateByName(std::string_view Name) const noexcept
    {
        const auto It = std::ranges::find_if(States, [Name](const FAnimState& State) { return State.Name.View() == Name; });
        return It != States.end() ? &*It : nullptr;
    }

    const FAnimParameter* FAnimStateMachine::FindParameter(FName Name) const noexcept
    {
        const auto It = std::ranges::find(Parameters, Name, &FAnimParameter::Name);
        return It != Parameters.end() ? &*It : nullptr;
    }

    FAnimStateMachine FAnimStateMachine::MakeEmpty()
    {
        FAnimStateMachine Machine;
        Machine.Parameters = {{AnimParameters::Speed}, {AnimParameters::VerticalSpeed}, {AnimParameters::InAir, true}, {AnimParameters::Crouched, true}};
        return Machine;
    }

    FAnimStateMachine FAnimStateMachine::MakeCharacterSample(const FString& StepSound)
    {
        constexpr float WalkSpeed = 150.0f; // a la que se anduvo al hacer el clip: el pie no patina
        constexpr float RunSpeed = 420.0f;
        FAnimStateMachine Machine = MakeEmpty();
        Machine.MeshPath = "Meshes/Personaje.gltf";
        const FName Speed(AnimParameters::Speed);
        const auto AddState = [&Machine](FAnimState State)
        {
            State.Id = ++Machine.LastId;
            Machine.States.push_back(std::move(State));
            return Machine.LastId;
        };
        const int32 Idle = AddState({.Name = "Reposo", .Samples = {{"Reposo", 0.0f}}, .bDecorative = true, .Position = {40, 40}});
        const int32 Walk = AddState(
            {.Name = "Andar", .Samples = {{"Andar", WalkSpeed}, {"Correr", RunSpeed}}, .Parameter = Speed, .bMatchRate = true, .Position = {400, 40}});
        const int32 Run =
            AddState({.Name = "Correr", .Samples = {{"Correr", RunSpeed}}, .Parameter = Speed, .bMatchRate = true, .Position = {760, 40}});
        const int32 Jump = AddState({.Name = "Saltar", .Samples = {{"Saltar", 0.0f}}, .bLoop = false, .Position = {400, 260}});
        Machine.EntryState = Idle;

        const FAnimCondition InAir{AnimParameters::InAir, EAnimCompare::IsTrue};
        const FAnimCondition OnGround{AnimParameters::InAir, EAnimCompare::IsFalse};
        const auto Connect = [&Machine](int32 From, int32 To, TArray<FAnimCondition> Conditions, float Duration, bool bKeepPhase = false)
        {
            Machine.Transitions.push_back(
                {.Id = ++Machine.LastId, .From = From, .To = To, .Conditions = std::move(Conditions), .Duration = Duration, .bKeepPhase = bKeepPhase});
        };
        // Saltar va delante: en el aire no importa a qué velocidad se iba.
        Connect(Idle, Jump, {InAir}, 0.12f);
        Connect(Walk, Jump, {InAir}, 0.12f);
        Connect(Run, Jump, {InAir}, 0.12f);
        // Se entra y se sale con valores distintos: con uno solo, una velocidad justo en el límite haría
        // cambiar de estado a cada fotograma.
        Connect(Idle, Walk, {{Speed, EAnimCompare::Greater, 10.0f}}, 0.2f);
        Connect(Walk, Idle, {{Speed, EAnimCompare::Less, 5.0f}}, 0.25f);
        Connect(Walk, Run, {{Speed, EAnimCompare::Greater, 400.0f}}, 0.2f, true);
        Connect(Run, Walk, {{Speed, EAnimCompare::Less, 370.0f}}, 0.2f, true);
        Connect(Jump, Walk, {OnGround, {Speed, EAnimCompare::Greater, 10.0f}}, 0.15f);
        Connect(Jump, Idle, {OnGround}, 0.2f);
        // Los pies se apoyan al llegar delante, una vez cada uno por ciclo.
        for (const char* const Clip : {"Andar", "Correr"})
        {
            for (const float Phase : {0.25f, 0.75f})
            {
                Machine.Notifies.push_back({.Id = ++Machine.LastId, .Name = "Paso", .Clip = Clip, .Phase = Phase, .Sound = StepSound, .Volume = 0.35f});
            }
        }
        return Machine;
    }

    // --- Con palabras -----------------------------------------------------------------------------

    FString FormatAnimNumber(float Value)
    {
        std::string Text = std::format("{:.3f}", Value);
        Text.erase(Text.find_last_not_of('0') + 1);
        if (Text.back() == '.')
        {
            Text.pop_back();
        }
        std::ranges::replace(Text, '.', ',');
        return Text == "-0" ? FString("0") : FString(Text);
    }

    FString DescribeAnimCondition(const FAnimCondition& Condition)
    {
        switch (Condition.Compare)
        {
        case EAnimCompare::IsTrue: return FormatText(FARO_TEXT("Animacion", "CondSi", "{} es sí"), Condition.Parameter);
        case EAnimCompare::IsFalse: return FormatText(FARO_TEXT("Animacion", "CondNo", "{} es no"), Condition.Parameter);
        case EAnimCompare::Less:
            return FormatText(FARO_TEXT("Animacion", "CondMenor", "{} es menor que {}"), Condition.Parameter, FormatAnimNumber(Condition.Value));
        case EAnimCompare::Greater: break;
        }
        return FormatText(FARO_TEXT("Animacion", "CondMayor", "{} es mayor que {}"), Condition.Parameter, FormatAnimNumber(Condition.Value));
    }

    FString DescribeAnimConditions(const FAnimTransition& Transition)
    {
        FString Text;
        for (const FAnimCondition& Condition : Transition.Conditions)
        {
            const FString One = DescribeAnimCondition(Condition);
            Text = Text.IsEmpty() ? FormatText(FARO_TEXT("Animacion", "CondPrimera", "si {}"), One)
                                  : FormatText(FARO_TEXT("Animacion", "CondOtra", "{} y {}"), Text, One);
        }
        if (Transition.bWhenFinished)
        {
            const FString Finished = FARO_TEXT("Animacion", "CondFinal", "cuando termina el clip").ToString();
            return Text.IsEmpty() ? Finished : FormatText(FARO_TEXT("Animacion", "CondFinalY", "{}, {}"), Finished, Text);
        }
        return Text.IsEmpty() ? FARO_TEXT("Animacion", "CondSiempre", "siempre, sin condiciones").ToString() : Text;
    }

    FString DescribeAnimTransition(const FAnimStateMachine& Machine, const FAnimTransition& Transition)
    {
        FString Text = FormatText(FARO_TEXT("Animacion", "Transicion", "De {} a {}, {}. Fundido de {} segundos."), GetStateName(Machine, Transition.From),
                                  GetStateName(Machine, Transition.To), DescribeAnimConditions(Transition), FormatAnimNumber(Transition.Duration));
        if (Transition.bKeepPhase)
        {
            Text = Text + " " + FARO_TEXT("Animacion", "ConservaPaso", "Conserva el paso.").ToString();
        }
        return Text;
    }

    FString DescribeAnimState(const FAnimStateMachine& Machine, const FAnimState& State)
    {
        FString Text;
        if (State.Samples.empty())
        {
            Text = FARO_TEXT("Animacion", "EstadoVacio", "No reproduce nada.").ToString();
        }
        else if (State.Samples.size() == 1)
        {
            const FString Clip = GetClipLabel(State.Samples[0].Clip);
            Text = State.bLoop ? FormatText(FARO_TEXT("Animacion", "EstadoClip", "Reproduce {} en bucle."), Clip)
                               : FormatText(FARO_TEXT("Animacion", "EstadoClipUnaVez", "Reproduce {} una vez."), Clip);
        }
        else
        {
            FString List;
            for (const FAnimSample& Sample : State.Samples)
            {
                const FString One = FormatText(FARO_TEXT("Animacion", "Muestra", "{} en {}"), GetClipLabel(Sample.Clip), FormatAnimNumber(Sample.Position));
                List = List.IsEmpty() ? One : List + ", " + One;
            }
            Text = FormatText(FARO_TEXT("Animacion", "EstadoMezcla", "Mezcla según {}: {}."), State.Parameter, List);
        }
        if (State.Id == Machine.EntryState)
        {
            Text = FARO_TEXT("Animacion", "EstadoInicial", "Estado inicial.").ToString() + " " + Text;
        }
        if (State.PlayRate != 1.0f)
        {
            Text = Text + " " + FormatText(FARO_TEXT("Animacion", "EstadoVelocidad", "Velocidad de reproducción {}."), FormatAnimNumber(State.PlayRate));
        }
        if (State.bMatchRate)
        {
            Text = Text + " " + FormatText(FARO_TEXT("Animacion", "EstadoRitmo", "El ritmo sigue a {}."), State.Parameter);
        }
        if (State.bDecorative)
        {
            Text = Text + " " + FARO_TEXT("Animacion", "EstadoAdorno", "Se para con «reducir animaciones».").ToString();
        }
        return Text;
    }

    FString DescribeAnimNotify(const FAnimNotify& Notify)
    {
        const FString Where = FormatText(FARO_TEXT("Animacion", "Aviso", "{}, en el {} % de {}"), Notify.Name, FormatAnimNumber(std::round(Notify.Phase * 1000.0f) / 10.0f),
                                         GetClipLabel(Notify.Clip));
        return Notify.Sound.IsEmpty() ? Where + "." : FormatText(FARO_TEXT("Animacion", "AvisoSonido", "{}, suena {}."), Where, Notify.Sound);
    }

    // --- Comprobación -----------------------------------------------------------------------------

    TArray<FAnimProblem> CheckAnimStateMachine(const FAnimStateMachine& Machine, const TArray<FString>& Clips)
    {
        TArray<FAnimProblem> Problems;
        const auto Add = [&Problems](int32 Item, bool bError, FString Message) { Problems.push_back({Item, bError, std::move(Message)}); };
        const auto CheckClip = [&](int32 Item, const FString& Owner, const FString& Clip)
        {
            if (Clip.IsEmpty())
            {
                Add(Item, true, FormatText(FARO_TEXT("Animacion", "ErrSinClip", "{}: falta elegir un clip."), Owner));
            }
            else if (!Clips.empty() && std::ranges::find(Clips, Clip) == Clips.end())
            {
                Add(Item, true, FormatText(FARO_TEXT("Animacion", "ErrClip", "{}: la malla no tiene la animación «{}»."), Owner, Clip));
            }
        };
        // Falso si el parámetro no existe o no es del tipo pedido.
        const auto CheckParameter = [&](int32 Item, const FString& Owner, FName Name, bool bFlag)
        {
            const FAnimParameter* const Parameter = Machine.FindParameter(Name);
            if (Parameter == nullptr)
            {
                Add(Item, true, Name.IsNone() ? FormatText(FARO_TEXT("Animacion", "ErrSinParametro", "{}: falta elegir un parámetro."), Owner)
                                              : FormatText(FARO_TEXT("Animacion", "ErrParametro", "{}: no existe el parámetro «{}»."), Owner, Name));
            }
            else if (Parameter->bFlag != bFlag)
            {
                Add(Item, true, bFlag ? FormatText(FARO_TEXT("Animacion", "ErrEsNumero", "{}: «{}» es un número, no un sí o no."), Owner, Name)
                                      : FormatText(FARO_TEXT("Animacion", "ErrEsSiNo", "{}: «{}» es un sí o no, no un número."), Owner, Name));
            }
        };

        if (Machine.States.empty())
        {
            Add(0, true, FARO_TEXT("Animacion", "ErrSinEstados", "La máquina no tiene estados.").ToString());
            return Problems;
        }
        if (Machine.FindState(Machine.EntryState) == nullptr)
        {
            Add(0, true, FARO_TEXT("Animacion", "ErrSinInicial", "Falta elegir el estado inicial.").ToString());
        }

        // Lo que se alcanza desde el inicial.
        std::set<int32> Reached{Machine.EntryState};
        for (size_t Before = 0; Before != Reached.size();)
        {
            Before = Reached.size();
            for (const FAnimTransition& Transition : Machine.Transitions)
            {
                if (Reached.contains(Transition.From))
                {
                    Reached.insert(Transition.To);
                }
            }
        }

        std::set<FString> Names;
        for (const FAnimState& State : Machine.States)
        {
            const FString Owner = FormatText(FARO_TEXT("Animacion", "ErrEstado", "Estado {}"), State.Name);
            if (State.Name.IsEmpty())
            {
                Add(State.Id, true, FARO_TEXT("Animacion", "ErrSinNombre", "Hay un estado sin nombre.").ToString());
            }
            else if (!Names.insert(State.Name).second)
            {
                Add(State.Id, true, FormatText(FARO_TEXT("Animacion", "ErrRepetido", "{}: hay otro estado con el mismo nombre."), Owner));
            }
            if (State.Samples.empty())
            {
                CheckClip(State.Id, Owner, FString());
            }
            for (size_t Index = 0; Index < State.Samples.size(); ++Index)
            {
                CheckClip(State.Id, Owner, State.Samples[Index].Clip);
                if (Index > 0 && State.Samples[Index].Position <= State.Samples[Index - 1].Position)
                {
                    Add(State.Id, true, FormatText(FARO_TEXT("Animacion", "ErrPosicion", "{}: dos muestras están en el mismo valor, {}."), Owner,
                                                   FormatAnimNumber(State.Samples[Index].Position)));
                }
            }
            if (State.Samples.size() > 1 || State.bMatchRate)
            {
                CheckParameter(State.Id, Owner, State.Parameter, false);
            }
            if (State.bMatchRate && !State.Samples.empty() && State.Samples.back().Position <= 0.0f)
            {
                Add(State.Id, false, FormatText(FARO_TEXT("Animacion", "AvisoRitmo", "{}: para que el ritmo siga al parámetro, el clip necesita un valor mayor que 0."), Owner));
            }
            if (!Reached.contains(State.Id))
            {
                Add(State.Id, false, FormatText(FARO_TEXT("Animacion", "AvisoInalcanzable", "{}: ninguna transición llega hasta él desde el estado inicial."), Owner));
            }
        }
        for (const FAnimTransition& Transition : Machine.Transitions)
        {
            const FAnimState* const From = Machine.FindState(Transition.From);
            const FString Owner = FormatText(FARO_TEXT("Animacion", "ErrTransicion", "Transición de {} a {}"), GetStateName(Machine, Transition.From),
                                             GetStateName(Machine, Transition.To));
            if (From == nullptr || Machine.FindState(Transition.To) == nullptr)
            {
                Add(Transition.Id, true, FormatText(FARO_TEXT("Animacion", "ErrExtremo", "{}: le falta un extremo."), Owner));
                continue;
            }
            for (const FAnimCondition& Condition : Transition.Conditions)
            {
                CheckParameter(Transition.Id, Owner, Condition.Parameter, Condition.Compare == EAnimCompare::IsTrue || Condition.Compare == EAnimCompare::IsFalse);
            }
            if (Transition.bWhenFinished && From->bLoop)
            {
                Add(Transition.Id, true, FormatText(FARO_TEXT("Animacion", "ErrBucle", "{}: espera el final de un clip en bucle, que nunca termina."), Owner));
            }
            if (Transition.Conditions.empty() && !Transition.bWhenFinished)
            {
                Add(Transition.Id, false, FormatText(FARO_TEXT("Animacion", "AvisoSiempre", "{}: no tiene condiciones, así que se sigue al momento."), Owner));
            }
        }
        for (const FAnimNotify& Notify : Machine.Notifies)
        {
            const FString Owner = FormatText(FARO_TEXT("Animacion", "ErrAviso", "Aviso {}"), Notify.Name);
            if (Notify.Name.IsNone())
            {
                Add(Notify.Id, true, FARO_TEXT("Animacion", "ErrAvisoSinNombre", "Hay un aviso sin nombre.").ToString());
            }
            CheckClip(Notify.Id, Owner, Notify.Clip);
        }
        return Problems;
    }

    // --- Disco ------------------------------------------------------------------------------------

    std::vector<uint8> WriteAnimPayload(const FAnimStateMachine& Machine)
    {
        const auto Text = [](FJsonValue& Json, const char* Key, const FString& Value) { Json.Add(Key, FJsonValue::MakeString(Value)); };
        const auto Number = [](FJsonValue& Json, const char* Key, double Value) { Json.Add(Key, FJsonValue::MakeNumber(Value)); };
        const auto Flag = [](FJsonValue& Json, const char* Key, bool bValue) { Json.Add(Key, FJsonValue::MakeBool(bValue)); };

        FJsonValue Json = FJsonValue::MakeObject();
        Number(Json, "Version", PayloadVersion);
        Text(Json, "Mesh", Machine.MeshPath);
        Number(Json, "Entry", Machine.EntryState);
        Number(Json, "LastId", Machine.LastId);
        FJsonValue Parameters = FJsonValue::MakeArray();
        for (const FAnimParameter& Parameter : Machine.Parameters)
        {
            FJsonValue Entry = FJsonValue::MakeObject();
            Text(Entry, "Name", Parameter.Name.ToString());
            Flag(Entry, "Flag", Parameter.bFlag);
            Number(Entry, "Default", Parameter.Default);
            Parameters.Add(std::move(Entry));
        }
        Json.Add("Parameters", std::move(Parameters));
        FJsonValue States = FJsonValue::MakeArray();
        for (const FAnimState& State : Machine.States)
        {
            FJsonValue Entry = FJsonValue::MakeObject();
            Number(Entry, "Id", State.Id);
            Text(Entry, "Name", State.Name);
            FJsonValue Samples = FJsonValue::MakeArray();
            for (const FAnimSample& Sample : State.Samples)
            {
                FJsonValue SampleJson = FJsonValue::MakeObject();
                Text(SampleJson, "Clip", Sample.Clip);
                Number(SampleJson, "Position", Sample.Position);
                Samples.Add(std::move(SampleJson));
            }
            Entry.Add("Samples", std::move(Samples));
            Text(Entry, "Parameter", State.Parameter.IsNone() ? FString() : State.Parameter.ToString());
            Number(Entry, "PlayRate", State.PlayRate);
            Flag(Entry, "Loop", State.bLoop);
            Flag(Entry, "MatchRate", State.bMatchRate);
            Flag(Entry, "Decorative", State.bDecorative);
            Number(Entry, "X", State.Position.X);
            Number(Entry, "Y", State.Position.Y);
            States.Add(std::move(Entry));
        }
        Json.Add("States", std::move(States));
        FJsonValue Transitions = FJsonValue::MakeArray();
        for (const FAnimTransition& Transition : Machine.Transitions)
        {
            FJsonValue Entry = FJsonValue::MakeObject();
            Number(Entry, "Id", Transition.Id);
            Number(Entry, "From", Transition.From);
            Number(Entry, "To", Transition.To);
            FJsonValue Conditions = FJsonValue::MakeArray();
            for (const FAnimCondition& Condition : Transition.Conditions)
            {
                FJsonValue ConditionJson = FJsonValue::MakeObject();
                Text(ConditionJson, "Parameter", Condition.Parameter.ToString());
                Text(ConditionJson, "Compare", GetCompareName(Condition.Compare));
                Number(ConditionJson, "Value", Condition.Value);
                Conditions.Add(std::move(ConditionJson));
            }
            Entry.Add("Conditions", std::move(Conditions));
            Flag(Entry, "WhenFinished", Transition.bWhenFinished);
            Number(Entry, "Duration", Transition.Duration);
            Flag(Entry, "KeepPhase", Transition.bKeepPhase);
            Transitions.Add(std::move(Entry));
        }
        Json.Add("Transitions", std::move(Transitions));
        FJsonValue Notifies = FJsonValue::MakeArray();
        for (const FAnimNotify& Notify : Machine.Notifies)
        {
            FJsonValue Entry = FJsonValue::MakeObject();
            Number(Entry, "Id", Notify.Id);
            Text(Entry, "Name", Notify.Name.ToString());
            Text(Entry, "Clip", Notify.Clip);
            Number(Entry, "Phase", Notify.Phase);
            Text(Entry, "Sound", Notify.Sound);
            Number(Entry, "Volume", Notify.Volume);
            Text(Entry, "Subtitle", Notify.Subtitle);
            Notifies.Add(std::move(Entry));
        }
        Json.Add("Notifies", std::move(Notifies));
        const FString Result = Json.ToString(false);
        return {Result.View().begin(), Result.View().end()};
    }

    bool ReadAnimPayload(std::span<const uint8> Bytes, FAnimStateMachine& Out, FString& OutError)
    {
        FJsonValue Json;
        if (!FJsonValue::Parse(std::string_view(reinterpret_cast<const char*>(Bytes.data()), Bytes.size()), Json, &OutError))
        {
            return false;
        }
        const FFields Root{Json};
        const float Version = Root.Number("Version", 0.0f);
        if (Version > PayloadVersion)
        {
            OutError = FARO_TEXT("Animacion", "VersionNueva", "La animación se guardó con una versión más nueva del motor.").ToString();
            return false;
        }
        FAnimStateMachine Machine;
        Machine.MeshPath = Root.Text("Mesh");
        Machine.EntryState = Root.Id("Entry");
        Machine.LastId = Root.Id("LastId");
        std::set<int32> Ids;
        bool bValid = Version >= 1.0f;
        const auto TakeId = [&](const FFields& Fields)
        {
            const int32 Id = Fields.Id("Id");
            bValid = bValid && Id != 0 && Ids.insert(Id).second;
            Machine.LastId = std::max(Machine.LastId, Id);
            return Id;
        };
        bool bLists = Root.ForEach("Parameters",
                                   [&](const FFields& Fields)
                                   {
                                       const FAnimParameter Parameter{FName(Fields.Text("Name")), Fields.Flag("Flag", false), Fields.Number("Default", 0.0f)};
                                       if (!Parameter.Name.IsNone() && Machine.FindParameter(Parameter.Name) == nullptr)
                                       {
                                           Machine.Parameters.push_back(Parameter);
                                       }
                                   });
        bLists = bLists && Root.ForEach("States",
                                        [&](const FFields& Fields)
                                        {
                                            FAnimState State;
                                            State.Id = TakeId(Fields);
                                            State.Name = Fields.Text("Name");
                                            bValid = Fields.ForEach("Samples", [&State](const FFields& Sample)
                                                                    { State.Samples.push_back({Sample.Text("Clip"), Sample.Number("Position", 0.0f)}); }) &&
                                                     bValid;
                                            SortSamples(State.Samples);
                                            State.Parameter = FName(Fields.Text("Parameter"));
                                            State.PlayRate = std::max(Fields.Number("PlayRate", 1.0f), 0.0f);
                                            State.bLoop = Fields.Flag("Loop", true);
                                            State.bMatchRate = Fields.Flag("MatchRate", false);
                                            State.bDecorative = Fields.Flag("Decorative", false);
                                            State.Position = {Fields.Number("X", 0.0f), Fields.Number("Y", 0.0f)};
                                            Machine.States.push_back(std::move(State));
                                        });
        bLists = bLists && Root.ForEach("Transitions",
                                        [&](const FFields& Fields)
                                        {
                                            FAnimTransition Transition;
                                            Transition.Id = TakeId(Fields);
                                            Transition.From = Fields.Id("From");
                                            Transition.To = Fields.Id("To");
                                            bValid = Fields.ForEach("Conditions",
                                                                    [&Transition](const FFields& Condition)
                                                                    {
                                                                        Transition.Conditions.push_back({FName(Condition.Text("Parameter")),
                                                                                                         ParseCompare(Condition.Text("Compare").View()),
                                                                                                         Condition.Number("Value", 0.0f)});
                                                                    }) &&
                                                     bValid;
                                            Transition.bWhenFinished = Fields.Flag("WhenFinished", false);
                                            Transition.Duration = std::max(Fields.Number("Duration", 0.2f), 0.0f);
                                            Transition.bKeepPhase = Fields.Flag("KeepPhase", false);
                                            Machine.Transitions.push_back(std::move(Transition));
                                        });
        bLists = bLists && Root.ForEach("Notifies",
                                        [&](const FFields& Fields)
                                        {
                                            FAnimNotify Notify;
                                            Notify.Id = TakeId(Fields);
                                            Notify.Name = FName(Fields.Text("Name"));
                                            Notify.Clip = Fields.Text("Clip");
                                            Notify.Phase = FMath::Clamp(Fields.Number("Phase", 0.0f), 0.0f, 1.0f);
                                            Notify.Sound = Fields.Text("Sound");
                                            Notify.Volume = FMath::Clamp(Fields.Number("Volume", 1.0f), 0.0f, 1.0f);
                                            Notify.Subtitle = Fields.Text("Subtitle");
                                            Machine.Notifies.push_back(std::move(Notify));
                                        });
        if (!bValid || !bLists)
        {
            OutError = FARO_TEXT("Animacion", "ArchivoDanado", "Los datos de la animación están dañados.").ToString();
            return false;
        }
        Out = std::move(Machine);
        return true;
    }

    std::shared_ptr<const FAnimStateMachine> LoadAnimStateMachine(const FGuid& Id, const FAssetLoader& Loader, FString& OutError)
    {
        FAsset Asset;
        auto Machine = std::make_shared<FAnimStateMachine>();
        if (!Id.IsValid())
        {
            OutError = FARO_TEXT("Animacion", "NoEsta", "No existe ese recurso.").ToString();
            return nullptr;
        }
        if (!Loader(Id, Asset, OutError))
        {
            return nullptr;
        }
        if (Asset.Header.Type != EAssetType::AnimStateMachine)
        {
            OutError = FARO_TEXT("Animacion", "OtroTipo", "El recurso no es una máquina de estados.").ToString();
            return nullptr;
        }
        return ReadAnimPayload(Asset.Payload, *Machine, OutError) ? Machine : nullptr;
    }

    // --- Ejecución --------------------------------------------------------------------------------

    FAnimBlend EvaluateAnimState(const FAnimState& State, float Value)
    {
        FAnimBlend Blend;
        Blend.Rate = State.PlayRate;
        if (State.Samples.empty())
        {
            return Blend;
        }
        float Reference = State.Samples[0].Position;
        Blend.A = State.Samples[0].Clip;
        if (State.Samples.size() > 1)
        {
            // La pareja que rodea al valor. En los extremos se queda la de fuera, con el peso en 0 o en 1: así
            // la pareja no cambia al rozar el borde.
            size_t Upper = 1;
            while (Upper + 1 < State.Samples.size() && Value > State.Samples[Upper].Position)
            {
                ++Upper;
            }
            const FAnimSample& Low = State.Samples[Upper - 1];
            const FAnimSample& High = State.Samples[Upper];
            const float Range = High.Position - Low.Position;
            Blend.A = Low.Clip;
            Blend.B = High.Clip;
            Blend.Weight = Range > 0.0f ? FMath::Clamp((Value - Low.Position) / Range, 0.0f, 1.0f) : 1.0f;
            Reference = FMath::Lerp(Low.Position, High.Position, Blend.Weight);
        }
        if (State.bMatchRate && Reference > 0.0f)
        {
            Blend.Rate *= FMath::Clamp(Value / Reference, MinMatchRate, MaxMatchRate);
        }
        return Blend;
    }

    bool CrossesAnimPhase(float Start, float End, float Phase, bool bLoop) noexcept
    {
        if (End <= Start)
        {
            return false;
        }
        if (!bLoop)
        {
            // Aquí el final sí cuenta: después no hay otra vuelta que lo recoja.
            return Start < 1.0f && Phase >= Start && (Phase < End || (Phase >= 1.0f && End >= 1.0f));
        }
        // La primera vuelta en la que Phase queda en Start o después.
        const float Next = Phase + std::ceil(Start - Phase);
        return Next < End;
    }

    void FAnimStateMachineInstance::SetMachine(std::shared_ptr<const FAnimStateMachine> InMachine)
    {
        Machine = std::move(InMachine);
        Restart();
    }

    void FAnimStateMachineInstance::Restart()
    {
        Values.clear();
        StateId = Machine != nullptr ? Machine->EntryState : 0;
        TimeInState = 0.0f;
        for (size_t Index = 0; Machine != nullptr && Index < Machine->Parameters.size(); ++Index)
        {
            Values[Machine->Parameters[Index].Name] = Machine->Parameters[Index].Default;
        }
        const FAnimState* const State = GetState();
        BlendValue = State != nullptr ? GetValue(State->Parameter) : 0.0f;
    }

    bool FAnimStateMachineInstance::SetValue(FName Parameter, float Value)
    {
        const auto It = Values.find(Parameter);
        if (It == Values.end() || !std::isfinite(Value))
        {
            return false;
        }
        It->second = Value;
        return true;
    }

    float FAnimStateMachineInstance::GetValue(FName Parameter) const
    {
        const auto It = Values.find(Parameter);
        return It != Values.end() ? It->second : 0.0f;
    }

    const FAnimTransition* FAnimStateMachineInstance::FindReadyTransition(bool bFinished) const
    {
        for (size_t Index = 0; Machine != nullptr && Index < Machine->Transitions.size(); ++Index)
        {
            const FAnimTransition& Transition = Machine->Transitions[Index];
            if (Transition.From != StateId || Machine->FindState(Transition.To) == nullptr || (Transition.bWhenFinished && !bFinished))
            {
                continue;
            }
            const bool bReady = std::ranges::all_of(Transition.Conditions,
                                                    [this](const FAnimCondition& Condition)
                                                    {
                                                        // Con un parámetro que ya no existe no se cambia: mejor quieto que al azar.
                                                        const auto It = Values.find(Condition.Parameter);
                                                        if (It == Values.end())
                                                        {
                                                            return false;
                                                        }
                                                        switch (Condition.Compare)
                                                        {
                                                        case EAnimCompare::Less: return It->second < Condition.Value;
                                                        case EAnimCompare::IsTrue: return It->second != 0.0f;
                                                        case EAnimCompare::IsFalse: return It->second == 0.0f;
                                                        case EAnimCompare::Greater: break;
                                                        }
                                                        return It->second > Condition.Value;
                                                    });
            if (bReady)
            {
                return &Transition;
            }
        }
        return nullptr;
    }

    const FAnimTransition* FAnimStateMachineInstance::Update(float DeltaSeconds, bool bFinished, bool bSmooth)
    {
        TimeInState += DeltaSeconds;
        const FAnimTransition* const Transition = FindReadyTransition(bFinished);
        if (Transition != nullptr)
        {
            StateId = Transition->To;
            TimeInState = 0.0f;
        }
        if (const FAnimState* const State = GetState())
        {
            const float Target = GetValue(State->Parameter);
            // Al entrar en un estado se parte del valor actual: del salto ya se ocupa el fundido.
            const float Alpha = Transition != nullptr || !bSmooth ? 1.0f : 1.0f - std::exp(-DeltaSeconds / SmoothTime);
            BlendValue += (Target - BlendValue) * Alpha;
        }
        return Transition;
    }

    FAnimBlend FAnimStateMachineInstance::GetBlend() const
    {
        const FAnimState* const State = GetState();
        return State != nullptr ? EvaluateAnimState(*State, BlendValue) : FAnimBlend{};
    }
}
