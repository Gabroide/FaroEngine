// ComponentTests.cpp — componentes: jerarquía y transformaciones (relativa/mundial, enganchar y
// desenganchar entre actores), ciclo de vida y tick, conexión con el renderer (mallas, luces,
// cámara), brazo de cámara con retardo, guardado en el nivel y metadatos de accesibilidad.
#include <string>
#include <vector>

#include "Components/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/World.h"
#include "GameFramework/WorldRenderScene.h"
#include "GameplayTags/GameplayTags.h"
#include "Object/GarbageCollector.h"
#include "Object/WeakObjectPtr.h"
#include "TestFramework.h"

using namespace Faro;

namespace ComponentTestTypes
{
    std::vector<std::string> GEvents;

    void Record(const char* Event, const UObject& Object)
    {
        GEvents.push_back(std::string(Event) + ":" + Object.GetName().ToString().ToStdString());
    }

    int32 IndexOf(const std::string& Event)
    {
        for (size_t Index = 0; Index < GEvents.size(); ++Index)
        {
            if (GEvents[Index] == Event)
            {
                return static_cast<int32>(Index);
            }
        }
        return -1;
    }

    class URecorderComponent : public UActorComponent
    {
        FARO_CLASS(URecorderComponent, UActorComponent)
    public:
        URecorderComponent() { bCanEverTick = true; }

    protected:
        void OnRegister() override { Record("Register", *this); }
        void OnUnregister() override { Record("Unregister", *this); }
        void BeginPlay() override { Record("BeginPlay", *this); }
        void TickComponent(float) override { Record("Tick", *this); }
        void EndPlay(EEndPlayReason) override { Record("EndPlay", *this); }
    };
    FARO_IMPLEMENT_CLASS(URecorderComponent);

    // Raíz → Malla (100 cm delante) → Punta (50 cm arriba de la malla), más un grabador.
    class AComponentTestActor : public AActor
    {
        FARO_CLASS(AComponentTestActor, AActor)
    public:
        AComponentTestActor()
        {
            Root = CreateDefaultSubobject<USceneComponent>("Raiz");
            Mesh = CreateDefaultSubobject<UStaticMeshComponent>("Malla");
            Mesh->AttachToComponent(Root);
            Mesh->SetRelativeLocation(FVector3(100.0f, 0.0f, 0.0f));
            Tip = CreateDefaultSubobject<USceneComponent>("Punta");
            Tip->AttachToComponent(Mesh);
            Tip->SetRelativeLocation(FVector3(0.0f, 0.0f, 50.0f));
            Recorder = CreateDefaultSubobject<URecorderComponent>("Grabador");
        }

        USceneComponent* Root = nullptr;
        UStaticMeshComponent* Mesh = nullptr;
        USceneComponent* Tip = nullptr;
        URecorderComponent* Recorder = nullptr;

    protected:
        void BeginPlay() override { Record("BeginPlay", *this); }
        void EndPlay(EEndPlayReason) override { Record("EndPlay", *this); }
    };
    FARO_IMPLEMENT_CLASS(AComponentTestActor);

    // Brazo de cámara con una cámara en su extremo.
    class ACameraRigActor : public AActor
    {
        FARO_CLASS(ACameraRigActor, AActor)
    public:
        ACameraRigActor()
        {
            Root = CreateDefaultSubobject<USceneComponent>("Raiz");
            Arm = CreateDefaultSubobject<USpringArmComponent>("Brazo");
            Arm->AttachToComponent(Root);
            Camera = CreateDefaultSubobject<UCameraComponent>("Camara");
            Camera->AttachToComponent(Arm);
        }
        USceneComponent* Root = nullptr;
        USpringArmComponent* Arm = nullptr;
        UCameraComponent* Camera = nullptr;
    };
    FARO_IMPLEMENT_CLASS(ACameraRigActor);

    bool Near(const FVector3& A, const FVector3& B, float Tolerance = 0.01f)
    {
        return A.Equals(B, Tolerance);
    }

    template <typename T>
    T* SpawnNamed(UWorld& World, const char* Name, const FVector3& Location = FVector3::Zero)
    {
        FActorSpawnParameters Parameters;
        Parameters.Name = Name;
        return World.SpawnActor<T>(Location, FRotator::Zero, Parameters);
    }

