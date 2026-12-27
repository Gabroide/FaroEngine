// TransactionHistory.h — deshacer y rehacer (etapa 07B).
//
// Una TRANSACCIÓN es un cambio del nivel con nombre: "Mover Faro_3". Guarda, de los actores que
// toca, cómo estaban ANTES y cómo quedaron DESPUÉS, más el orden del nivel, los grupos y la
// selección. Deshacer aplica el "antes"; rehacer, el "después".
//
// Uso, alrededor de CUALQUIER código que cambie actores:
//
//   {
//       const FScopedTransaction Scope(History, MakeChangeLabel(FARO_TEXT(...), Actors), Actors);
//       Actor->SetActorLocation(...);
//   } // aquí se compara y, si de verdad cambió algo, se apunta en el historial
//
// Los actores que se vayan a modificar o destruir se declaran al abrir (hay que fotografiarlos
// antes); los que se creen dentro se detectan solos. Si al cerrar nada cambió, no queda rastro.
// Abrir una transacción dentro de otra la amplía: el resultado es un único paso.
//
// Los actores se identifican por nombre y no por puntero: deshacer un borrado crea un actor NUEVO
// con el mismo nombre, y los pasos anteriores del historial deben seguir encontrándolo.
//
// Solo lógica, sin ventanas: lo prueban los Tests.
#pragma once

#include <functional>
#include <optional>
#include <unordered_map>

#include "Containers/Array.h"
#include "String/FaroString.h"
#include "String/Name.h"
#include "String/Text.h"
#include "Transactions/ActorSnapshot.h"

namespace Faro::Editor
{
    class FEditorWorld;

    // "Mover Faro_3" con un actor, "Mover 3 actores" con varios. Pattern: "Mover {}".
    [[nodiscard]] FString MakeChangeLabel(const FText& Pattern, const TArray<AActor*>& Actors);

    // Clase vieja → la que la sustituye tras recargar el código del juego; nula si ya no existe (11A).
    using FClassRemap = std::unordered_map<const UClass*, const UClass*>;

    class FTransactionHistory
    {
    public:
        // Los cambios más antiguos se olvidan: cada uno ocupa memoria y nadie deshace 200 pasos.
        static constexpr size_t MaxTransactions = 200;

        explicit FTransactionHistory(FEditorWorld& InWorld) : World(InWorld) {}
        FTransactionHistory(const FTransactionHistory&) = delete;
        FTransactionHistory& operator=(const FTransactionHistory&) = delete;

        // Se llama antes de fotografiar o cambiar el nivel, para que quien tenga algo prestado lo devuelva: la vista previa de
        // una cinemática mueve los actores (13D), y sin esto su posición pasaría por un cambio.
        void SetBeforeAccess(std::function<void()> Function) { BeforeAccess = std::move(Function); }

        // --- Registrar -------------------------------------------------------------------------
        // MergeKey: con una clave no vacía, si el último cambio tiene la misma se AMPLÍA en vez de
        // añadir otro. Lo usan las teclas mantenidas: una flecha pulsada dos segundos es un paso.
        void Begin(FString Label, const TArray<AActor*>& Touched, FString MergeKey = {}, bool bMerge = false);
        // Para cuando el nombre solo se sabe al final ("Crear Faro_7").
        void SetLabel(FString Label);
        // true si se apuntó algo (o se amplió el último).
        bool End();
        // Abandona la transacción abierta y deja todo como estaba al empezarla.
        void Cancel();
        [[nodiscard]] bool IsOpen() const noexcept { return Depth > 0; }

        // --- Recorrer --------------------------------------------------------------------------
        // Las transacciones [0, GetPosition()) están aplicadas; las demás, deshechas.
        [[nodiscard]] int32 Num() const noexcept { return static_cast<int32>(Transactions.size()); }
        [[nodiscard]] int32 GetPosition() const noexcept { return Position; }
        [[nodiscard]] const FString& GetLabel(int32 Index) const { return Transactions[static_cast<size_t>(Index)].Label; }
        [[nodiscard]] bool CanUndo() const noexcept { return Position > 0 && !IsOpen(); }
        [[nodiscard]] bool CanRedo() const noexcept { return Position < Num() && !IsOpen(); }
        [[nodiscard]] FString GetUndoLabel() const { return CanUndo() ? GetLabel(Position - 1) : FString(); }
        [[nodiscard]] FString GetRedoLabel() const { return CanRedo() ? GetLabel(Position) : FString(); }
        // true si se olvidó algún cambio antiguo: el principio de la lista ya no es el nivel original.
        [[nodiscard]] bool IsTruncated() const noexcept { return bTruncated; }

