// GraphClass.cpp — clases de grafo y el componente que las ejecuta (ver GraphClass.h).
#include "Graph/GraphClass.h"

#include <array>

#include "Assert.h"
#include "Object/GarbageCollector.h"
#include "Reflection/Registry.h"

namespace Faro::Scripting
{
    FARO_IMPLEMENT_CLASS(UGraphClass);
    FARO_IMPLEMENT_CLASS(UGraphComponent);

    FGraphCompileResult UGraphClass::Compile()
    {
        FGraphCompileResult Result = CompileGraph(Graph);
        if (Result.Succeeded())
        {
            Program = Result.Program;
        }
        return Result;
    }

    // --- UGraphComponent --------------------------------------------------------------------------

    bool UGraphComponent::SetGraphClass(UGraphClass* NewClass)
    {
        if (HasBegunPlay() || NewClass == nullptr)
        {
            return false;
        }
        std::shared_ptr<FGraphInstance> NewInstance = FGraphInstance::Create(NewClass->GetProgram(), GetOwner());
        if (NewInstance == nullptr)
        {
            return false;
        }
        GraphClass = NewClass;
        Instance = std::move(NewInstance);
        bCanEverTick = Instance->HasEvent(GetEventName(EGraphEvent::Tick));
        return true;
    }

    void UGraphComponent::AddReferencedObjects(FReferenceCollector& Collector)
    {
        Super::AddReferencedObjects(Collector);
        Collector.AddReferencedObject(GraphClass);
    }

    void UGraphComponent::BeginPlay()
    {
        Super::BeginPlay();
        if (Instance != nullptr && Instance->IsStopped())
        {
            Instance = FGraphInstance::Create(GraphClass != nullptr ? GraphClass->GetProgram() : nullptr, GetOwner()); // Se vuelve a jugar.
        }
        if (Instance == nullptr)
        {
            return;
        }
        const bool bBegin = Instance->HasEvent(GetEventName(EGraphEvent::BeginOverlap));
        const bool bEnd = Instance->HasEvent(GetEventName(EGraphEvent::EndOverlap));
        const bool bHit = Instance->HasEvent(GetEventName(EGraphEvent::Hit));
        for (UPrimitiveComponent* Primitive : GetOwner()->GetComponentsByClass<UPrimitiveComponent>())
        {
            if (bBegin)
            {
                Primitive->OnBeginOverlap.AddRaw(this, &UGraphComponent::HandleBeginOverlap);
            }
            if (bEnd)
            {
                Primitive->OnEndOverlap.AddRaw(this, &UGraphComponent::HandleEndOverlap);
            }
            if (bHit)
            {
                Primitive->OnHit.AddRaw(this, &UGraphComponent::HandleHit);
            }
        }
        Instance->RunEvent(GetEventName(EGraphEvent::BeginPlay));
    }

    void UGraphComponent::TickComponent(float DeltaSeconds)
    {
        Super::TickComponent(DeltaSeconds);
        if (Instance != nullptr)
        {
            Instance->RunEvent(GetEventName(EGraphEvent::Tick), std::array{FGraphValue(FValue(DeltaSeconds))});
        }
    }

    void UGraphComponent::EndPlay(EEndPlayReason Reason)
    {
        if (Instance != nullptr)
        {
            Instance->RunEvent(GetEventName(EGraphEvent::EndPlay), std::array{FGraphValue(FValue(static_cast<int64>(Reason)))});
            Instance->Stop();
            for (UPrimitiveComponent* Primitive : GetOwner()->GetComponentsByClass<UPrimitiveComponent>())
            {
                Primitive->OnBeginOverlap.RemoveAll(this);
                Primitive->OnEndOverlap.RemoveAll(this);
                Primitive->OnHit.RemoveAll(this);
            }
        }
        Super::EndPlay(Reason);
    }

    void UGraphComponent::BeginDestroy()
    {
        if (Instance != nullptr)
        {
            Instance->Stop(); // Por si el depurador aún tenía una ejecución suya.
        }
        Super::BeginDestroy();
    }

