// WorldTests.cpp — UWorld, ULevel y AActor: ciclo de vida, grupos de tick, creación diferida,
// destrucción durante el tick, subniveles, guardar/cargar niveles en JSON y ausencia de fugas.
#include <filesystem>
#include <string>
#include <vector>

#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/World.h"
#include "Object/GarbageCollector.h"
#include "Object/WeakObjectPtr.h"
#include "TestFramework.h"

using namespace Faro;

namespace WorldTestTypes
{
    // Registro de eventos: "BeginPlay:Nombre", "Tick:Nombre", "EndPlay:Nombre:Motivo".
    std::vector<std::string> GEvents;
    int32 GLiveActors = 0;

    void Record(const char* Event, const UObject& Actor)
    {
        GEvents.push_back(std::string(Event) + ":" + Actor.GetName().ToString().ToStdString());
    }

    int32 CountEvents(std::string_view Prefix)
    {
        int32 Count = 0;
        for (const std::string& Event : GEvents)
        {
            Count += Event.starts_with(Prefix) ? 1 : 0;
        }
        return Count;
    }

    FARO_ENUM(EWorldTestColor, uint8, Blanco, Rojo, Verde);

    class AWorldTestActor : public AActor
    {
        FARO_CLASS(AWorldTestActor, AActor)
    public:
        FARO_PROPERTY("Prueba", float, Intensity) = 1.0f;
        FARO_PROPERTY("Prueba", FString, Label);
        FARO_PROPERTY("Prueba", EWorldTestColor, Color) = EWorldTestColor::Blanco;

        AWorldTestActor() { ++GLiveActors; }
        ~AWorldTestActor() override { --GLiveActors; }

        // Comportamientos opcionales para probar cambios durante el tick.
        AActor* DestroyOnTick = nullptr;
        bool bSpawnOnTick = false;
        bool bUnloadLevelOnTick = false;
        float IntensitySeenAtBeginPlay = -1.0f;

    protected:
        void BeginPlay() override
        {
            IntensitySeenAtBeginPlay = Intensity;
            Record("BeginPlay", *this);
        }
        void Tick(float) override
        {
            Record("Tick", *this);
            if (DestroyOnTick != nullptr)
            {
                DestroyOnTick->Destroy();
                DestroyOnTick = nullptr;
            }
            if (bSpawnOnTick)
            {
                bSpawnOnTick = false;
                FActorSpawnParameters Parameters;
                Parameters.Name = "Nacido";
                GetWorld()->SpawnActor<AWorldTestActor>(FVector3::Zero, FRotator::Zero, Parameters);
            }
            if (bUnloadLevelOnTick)
            {
                bUnloadLevelOnTick = false;
                GetWorld()->UnloadSubLevel(GetLevel()->GetName());
            }
        }
        void EndPlay(EEndPlayReason Reason) override
        {
            GEvents.push_back("EndPlay:" + GetName().ToString().ToStdString() + ":" +
                              std::to_string(static_cast<int32>(Reason)));
        }
    };

    FARO_IMPLEMENT_CLASS(AWorldTestActor);

    AWorldTestActor* Spawn(UWorld& World, const char* Name, ETickGroup Group = ETickGroup::DuringPhysics,
                           ULevel* Level = nullptr)
    {
        FActorSpawnParameters Parameters;
        Parameters.Name = Name;
        Parameters.Level = Level;
        AWorldTestActor* Actor = World.SpawnActorDeferred<AWorldTestActor>(FVector3::Zero, FRotator::Zero, Parameters);
        Actor->TickGroup = Group;
        World.FinishSpawning(Actor);
        return Actor;
    }

    // Destruye el mundo, recolecta y comprueba que no queda nada de la prueba.
    void TearDown(UWorld* World, int32 Baseline)
    {
        World->DestroyWorld();
        FGarbageCollector::Collect();
        FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
        FARO_EXPECT(GLiveActors == 0);
    }
}

using namespace WorldTestTypes;

