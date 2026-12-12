// LevelSerialization.cpp — guardar y cargar niveles en JSON (formato en Level.h).
//
// El trabajo pesado lo hace FJsonSerializer con la reflexión: aquí solo se decide la envoltura
// (clase y nombre de cada actor) y el orden de creación. La carga es "todo o nada" en dos
// pasadas: primero se crean TODOS los actores en diferido y se les aplican sus propiedades; si
// alguno falla se deshace todo; si no, se terminan de crear juntos. Así, cuando un BeginPlay se
// ejecuta, el resto de actores del nivel ya existen y tienen sus valores del archivo.
#include <format>

#include "Components/ActorComponent.h"
#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/World.h"
#include "Reflection/Registry.h"
#include "Serialization/JsonSerializer.h"

namespace Faro
{
    namespace
    {
        constexpr std::string_view LevelTypeName = "FaroLevel";
        constexpr int32 LevelFormatVersion = 1;

        void SetError(FString* OutError, FString Message)
        {
            FARO_LOG(LogWorld, Error, "{}", Message);
            if (OutError != nullptr)
            {
                *OutError = std::move(Message);
            }
        }
    }

    FJsonValue UWorld::SaveLevelToJson(const ULevel& Level)
    {
        FJsonValue Root = FJsonValue::MakeObject();
        Root.Add("$Type", FJsonValue::MakeString(FString(LevelTypeName)));
        Root.Add("Version", FJsonValue::MakeNumber(LevelFormatVersion));
        Root.Add("Name", FJsonValue::MakeString(Level.GetName().ToString()));

        FJsonValue Actors = FJsonValue::MakeArray();
        for (const AActor* Actor : Level.GetActors())
        {
            // Los transitorios (GameMode, controladores, pawn del jugador...) los recrea la partida.
            if (Actor == nullptr || Actor->IsPendingKill() || Actor->IsTransient())
            {
                continue;
            }
            const UClass& Class = Actor->GetClass();
            FJsonValue Entry = FJsonValue::MakeObject();
            Entry.Add("Class", FJsonValue::MakeString(Class.GetName().ToString()));
            Entry.Add("Name", FJsonValue::MakeString(Actor->GetName().ToString()));
            // dynamic_cast<const void*>: dirección del objeto completo, la que espera la
            // reflexión cuando se le pasa la clase real.
            Entry.Add("Properties", FJsonSerializer::StructToJson(Class, dynamic_cast<const void*>(Actor), false));
            // Componentes: solo sus propiedades, por nombre. Los componentes los crea el
            // constructor del actor (o la carga los busca por nombre); el enganche no se guarda.
            if (!Actor->GetComponents().empty())
            {
                FJsonValue Components = FJsonValue::MakeObject();
                for (const UActorComponent* Component : Actor->GetComponents())
                {
                    if (Component != nullptr && !Component->IsBeingDestroyed())
                    {
                        Components.Add(Component->GetName().ToString().View(),
                                       FJsonSerializer::StructToJson(Component->GetClass(), dynamic_cast<const void*>(Component), false));
                    }
                }
                Entry.Add("Components", std::move(Components));
            }
            Actors.Add(std::move(Entry));
        }
        Root.Add("Actors", std::move(Actors));
        return Root;
    }

