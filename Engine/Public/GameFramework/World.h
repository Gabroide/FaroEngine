// World.h — UWorld: el contenedor de todo lo que existe en una partida (o en el viewport del editor).
//
// Responsabilidades:
//  - Niveles: uno persistente y subniveles que se cargan y descargan (Level.h).
//  - Actores: crearlos (SpawnActor / SpawnActorDeferred), su BeginPlay/EndPlay y su destrucción.
//  - Tick: cada fotograma recorre los grupos de tick en orden (ETickGroup).
//  - Física: simula entre DuringPhysics y PostPhysics (Components/PrimitiveComponent.h).
//  - Niveles en JSON: guardar y cargar (formato en Level.h).
//
// Por qué los cambios durante el tick se aplazan: si un actor destruye a otro (o se crea uno
// nuevo) mientras se recorre la lista de actores, borrar o insertar en esa lista invalidaría el
// recorrido. Por eso el tick trabaja sobre una instantánea tomada al empezar el fotograma, los
// destruidos se sacan de sus niveles al terminar cada grupo y los subniveles que se descargan
// durante el tick se descargan al terminar el fotograma.
//
// El mundo se crea como raíz del recolector (CreateWorld) y DestroyWorld lo deja listo para que
// la siguiente recolección lo libere junto con sus niveles y actores.
#pragma once

#include <memory>
#include <string_view>

#include "Containers/Array.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Level.h"
#include "Json/Json.h"
#include "Log.h"
#include "Object/Object.h"
#include "TimerManager.h"

FARO_DECLARE_ENGINE_LOG_CATEGORY(LogWorld);

namespace Faro
{
    class AGameModeBase;
    class AGameStateBase;
    class APlayerController;
    class UPrimitiveComponent;
    namespace Physics
    {
        class FPhysicsWorld;
    }

    // Parámetros opcionales de creación de un actor.
    struct FActorSpawnParameters
    {
        FName Name;               // Vacío: "Clase_N".
        ULevel* Level = nullptr;  // nullptr: el nivel persistente.
    };

    class UWorld : public UObject
    {
        FARO_CLASS(UWorld, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UWorld", "mundo"),
                           FARO_TEXT("Tipos", "UWorld.Description",
                                     "Contiene los niveles y actores de una partida o del viewport del editor."))
    public:
        UWorld();
        ~UWorld() override;

        // Crea un mundo (raíz del recolector) con su nivel persistente vacío.
        [[nodiscard]] static UWorld* CreateWorld(FName WorldName);
        // EndPlay a todo si se estaba jugando, quita la raíz y marca para destruir mundo, niveles
        // y actores. La memoria se libera en la siguiente recolección.
        void DestroyWorld();

        // --- Juego -----------------------------------------------------------------------------
        void BeginPlay();
        [[nodiscard]] bool HasBegunPlay() const noexcept { return bHasBegunPlay; }
        // Un fotograma: los grupos de tick en orden. Solo hace algo si el mundo está jugando.
        void Tick(float DeltaSeconds);
        [[nodiscard]] bool IsTicking() const noexcept { return bIsTicking; }
        [[nodiscard]] uint64 GetFrameNumber() const noexcept { return FrameNumber; }

        // --- Partida (etapa 05C, ver GameFramework/GameModeBase.h) ----------------------------
        // Clase del GameMode que BeginPlay creará (debe derivar de AGameModeBase). Sin ella (por
        // defecto), el mundo juega sin GameMode ni jugador: así lo usan el editor y las pruebas de 05A.
        void SetGameModeClass(const UClass* InGameModeClass) noexcept { GameModeClass = InGameModeClass; }
        [[nodiscard]] const UClass* GetGameModeClass() const noexcept { return GameModeClass; }
        [[nodiscard]] AGameModeBase* GetAuthGameMode() const noexcept { return GameMode; }
        [[nodiscard]] AGameStateBase* GetGameState() const;
        [[nodiscard]] APlayerController* GetFirstPlayerController() const;
        // Temporizadores del mundo: avanzan al principio de cada Tick (ver TimerManager.h).
        [[nodiscard]] FTimerManager& GetTimerManager() noexcept { return TimerManager; }

        // --- Física ----------------------------------------------------------------------------
        // Para la gravedad y las consultas (rayos, barridos). Los cuerpos los crean los componentes.
        [[nodiscard]] Physics::FPhysicsWorld& GetPhysicsWorld() const noexcept { return *PhysicsWorld; }