FARO_TEST(World, ActorLifecycle)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    GEvents.clear();
    UWorld* World = UWorld::CreateWorld("MundoPrueba");
    FARO_EXPECT(World->GetPersistentLevel() != nullptr && World->GetPersistentLevel()->IsPersistentLevel());

    AWorldTestActor* Actor = Spawn(*World, "Faro");
    // El mundo no juega todavía: ni BeginPlay ni tick.
    World->Tick(0.016f);
    FARO_EXPECT(GEvents.empty());
    FARO_EXPECT(Actor->GetWorld() == World && Actor->GetLevel() == World->GetPersistentLevel());

    World->BeginPlay();
    FARO_EXPECT(GEvents.size() == 1 && GEvents[0] == "BeginPlay:Faro");
    World->Tick(0.016f);
    World->Tick(0.016f);
    FARO_EXPECT(CountEvents("Tick:Faro") == 2);

    // Tick pausado: no hace tick, pero sigue vivo.
    Actor->SetActorTickEnabled(false);
    World->Tick(0.016f);
    FARO_EXPECT(CountEvents("Tick:Faro") == 2);

    TWeakObjectPtr<AWorldTestActor> Weak = Actor;
    FARO_EXPECT(Actor->Destroy());
    FARO_EXPECT(!Actor->Destroy()); // Dos veces no repite EndPlay.
    FARO_EXPECT(GEvents.back() == "EndPlay:Faro:0");
    FARO_EXPECT(CountEvents("EndPlay:") == 1);
    FARO_EXPECT(World->GetPersistentLevel()->GetNumActors() == 0);
    FARO_EXPECT(!Weak.IsValid());

    FGarbageCollector::Collect();
    FARO_EXPECT(GLiveActors == 0);
    FARO_EXPECT(Weak.IsStale());
    TearDown(World, Baseline);
}

FARO_TEST(World, TickGroupsRunInOrder)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoGrupos");
    // Creados en desorden a propósito.
    Spawn(*World, "Final", ETickGroup::PostUpdateWork);
    Spawn(*World, "Despues", ETickGroup::PostPhysics);
    Spawn(*World, "Antes", ETickGroup::PrePhysics);
    Spawn(*World, "Durante", ETickGroup::DuringPhysics);
    World->BeginPlay();
    GEvents.clear();
    World->Tick(0.016f);
    const std::vector<std::string> Expected = {"Tick:Antes", "Tick:Durante", "Tick:Despues", "Tick:Final"};
    FARO_EXPECT(GEvents == Expected);
    FARO_EXPECT(World->GetFrameNumber() == 1);
    TearDown(World, Baseline);
}

FARO_TEST(World, DeferredSpawnWaitsForFinish)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    GEvents.clear();
    UWorld* World = UWorld::CreateWorld("MundoDiferido");
    World->BeginPlay();

    AWorldTestActor* Actor = World->SpawnActorDeferred<AWorldTestActor>(FVector3(100.0f, 0.0f, 0.0f));
    FARO_EXPECT(Actor->IsSpawnDeferred() && !Actor->HasActorBegunPlay());
    World->Tick(0.016f);
    FARO_EXPECT(GEvents.empty()); // Ni BeginPlay ni tick mientras es diferido.

    Actor->Intensity = 42.0f; // Configurado antes de que BeginPlay lo vea.
    World->FinishSpawning(Actor);
    FARO_EXPECT(Actor->HasActorBegunPlay());
    FARO_EXPECT_NEAR(Actor->IntensitySeenAtBeginPlay, 42.0f);
    FARO_EXPECT_NEAR(Actor->Location.X, 100.0f);
    World->Tick(0.016f);
    FARO_EXPECT(CountEvents("Tick:") == 1);
    TearDown(World, Baseline);
}

FARO_TEST(World, ChangesDuringTickAreDeferred)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoCambios");
    AWorldTestActor* Killer = Spawn(*World, "Verdugo", ETickGroup::PrePhysics);
    AWorldTestActor* Victim = Spawn(*World, "Victima", ETickGroup::PostPhysics);
    Killer->DestroyOnTick = Victim;
    Killer->bSpawnOnTick = true;
    World->BeginPlay();
    GEvents.clear();

    World->Tick(0.016f);
    // La víctima se destruyó antes de su grupo: no hace tick. El nacido juega ya, pero su
    // primer tick es en el fotograma siguiente.
    FARO_EXPECT(CountEvents("Tick:Victima") == 0);
    FARO_EXPECT(CountEvents("EndPlay:Victima:0") == 1);
    FARO_EXPECT(CountEvents("BeginPlay:Nacido") == 1);
    FARO_EXPECT(CountEvents("Tick:Nacido") == 0);
    FARO_EXPECT(World->FindActor("Victima") == nullptr);
    FARO_EXPECT(World->GetPersistentLevel()->GetNumActors() == 2);

    World->Tick(0.016f);
    FARO_EXPECT(CountEvents("Tick:Nacido") == 1);
    TearDown(World, Baseline);
}

