// EditorWorld.h — el mundo que se edita en el viewport y su selección (etapa 06A).
//
// El editor tiene su propio UWorld, que NO juega (sin BeginPlay ni Tick): los actores están
// quietos y solo cambian cuando el usuario los mueve. El nivel es el inicial del proyecto (14A), y
// al colocar un asset, el actor usa su malla (08B).
//
// La selección es una lista ordenada: el ÚLTIMO seleccionado es el principal, donde se coloca
// el gizmo y alrededor del cual giran los demás (como en Unreal). Se guarda aparte de la vista
// para que el clic, el recuadro y las órdenes del menú (y en 06B el teclado) compartan la misma
// lógica, que además se prueba sin ventanas.
#pragma once

#include "Containers/Array.h"
#include "Json/Json.h"
#include "Math/FaroMath.h"
#include "String/FaroString.h"
#include "String/Name.h"

namespace Faro
{
    class AActor;
    class UClass;
    class UWorld;
}

namespace Faro::Editor
{
    class FEditorSelection
    {
    public:
        [[nodiscard]] const TArray<AActor*>& Get() const noexcept { return Actors; }
        [[nodiscard]] bool IsEmpty() const noexcept { return Actors.empty(); }
        [[nodiscard]] size_t Num() const noexcept { return Actors.size(); }
        [[nodiscard]] bool Contains(const AActor* Actor) const noexcept;
        // El principal (el último seleccionado) o nulo.
        [[nodiscard]] AActor* GetPrimary() const noexcept { return Actors.empty() ? nullptr : Actors.back(); }

        void Clear() noexcept { Actors.clear(); }
        void Set(const TArray<AActor*>& NewActors);
        // Lo añade (pasa a ser el principal) o, si ya estaba, lo quita.
        void Toggle(AActor* Actor);
        void Remove(const AActor* Actor);

        // Clic: sin Ctrl, el actor tocado queda solo (o nada si se tocó el vacío); con Ctrl,
        // se añade o se quita, y tocar el vacío no cambia nada (no se pierde una selección
        // trabajada por fallar un clic).
        void ApplyClick(AActor* Hit, bool bToggle);
        // Recuadro: sin Ctrl sustituye la selección; con Ctrl añade los que no estaban.
        void ApplyBox(const TArray<AActor*>& Hits, bool bAdd);

    private:
        TArray<AActor*> Actors;
    };

    class FEditorWorld
    {
    public:
        static constexpr const char* SampleMeshPath = "Meshes/Muestra.gltf";

        FEditorWorld() = default;
        ~FEditorWorld() { Shutdown(); }
        FEditorWorld(const FEditorWorld&) = delete;
        FEditorWorld& operator=(const FEditorWorld&) = delete;

        // Crea el mundo con SampleCount faros en fila, separados Spacing cm, centrados en el origen.
        bool Initialize(float Spacing, int32 SampleCount = 3);
        void Shutdown();
        [[nodiscard]] bool IsActive() const noexcept { return World != nullptr; }
        [[nodiscard]] UWorld* GetWorld() const noexcept { return World; }

        // --- Archivo (14A) ---------------------------------------------------------------------
        // El formato de UWorld::SaveLevelToJson más lo que solo usa el editor: grupos y carpetas.
        [[nodiscard]] FJsonValue SaveLevel() const;
        // Sustituye al nivel que hubiera. Si falla queda vacío, y OutError dice por qué.
        bool LoadLevel(const FJsonValue& Json, FString& OutError);
        // Los actores de clases que aún no existen, casi siempre porque el código del juego no se ha cargado. No se ven,
        // pero SaveLevel los conserva tal como estaban: guardar antes de compilar no debe borrarlos.
        [[nodiscard]] size_t GetUnresolvedCount() const noexcept { return Unresolved.size(); }
        // Vuelve a intentarlo, al cargar el código. Devuelve cuántos han aparecido.
        int32 LoadUnresolved();

        // Actores con malla, en orden estable (el de sus niveles), y la matriz de mundo de cada
        // malla. El índice de cada matriz es el número que usa el búfer de selección.
        void GatherMeshes(TArray<AActor*>& OutActors, TArray<FMatrix44>& OutWorlds) const;
        [[nodiscard]] TArray<AActor*> GetAllActors() const;
        // Los que se ven: sin los ocultos desde el World Outliner ni los que cuelgan de ellos (07C).
        [[nodiscard]] TArray<AActor*> GetVisibleActors() const;
        [[nodiscard]] size_t GetActorCount() const;