    void TearDown(UWorld* World, int32 Baseline)
    {
        World->DestroyWorld();
        FGarbageCollector::Collect();
        FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
    }
}

using namespace ComponentTestTypes;

FARO_TEST(Components, HierarchyMovesTogether)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoComponentes");
    AComponentTestActor* Actor = SpawnNamed<AComponentTestActor>(*World, "Faro", FVector3(10.0f, 20.0f, 30.0f));

    // El primer componente de escena es la raíz y lleva la posición del spawn.
    FARO_EXPECT(Actor->GetRootComponent() == Actor->Root);
    FARO_EXPECT(Actor->GetComponents().size() == 4);
    FARO_EXPECT(Actor->Mesh->IsRegistered() && Actor->Root->IsRegistered());
    FARO_EXPECT(Near(Actor->Root->GetComponentLocation(), FVector3(10.0f, 20.0f, 30.0f)));
    FARO_EXPECT(Near(Actor->Mesh->GetComponentLocation(), FVector3(110.0f, 20.0f, 30.0f)));
    FARO_EXPECT(Near(Actor->Tip->GetComponentLocation(), FVector3(110.0f, 20.0f, 80.0f)));

    // Mover el actor mueve todo el árbol y sincroniza sus propiedades guardables.
    Actor->SetActorLocation(FVector3(0.0f, 0.0f, 0.0f));
    FARO_EXPECT(Near(Actor->Tip->GetComponentLocation(), FVector3(100.0f, 0.0f, 50.0f)));
    FARO_EXPECT(Near(Actor->Location, FVector3::Zero));

    // Girar 90° de guiñada: la malla sigue a 100 cm, ahora en el eje lateral.
    const FRotator Yaw90(0.0f, 90.0f, 0.0f);
    Actor->SetActorRotation(Yaw90);
    const FVector3 ExpectedMesh = Yaw90.RotateVector(FVector3(100.0f, 0.0f, 0.0f));
    FARO_EXPECT(Near(Actor->Mesh->GetComponentLocation(), ExpectedMesh));
    FARO_EXPECT(FMath::Abs(ExpectedMesh.Y) > 99.0f && FMath::Abs(ExpectedMesh.X) < 0.01f);
    FARO_EXPECT(Actor->Mesh->GetComponentRotation().Equals(Yaw90, 0.01f));
    FARO_EXPECT(Actor->Rotation.Equals(Yaw90, 0.01f));

    // Escala del actor: las distancias de los hijos se escalan.
    Actor->SetActorRotation(FRotator::Zero);
    Actor->SetActorScale3D(FVector3(2.0f));
    FARO_EXPECT(Near(Actor->Tip->GetComponentLocation(), FVector3(200.0f, 0.0f, 100.0f)));
    Actor->SetActorScale3D(FVector3::One);

    // Mundial → relativa bajo un padre girado: queda exactamente donde se pidió.
    Actor->SetActorRotation(FRotator(0.0f, 45.0f, 0.0f));
    Actor->Tip->SetWorldLocation(FVector3(-30.0f, 40.0f, 5.0f));
    FARO_EXPECT(Near(Actor->Tip->GetComponentLocation(), FVector3(-30.0f, 40.0f, 5.0f)));
    // ... y sigue al padre cuando este se mueve.
    Actor->SetActorLocation(FVector3(0.0f, 0.0f, 100.0f));
    FARO_EXPECT(Near(Actor->Tip->GetComponentLocation(), FVector3(-30.0f, 40.0f, 105.0f)));

    // Sin ciclos ni autoenganche.
    FARO_EXPECT(!Actor->Root->AttachToComponent(Actor->Tip));
    FARO_EXPECT(!Actor->Root->AttachToComponent(Actor->Root));
    FARO_EXPECT(Actor->Tip->IsAttachedTo(Actor->Root) && !Actor->Root->IsAttachedTo(Actor->Tip));
    FARO_EXPECT(Actor->Root->GetChildrenComponents(true).size() == 2);
    FARO_EXPECT(Actor->Root->GetChildrenComponents(false).size() == 1);

    // Visibilidad heredada.
    Actor->Root->SetVisibility(false);
    FARO_EXPECT(!Actor->Tip->IsVisibleInHierarchy());
    Actor->Root->SetVisibility(true);

    TearDown(World, Baseline);
}