FARO_TEST(World, SubLevelsLoadAndUnload)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    GEvents.clear();
    UWorld* World = UWorld::CreateWorld("MundoSubniveles");
    World->BeginPlay();
    ULevel* Harbor = World->CreateSubLevel("Puerto");
    FARO_EXPECT(Harbor != nullptr && !Harbor->IsPersistentLevel());
    FARO_EXPECT(World->CreateSubLevel("Puerto") == nullptr); // Nombre repetido.
    Spawn(*World, "Grua", ETickGroup::DuringPhysics, Harbor);
    AWorldTestActor* Boat = Spawn(*World, "Barco", ETickGroup::DuringPhysics, Harbor);
    Spawn(*World, "Torre");
    TWeakObjectPtr<ULevel> WeakHarbor = Harbor;
    TWeakObjectPtr<AWorldTestActor> WeakBoat = Boat;
    FARO_EXPECT(World->GetAllActors().size() == 3);

    // El persistente no se descarga; un nombre inexistente tampoco.
    FARO_EXPECT(!World->UnloadSubLevel("Persistente"));
    FARO_EXPECT(!World->UnloadSubLevel("NoExiste"));

    // Descarga pedida desde el tick: se aplaza al final del fotograma.
    Boat->bUnloadLevelOnTick = true;
    World->Tick(0.016f);
    FARO_EXPECT(CountEvents("EndPlay:Grua:1") == 1 && CountEvents("EndPlay:Barco:1") == 1);
    FARO_EXPECT(World->GetSubLevels().empty());
    FARO_EXPECT(World->FindLevel("Puerto") == nullptr);
    FARO_EXPECT(World->GetAllActors().size() == 1);

    FGarbageCollector::Collect();
    FARO_EXPECT(!WeakHarbor.IsValid() && WeakHarbor.IsStale());
    FARO_EXPECT(WeakBoat.IsStale());
    FARO_EXPECT(GLiveActors == 1);

    // Se puede volver a crear un subnivel con el mismo nombre tras descargarlo.
    FARO_EXPECT(World->CreateSubLevel("Puerto") != nullptr);
    TearDown(World, Baseline);
}

FARO_TEST(World, LevelSavedAndReloaded)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* Source = UWorld::CreateWorld("MundoOrigen");
    AWorldTestActor* Lamp = Spawn(*Source, "Linterna", ETickGroup::PostPhysics);
    Lamp->Location = FVector3(10.0f, -20.0f, 30.5f);
    Lamp->Rotation = FRotator(0.0f, 90.0f, 0.0f);
    Lamp->Scale = FVector3(2.0f, 2.0f, 2.0f);
    Lamp->Intensity = 3.5f;
    Lamp->Label = "Luz del muelle";
    Lamp->Color = EWorldTestColor::Rojo;
    Lamp->bCanEverTick = false;
    Spawn(*Source, "Boya");
    const FString Text = UWorld::SaveLevelToJson(*Source->GetPersistentLevel()).ToString(true);
    FARO_EXPECT(Text.View().find("\"Class\": \"AWorldTestActor\"") != std::string_view::npos);
    FARO_EXPECT(Text.View().find("\"Rojo\"") != std::string_view::npos); // Enumeración por nombre.

    // Otro mundo, jugando ya: los actores cargados reciben BeginPlay con sus valores del archivo.
    UWorld* Target = UWorld::CreateWorld("MundoDestino");
    Target->BeginPlay();
    FJsonValue Json;
    FARO_EXPECT(FJsonValue::Parse(Text.View(), Json));
    FString Error;
    FARO_EXPECT(Target->LoadLevelFromJson(*Target->GetPersistentLevel(), Json, &Error));
    FARO_EXPECT(Error.IsEmpty());
    FARO_EXPECT(Target->GetPersistentLevel()->GetNumActors() == 2);

    AWorldTestActor* Loaded = Cast<AWorldTestActor>(Target->FindActor("Linterna"));
    FARO_EXPECT(Loaded != nullptr);
    if (Loaded != nullptr)
    {
        FARO_EXPECT(Loaded->Location == Lamp->Location);
        FARO_EXPECT_NEAR(Loaded->Rotation.Yaw, 90.0f);
        FARO_EXPECT_NEAR(Loaded->Scale.Z, 2.0f);
        FARO_EXPECT_NEAR(Loaded->Intensity, 3.5f);
        FARO_EXPECT_NEAR(Loaded->IntensitySeenAtBeginPlay, 3.5f);
        FARO_EXPECT(Loaded->Label == Lamp->Label);
        FARO_EXPECT(Loaded->Color == EWorldTestColor::Rojo);
        FARO_EXPECT(Loaded->TickGroup == ETickGroup::PostPhysics);
        FARO_EXPECT(!Loaded->bCanEverTick);
        FARO_EXPECT(Loaded->HasActorBegunPlay());
    }
    // Guardar lo cargado da el mismo JSON (salvo el nombre del nivel, que es el mismo aquí).
    FARO_EXPECT(UWorld::SaveLevelToJson(*Target->GetPersistentLevel()).ToString(true) == Text);

    Source->DestroyWorld();
    TearDown(Target, Baseline);
}

