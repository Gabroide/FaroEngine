// EditorWorld.h — el mundo que se edita en el viewport y su selección (etapa 06A).
//
// El editor tiene su propio UWorld, que NO juega (sin BeginPlay ni Tick): los actores están
// quietos y solo cambian cuando el usuario los mueve. Por ahora el nivel se crea en memoria con
// unos faros de muestra (abrir y guardar niveles llegará con el Content Browser) y todas las
// mallas se dibujan con la muestra, como en el Runtime.
//
// La selección es una lista ordenada: el ÚLTIMO seleccionado es el principal, donde se coloca
// el gizmo y alrededor del cual giran los demás (como en Unreal). Se guarda aparte de la vista
// para que el clic, el recuadro y las órdenes del menú (y en 06B el teclado) compartan la misma
// lógica, que además se prueba sin ventanas.
#pragma once

#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "String/Name.h"

namespace Faro
{
    class AActor;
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

        // Actores con malla, en orden estable (el de sus niveles), y la matriz de mundo de cada
        // malla. El índice de cada matriz es el número que usa el búfer de selección.
        void GatherMeshes(TArray<AActor*>& OutActors, TArray<FMatrix44>& OutWorlds) const;
        [[nodiscard]] TArray<AActor*> GetAllActors() const;
        [[nodiscard]] size_t GetActorCount() const;

        // Actor con la malla de muestra, llamado "Faro_N" con el primer N libre. Nulo si falla.
        AActor* SpawnMeshActor(const FVector3& Location);
        // Los saca de la selección, los destruye y recoge la basura. Devuelve cuántos destruyó.
        int32 DestroyActors(const TArray<AActor*>& Actors);

        [[nodiscard]] FEditorSelection& GetSelection() noexcept { return Selection; }
        [[nodiscard]] const FEditorSelection& GetSelection() const noexcept { return Selection; }

    private:
        UWorld* World = nullptr;
        FEditorSelection Selection;
    };
}