    bool UWorld::LoadLevelFromJson(ULevel& Level, const FJsonValue& Json, FString* OutError)
    {
        if (Level.GetWorld() != this)
        {
            SetError(OutError, std::format("El nivel {} no pertenece al mundo {}.", Level.GetName(), GetName()));
            return false;
        }
        const FJsonValue* Type = Json.Find("$Type");
        if (!Json.IsObject() || Type == nullptr || Type->AsString().View() != LevelTypeName)
        {
            SetError(OutError, FString("El archivo no es un nivel de Faro."));
            return false;
        }
        const FJsonValue* Version = Json.Find("Version");
        const double VersionNumber = Version != nullptr ? Version->AsNumber(-1.0) : -1.0;
        if (VersionNumber < 1.0 || VersionNumber > LevelFormatVersion)
        {
            SetError(OutError, std::format("El nivel usa la versión de formato {}, y este motor lee hasta la {}.", VersionNumber,
                                           LevelFormatVersion));
            return false;
        }

        const FJsonValue* ActorList = Json.Find("Actors");
        if (ActorList != nullptr && !ActorList->IsArray())
        {
            SetError(OutError, FString("El campo Actors del nivel debería ser una lista."));
            return false;
        }

        TArray<AActor*> Spawned;
        int32 NumSkipped = 0;
        FString Error;
        const int32 NumEntries = ActorList != nullptr ? ActorList->Num() : 0;

        // Pasada 1: crear en diferido y aplicar propiedades.
        for (int32 Index = 0; Index < NumEntries && Error.IsEmpty(); ++Index)
        {
            const FJsonValue& Entry = ActorList->GetChild(Index);
            const FJsonValue* ClassField = Entry.IsObject() ? Entry.Find("Class") : nullptr;
            if (ClassField == nullptr || !ClassField->IsString())
            {
                Error = std::format("El actor número {} del nivel no indica su clase.", Index + 1);
                break;
            }
            const UClass* Class = FReflectionRegistry::FindClass(FName(ClassField->AsString()));
            if (Class == nullptr || !Class->IsChildOf(AActor::StaticClass()) || !Class->CanConstruct())
            {
                // Una clase que ya no existe (o de un módulo no cargado) no debe impedir abrir el
                // resto del nivel: se omite ese actor y se avisa.
                FARO_LOG(LogWorld, Warning, "Se omite el actor número {}: la clase {} no existe o no es un actor.", Index + 1,
                         ClassField->AsString());
                ++NumSkipped;
                continue;
            }

            FActorSpawnParameters Parameters;
            Parameters.Level = &Level;
            if (const FJsonValue* NameField = Entry.Find("Name"); NameField != nullptr && NameField->IsString())
            {
                Parameters.Name = FName(NameField->AsString());
            }
            AActor* Actor = SpawnActorDeferred(*Class, FVector3::Zero, FRotator::Zero, Parameters);
            if (Actor == nullptr)
            {
                Error = std::format("No se pudo crear el actor número {} (clase {}).", Index + 1, Class->GetName());
                break;
            }
            Spawned.push_back(Actor);

            if (const FJsonValue* Properties = Entry.Find("Properties"))
            {
                FString PropertyError;
                if (!FJsonSerializer::JsonToStruct(*Properties, *Class, dynamic_cast<void*>(Actor), &PropertyError))
                {
                    Error = std::format("Actor {} ({}): {}", Actor->GetName(), Class->GetName(), PropertyError);
                }
            }
            if (const FJsonValue* Components = Entry.Find("Components"); Components != nullptr && Error.IsEmpty())
            {
                for (int32 ComponentIndex = 0; ComponentIndex < Components->Num() && Error.IsEmpty(); ++ComponentIndex)
                {
                    const FString& ComponentName = Components->GetKey(ComponentIndex);
                    UActorComponent* Component = Actor->FindComponentByName(FName(ComponentName));
                    if (Component == nullptr)
                    {
                        // Como con las clases desconocidas: un componente que ya no existe no
                        // impide abrir el nivel.
                        FARO_LOG(LogWorld, Warning, "Se omite el componente {} de {}: el actor ya no lo tiene.", ComponentName,
                                 Actor->GetName());
                        continue;
                    }
                    FString PropertyError;
                    if (!FJsonSerializer::JsonToStruct(Components->GetChild(ComponentIndex), Component->GetClass(),
                                                       dynamic_cast<void*>(Component), &PropertyError))
                    {
                        Error = std::format("Actor {}, componente {}: {}", Actor->GetName(), ComponentName, PropertyError);
                    }
                }
            }
        }

        if (!Error.IsEmpty())
        {
            // Deshacer: ninguno empezó a jugar, así que no hay EndPlay que llamar.
            for (AActor* Actor : Spawned)
            {
                Actor->MarkActorAsGarbage();
                Level.RemoveActor(Actor);
            }
            SetError(OutError, std::format("No se pudo cargar el nivel {}. {}", Level.GetName(), Error));
            return false;
        }

        // Pasada 2: terminar de crear todos (BeginPlay si el mundo ya juega).
        for (AActor* Actor : Spawned)
        {
            FinishSpawning(Actor);
        }
        if (NumSkipped > 0)
        {
            FARO_LOG(LogWorld, Log, "Nivel {} cargado: {} actores, {} omitidos.", Level.GetName(),
                     static_cast<int32>(Spawned.size()), NumSkipped);
        }
        else
        {
            FARO_LOG(LogWorld, Log, "Nivel {} cargado: {} actores.", Level.GetName(), static_cast<int32>(Spawned.size()));
        }
        return true;
    }