FARO_TEST(World, LevelFileAsSubLevel)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    const std::filesystem::path Root = std::filesystem::temp_directory_path() / "FaroNivelesPrueba";
    std::error_code Ignored;
    std::filesystem::remove_all(Root, Ignored);
    std::filesystem::create_directories(Root);
    FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
    FARO_EXPECT(FileSystem.Mount("/NivelesPrueba", Root));

    UWorld* World = UWorld::CreateWorld("MundoArchivos");
    ULevel* Harbor = World->CreateSubLevel("Muelle");
    AWorldTestActor* Crane = Spawn(*World, "Grua", ETickGroup::DuringPhysics, Harbor);
    Crane->Intensity = 8.0f;
    FString Error;
    FARO_EXPECT(World->SaveLevelToFile(*Harbor, "/NivelesPrueba/Muelle.json", &Error));
    FARO_EXPECT(World->UnloadSubLevel("Muelle"));
    FGarbageCollector::Collect();

    ULevel* Reloaded = World->LoadSubLevel("/NivelesPrueba/Muelle.json", &Error);
    FARO_EXPECT(Reloaded != nullptr);
    if (Reloaded != nullptr)
    {
        FARO_EXPECT(Reloaded->GetName() == FName("Muelle"));
        FARO_EXPECT(Reloaded->GetSourcePath().View() == "/NivelesPrueba/Muelle.json");
        AWorldTestActor* Loaded = Cast<AWorldTestActor>(Reloaded->FindActor("Grua"));
        FARO_EXPECT(Loaded != nullptr && Loaded->Intensity == 8.0f);
    }
    // Cargar dos veces el mismo subnivel es un error, no un duplicado.
    FARO_EXPECT(World->LoadSubLevel("/NivelesPrueba/Muelle.json", &Error) == nullptr);
    FARO_EXPECT(!Error.IsEmpty());
    FARO_EXPECT(World->LoadSubLevel("/NivelesPrueba/NoExiste.json", &Error) == nullptr);

    TearDown(World, Baseline);
    FARO_EXPECT(FileSystem.Unmount("/NivelesPrueba"));
    std::filesystem::remove_all(Root, Ignored);
}

FARO_TEST(World, BadLevelLoadsNothing)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UWorld* World = UWorld::CreateWorld("MundoErrores");
    ULevel* Level = World->GetPersistentLevel();
    FString Error;
    FJsonValue Json;

    // Tipo equivocado en el segundo actor: todo o nada, no queda ninguno.
    FARO_EXPECT(FJsonValue::Parse(R"({"$Type":"FaroLevel","Version":1,"Name":"Roto","Actors":[
        {"Class":"AWorldTestActor","Name":"Bueno","Properties":{"Intensity":2}},
        {"Class":"AWorldTestActor","Name":"Malo","Properties":{"Intensity":"mucho"}}]})",
                                  Json));
    FARO_EXPECT(!World->LoadLevelFromJson(*Level, Json, &Error));
    FARO_EXPECT(Error.View().find("Intensity") != std::string_view::npos);
    FARO_EXPECT(Level->GetNumActors() == 0);

    // Clase desconocida: se omite y el resto carga.
    FARO_EXPECT(FJsonValue::Parse(R"({"$Type":"FaroLevel","Version":1,"Name":"Mixto","Actors":[
        {"Class":"AClaseQueNoExiste","Name":"Fantasma"},
        {"Class":"UObject","Name":"NoEsActor"},
        {"Class":"AWorldTestActor","Name":"Real"}]})",
                                  Json));
    FARO_EXPECT(World->LoadLevelFromJson(*Level, Json, &Error));
    FARO_EXPECT(Level->GetNumActors() == 1 && Level->FindActor("Real") != nullptr);

    // Versión futura y archivo que no es un nivel.
    FARO_EXPECT(FJsonValue::Parse(R"({"$Type":"FaroLevel","Version":99,"Actors":[]})", Json));
    FARO_EXPECT(!World->LoadLevelFromJson(*Level, Json, &Error));
    FARO_EXPECT(FJsonValue::Parse(R"({"Health":10})", Json));
    FARO_EXPECT(!World->LoadLevelFromJson(*Level, Json, &Error));

    // Nombre repetido al crear: se usa uno generado, no se pisa al existente.
    FActorSpawnParameters Parameters;
    Parameters.Name = "Real";
    AActor* Twin = World->SpawnActor<AWorldTestActor>(FVector3::Zero, FRotator::Zero, Parameters);
    FARO_EXPECT(Twin != nullptr && Twin->GetName() != FName("Real"));

    TearDown(World, Baseline);
}
