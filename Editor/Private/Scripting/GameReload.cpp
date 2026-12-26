// GameReload.cpp — ver GameReload.h.
#include "Scripting/GameReload.h"

#include <algorithm>
#include <set>
#include <string>
#include <unordered_map>

#include "Components/SceneComponent.h"
#include "Details/DetailsModel.h"
#include "GameFramework/Actor.h"
#include "GameFramework/World.h"
#include "GameModuleLoader.h"
#include "Object/GarbageCollector.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"

namespace Faro::Editor
{
    namespace
    {
        // Las filas que siguen en su valor de serie, por actor. El modelo de Detalles ya sabe
        // compararlas y restablecerlas; aquí solo se recuerda cuáles eran.
        using FUntouchedRows = std::unordered_map<std::string, std::set<std::string>>;

        // El sitio del actor es suyo aunque coincida con el de serie. El de un componente que cuelga de
        // la raíz, en cambio, lo decide el código como cualquier otro valor.
        bool IsActorPlace(const FDetailsRow& Row)
        {
            const FName Name = Row.Path.front().Property->GetName();
            if (const auto* Scene = Cast<USceneComponent>(Row.Object.Get()))
            {
                return Scene->GetOwner()->GetRootComponent() == Scene &&
                       (Name == FName("RelativeLocation") || Name == FName("RelativeRotation") || Name == FName("RelativeScale3D"));
            }
            return Row.Object->IsA<AActor>() && (Name == FName("Location") || Name == FName("Rotation") || Name == FName("Scale"));
        }

        std::string KeyOf(const FDetailsRow& Row)
        {
            std::string Key = Row.Object->IsA<AActor>() ? std::string() : Row.Object->GetName().ToString().ToStdString();
            for (const FPropertyStep& Step : Row.Path)
            {
                Key += "." + Step.Property->GetName().ToString().ToStdString() + "." + std::to_string(Step.ArrayIndex);
            }
            return Key + "." + std::to_string(Row.Component);
        }

        // Un actor bloqueado da filas de solo lectura. El bloqueo protege de los despistes de quien edita,
        // no de los cambios del código: se levanta mientras dura el bloque.
        struct FScopedUnlock
        {
            explicit FScopedUnlock(AActor& InActor) : Actor(InActor), bWasLocked(InActor.bLockedInEditor) { Actor.bLockedInEditor = false; }
            ~FScopedUnlock() { Actor.bLockedInEditor = bWasLocked; }
            FScopedUnlock(const FScopedUnlock&) = delete;
            FScopedUnlock& operator=(const FScopedUnlock&) = delete;
            AActor& Actor;
            bool bWasLocked;
        };

        FUntouchedRows FindUntouched(const TArray<AActor*>& Actors)
        {
            FUntouchedRows Result;
            FDetailsModel Model; // al salir libera los objetos de serie de las clases viejas
            for (AActor* Actor : Actors)
            {
                const FScopedUnlock Unlock(*Actor);
                std::set<std::string>& Rows = Result[Actor->GetName().ToString().ToStdString()];
                Model.SetActor(Actor);
                for (const FDetailsRow& Row : Model.GetRows())
                {
                    if (!IsActorPlace(Row) && !Model.IsModified(Row))
                    {
                        Rows.insert(KeyOf(Row));
                    }
                }
            }
            return Result;
        }

        void ApplyNewDefaults(const UWorld& World, const FUntouchedRows& Untouched)
        {
            FDetailsModel Model;
            for (const auto& [Name, Keys] : Untouched)
            {
                AActor* const Actor = World.FindActor(FName(Name.c_str()));
                if (Actor == nullptr)
                {
                    continue;
                }
                const FScopedUnlock Unlock(*Actor);
                Model.SetActor(Actor);
                for (size_t Index = 0; Index < Model.GetRows().size(); ++Index)
                {
                    const FDetailsRow Row = Model.GetRows()[Index]; // copia: SetActor rehace la lista
                    if (!Row.bReadOnly && !IsActorPlace(Row) && Keys.contains(KeyOf(Row)) && Model.IsModified(Row))
                    {
                        static_cast<void>(Model.ResetToDefault(Row));
                        if (!Model.IsCurrent())
                        {
                            Model.SetActor(Actor); // una lista ha cambiado de tamaño
                        }
                    }
                }
            }
        }