FARO_TEST(Components, AttachActorsKeepWorldAndDetachOnDestroy)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoEnganche");
    AComponentTestActor* Parent = SpawnNamed<AComponentTestActor>(*World, "Barco");
    AComponentTestActor* Child = SpawnNamed<AComponentTestActor>(*World, "Grumete", FVector3(500.0f, 0.0f, 0.0f));

    // KeepWorld: el hijo no se mueve al engancharlo.
    FARO_EXPECT(Child->AttachToActor(Parent, EAttachmentRule::KeepWorld));
    FARO_EXPECT(Near(Child->GetActorLocation(), FVector3(500.0f, 0.0f, 0.0f)));
    FARO_EXPECT(!Parent->AttachToActor(Child, EAttachmentRule::KeepWorld)); // Ciclo entre actores.

    // Mover al padre arrastra al hijo y actualiza las propiedades del hijo.
    Parent->SetActorLocation(FVector3(0.0f, 100.0f, 0.0f));
    FARO_EXPECT(Near(Child->GetActorLocation(), FVector3(500.0f, 100.0f, 0.0f)));
    FARO_EXPECT(Near(Child->Location, FVector3(500.0f, 100.0f, 0.0f)));

    // SnapToTarget: el hijo se coloca en el punto de enganche (la malla del padre).
    FARO_EXPECT(Child->AttachToComponent(Parent->Mesh, EAttachmentRule::SnapToTarget));
    FARO_EXPECT(Near(Child->GetActorLocation(), Parent->Mesh->GetComponentLocation()));

    // Al desengancharse se queda en su sitio del mundo; después se vuelve a enganchar.
    Child->DetachFromActor();
    FARO_EXPECT(Child->GetRootComponent()->GetAttachParent() == nullptr);
    FARO_EXPECT(Near(Child->GetActorLocation(), FVector3(100.0f, 100.0f, 0.0f)));
    FARO_EXPECT(Child->AttachToActor(Parent, EAttachmentRule::KeepWorld));

    // Destruir al padre: el hijo se queda donde estaba en el mundo y suelto.
    TWeakObjectPtr<AComponentTestActor> WeakChild = Child;
    FARO_EXPECT(Parent->Destroy());
    FARO_EXPECT(Child->GetRootComponent()->GetAttachParent() == nullptr);
    FARO_EXPECT(Near(Child->GetActorLocation(), FVector3(100.0f, 100.0f, 0.0f)));
    FGarbageCollector::Collect();
    FARO_EXPECT(WeakChild.IsValid());
    FARO_EXPECT(Child->GetRootComponent()->GetAttachChildren().size() == 1);

    TearDown(World, Baseline);
}