    bool UWorld::SaveLevelToFile(const ULevel& Level, std::string_view VirtualPath, FString* OutError) const
    {
        const FString Text = SaveLevelToJson(Level).ToString(true);
        if (!FVirtualFileSystem::Get().WriteTextFile(VirtualPath, Text.View()))
        {
            SetError(OutError, std::format("No se pudo guardar el nivel {} en {}.", Level.GetName(), VirtualPath));
            return false;
        }
        FARO_LOG(LogWorld, Log, "Nivel {} guardado en {}: {} actores.", Level.GetName(), VirtualPath, Level.GetNumActors());
        return true;
    }

    bool UWorld::ReadLevelFile(std::string_view VirtualPath, FJsonValue& OutJson, FString* OutError) const
    {
        FString Text;
        if (!FVirtualFileSystem::Get().ReadTextFile(VirtualPath, Text))
        {
            SetError(OutError, std::format("No se encontró el archivo de nivel {}.", VirtualPath));
            return false;
        }
        FString ParseError;
        if (!FJsonValue::Parse(Text.View(), OutJson, &ParseError))
        {
            SetError(OutError, std::format("El archivo de nivel {} no es JSON válido: {}", VirtualPath, ParseError));
            return false;
        }
        return true;
    }

    bool UWorld::LoadPersistentLevel(std::string_view VirtualPath, FString* OutError)
    {
        FJsonValue Json;
        if (!ReadLevelFile(VirtualPath, Json, OutError) || !LoadLevelFromJson(*PersistentLevel, Json, OutError))
        {
            return false;
        }
        PersistentLevel->SourcePath = FString(VirtualPath);
        return true;
    }

    ULevel* UWorld::LoadSubLevel(std::string_view VirtualPath, FString* OutError)
    {
        FJsonValue Json;
        if (!ReadLevelFile(VirtualPath, Json, OutError))
        {
            return nullptr;
        }
        const FJsonValue* NameField = Json.Find("Name");
        if (NameField == nullptr || !NameField->IsString() || NameField->AsString().IsEmpty())
        {
            SetError(OutError, std::format("El archivo de nivel {} no tiene nombre.", VirtualPath));
            return nullptr;
        }
        const FName LevelName(NameField->AsString());
        if (FindLevel(LevelName) != nullptr)
        {
            SetError(OutError, std::format("El subnivel {} ya está cargado.", LevelName));
            return nullptr;
        }
        ULevel* Level = CreateSubLevel(LevelName);
        if (Level == nullptr)
        {
            SetError(OutError, std::format("No se pudo crear el subnivel {}.", LevelName));
            return nullptr;
        }
        if (!LoadLevelFromJson(*Level, Json, OutError))
        {
            Level->MarkPendingKill();
            std::erase(SubLevels, Level);
            return nullptr;
        }
        Level->SourcePath = FString(VirtualPath);
        return Level;
    }
}
