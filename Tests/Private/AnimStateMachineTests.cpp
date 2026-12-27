// AnimStateMachineTests.cpp — máquina de estados de animación, blend space 1D y notifies (etapa 13B).
#include "TestFramework.h"

#include <cmath>

#include "Animation/AnimStateMachine.h"
#include "Components/AnimationComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "Graph/GraphClass.h"
#include "Object/GarbageCollector.h"

using namespace Faro;

namespace
{
    constexpr float Frame = 1.0f / 60.0f;

    [[nodiscard]] std::shared_ptr<const FAnimStateMachine> Share(FAnimStateMachine Machine)
    {
        return std::make_shared<const FAnimStateMachine>(std::move(Machine));
    }

    [[nodiscard]] FString StateOf(const FAnimStateMachineInstance& Instance) { return Instance.GetState() != nullptr ? Instance.GetState()->Name : FString(); }

    [[nodiscard]] int32 CountProblems(const FAnimStateMachine& Machine, bool bErrors, const TArray<FString>& Clips = {})
    {
        int32 Count = 0;
        for (const FAnimProblem& Problem : CheckAnimStateMachine(Machine, Clips))
        {
            Count += Problem.bError == bErrors ? 1 : 0;
        }
        return Count;
    }

    struct FCharacterWorld
    {
        UWorld* World = UWorld::CreateWorld("MundoEstados");
        ACharacter* Character = nullptr;
        USkeletalMeshComponent* Body = nullptr;
        UAnimationComponent* Animation = nullptr;

        FCharacterWorld()
        {
            World->BeginPlay();
            Character = World->SpawnActor<ACharacter>(FVector3::Zero);
            Attach(FAnimStateMachine::MakeCharacterSample());
        }
        ~FCharacterWorld()
        {
            USkeletalMeshComponent::SetReduceMotion(false);
            World->DestroyWorld();
            FGarbageCollector::Collect();
        }
        void Attach(FAnimStateMachine Machine)
        {
            Body = Cast<USkeletalMeshComponent>(Character->AddComponent(USkeletalMeshComponent::StaticClass(), "Cuerpo"));
            Body->MeshPath = "Meshes/Personaje.gltf";
            FString Error;
            FARO_EXPECT(Body->LoadMesh(Error));
            Animation = Cast<UAnimationComponent>(Character->AddComponent(UAnimationComponent::StaticClass(), "Animacion"));
            Animation->SetStateMachine(Share(std::move(Machine)));
        }
        void Run(float Seconds, const FVector3& Direction = FVector3::Zero)
        {
            for (int32 Index = 0; Index < static_cast<int32>(Seconds / Frame + 0.5f); ++Index)
            {
                if (Direction != FVector3::Zero)
                {
                    Character->AddMovementInput(Direction);
                }
                World->Tick(Frame);
            }
        }
    };
}

FARO_TEST(AnimState, SampleMachineIsValidAndSurvivesTheDisk)
{
    const FAnimStateMachine Machine = FAnimStateMachine::MakeCharacterSample("/Game/Paso");
    FARO_EXPECT(CheckAnimStateMachine(Machine, {"Reposo", "Andar", "Correr", "Saltar"}).empty());
    FARO_EXPECT(CountProblems(Machine, true, {"Reposo", "Andar", "Correr"}) == 1); // falta Saltar
    FAnimStateMachine Read;
    FString Error;
    FARO_EXPECT(ReadAnimPayload(WriteAnimPayload(Machine), Read, Error));
    FARO_EXPECT(Read == Machine);
}

FARO_TEST(AnimState, DamagedFilesAreRejected)
{
    const auto Fails = [](std::string_view Text)
    {
        FAnimStateMachine Machine;
        Machine.MeshPath = "Intacta";
        FString Error;
        const std::vector<uint8> Bytes(Text.begin(), Text.end());
        const bool bRead = ReadAnimPayload(Bytes, Machine, Error);
        return !bRead && !Error.IsEmpty() && Machine.MeshPath.View() == "Intacta";
    };
    FARO_EXPECT(Fails(""));
    FARO_EXPECT(Fails("{}"));
    FARO_EXPECT(Fails(R"({"Version":99})"));
    FARO_EXPECT(Fails(R"({"Version":1,"States":7})"));
    FARO_EXPECT(Fails(R"({"Version":1,"States":[{"Id":1,"Name":"A"},{"Id":1,"Name":"B"}]})")); // Id repetido
    FARO_EXPECT(Fails(R"({"Version":1,"States":[{"Name":"SinId"}]})"));
}