FARO_TEST(Components, LifecycleOrderAndTick)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    GEvents.clear();
    UWorld* World = UWorld::CreateWorld("MundoCiclo");
    AComponentTestActor* Actor = SpawnNamed<AComponentTestActor>(*World, "Faro");
    FARO_EXPECT(IndexOf("Register:Grabador") >= 0);
    FARO_EXPECT(Actor->Recorder->IsActive()); // bAutoActivate al registrar.

    World->BeginPlay();
    // Los componentes empiezan a jugar antes que su actor.
    FARO_EXPECT(IndexOf("BeginPlay:Grabador") >= 0 && IndexOf("BeginPlay:Grabador") < IndexOf("BeginPlay:Faro"));

    World->Tick(0.016f);
    FARO_EXPECT(IndexOf("Tick:Grabador") >= 0);

    // Inactivo o con el tick apagado: no hace tick.
    GEvents.clear();
    Actor->Recorder->Deactivate();
    World->Tick(0.016f);
    Actor->Recorder->Activate();
    Actor->Recorder->SetComponentTickEnabled(false);
    World->Tick(0.016f);
    FARO_EXPECT(IndexOf("Tick:Grabador") < 0);
    Actor->Recorder->SetComponentTickEnabled(true);

    // Un componente añadido en juego se registra y empieza a jugar en el acto.
    GEvents.clear();
    UActorComponent* Added = Actor->AddComponent(URecorderComponent::StaticClass(), "Nuevo");
    FARO_EXPECT(Added != nullptr && Added->IsRegistered() && Added->HasBegunPlay());
    FARO_EXPECT(IndexOf("Register:Nuevo") >= 0 && IndexOf("BeginPlay:Nuevo") > IndexOf("Register:Nuevo"));
    FARO_EXPECT(Actor->AddComponent(AActor::StaticClass()) == nullptr); // No es un componente.

    // Destruir un componente: EndPlay y fuera del actor. La raíz no se puede destruir suelta.
    FARO_EXPECT(Added->DestroyComponent());
    FARO_EXPECT(IndexOf("EndPlay:Nuevo") >= 0 && IndexOf("Unregister:Nuevo") > IndexOf("EndPlay:Nuevo"));
    FARO_EXPECT(Actor->FindComponentByName("Nuevo") == nullptr);
    FARO_EXPECT(!Actor->Root->DestroyComponent());
    FARO_EXPECT(Actor->FindComponentByClass<UStaticMeshComponent>() == Actor->Mesh);
    FARO_EXPECT(Actor->GetComponentsByClass<USceneComponent>().size() == 3);

    // Destruir el actor: su EndPlay antes que el de sus componentes; todos quedan para el GC.
    GEvents.clear();
    TWeakObjectPtr<UStaticMeshComponent> WeakMesh = Actor->Mesh;
    FARO_EXPECT(Actor->Destroy());
    FARO_EXPECT(IndexOf("EndPlay:Faro") >= 0 && IndexOf("EndPlay:Grabador") > IndexOf("EndPlay:Faro"));
    FGarbageCollector::Collect();
    FARO_EXPECT(!WeakMesh.IsValid());

    TearDown(World, Baseline);
}

