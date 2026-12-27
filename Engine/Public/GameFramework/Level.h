// Level.h — ULevel: un conjunto de actores que se carga y descarga junto.
//
// Un mundo tiene un nivel PERSISTENTE (siempre cargado: el "mapa" principal) y cero o más
// SUBNIVELES que se cargan y descargan durante el juego (otra zona, el interior de un edificio).
// El nivel es dueño de la lista de sus actores; su Outer es el mundo.
//
// Formato en disco (JSON, ver UWorld::SaveLevelToJson):
//   {
//       "$Type": "FaroLevel",
//       "Version": 1,
//       "Name": "Puerto",
//       "Actors": [
//           { "Class": "AFaroLamp", "Name": "Faro_1", "Properties": { "Location": [0, 0, 0], ... } }
//       ]
//   }
// Las propiedades de cada actor son las de la reflexión (FJsonSerializer), así que un actor nuevo
// se guarda sin escribir código de serialización. También los componentes y los enganches entre actores (14A).
#pragma once

#include "Containers/Array.h"
#include "Object/Object.h"

namespace Faro
{
    class AActor;
    class UWorld;

    class ULevel : public UObject
    {
        FARO_CLASS(ULevel, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "ULevel", "nivel"),
                           FARO_TEXT("Tipos", "ULevel.Description", "Conjunto de actores que se carga y se descarga junto."))
    public:
        [[nodiscard]] UWorld* GetWorld() const;
        [[nodiscard]] bool IsPersistentLevel() const noexcept { return bIsPersistent; }

        // Actores del nivel en orden de creación (los destruidos ya no aparecen tras el grupo
        // de tick en que se destruyeron). Incluye los diferidos que aún no terminaron de crearse.
        [[nodiscard]] const TArray<AActor*>& GetActors() const noexcept { return Actors; }
        [[nodiscard]] int32 GetNumActors() const noexcept { return static_cast<int32>(Actors.size()); }
        [[nodiscard]] AActor* FindActor(FName ActorName) const;

        // Reordena los actores según Names (los que no estén, detrás y en su orden actual). Lo usa el
        // editor al deshacer un borrado: el orden del nivel es el que se recorre y el que se guarda.
        void SortActors(const TArray<FName>& Names);

        // Ruta virtual del archivo del que se cargó (vacía si se creó en memoria).
        [[nodiscard]] const FString& GetSourcePath() const noexcept { return SourcePath; }

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    private:
        friend class UWorld;

        void RemoveActor(AActor* Actor);

        TArray<AActor*> Actors;
        FString SourcePath;
        bool bIsPersistent = false;
    };
}