FARO_TEST(AnimState, CheckFindsWhatIsWrong)
{
    FARO_EXPECT(CountProblems(FAnimStateMachine::MakeEmpty(), true) == 1); // sin estados
    FAnimStateMachine Machine = FAnimStateMachine::MakeCharacterSample();
    Machine.EntryState = 999;
    FARO_EXPECT(CountProblems(Machine, true) == 1);
    FARO_EXPECT(CountProblems(Machine, false) == 4); // y ya no se llega a ninguno

    Machine = FAnimStateMachine::MakeCharacterSample();
    Machine.States[1].Name = "Reposo";                                    // repetido
    Machine.States[1].Samples[1].Position = 150.0f;                       // dos muestras en el mismo valor
    Machine.States[2].Parameter = AnimParameters::InAir;                  // un sí o no donde va un número
    Machine.Transitions[0].Conditions[0].Parameter = "NoExiste";
    Machine.Transitions[1].bWhenFinished = true;                          // Andar está en bucle
    FARO_EXPECT(CountProblems(Machine, true) == 5);
}

FARO_TEST(AnimState, BlendSpaceMixesTheTwoNeighbours)
{
    const FAnimState State{.Samples = {{"A", 100.0f}, {"B", 200.0f}, {"C", 400.0f}}, .Parameter = "V", .bMatchRate = true};
    const FAnimBlend Low = EvaluateAnimState(State, 50.0f);
    FARO_EXPECT(Low.A.View() == "A" && Low.Weight == 0.0f);
    FARO_EXPECT_NEAR(Low.Rate, 0.5f, 1e-4f); // a la mitad de velocidad, pasos a la mitad de ritmo
    const FAnimBlend Middle = EvaluateAnimState(State, 300.0f);
    FARO_EXPECT(Middle.A.View() == "B" && Middle.B.View() == "C");
    FARO_EXPECT_NEAR(Middle.Weight, 0.5f, 1e-4f);
    FARO_EXPECT_NEAR(Middle.Rate, 1.0f, 1e-4f);
    // Al cruzar una muestra cambia la pareja, pero justo antes y justo después manda el mismo clip.
    const FAnimBlend Before = EvaluateAnimState(State, 199.9f);
    const FAnimBlend After = EvaluateAnimState(State, 200.1f);
    FARO_EXPECT(Before.B.View() == "B" && Before.Weight > 0.99f && After.A.View() == "B" && After.Weight < 0.01f);
    const FAnimBlend High = EvaluateAnimState(State, 9000.0f);
    FARO_EXPECT(High.B.View() == "C" && High.Weight == 1.0f && High.Rate == 2.0f); // el ritmo tiene tope
}

FARO_TEST(AnimState, TransitionsFollowTheirOrderAndConditions)
{
    FAnimStateMachineInstance Instance;
    FARO_EXPECT(Instance.Update(Frame, false) == nullptr && Instance.GetState() == nullptr); // sin máquina
    Instance.SetMachine(Share(FAnimStateMachine::MakeCharacterSample()));
    FARO_EXPECT(StateOf(Instance).View() == "Reposo");
    FARO_EXPECT(Instance.Update(Frame, false) == nullptr);
    FARO_EXPECT(!Instance.SetValue("NoExiste", 1.0f) && !Instance.SetValue(AnimParameters::Speed, NAN));
    // Se cumplen las dos: gana Saltar, que va antes.
    FARO_EXPECT(Instance.SetValue(AnimParameters::Speed, 200.0f) && Instance.SetValue(AnimParameters::InAir, 1.0f));
    FARO_EXPECT(Instance.Update(Frame, false) != nullptr && StateOf(Instance).View() == "Saltar");
    FARO_EXPECT(Instance.Update(Frame, false) == nullptr);
    Instance.SetValue(AnimParameters::InAir, 0.0f);
    FARO_EXPECT(Instance.Update(Frame, false) != nullptr && StateOf(Instance).View() == "Andar");
    // Entre los dos límites no se va y viene.
    Instance.SetValue(AnimParameters::Speed, 410.0f);
    FARO_EXPECT(Instance.Update(Frame, false) != nullptr && StateOf(Instance).View() == "Correr");
    Instance.SetValue(AnimParameters::Speed, 390.0f);
    FARO_EXPECT(Instance.Update(Frame, false) == nullptr && StateOf(Instance).View() == "Correr");
}