FARO_TEST(Components, RenderSceneFromWorld)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoRender");

    AComponentTestActor* Lighthouse = SpawnNamed<AComponentTestActor>(*World, "Faro", FVector3(0.0f, 0.0f, 10.0f));
    Lighthouse->Mesh->SetMeshPath(FString("/Engine/Meshes/Muestra.gltf"));
    AComponentTestActor* Hidden = SpawnNamed<AComponentTestActor>(*World, "Oculto");
    Hidden->Mesh->SetMeshPath(FString("/Engine/Meshes/Muestra.gltf"));
    Hidden->Mesh->SetVisibility(false);

    AActor* Lights = SpawnNamed<AActor>(*World, "Luces");
    auto* Sun = Cast<ULightComponent>(Lights->AddComponent(ULightComponent::StaticClass(), "Sol"));
    Sun->LightType = ELightType::Directional;
    Sun->SetWorldRotation(FRotator(-45.0f, 0.0f, 0.0f));
    auto* Lamp = Cast<ULightComponent>(Lights->AddComponent(ULightComponent::StaticClass(), "Farol"));
    Lamp->LightType = ELightType::Spot;
    Lamp->InnerConeAngle = 40.0f; // Mayor que el exterior: se corrige al volcarlo.
    Lamp->OuterConeAngle = 30.0f;
    Lamp->SetRelativeLocation(FVector3(0.0f, 300.0f, 0.0f));
    auto* SecondSun = Cast<ULightComponent>(Lights->AddComponent(ULightComponent::StaticClass(), "OtroSol"));
    SecondSun->LightType = ELightType::Directional;

    ACameraRigActor* Rig = SpawnNamed<ACameraRigActor>(*World, "Jugador");
    Rig->Camera->FieldOfView = 75.0f;

    const FWorldRenderScene Scene = GatherWorldRenderScene(*World);
    // Solo la malla visible y con ruta (las de Luces/Jugador no tienen).
    FARO_EXPECT(Scene.Meshes.size() == 1);
    if (Scene.Meshes.size() == 1)
    {
        const FStaticMeshRenderItem& Item = Scene.Meshes[0];
        FARO_EXPECT(Item.OwnerName == FName("Faro") && Item.ComponentName == FName("Malla"));
        // Fila 3 de la matriz (V·M) = traslación: la malla está 100 cm delante del actor.
        FARO_EXPECT(Near(Item.WorldMatrix.TransformPosition(FVector3::Zero), FVector3(100.0f, 0.0f, 10.0f)));
    }
    // Un solo sol (el segundo se ignora) apuntando a donde mira su componente.
    FARO_EXPECT(Scene.bHasSunFromWorld);
    FARO_EXPECT(Near(Scene.Lighting.Sun.Direction, Sun->GetForwardVector()));
    FARO_EXPECT(Scene.Lighting.LocalLights.size() == 1);
    if (Scene.Lighting.LocalLights.size() == 1)
    {
        const Renderer::FLocalLight& Light = Scene.Lighting.LocalLights[0];
        FARO_EXPECT(Light.Type == Renderer::ELocalLightType::Spot);
        FARO_EXPECT(Near(Light.Position, Lamp->GetComponentLocation()));
        FARO_EXPECT(Light.InnerConeDegrees < Light.OuterConeDegrees);
    }
    // La cámara del brazo: 300 cm detrás del jugador y mirando hacia delante.
    FARO_EXPECT(Scene.bHasCamera && Scene.CameraOwnerName == FName("Jugador"));
    FARO_EXPECT(Near(Scene.Camera.Position, FVector3(-300.0f, 0.0f, 0.0f)));
    FARO_EXPECT(Near(Scene.Camera.GetForward(), FVector3(1.0f, 0.0f, 0.0f)));
    FARO_EXPECT_NEAR(Scene.Camera.FieldOfViewY, 75.0f);

    // La cámara de un actor girado mira hacia donde mira el componente (convención de FCamera).
    Rig->SetActorRotation(FRotator(-20.0f, 135.0f, 0.0f));
    const Renderer::FCamera Turned = Rig->Camera->GetCameraView();
    FARO_EXPECT(Near(Turned.GetForward(), Rig->Camera->GetForwardVector()));

    // Una cámara inactiva no cuenta.
    Rig->Camera->Deactivate();
    FARO_EXPECT(!GatherWorldRenderScene(*World).bHasCamera);

    TearDown(World, Baseline);
}

FARO_TEST(Components, SpringArmLagAndReducedMotion)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoBrazo");
    ACameraRigActor* Rig = SpawnNamed<ACameraRigActor>(*World, "Jugador");
    Rig->Arm->SocketOffset = FVector3(0.0f, 0.0f, 50.0f);
    Rig->Arm->UpdateComponentToWorld();
    FARO_EXPECT(Near(Rig->Camera->GetComponentLocation(), FVector3(-300.0f, 0.0f, 50.0f)));

    // Girar al jugador gira el brazo: la cámara queda detrás según la nueva orientación.
    Rig->SetActorRotation(FRotator(0.0f, 90.0f, 0.0f));
    const FVector3 Behind = FRotator(0.0f, 90.0f, 0.0f).RotateVector(FVector3(-300.0f, 0.0f, 50.0f));
    FARO_EXPECT(Near(Rig->Camera->GetComponentLocation(), Behind));
    Rig->SetActorRotation(FRotator::Zero);

    // Con retardo: tras moverse, la cámara recorre una fracción dt·velocidad (0,05 · 10 = la mitad).
    Rig->Arm->bEnableCameraLag = true;
    Rig->Arm->CameraLagSpeed = 10.0f;
    World->BeginPlay();
    Rig->SetActorLocation(FVector3(1000.0f, 0.0f, 0.0f));
    FARO_EXPECT(Near(Rig->Camera->GetComponentLocation(), FVector3(-300.0f, 0.0f, 50.0f)));
    World->Tick(0.05f);
    FARO_EXPECT(Near(Rig->Camera->GetComponentLocation(), FVector3(200.0f, 0.0f, 50.0f)));
    // Sin retardo deseado, el extremo deseado sigue siendo el exacto.
    FARO_EXPECT(Near(Rig->Arm->GetDesiredSocketTransform().Translation, FVector3(700.0f, 0.0f, 50.0f)));

    // "Reducir animaciones": la cámara va pegada al instante, sin persecución.
    USpringArmComponent::SetReduceMotion(true);
    Rig->SetActorLocation(FVector3(2000.0f, 0.0f, 0.0f));
    FARO_EXPECT(Near(Rig->Camera->GetComponentLocation(), FVector3(1700.0f, 0.0f, 50.0f)));
    World->Tick(0.05f);
    FARO_EXPECT(Near(Rig->Camera->GetComponentLocation(), FVector3(1700.0f, 0.0f, 50.0f)));
    USpringArmComponent::SetReduceMotion(false);

    TearDown(World, Baseline);
}

