// GraphClass.h — clases de grafo: una clase C++ de actor más un grafo que le añade comportamiento.
//
// Una clase de grafo NO es un UClass nuevo. SpawnGraphActor crea un actor de la clase C++ padre y le
// añade un UGraphComponent que ejecuta el grafo: el actor tiene todas las propiedades, componentes y
// funciones de su padre, y el grafo las usa como propias. Así el actor es un objeto C++ corriente para
// la reflexión, el guardado y la recarga en caliente. GetClass() devuelve la clase C++;
// FindGraphClass, la de grafo.
//
//   UGraphClass* Puerta = NewObject<UGraphClass>(nullptr, "BP_Puerta");
//   Puerta->Graph = FGraph("APuerta");
//   ... añadir nodos y conectarlos ...
//   if (Puerta->Compile().Succeeded())
//   {
//       SpawnGraphActor(*World, *Puerta);
//   }
#pragma once

#include <memory>

#include "Components/ActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/World.h"
#include "Graph/GraphCompiler.h"
#include "Graph/GraphVM.h"

namespace Faro::Scripting
{
    class UGraphClass : public UObject
    {
        FARO_CLASS(UGraphClass, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UGraphClass", "clase de grafo"),
                           FARO_TEXT("Tipos", "UGraphClass.Description",
                                     "Clase de actor cuyo comportamiento se define conectando nodos en un grafo."))
    public:
        FGraph Graph;

        // Si hay errores se conserva el programa anterior. Los actores ya creados siguen con el suyo.
        FGraphCompileResult Compile();
        // nullptr si nunca se compiló bien.
        [[nodiscard]] const FGraphProgramPtr& GetProgram() const noexcept { return Program; }

    private:
        FGraphProgramPtr Program;
    };

    // Une el grafo con su actor: le hace llegar BeginPlay, Tick, EndPlay, solapes y choques.
    //
    // Los solapes y choques son los de los componentes físicos que el actor tenga al empezar a jugar. Su
    // BeginPlay, como el de cualquier componente, ocurre antes que el del actor C++.
    class UGraphComponent : public UActorComponent
    {
        FARO_CLASS(UGraphComponent, UActorComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UGraphComponent", "componente de grafo"),
                           FARO_TEXT("Tipos", "UGraphComponent.Description", "Ejecuta en un actor el grafo de su clase."))
    public:
        // Antes de jugar. Falso si la clase no está compilada o el actor no es de su clase padre.
        bool SetGraphClass(UGraphClass* NewClass);
        [[nodiscard]] UGraphClass* GetGraphClass() const noexcept { return GraphClass; }
        // Para leer y cambiar variables o lanzar eventos. nullptr sin clase de grafo.
        [[nodiscard]] FGraphInstance* GetInstance() const noexcept { return Instance.get(); }

        [[nodiscard]] EDynamicEventMatch MatchDynamicEvent(FName EventName, std::span<const EPropertyType> ParameterTypes) const override;
        bool InvokeDynamicEvent(FName EventName, std::span<const FValue> Arguments) override;
        void AddReferencedObjects(FReferenceCollector& Collector) override;

    protected:
        void BeginPlay() override;
        void TickComponent(float DeltaSeconds) override;
        void EndPlay(EEndPlayReason Reason) override;
        void BeginDestroy() override;

    private:
        void HandleBeginOverlap(UPrimitiveComponent* Own, UPrimitiveComponent* Other);
        void HandleEndOverlap(UPrimitiveComponent* Own, UPrimitiveComponent* Other);
        void HandleHit(const FComponentHit& Hit);

        UGraphClass* GraphClass = nullptr;
        std::shared_ptr<FGraphInstance> Instance;
    };

    // nullptr (y un error en el registro) si la clase no está compilada o su padre no es un actor.
    AActor* SpawnGraphActor(UWorld& World, UGraphClass& Class, const FVector3& Location = FVector3::Zero,
                            const FRotator& Rotation = FRotator::Zero, const FActorSpawnParameters& Parameters = {});
    // Sin BeginPlay hasta UWorld::FinishSpawning: para dar antes valor a las variables de este actor.
    AActor* SpawnGraphActorDeferred(UWorld& World, UGraphClass& Class, const FVector3& Location = FVector3::Zero,
                                    const FRotator& Rotation = FRotator::Zero, const FActorSpawnParameters& Parameters = {});
    // La clase de grafo del actor; nullptr si es un actor de C++ sin grafo.
    [[nodiscard]] UGraphClass* FindGraphClass(const AActor& Actor);
}