        bool Undo() { return GoTo(Position - 1); }
        bool Redo() { return GoTo(Position + 1); }
        // Deshace o rehace hasta dejar aplicadas las NewPosition primeras.
        bool GoTo(int32 NewPosition);
        void Clear();

        // --- Recargar el código del juego (11A) --------------------------------------------------
        // Destruye Actors, llama a Swap (que cambia la DLL) y los vuelve a crear como estaban, también su
        // sitio en el nivel, sus grupos y la selección. No es un paso del historial: no hay nada que deshacer.
        // Swap recibe las clases que hacen falta para rehacerlos. Los pasos ya apuntados pasan a usar las
        // clases nuevas; si alguna ya no existe, se olvidan todos (bOutCleared). Devuelve cuántos no se
        // han podido rehacer por falta de su clase.
        int32 RecreateAround(const TArray<AActor*>& Actors, const std::function<FClassRemap(const TArray<const UClass*>& Needed)>& Swap,
                             bool& bOutCleared);

        // Cambia cada vez que cambia el historial: el panel lo compara para saber si repintar.
        [[nodiscard]] uint64 GetRevision() const noexcept { return Revision; }

    private:
        struct FActorChange
        {
            std::optional<FActorSnapshot> Before; // vacío: el actor no existía
            std::optional<FActorSnapshot> After;  // vacío: el actor dejó de existir
        };
        // Lo que no es de ningún actor concreto. La selección se restaura, pero cambiarla sola no
        // es un cambio del nivel: no se apunta.
        struct FSceneState
        {
            TArray<FName> Order;
            TArray<TArray<FName>> Groups;
            TArray<FString> Folders; // también las vacías
            TArray<FName> Selection;
        };
        struct FTransaction
        {
            FString Label;
            FString MergeKey;
            TArray<FActorChange> Changes;
            FSceneState Before;
            FSceneState After;
        };

        [[nodiscard]] FSceneState CaptureScene() const;
        [[nodiscard]] AActor* Find(FName Name) const;
        // También apunta a los que cuelgan de ellos: mover o destruir al padre los cambia.
        void AddTouched(const TArray<AActor*>& Touched);
        void RestoreAttachments(const FTransaction& Transaction, bool bAfter) const;
        // Rellena el "después" y quita los actores que no cambiaron. false si no cambió nada.
        bool Finish(FTransaction& Transaction) const;
        void Apply(const FTransaction& Transaction, bool bAfter);
        void MergeIntoLast(FTransaction&& Newer);
        // Falso si alguna de sus clases ya no existe.
        static bool RemapClasses(FTransaction& Transaction, const FClassRemap& Remap);

        void PrepareAccess() const
        {
            if (BeforeAccess)
            {
                BeforeAccess();
            }
        }

        FEditorWorld& World;
        std::function<void()> BeforeAccess;
        TArray<FTransaction> Transactions;
        int32 Position = 0;
        FTransaction Open;
        int32 Depth = 0;
        bool bMergeOpen = false;
        bool bTruncated = false;
        uint64 Revision = 0;
    };

    // Abre al construirse y cierra al destruirse. Con historial nulo (sin mundo) no hace nada.
    class FScopedTransaction
    {
    public:
        FScopedTransaction(FTransactionHistory* InHistory, FString Label, const TArray<AActor*>& Touched, FString MergeKey = {},
                           bool bMerge = false)
            : History(InHistory)
        {
            if (History != nullptr)
            {
                History->Begin(std::move(Label), Touched, std::move(MergeKey), bMerge);
            }
        }
        ~FScopedTransaction()
        {
            if (History != nullptr)
            {
                History->End();
            }
        }
        FScopedTransaction(const FScopedTransaction&) = delete;
        FScopedTransaction& operator=(const FScopedTransaction&) = delete;

    private:
        FTransactionHistory* History;
    };
}