        FString JoinNames(const TArray<FName>& Names)
        {
            FString Text;
            for (const FName Name : Names)
            {
                Text = Text.IsEmpty() ? Name.ToString() : FString::Printf("{}, {}", Text, Name);
            }
            return Text;
        }
    }

    FGameReloadResult ReloadGameModule(Scripting::FGameModule& Module, const std::filesystem::path& NewDll, FEditorWorld* World,
                                       FTransactionHistory* History)
    {
        FGameReloadResult Result;
        if (!Module.IsLoaded())
        {
            Result.bSuccess = Module.Load(NewDll, &Result.Error);
            return Result;
        }

        TArray<AActor*> Actors;
        if (World != nullptr && World->IsActive() && History != nullptr)
        {
            for (AActor* Actor : World->GetAllActors())
            {
                const TArray<UActorComponent*>& Components = Actor->GetComponents();
                if (Module.Owns(*Actor) || std::any_of(Components.begin(), Components.end(), [&Module](const UActorComponent* Component) {
                        return Component != nullptr && Module.Owns(*Component);
                    }))
                {
                    Actors.push_back(Actor);
                }
            }
        }
        const FUntouchedRows Untouched = FindUntouched(Actors);
        Result.ActorCount = static_cast<int32>(Actors.size());

        const std::filesystem::path OldCopy = Module.GetLoadedCopy();
        // Con el nivel ya sin actores del juego. Needed: las clases que hacen falta para rehacerlos.
        const auto Swap = [&](const TArray<const UClass*>& Needed) {
            TArray<std::pair<const UClass*, FName>> OldClasses;
            for (const UClass* Class : Module.GetClasses())
            {
                OldClasses.push_back({Class, Class->GetName()});
            }
            TArray<FName> NeededNames;
            for (const UClass* Class : Needed)
            {
                if (Module.Contains(Class))
                {
                    NeededNames.push_back(Class->GetName());
                }
            }
            FClassRemap Remap;
            if (!Module.Unload(&Result.Error))
            {
                return Remap; // sigue la de antes: nada cambia de sitio
            }
            Result.bSuccess = Module.Load(NewDll, &Result.Error);
            if (Result.bSuccess)
            {
                std::erase_if(NeededNames, [](FName Name) { return FReflectionRegistry::FindClass(Name) != nullptr; });
                if (!NeededNames.empty())
                {
                    Result.bSuccess = false;
                    Result.Error = FormatText(FARO_TEXT("Editor", "RecargaFaltanClases",
                                                        "El código nuevo ya no tiene estas clases, que se usan en el nivel: {}. Elimina "
                                                        "antes sus actores o recupera las clases."),
                                              JoinNames(NeededNames));
                    Module.Unload();
                }
            }
            if (!Result.bSuccess && !Module.LoadCopy(OldCopy))
            {
                Result.Error = FString::Printf("{} {}", Result.Error,
                                               FARO_TEXT("Editor", "RecargaSinVuelta", "Tampoco se ha podido volver a la versión anterior.").ToString());
            }
            for (const auto& [Class, Name] : OldClasses)
            {
                Remap[Class] = FReflectionRegistry::FindClass(Name);
            }
            return Remap;
        };

        if (World == nullptr || !World->IsActive() || History == nullptr)
        {
            Swap({});
            return Result;
        }
        FGarbageCollector::Collect(); // lo ya destruido que aún no se ha liberado
        Result.LostActors = History->RecreateAround(Actors, Swap, Result.bHistoryCleared);
        if (Result.bSuccess)
        {
            ApplyNewDefaults(*World->GetWorld(), Untouched);
        }
        return Result;
    }
}