        // De una lista de actores, los que no cuelgan de otro de la lista. Mover a un padre ya mueve a
        // sus hijos: si la selección tiene a los dos, mover también al hijo lo desplazaría el doble.
        [[nodiscard]] static TArray<AActor*> GetTopmost(const TArray<AActor*>& Actors);

        // --- Carpetas (07C) --------------------------------------------------------------------
        // Rutas completas ("Puerto/Muelle"), incluidas las vacías. Cada actor guarda la suya en
        // FolderPath; las operaciones con ellas están en Outliner/OutlinerModel.h.
        [[nodiscard]] const TArray<FString>& GetFolders() const noexcept { return Folders; }
        void SetFolders(TArray<FString> NewFolders) { Folders = std::move(NewFolders); }

        // Actor con una malla (de serie, la de muestra), llamado "Prefijo_N" con el primer N libre. Nulo si falla.
        AActor* SpawnMeshActor(const FVector3& Location, const FString& MeshPath = SampleMeshPath, const FString& NamePrefix = "Faro");
        // Actor de una clase del juego (11A), llamado como ella: AFaroGiratorio → "FaroGiratorio_1". Nulo si falla.
        AActor* SpawnClassActor(const UClass& Class, const FVector3& Location);
        // Ruta de la malla del actor; vacía si no tiene.
        [[nodiscard]] static FString GetMeshPath(const AActor& Actor);
        // Los saca de la selección, los destruye y recoge la basura. Devuelve cuántos destruyó.
        int32 DestroyActors(const TArray<AActor*>& Actors);

        // Las copias quedan en la misma carpeta y cuelgan del mismo actor que el original o, si el padre
        // también se duplicó, de la copia del padre.
        // Copias con la misma malla, rotación y escala, desplazadas Offset y con el primer nombre
        // "Faro_N" (o "Torre_N", el de su malla) libre. Si se duplica un grupo entero, las copias forman otro.
        // Devuelve las copias en el mismo orden (las que no se pudieron crear se omiten).
        TArray<AActor*> DuplicateActors(const TArray<AActor*>& Actors, const FVector3& Offset);

        // --- Grupos (06B) ----------------------------------------------------------------------
        // Un grupo se selecciona entero: tocar cualquiera de sus actores (clic, recuadro, Tab o
        // búsqueda) selecciona todos. Viven en memoria, como el propio nivel del editor.
        // Agrupar saca a los actores de los grupos en que estuvieran. Hacen falta dos o más:
        // devuelve cuántos quedaron en el grupo nuevo (0 si no se agrupó).
        int32 GroupActors(const TArray<AActor*>& Actors);
        // Deshace los grupos de esos actores. Devuelve cuántos grupos se deshicieron.
        int32 UngroupActors(const TArray<AActor*>& Actors);
        [[nodiscard]] int32 FindGroup(const AActor* Actor) const;
        [[nodiscard]] size_t GetGroupCount() const noexcept { return Groups.size(); }
        [[nodiscard]] const TArray<AActor*>& GetGroupMembers(int32 Group) const { return Groups[static_cast<size_t>(Group)]; }
        // Sustituye todos los grupos (los repone el historial al deshacer).
        void SetGroups(TArray<TArray<AActor*>> NewGroups) { Groups = std::move(NewGroups); }
        // Completa la lista con los demás miembros de sus grupos. El último de la entrada sigue
        // siendo el último (el principal de la selección).
        [[nodiscard]] TArray<AActor*> ExpandToGroups(const TArray<AActor*>& Actors) const;
        // Clic respetando grupos: como FEditorSelection::ApplyClick, pero con todo el grupo;
        // Ctrl+clic sobre un actor de un grupo seleccionado quita el grupo entero.
        void ApplyClickWithGroups(AActor* Hit, bool bToggle);
        void ApplyBoxWithGroups(const TArray<AActor*>& Hits, bool bAdd);
        // Selección de uno solo (Tab, búsqueda, N): el actor y su grupo, con el actor de principal.
        void SelectWithGroup(AActor* Actor);

        [[nodiscard]] FEditorSelection& GetSelection() noexcept { return Selection; }
        [[nodiscard]] const FEditorSelection& GetSelection() const noexcept { return Selection; }

    private:
        [[nodiscard]] FName MakeFreeName(const FString& Prefix) const;
        void RemoveFromGroups(const AActor* Actor);

        UWorld* World = nullptr;
        FEditorSelection Selection;
        TArray<TArray<AActor*>> Groups;
        TArray<FString> Folders;
        TArray<FJsonValue> Unresolved;
        struct FPendingAttachment
        {
            FName Child;
            FName Parent; // uno de Unresolved
        };
        TArray<FPendingAttachment> PendingAttachments;
        void ResolveAttachments();
    };
}