        // --- Actores -----------------------------------------------------------------------------
        AActor* SpawnActor(const UClass& Class, const FVector3& Location = FVector3::Zero,
                           const FRotator& Rotation = FRotator::Zero, const FActorSpawnParameters& Parameters = {});
        // Crea el actor sin BeginPlay ni tick hasta FinishSpawning.
        AActor* SpawnActorDeferred(const UClass& Class, const FVector3& Location = FVector3::Zero,
                                   const FRotator& Rotation = FRotator::Zero, const FActorSpawnParameters& Parameters = {});
        void FinishSpawning(AActor* Actor);

        template <typename T>
            requires std::derived_from<T, AActor>
        T* SpawnActor(const FVector3& Location = FVector3::Zero, const FRotator& Rotation = FRotator::Zero,
                      const FActorSpawnParameters& Parameters = {})
        {
            return static_cast<T*>(SpawnActor(T::StaticClass(), Location, Rotation, Parameters));
        }
        template <typename T>
            requires std::derived_from<T, AActor>
        T* SpawnActorDeferred(const FVector3& Location = FVector3::Zero, const FRotator& Rotation = FRotator::Zero,
                              const FActorSpawnParameters& Parameters = {})
        {
            return static_cast<T*>(SpawnActorDeferred(T::StaticClass(), Location, Rotation, Parameters));
        }

        // Lo llama AActor::Destroy.
        bool DestroyActor(AActor* Actor);

        // Actores de todos los niveles cargados (copia: se puede destruir mientras se recorre).
        [[nodiscard]] TArray<AActor*> GetAllActors() const;
        [[nodiscard]] AActor* FindActor(FName ActorName) const;

        // --- Niveles ---------------------------------------------------------------------------
        [[nodiscard]] ULevel* GetPersistentLevel() const noexcept { return PersistentLevel; }
        [[nodiscard]] const TArray<ULevel*>& GetSubLevels() const noexcept { return SubLevels; }
        [[nodiscard]] ULevel* FindLevel(FName LevelName) const;

        // Subnivel vacío (para crearlo en el editor o en pruebas). nullptr si el nombre ya existe.
        ULevel* CreateSubLevel(FName LevelName);
        // Carga un subnivel desde un archivo JSON (ruta virtual, p. ej. "/Game/Niveles/Puerto.json").
        // Si el mundo está jugando, sus actores reciben BeginPlay. nullptr y OutError si falla.
        ULevel* LoadSubLevel(std::string_view VirtualPath, FString* OutError = nullptr);
        // EndPlay(LevelUnloaded) a sus actores y los marca para destruir. Durante el tick se
        // aplaza al final del fotograma. Falso si no existe o es el persistente.
        bool UnloadSubLevel(FName LevelName);

        // --- Guardar y cargar ------------------------------------------------------------------
        [[nodiscard]] static FJsonValue SaveLevelToJson(const ULevel& Level);
        // Añade al nivel los actores del JSON. Todo o nada: si una propiedad no encaja, no queda
        // ningún actor nuevo. Las clases desconocidas se omiten con un aviso.
        bool LoadLevelFromJson(ULevel& Level, const FJsonValue& Json, FString* OutError = nullptr);
        bool SaveLevelToFile(const ULevel& Level, std::string_view VirtualPath, FString* OutError = nullptr) const;
        // Carga el archivo en el nivel persistente (que debería estar vacío: no se borra nada).
        bool LoadPersistentLevel(std::string_view VirtualPath, FString* OutError = nullptr);

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    private:
        friend class UPrimitiveComponent; // Se apunta en PhysicsComponents.

        void SimulatePhysics(float DeltaSeconds);
        // Se escucha desde la cámara del jugador.
        void UpdateAudioListener() const;
        void DoUnloadSubLevel(ULevel* Level);
        void FlushPendingActorRemovals();
        bool ReadLevelFile(std::string_view VirtualPath, FJsonValue& OutJson, FString* OutError) const;

        ULevel* PersistentLevel = nullptr;
        TArray<ULevel*> SubLevels;
        const UClass* GameModeClass = nullptr;
        AGameModeBase* GameMode = nullptr;
        // Destruidos durante el tick, a sacar de su nivel al terminar el grupo.
        TArray<AActor*> PendingActorRemovals;
        TArray<ULevel*> PendingLevelUnloads;
        std::unique_ptr<Physics::FPhysicsWorld> PhysicsWorld;
        // Componentes con cuerpo. Se apuntan en BeginPlay y se borran en EndPlay.
        TArray<UPrimitiveComponent*> PhysicsComponents;
        FTimerManager TimerManager;
        uint64 FrameNumber = 0;
        bool bHasBegunPlay = false;
        bool bIsTicking = false;
    };
}