FARO_TEST(AnimState, EndOfClipAndPingPong)
{
    FAnimStateMachine Machine = FAnimStateMachine::MakeEmpty();
    Machine.States = {{.Id = 1, .Name = "A", .Samples = {{"X"}}, .bLoop = false}, {.Id = 2, .Name = "B", .Samples = {{"X"}}, .bLoop = false}};
    Machine.Transitions = {{.Id = 3, .From = 1, .To = 2, .bWhenFinished = true}, {.Id = 4, .From = 2, .To = 1}};
    Machine.EntryState = 1;
    FAnimStateMachineInstance Instance;
    Instance.SetMachine(Share(Machine));
    FARO_EXPECT(Instance.Update(Frame, false) == nullptr);
    FARO_EXPECT(Instance.Update(Frame, true) != nullptr && StateOf(Instance).View() == "B");
    // Sin condiciones se devuelve al momento, pero una vez por fotograma: no se cuelga.
    FARO_EXPECT(Instance.Update(Frame, false) != nullptr && StateOf(Instance).View() == "A");
}

FARO_TEST(AnimState, NotifyPhaseIsCrossedExactlyOnce)
{
    // Un bucle recorrido a pasos desiguales: una vez por vuelta, ni más ni menos.
    for (const float Phase : {0.0f, 0.25f, 0.999f})
    {
        float Position = 0.0f;
        int32 Count = 0;
        for (int32 Step = 0; Step < 1000; ++Step)
        {
            const float End = Position + (Step % 3 == 0 ? 0.013f : 0.031f);
            Count += CrossesAnimPhase(Position, End, Phase, true) ? 1 : 0;
            Position = End - std::floor(End);
        }
        FARO_EXPECT(Count == 25 || Count == 24); // 1000 pasos son 24,99 vueltas
    }
    FARO_EXPECT(CrossesAnimPhase(0.9f, 1.1f, 0.0f, true) && !CrossesAnimPhase(0.9f, 1.0f, 0.0f, true));
    FARO_EXPECT(!CrossesAnimPhase(0.5f, 0.5f, 0.5f, true)); // en pausa no pasa nada
    // Sin bucle, el final cuenta una vez y no se repite mientras se queda quieto.
    FARO_EXPECT(CrossesAnimPhase(0.9f, 1.05f, 1.0f, false) && !CrossesAnimPhase(1.0f, 1.1f, 1.0f, false));
    FARO_EXPECT(!CrossesAnimPhase(0.9f, 1.3f, 0.2f, false));
}

FARO_TEST(AnimState, IsToldInWords)
{
    const FAnimStateMachine Machine = FAnimStateMachine::MakeCharacterSample("/Game/Paso");
    FARO_EXPECT(FormatAnimNumber(0.25f).View() == "0,25" && FormatAnimNumber(-0.0f).View() == "0" && FormatAnimNumber(420.0f).View() == "420");
    FARO_EXPECT(DescribeAnimTransition(Machine, Machine.Transitions[3]).View() == "De Reposo a Andar, si Velocidad es mayor que 10. Fundido de 0,2 segundos.");
    FARO_EXPECT(DescribeAnimState(Machine, Machine.States[1]).View() ==
                "Mezcla según Velocidad: Andar en 150, Correr en 420. El ritmo sigue a Velocidad.");
    FARO_EXPECT(DescribeAnimNotify(Machine.Notifies[0]).View() == "Paso, en el 25 % de Andar, suena /Game/Paso.");
}

FARO_TEST(AnimState, CharacterMovementDrivesSmoothTransitions)
{
    FCharacterWorld Test;
    TArray<FString> States;
    Test.Animation->OnStateChanged.Add([&States](const FAnimState*, const FAnimState* New) { States.push_back(New->Name); });
    // Lo más que se mueve un hueso en un fotograma, en cm y respecto al cuerpo.
    float Largest = 0.0f;
    Renderer::FSkeletonPose Last;
    const auto Run = [&](float Seconds, const FVector3& Direction = FVector3::Zero)
    {
        for (int32 Index = 0; Index < static_cast<int32>(Seconds / Frame + 0.5f); ++Index)
        {
            Test.Run(Frame, Direction);
            const Renderer::FSkeleton& Skeleton = Test.Body->GetMeshData()->Skeleton;
            if (!Last.empty())
            {
                const auto Old = Skeleton.ComputeGlobalMatrices(Last);
                const auto New = Skeleton.ComputeGlobalMatrices(Test.Body->GetPose());
                for (size_t Bone = 0; Bone < New.size(); ++Bone)
                {
                    Largest = FMath::Max(Largest, (New[Bone].GetOrigin() - Old[Bone].GetOrigin()).Length());
                }
            }
            Last = Test.Body->GetPose();
        }
    };
    Run(0.5f);
    FARO_EXPECT(Test.Animation->GetStateName().View() == "Reposo");
    Run(1.5f, FVector3(1, 0, 0));
    FARO_EXPECT(Test.Animation->GetStateName().View() == "Correr" && Test.Body->GetClipName().View() == "Correr");
    Test.Character->Jump();
    Run(0.3f, FVector3(1, 0, 0));
    FARO_EXPECT(Test.Animation->GetStateName().View() == "Saltar");
    Run(2.0f);
    FARO_EXPECT(Test.Animation->GetStateName().View() == "Reposo" && Test.Body->GetClipName().View() == "Reposo");
    FARO_EXPECT(States.size() >= 5 && States[0].View() == "Reposo" && States[1].View() == "Andar" && States[2].View() == "Correr" && States[3].View() == "Saltar");
    // Corriendo, un pie recorre unos 10 cm por fotograma; un cambio sin fundido daría saltos de 50 o más.
    FARO_EXPECT(Largest > 1.0f && Largest < 22.0f);
}

