// OutlinerModel.h — el World Outliner sin ventanas: el árbol del nivel y lo que se hace con él (07C).
//
// El árbol mezcla dos jerarquías distintas:
//  - CARPETAS: solo ordenan. No tienen posición y moverlas no mueve nada. La ruta se guarda en cada
//    actor (AActor::FolderPath) y las vacías, en FEditorWorld::GetFolders.
//  - ENGANCHE: un actor cuelga de otro y se mueve con él. Al enganchar o soltar, el actor se queda
//    donde está en el mundo.
// Un actor enganchado aparece debajo de su padre, no en una carpeta.
//
// Cada operación se apunta en el historial como un solo paso y devuelve la frase que hay que anunciar,
// también cuando no se puede hacer: el motivo importa más que el "no".
//
// Los elementos se nombran con FOutlinerRef (ruta o nombre interno) y no con punteros: deshacer un
// borrado crea un actor nuevo y el árbol debe seguir reconociéndolo.
#pragma once

#include "Containers/Array.h"
#include "String/FaroString.h"
#include "String/Name.h"

namespace Faro
{
    class AActor;
}

namespace Faro::Editor
{
    class FEditorWorld;
    class FTransactionHistory;

    enum class EOutlinerItem : uint8
    {
        Level, // la raíz del árbol
        Folder,
        Actor,
    };

    struct FOutlinerRef
    {
        EOutlinerItem Kind = EOutlinerItem::Level;
        FString Folder; // ruta completa, si es una carpeta
        FName Actor;    // nombre interno, si es un actor

        [[nodiscard]] static FOutlinerRef ForFolder(FString Path) { return {EOutlinerItem::Folder, std::move(Path), FName()}; }
        [[nodiscard]] static FOutlinerRef ForActor(const AActor& Actor);
        friend bool operator==(const FOutlinerRef&, const FOutlinerRef&) = default;
    };

    struct FOutlinerNode
    {
        FOutlinerRef Ref;
        int32 Depth = 0; // 0 = el nivel
        FString Label;   // lo que se edita con F2
        FString Text;    // lo que se ve y se lee: "Faro_1 (oculto, bloqueado)"

        friend bool operator==(const FOutlinerNode&, const FOutlinerNode&) = default;
    };

    struct FOutlinerResult
    {
        bool bSuccess = false;
        FString Message;
        FOutlinerRef Created; // CreateFolder, y Rename o Move de una carpeta: su referencia nueva
    };

    class FOutlinerModel
    {
    public:
        // History puede ser nulo (pruebas): los cambios no se apuntan.
        FOutlinerModel(FEditorWorld& InWorld, FTransactionHistory* InHistory) : World(InWorld), History(InHistory) {}

        // El árbol en orden de lectura: cada elemento detrás de su padre; las carpetas primero y todo
        // por nombre (Faro_2 antes que Faro_10). Cut: los que se marcan como cortados.
        [[nodiscard]] TArray<FOutlinerNode> Build(const TArray<FOutlinerRef>& Cut = {}) const;

        [[nodiscard]] AActor* FindActor(const FOutlinerRef& Ref) const;
        [[nodiscard]] bool Exists(const FOutlinerRef& Ref) const;
        // Los actores y los de dentro de las carpetas (sin los que cuelgan de ellos).
        [[nodiscard]] TArray<AActor*> GetActors(const TArray<FOutlinerRef>& Refs) const;
        // El nombre visible, sin estados.
        [[nodiscard]] FString GetLabel(const FOutlinerRef& Ref) const;

        FOutlinerResult Rename(const FOutlinerRef& Ref, const FString& NewName);
        // Dentro de la carpeta indicada, o de la carpeta en que está el actor indicado.
        FOutlinerResult CreateFolder(const FOutlinerRef& Where);
        // Vacío si se puede; si no, el motivo. Lo consulta también el arrastre para el cursor.
        [[nodiscard]] FString WhyCannotMove(const TArray<FOutlinerRef>& Refs, const FOutlinerRef& Target) const;
        // Target: un actor (engancha), una carpeta o el nivel (suelta y deja fuera de carpetas).
        FOutlinerResult Move(const TArray<FOutlinerRef>& Refs, const FOutlinerRef& Target);
        // Elimina los actores. Las carpetas se deshacen: lo que contienen sube a la de encima.
        FOutlinerResult Delete(const TArray<FOutlinerRef>& Refs);

        // true si lo está todo lo indicado (y hay algo): alternar hará lo contrario.
        [[nodiscard]] bool AreHidden(const TArray<FOutlinerRef>& Refs) const;
        [[nodiscard]] bool AreLocked(const TArray<FOutlinerRef>& Refs) const;
        FOutlinerResult SetHidden(const TArray<FOutlinerRef>& Refs, bool bHidden);
        FOutlinerResult SetLocked(const TArray<FOutlinerRef>& Refs, bool bLocked);

        // "Faro_2 está bloqueado…" si alguno lo está; vacío si no. Un actor bloqueado no se mueve, ni se
        // edita, ni se elimina, ni cambia de sitio en el árbol.
        [[nodiscard]] static FString WhyLocked(const TArray<AActor*>& Actors);

    private:
        // Quita los que ya van dentro de otro de la lista.
        [[nodiscard]] TArray<FOutlinerRef> Topmost(const TArray<FOutlinerRef>& Refs) const;
        [[nodiscard]] FString JoinLabels(const TArray<FOutlinerRef>& Refs) const;
        [[nodiscard]] bool HasFolder(const FString& Path) const;
        // Mueve la carpeta con todo lo suyo. NewPath vacía: se deshace y su contenido sube un nivel.
        void RepathFolder(const FString& OldPath, const FString& NewPath);

        FEditorWorld& World;
        FTransactionHistory* History;
    };

    // "Puerto/Muelle" -> "Muelle" y "Puerto".
    [[nodiscard]] FString GetFolderName(const FString& Path);
    [[nodiscard]] FString GetParentFolder(const FString& Path);
    // true si Path es Folder o está dentro de ella.
    [[nodiscard]] bool IsInFolder(const FString& Path, const FString& Folder);
}