    void UGraphComponent::HandleBeginOverlap(UPrimitiveComponent* Own, UPrimitiveComponent* Other)
    {
        Instance->RunEvent(GetEventName(EGraphEvent::BeginOverlap),
                           std::array{FGraphValue::FromObject(Other->GetOwner()), FGraphValue::FromObject(Own), FGraphValue::FromObject(Other)});
    }

    void UGraphComponent::HandleEndOverlap(UPrimitiveComponent* Own, UPrimitiveComponent* Other)
    {
        Instance->RunEvent(GetEventName(EGraphEvent::EndOverlap),
                           std::array{FGraphValue::FromObject(Other->GetOwner()), FGraphValue::FromObject(Own), FGraphValue::FromObject(Other)});
    }

    void UGraphComponent::HandleHit(const FComponentHit& Hit)
    {
        Instance->RunEvent(GetEventName(EGraphEvent::Hit),
                           std::array{FGraphValue::FromObject(Hit.Other->GetOwner()), FGraphValue::FromObject(Hit.Component),
                                      FGraphValue::FromObject(Hit.Other), FGraphValue(FValue(Hit.Location)), FGraphValue(FValue(Hit.Normal))});
    }

    EDynamicEventMatch UGraphComponent::MatchDynamicEvent(FName EventName, std::span<const EPropertyType> ParameterTypes) const
    {
        const int32 Index = Instance != nullptr ? Instance->GetProgram().FindEvent(EventName) : -1;
        if (Index < 0)
        {
            return EDynamicEventMatch::NotFound;
        }
        const TArray<FGraphType>& Expected = Instance->GetProgram().Events[static_cast<size_t>(Index)].ParameterTypes;
        if (Expected.size() != ParameterTypes.size())
        {
            return EDynamicEventMatch::WrongParameters;
        }
        for (size_t Parameter = 0; Parameter < Expected.size(); ++Parameter)
        {
            FGraphType Sent;
            if (!ToGraphType(ParameterTypes[Parameter], Sent) || !CanAssign(Sent, Expected[Parameter]))
            {
                return EDynamicEventMatch::WrongParameters;
            }
        }
        return EDynamicEventMatch::Ok;
    }

    bool UGraphComponent::InvokeDynamicEvent(FName EventName, std::span<const FValue> Arguments)
    {
        if (Instance == nullptr)
        {
            return false;
        }
        const TArray<FGraphValue> Values(Arguments.begin(), Arguments.end());
        return Instance->RunEvent(EventName, Values);
    }

    // --- Creación ---------------------------------------------------------------------------------

    AActor* SpawnGraphActorDeferred(UWorld& World, UGraphClass& Class, const FVector3& Location, const FRotator& Rotation,
                                    const FActorSpawnParameters& Parameters)
    {
        const UClass* Parent = Class.GetProgram() != nullptr ? FReflectionRegistry::FindClass(Class.GetProgram()->ParentClassName) : nullptr;
        if (Parent == nullptr || !Parent->IsChildOf(AActor::StaticClass()))
        {
            FARO_LOG(LogGraph, Error, "No se puede crear un actor de {}: no está compilada o su clase padre no es un actor.", Class.GetName());
            return nullptr;
        }
        AActor* Actor = World.SpawnActorDeferred(*Parent, Location, Rotation, Parameters);
        if (Actor != nullptr)
        {
            verify(Actor->CreateDefaultSubobject<UGraphComponent>("Grafo")->SetGraphClass(&Class));
        }
        return Actor;
    }

    AActor* SpawnGraphActor(UWorld& World, UGraphClass& Class, const FVector3& Location, const FRotator& Rotation,
                            const FActorSpawnParameters& Parameters)
    {
        AActor* Actor = SpawnGraphActorDeferred(World, Class, Location, Rotation, Parameters);
        if (Actor != nullptr)
        {
            World.FinishSpawning(Actor);
        }
        return Actor;
    }

    UGraphClass* FindGraphClass(const AActor& Actor)
    {
        const UGraphComponent* Component = Actor.FindComponentByClass<UGraphComponent>();
        return Component != nullptr ? Component->GetGraphClass() : nullptr;
    }
}