FARO_TEST(Components, ComponentPropertiesSavedInLevel)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* Source = UWorld::CreateWorld("MundoOrigen");
    AComponentTestActor* Actor = SpawnNamed<AComponentTestActor>(*Source, "Faro", FVector3(1.0f, 2.0f, 3.0f));
    Actor->Mesh->SetMeshPath(FString("/Engine/Meshes/Muestra.gltf"));
    Actor->Mesh->SetRelativeLocation(FVector3(5.0f, 6.0f, 7.0f));
    Actor->Mesh->bCastShadow = false;
    const FJsonValue Json = UWorld::SaveLevelToJson(*Source->GetPersistentLevel());

    UWorld* Target = UWorld::CreateWorld("MundoDestino");
    FString Error;
    FARO_EXPECT(Target->LoadLevelFromJson(*Target->GetPersistentLevel(), Json, &Error));
    auto* Loaded = Cast<AComponentTestActor>(Target->FindActor("Faro"));
    FARO_EXPECT(Loaded != nullptr);
    if (Loaded != nullptr)
    {
        FARO_EXPECT(Loaded->Mesh->MeshPath == FString("/Engine/Meshes/Muestra.gltf"));
        FARO_EXPECT(!Loaded->Mesh->bCastShadow);
        // La transformación mundial se recalcula tras cargar (actor + relativa cargada).
        FARO_EXPECT(Near(Loaded->Mesh->GetComponentLocation(), FVector3(6.0f, 8.0f, 10.0f)));
        FARO_EXPECT(Near(Loaded->Tip->GetComponentLocation(), FVector3(6.0f, 8.0f, 60.0f)));
    }

    Source->DestroyWorld();
    Target->DestroyWorld();
    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
}

FARO_TEST(Components, AccessibilityMetadataOnEveryEngineClass)
{
    const UStruct* Types[] = {&UObject::StaticClass(),
                              &AActor::StaticClass(),
                              &ULevel::StaticClass(),
                              &UWorld::StaticClass(),
                              &UActorComponent::StaticClass(),
                              &USceneComponent::StaticClass(),
                              &UStaticMeshComponent::StaticClass(),
                              &UCameraComponent::StaticClass(),
                              &ULightComponent::StaticClass(),
                              &USpringArmComponent::StaticClass(),
                              &FGameplayTag::StaticStruct(),
                              &FGameplayTagContainer::StaticStruct()};
    for (const UStruct* Type : Types)
    {
        FARO_EXPECT(Type->HasAccessibilityMetadata());
        FARO_EXPECT(!Type->GetDisplayName().ToString().IsEmpty());
        FARO_EXPECT(!Type->GetDescription().ToString().IsEmpty());
        // El nombre legible no es el identificador de C++ (se lee en voz alta).
        FARO_EXPECT(Type->GetDisplayName().ToString() != Type->GetName().ToString());
    }
    FARO_EXPECT(UCameraComponent::StaticClass().GetDisplayName().ToString() == FString("cámara") ||
                UCameraComponent::StaticClass().GetDisplayName().ToString() == FString("camera"));
    // Los metadatos no se heredan: una clase sin ellos no se describe con el texto de su base.
    FARO_EXPECT(!AComponentTestActor::StaticClass().HasAccessibilityMetadata());
    FARO_EXPECT(AComponentTestActor::StaticClass().GetDisplayName().ToString() == FString("AComponentTestActor"));
}