FARO_TEST(AnimState, StepsSoundAndCallTheGraph)
{
    UWorld* const World = UWorld::CreateWorld("MundoPasos");
    World->BeginPlay();
    auto* const Class = NewObject<Scripting::UGraphClass>(World->GetPersistentLevel());
    Class->Graph = Scripting::FGraph("ACharacter");
    FARO_EXPECT(Class->Graph.AddVariable("Pisado", Scripting::EGraphType::Bool));
    const int32 Event = Class->Graph.AddCustomEvent("Paso");
    const int32 Set = Class->Graph.AddSetVariable("Pisado");
    FARO_EXPECT(Class->Graph.SetPinDefault({Set, "Value"}, Scripting::FGraphValue(FValue(true))));
    FARO_EXPECT(Class->Graph.Connect({Event, "Then"}, {Set, "Exec"}));
    FARO_EXPECT(Class->Compile().Succeeded());
    auto* const Character = Cast<ACharacter>(Scripting::SpawnGraphActor(*World, *Class));
    FARO_EXPECT(Character != nullptr);
    if (Character != nullptr)
    {
        auto* const Body = Cast<USkeletalMeshComponent>(Character->AddComponent(USkeletalMeshComponent::StaticClass(), "Cuerpo"));
        Body->MeshPath = "Meshes/Personaje.gltf";
        FString Error;
        FARO_EXPECT(Body->LoadMesh(Error));
        auto* const Animation = Cast<UAnimationComponent>(Character->AddComponent(UAnimationComponent::StaticClass(), "Animacion"));
        Audio::FSoundData Tone;
        Tone.SampleRate = 22050;
        Tone.ChannelCount = 1;
        Tone.Samples.assign(2205, 1000);
        FSoundLibrary::Get().AddGenerated("generado:paso-prueba", std::move(Tone));
        Animation->SetStateMachine(Share(FAnimStateMachine::MakeCharacterSample("generado:paso-prueba")));
        int32 Steps = 0;
        Animation->OnNotify.Add([&Steps](const FAnimNotify& Notify) { Steps += Notify.Name == FName("Paso") ? 1 : 0; });
        for (int32 Index = 0; Index < 30; ++Index)
        {
            World->Tick(Frame);
        }
        const Scripting::FGraphInstance* const Instance = Character->FindComponentByClass<Scripting::UGraphComponent>()->GetInstance();
        FARO_EXPECT(Steps == 0 && Character->FindComponentByClass<UAudioComponent>() == nullptr); // quieto no hay pasos
        for (int32 Index = 0; Index < 180; ++Index)
        {
            Character->AddMovementInput(FVector3(1, 0, 0));
            World->Tick(Frame);
        }
        // Tres segundos corriendo: dos pasos por ciclo de 0,64 s, algo más rápido por ir a 450 cm/s.
        FARO_EXPECT(Steps >= 8 && Steps <= 11);
        Scripting::FGraphValue Stepped;
        FARO_EXPECT(Instance->GetVariable("Pisado", Stepped) && Stepped.AsBool());
        const auto* const Sound = Character->FindComponentByClass<UAudioComponent>();
        FARO_EXPECT(Sound != nullptr && Sound->SoundPath.View() == "generado:paso-prueba");
    }
    World->DestroyWorld();
    FGarbageCollector::Collect();
}

FARO_TEST(AnimState, ReduceMotionStopsOnlyTheDecoration)
{
    FCharacterWorld Test;
    USkeletalMeshComponent::SetReduceMotion(true);
    Test.Run(0.2f);
    FARO_EXPECT(Test.Body->IsPaused()); // respirar es un adorno
    Test.Run(1.0f, FVector3(1, 0, 0));
    FARO_EXPECT(!Test.Body->IsPaused() && !Test.Body->IsInTransition() && Test.Body->GetClipName().View() == "Correr");
}
