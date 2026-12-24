// ActorSnapshot.h — fotografía de un actor: todo lo necesario para dejarlo EXACTAMENTE como estaba
// o para volver a crearlo si se destruyó (etapa 07B).
//
// Por qué instantáneas y no "operaciones inversas" (mover -10, rotar -5…): una operación inversa
// hay que escribirla para cada orden nueva, y con números en coma flotante +10 -10 no siempre
// vuelve al mismo sitio. La instantánea guarda las propiedades reflejadas tal cual, así que sirve
// para cualquier cambio presente o futuro y restaura los valores bit a bit.
//
// Se guardan en binario (FBinarySerializer) porque los float viajan sin pasar por texto y porque
// comparar dos instantáneas es comparar bytes.
//
// El enganche a otro actor (07C) se guarda por nombre, pero Restore no lo repone: el padre puede no
// existir todavía. Lo hace FTransactionHistory cuando ya están todos, y después llama a
// RestoreActorProperties.
#pragma once

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "String/Name.h"

namespace Faro
{
    class AActor;
    class UClass;
}

namespace Faro::Editor
{
    struct FComponentSnapshot
    {
        const UClass* Class = nullptr;
        FName Name;
        FName AttachParent; // componente del mismo actor del que cuelga; vacío si de ninguno
        TArray<uint8> Properties;

        friend bool operator==(const FComponentSnapshot&, const FComponentSnapshot&) = default;
    };

    struct FActorSnapshot
    {
        const UClass* Class = nullptr;
        FName Name;
        FName RootComponent;
        // Actor del que cuelga y a qué componente suyo está enganchado; vacíos si de ninguno.
        FName ParentActor;
        FName ParentComponent;
        TArray<uint8> Properties;
        TArray<FComponentSnapshot> Components;

        friend bool operator==(const FActorSnapshot&, const FActorSnapshot&) = default;

        [[nodiscard]] static FActorSnapshot Capture(const AActor& Actor);
        // Deja al actor como en la instantánea: crea los componentes que falten, quita los que
        // sobren y escribe las propiedades. El actor debe ser de la misma clase.
        void Restore(AActor& Actor) const;
        // Solo las propiedades del actor, sin avisar. Enganchar recalcula Location, Rotation y Scale a
        // partir del padre y puede variar el último decimal: con esto vuelven a ser idénticas.
        void RestoreActorProperties(AActor& Actor) const;
    };
}
