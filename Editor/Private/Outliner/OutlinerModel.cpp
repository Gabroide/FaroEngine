// OutlinerModel.cpp — ver OutlinerModel.h.
#include "Outliner/OutlinerModel.h"

#include <algorithm>
#include <functional>

#include "Components/SceneComponent.h"
#include "EditorContext.h"
#include "GameFramework/Actor.h"
#include "GameFramework/World.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"
#include "Viewport/KeyboardEdit.h"
#include "Viewport/SceneDescription.h"

namespace Faro::Editor
{
    namespace
    {
        FString JoinPath(const FString& Parent, const FString& Name)
        {
            return Parent.IsEmpty() ? Name : FString::Printf("{}/{}", Parent, Name);
        }

        FOutlinerResult Fail(FString Message) { return {false, std::move(Message), {}}; }
        FOutlinerResult Succeed(FString Message) { return {true, std::move(Message), {}}; }

        // Con mayúsculas o sin ellas es el mismo nombre: de oído no se distinguen.
        bool SameName(const FString& A, const FString& B) { return A.ToLower() == B.ToLower(); }

        FString LevelName() { return FARO_TEXT("Editor", "OutNivel", "Nivel del editor").ToString(); }

        template <typename T>
        bool Contains(const TArray<T>& List, const T& Item)
        {
            return std::find(List.begin(), List.end(), Item) != List.end();
        }

        void AddUnique(TArray<AActor*>& List, AActor* Actor)
        {
            if (!Contains(List, Actor))
            {
                List.push_back(Actor);
            }
        }

        void SortByLabel(TArray<AActor*>& Actors)
        {
            std::stable_sort(Actors.begin(), Actors.end(),
                             [](const AActor* A, const AActor* B) { return NaturalLess(A->GetActorLabel(), B->GetActorLabel()); });
        }
    }

    FString GetFolderName(const FString& Path)
    {
        const size_t Slash = Path.View().rfind('/');
        return Slash == std::string_view::npos ? Path : FString(Path.View().substr(Slash + 1));
    }

    FString GetParentFolder(const FString& Path)
    {
        const size_t Slash = Path.View().rfind('/');
        return Slash == std::string_view::npos ? FString() : FString(Path.View().substr(0, Slash));
    }

    bool IsInFolder(const FString& Path, const FString& Folder)
    {
        return !Folder.IsEmpty() && (Path == Folder || Path.StartsWith(FString::Printf("{}/", Folder).View()));
    }

    FOutlinerRef FOutlinerRef::ForActor(const AActor& Actor) { return {EOutlinerItem::Actor, FString(), Actor.GetName()}; }

    // --- Consulta --------------------------------------------------------------------------------

    AActor* FOutlinerModel::FindActor(const FOutlinerRef& Ref) const
    {
        const UWorld* Level = World.GetWorld();
        return Ref.Kind == EOutlinerItem::Actor && Level != nullptr ? Level->FindActor(Ref.Actor) : nullptr;
    }

    bool FOutlinerModel::HasFolder(const FString& Path) const { return Contains(World.GetFolders(), Path); }

    bool FOutlinerModel::Exists(const FOutlinerRef& Ref) const
    {
        switch (Ref.Kind)
        {
        case EOutlinerItem::Actor:
            return FindActor(Ref) != nullptr;
        case EOutlinerItem::Folder:
            return HasFolder(Ref.Folder);
        case EOutlinerItem::Level:
        default:
            return World.IsActive();
        }
    }

    FString FOutlinerModel::GetLabel(const FOutlinerRef& Ref) const
    {
        if (Ref.Kind == EOutlinerItem::Level)
        {
            return LevelName();
        }
        if (Ref.Kind == EOutlinerItem::Folder)
        {
            return GetFolderName(Ref.Folder);
        }
        const AActor* Actor = FindActor(Ref);
        return Actor != nullptr ? Actor->GetActorLabel() : Ref.Actor.ToString();
    }

    TArray<AActor*> FOutlinerModel::GetActors(const TArray<FOutlinerRef>& Refs) const
    {
        TArray<AActor*> Result;
        for (const FOutlinerRef& Ref : Refs)
        {
            if (AActor* Actor = FindActor(Ref))
            {
                AddUnique(Result, Actor);
            }
            else if (Ref.Kind == EOutlinerItem::Folder)
            {
                for (AActor* Candidate : World.GetAllActors())
                {
                    if (Candidate->GetAttachParentActor() == nullptr && IsInFolder(Candidate->FolderPath, Ref.Folder))
                    {
                        AddUnique(Result, Candidate);
                    }
                }
            }
        }
        return Result;
    }

    TArray<FOutlinerNode> FOutlinerModel::Build(const TArray<FOutlinerRef>& Cut) const
    {
        TArray<FOutlinerNode> Nodes;
        TArray<AActor*> Actors = World.GetAllActors();
        SortByLabel(Actors);
        TArray<FString> Folders = World.GetFolders();
        std::stable_sort(Folders.begin(), Folders.end(), [](const FString& A, const FString& B) { return NaturalLess(A, B); });

        const auto Push = [&Nodes, &Cut](FOutlinerRef Ref, int32 Depth, const FString& Label, TArray<FString> States) {
            if (Contains(Cut, Ref))
            {
                States.push_back(FARO_TEXT("Editor", "OutCortado", "cortado").ToString());
            }
            const FString Text = States.empty() ? Label : FString::Printf("{} ({})", Label, FString::Join(States, ", "));
            Nodes.push_back({std::move(Ref), Depth, Label, Text});
        };

        const std::function<void(AActor*, int32)> AddActor = [&](AActor* Actor, int32 Depth) {
            TArray<FString> States;
            if (Actor->bHiddenInEditor)
            {
                States.push_back(FARO_TEXT("Editor", "OutOculto", "oculto").ToString());
            }
            else if (Actor->IsHiddenInEditor())
            {
                States.push_back(FARO_TEXT("Editor", "OutOcultoPorPadre", "oculto con su padre").ToString());
            }
            if (Actor->bLockedInEditor)
            {
                States.push_back(FARO_TEXT("Editor", "OutBloqueado", "bloqueado").ToString());
            }
            Push(FOutlinerRef::ForActor(*Actor), Depth, Actor->GetActorLabel(), std::move(States));
            TArray<AActor*> Children = Actor->GetAttachedActors();
            SortByLabel(Children);
            for (AActor* Child : Children)
            {
                AddActor(Child, Depth + 1);
            }
        };
        const std::function<void(const FString&, int32)> AddContents = [&](const FString& Path, int32 Depth) {
            for (const FString& Folder : Folders)
            {
                if (Folder.IsEmpty() || GetParentFolder(Folder) != Path)
                {
                    continue;
                }
                const FOutlinerRef Ref = FOutlinerRef::ForFolder(Folder);
                const bool bHasFolders =
                    std::any_of(Folders.begin(), Folders.end(), [&Folder](const FString& Other) { return GetParentFolder(Other) == Folder; });
                TArray<FString> States;
                States.push_back(GetActors({Ref}).empty() && !bHasFolders ? FARO_TEXT("Editor", "OutCarpetaVacia", "carpeta vacía").ToString()
                                                                         : FARO_TEXT("Editor", "OutCarpeta", "carpeta").ToString());
                if (AreHidden({Ref}))
                {
                    States.push_back(FARO_TEXT("Editor", "OutOculta", "oculta").ToString());
                }
                if (AreLocked({Ref}))
                {
                    States.push_back(FARO_TEXT("Editor", "OutBloqueada", "bloqueada").ToString());
                }
                Push(Ref, Depth, GetFolderName(Folder), std::move(States));
                AddContents(Folder, Depth + 1);
            }
            for (AActor* Actor : Actors)
            {
                // Un actor con una carpeta que ya no existe se enseña en la raíz: nunca se pierde de vista.
                const bool bHere = Actor->FolderPath == Path || (Path.IsEmpty() && !HasFolder(Actor->FolderPath));
                if (bHere && Actor->GetAttachParentActor() == nullptr)
                {
                    AddActor(Actor, Depth);
                }
            }
        };

        FString Count = FormatText(FARO_TEXT("Editor", "HistVariosActores", "{} actores"), Actors.size());
        if (!World.IsActive())
        {
            Count = FARO_TEXT("Editor", "OutSinNivel", "sin cargar").ToString();
        }
        else if (Actors.size() == 1)
        {
            Count = FARO_TEXT("Editor", "OutUnActor", "1 actor").ToString();
        }
        Push({}, 0, LevelName(), {Count});
        AddContents(FString(), 1);
        return Nodes;
    }

    TArray<FOutlinerRef> FOutlinerModel::Topmost(const TArray<FOutlinerRef>& Refs) const
    {
        TArray<FOutlinerRef> Result;
        for (const FOutlinerRef& Ref : Refs)
        {
            if (Ref.Kind == EOutlinerItem::Level || !Exists(Ref) || Contains(Result, Ref))
            {
                continue;
            }
            const AActor* Actor = FindActor(Ref);
            FString Folder = Ref.Folder; // la carpeta en que está: la suya o la del actor más alto
            for (const AActor* Top = Actor; Top != nullptr; Top = Top->GetAttachParentActor())
            {
                Folder = Top->FolderPath;
            }
            const bool bInside = std::any_of(Refs.begin(), Refs.end(), [&](const FOutlinerRef& Other) {
                if (Other == Ref)
                {
                    return false;
                }
                if (Other.Kind == EOutlinerItem::Folder)
                {
                    return IsInFolder(Folder, Other.Folder);
                }
                const AActor* Parent = FindActor(Other);
                return Actor != nullptr && Parent != nullptr && Actor->IsAttachedToActor(Parent);
            });
            if (!bInside)
            {
                Result.push_back(Ref);
            }
        }
        return Result;
    }

    FString FOutlinerModel::JoinLabels(const TArray<FOutlinerRef>& Refs) const
    {
        constexpr size_t MaxSpoken = 4;
        if (Refs.size() > MaxSpoken)
        {
            return FormatText(FARO_TEXT("Editor", "OutVariosElementos", "{} elementos"), Refs.size());
        }
        TArray<FString> Labels;
        for (const FOutlinerRef& Ref : Refs)
        {
            Labels.push_back(GetLabel(Ref));
        }
        return JoinWithAnd(Labels);
    }

    FString FOutlinerModel::WhyLocked(const TArray<AActor*>& Actors)
    {
        const auto Found = std::find_if(Actors.begin(), Actors.end(), [](const AActor* Actor) { return Actor->bLockedInEditor; });
        if (Found == Actors.end())
        {
            return FString();
        }
        return FormatText(FARO_TEXT("Editor", "OutEstaBloqueado", "{} está bloqueado: desbloquéalo antes con la orden Bloquear del menú Actores."),
                          (*Found)->GetActorLabel());
    }

    // --- Nombres y carpetas ------------------------------------------------------------------------

    void FOutlinerModel::RepathFolder(const FString& OldPath, const FString& NewPath)
    {
        const FString Parent = GetParentFolder(OldPath);
        const auto Repath = [&](const FString& Path) {
            const FString Rest(Path.View().substr(OldPath.View().size())); // "" o "/Muelle"
            if (!NewPath.IsEmpty())
            {
                return FString::Printf("{}{}", NewPath, Rest);
            }
            return Rest.IsEmpty() ? Parent : JoinPath(Parent, FString(Rest.View().substr(1)));
        };
        TArray<FString> Folders;
        for (const FString& Folder : World.GetFolders())
        {
            const FString Moved = IsInFolder(Folder, OldPath) ? Repath(Folder) : Folder;
            if (!Moved.IsEmpty() && !Contains(Folders, Moved))
            {
                Folders.push_back(Moved);
            }
        }
        World.SetFolders(std::move(Folders));
        for (AActor* Actor : World.GetAllActors())
        {
            if (IsInFolder(Actor->FolderPath, OldPath))
            {
                Actor->FolderPath = Repath(Actor->FolderPath);
            }
        }
    }

    FOutlinerResult FOutlinerModel::Rename(const FOutlinerRef& Ref, const FString& NewName)
    {
        if (Ref.Kind == EOutlinerItem::Level || !Exists(Ref))
        {
            return Fail(FARO_TEXT("Editor", "OutNivelSinNombre", "Elige un actor o una carpeta para cambiarle el nombre.").ToString());
        }
        const FString Name = NewName.TrimStartAndEnd();
        const FString OldName = GetLabel(Ref);
        if (Name.IsEmpty())
        {
            return Fail(FormatText(FARO_TEXT("Editor", "OutNombreVacio", "El nombre no puede estar vacío; sigue siendo {}."), OldName));
        }
        FOutlinerResult Result = Succeed(FormatText(FARO_TEXT("Editor", "OutRenombrado", "{} se llama ahora {}."), OldName, Name));
        Result.Created = Ref;
        if (Name == OldName)
        {
            Result.Message = FormatText(FARO_TEXT("Editor", "OutNombreIgual", "El nombre no cambia: {}."), OldName);
            return Result;
        }
        const FString Repeated =
            FormatText(FARO_TEXT("Editor", "OutNombreRepetido", "Ya hay otro elemento llamado {}; este sigue siendo {}."), Name, OldName);
        const FString Label = FormatText(FARO_TEXT("Editor", "HistRenombrar", "Renombrar {} como {}"), OldName, Name);
        if (AActor* Actor = FindActor(Ref))
        {
            for (const AActor* Other : World.GetAllActors())
            {
                if (Other != Actor && SameName(Other->GetActorLabel(), Name))
                {
                    return Fail(Repeated);
                }
            }
            const FScopedTransaction Transaction(History, Label, {Actor});
            Actor->ActorLabel = Name;
            return Result;
        }
        if (Name.Contains("/"))
        {
            return Fail(
                FormatText(FARO_TEXT("Editor", "OutNombreBarra", "El nombre de una carpeta no puede llevar una barra; sigue siendo {}."), OldName));
        }
        const FString Parent = GetParentFolder(Ref.Folder);
        for (const FString& Other : World.GetFolders())
        {
            if (Other != Ref.Folder && GetParentFolder(Other) == Parent && SameName(GetFolderName(Other), Name))
            {
                return Fail(Repeated);
            }
        }
        const FString NewPath = JoinPath(Parent, Name);
        const FScopedTransaction Transaction(History, Label, GetActors({Ref}));
        RepathFolder(Ref.Folder, NewPath);
        Result.Created = FOutlinerRef::ForFolder(NewPath);
        return Result;
    }

    FOutlinerResult FOutlinerModel::CreateFolder(const FOutlinerRef& Where)
    {
        if (!World.IsActive())
        {
            return Fail(FARO_TEXT("Editor", "OutNoHayNivel", "No hay ningún nivel abierto.").ToString());
        }
        FString Parent = Where.Folder;
        for (const AActor* Actor = FindActor(Where); Actor != nullptr; Actor = Actor->GetAttachParentActor())
        {
            Parent = Actor->FolderPath;
        }
        if (!HasFolder(Parent))
        {
            Parent = FString();
        }
        const FString Base = FARO_TEXT("Editor", "OutCarpetaNueva", "Carpeta nueva").ToString();
        FString Name = Base;
        for (int32 Number = 2; HasFolder(JoinPath(Parent, Name)); ++Number)
        {
            Name = FString::Printf("{} {}", Base, Number);
        }
        const FString Path = JoinPath(Parent, Name);
        const FScopedTransaction Transaction(History, FormatText(FARO_TEXT("Editor", "HistCrear", "Crear {}"), Name), {});
        TArray<FString> Folders = World.GetFolders();
        Folders.push_back(Path);
        World.SetFolders(std::move(Folders));
        FOutlinerResult Result =
            Succeed(Parent.IsEmpty() ? FormatText(FARO_TEXT("Editor", "OutCarpetaCreada", "Creada la carpeta {}."), Name)
                                     : FormatText(FARO_TEXT("Editor", "OutCarpetaCreadaEn", "Creada la carpeta {} dentro de {}."), Name,
                                                  GetFolderName(Parent)));
        Result.Created = FOutlinerRef::ForFolder(Path);
        return Result;
    }

    // --- Mover ---------------------------------------------------------------------------------------

    FString FOutlinerModel::WhyCannotMove(const TArray<FOutlinerRef>& Refs, const FOutlinerRef& Target) const
    {
        const TArray<FOutlinerRef> Moved = Topmost(Refs);
        if (Moved.empty())
        {
            return FARO_TEXT("Editor", "OutNadaQueMover", "No hay nada que mover.").ToString();
        }
        if (!Exists(Target))
        {
            return FARO_TEXT("Editor", "OutDestinoNoExiste", "El destino ya no existe.").ToString();
        }
        const FText IntoItself = FARO_TEXT("Editor", "OutSobreSiMismo", "{} no puede ir dentro de sí mismo.");
        const AActor* TargetActor = FindActor(Target);
        bool bAllThere = true;
        for (const FOutlinerRef& Ref : Moved)
        {
            const FString Name = GetLabel(Ref);
            if (AActor* Actor = FindActor(Ref))
            {
                if (TargetActor == Actor)
                {
                    return FormatText(IntoItself, Name);
                }
                if (TargetActor != nullptr && TargetActor->IsAttachedToActor(Actor))
                {
                    return FormatText(FARO_TEXT("Editor", "OutCiclo", "No se puede: {} ya cuelga de {}."), TargetActor->GetActorLabel(), Name);
                }
                if (FString Locked = WhyLocked({Actor}); !Locked.IsEmpty())
                {
                    return Locked;
                }
                bAllThere = bAllThere && Actor->GetAttachParentActor() == TargetActor && (TargetActor != nullptr || Actor->FolderPath == Target.Folder);
                continue;
            }
            if (TargetActor != nullptr)
            {
                return FormatText(FARO_TEXT("Editor", "OutCarpetaEnActor", "La carpeta {} no puede colgar de un actor."), Name);
            }
            if (IsInFolder(Target.Folder, Ref.Folder))
            {
                return FormatText(IntoItself, Name);
            }
            if (GetParentFolder(Ref.Folder) == Target.Folder)
            {
                continue;
            }
            bAllThere = false;
            const auto Clashes = [&](const FString& Other) { return Other != Ref.Folder && SameName(GetFolderName(Other), Name); };
            const bool bTaken = std::any_of(World.GetFolders().begin(), World.GetFolders().end(), [&](const FString& Other) {
                return GetParentFolder(Other) == Target.Folder && Clashes(Other);
            });
            // Dos carpetas con el mismo nombre que llegan a la vez de sitios distintos también chocan.
            const bool bTwice = std::any_of(Moved.begin(), Moved.end(), [&](const FOutlinerRef& Other) {
                return Other.Kind == EOutlinerItem::Folder && Clashes(Other.Folder);
            });
            if (bTaken || bTwice)
            {
                return FormatText(FARO_TEXT("Editor", "OutCarpetaRepetida", "En {} ya hay una carpeta llamada {}."), GetLabel(Target), Name);
            }
        }
        return bAllThere ? FormatText(FARO_TEXT("Editor", "OutYaEsta", "Ya está en {}: {}."), GetLabel(Target), JoinLabels(Moved)) : FString();
    }

    FOutlinerResult FOutlinerModel::Move(const TArray<FOutlinerRef>& Refs, const FOutlinerRef& Target)
    {
        if (FString Reason = WhyCannotMove(Refs, Target); !Reason.IsEmpty())
        {
            return Fail(std::move(Reason));
        }
        const TArray<FOutlinerRef> Moved = Topmost(Refs);
        const FString Names = JoinLabels(Moved);
        const FString Where = GetLabel(Target);
        AActor* const TargetActor = FindActor(Target);
        FOutlinerResult Result = Succeed(FormatText(TargetActor != nullptr ? FARO_TEXT("Editor", "OutEnganchado", "Cuelga ahora de {}, y se moverá con él: {}.")
                                                                           : FARO_TEXT("Editor", "OutMovido", "Movido a {}: {}."),
                                                    Where, Names));
        const FScopedTransaction Transaction(History, FormatText(FARO_TEXT("Editor", "HistMoverA", "Mover {} a {}"), Names, Where),
                                             GetActors(Moved));
        for (const FOutlinerRef& Ref : Moved)
        {
            if (AActor* Actor = FindActor(Ref))
            {
                if (TargetActor != nullptr)
                {
                    Actor->AttachToActor(TargetActor, EAttachmentRule::KeepWorld);
                }
                else if (Actor->GetAttachParentActor() != nullptr)
                {
                    Actor->DetachFromActor(); // sin padre ya no hace falta, y recalcular perdería decimales
                }
                Actor->FolderPath = TargetActor != nullptr ? FString() : Target.Folder;
            }
            else if (GetParentFolder(Ref.Folder) != Target.Folder)
            {
                const FString NewPath = JoinPath(Target.Folder, GetFolderName(Ref.Folder));
                RepathFolder(Ref.Folder, NewPath);
                Result.Created = FOutlinerRef::ForFolder(NewPath);
            }
        }
        return Result;
    }

    FOutlinerResult FOutlinerModel::Delete(const TArray<FOutlinerRef>& Refs)
    {
        TArray<AActor*> Doomed;
        TArray<FOutlinerRef> Folders;
        TArray<FOutlinerRef> Named;
        for (const FOutlinerRef& Ref : Refs)
        {
            if (Ref.Kind == EOutlinerItem::Level || !Exists(Ref))
            {
                continue;
            }
            Named.push_back(Ref);
            if (AActor* Actor = FindActor(Ref))
            {
                AddUnique(Doomed, Actor);
            }
            else
            {
                Folders.push_back(Ref);
            }
        }
        if (Named.empty())
        {
            return Fail(FARO_TEXT("Editor", "OutNadaQueEliminar", "Elige antes un actor o una carpeta.").ToString());
        }
        if (FString Locked = WhyLocked(Doomed); !Locked.IsEmpty())
        {
            return Fail(std::move(Locked));
        }
        const bool bOrphans = std::any_of(Doomed.begin(), Doomed.end(), [&Doomed](const AActor* Actor) {
            const TArray<AActor*> Children = Actor->GetAttachedActors();
            return std::any_of(Children.begin(), Children.end(), [&Doomed](AActor* Child) { return !Contains(Doomed, Child); });
        });
        FString Message = FormatText(FARO_TEXT("Editor", "OutEliminado", "Eliminado: {}. Deshacer lo recupera."), JoinLabels(Named));
        if (!Folders.empty())
        {
            Message = FString::Printf(
                "{} {}", Message,
                FARO_TEXT("Editor", "OutContenidoSube", "Lo que había en la carpeta se conserva, un nivel más arriba.").ToString());
        }
        if (bOrphans)
        {
            Message = FString::Printf("{} {}", Message,
                                      FARO_TEXT("Editor", "OutHijosSueltos", "Los actores que colgaban de él siguen donde estaban.").ToString());
        }
        TArray<AActor*> Touched = GetActors(Folders);
        Touched.insert(Touched.end(), Doomed.begin(), Doomed.end());
        const FScopedTransaction Transaction(History, FormatText(FARO_TEXT("Editor", "HistEliminar", "Eliminar {}"), JoinLabels(Named)), Touched);
        // De dentro afuera: deshacer antes la exterior cambiaría la ruta de las interiores.
        std::sort(Folders.begin(), Folders.end(),
                  [](const FOutlinerRef& A, const FOutlinerRef& B) { return A.Folder.View().size() > B.Folder.View().size(); });
        for (const FOutlinerRef& Folder : Folders)
        {
            RepathFolder(Folder.Folder, FString());
        }
        World.DestroyActors(Doomed);
        return Succeed(std::move(Message));
    }

    // --- Ocultar y bloquear --------------------------------------------------------------------------

    bool FOutlinerModel::AreHidden(const TArray<FOutlinerRef>& Refs) const
    {
        const TArray<AActor*> Actors = GetActors(Refs);
        return !Actors.empty() && std::all_of(Actors.begin(), Actors.end(), [](const AActor* Actor) { return Actor->bHiddenInEditor; });
    }

    bool FOutlinerModel::AreLocked(const TArray<FOutlinerRef>& Refs) const
    {
        const TArray<AActor*> Actors = GetActors(Refs);
        return !Actors.empty() && std::all_of(Actors.begin(), Actors.end(), [](const AActor* Actor) { return Actor->bLockedInEditor; });
    }

    FOutlinerResult FOutlinerModel::SetHidden(const TArray<FOutlinerRef>& Refs, bool bHidden)
    {
        const TArray<AActor*> Actors = GetActors(Refs);
        if (Actors.empty())
        {
            return Fail(FARO_TEXT("Editor", "OutSinActores", "Elige antes un actor o una carpeta con actores.").ToString());
        }
        const FString Names = JoinLabels(Refs);
        const FScopedTransaction Transaction(
            History, FormatText(bHidden ? FARO_TEXT("Editor", "HistOcultar", "Ocultar {}") : FARO_TEXT("Editor", "HistMostrar", "Mostrar {}"), Names),
            Actors);
        for (AActor* Actor : Actors)
        {
            Actor->bHiddenInEditor = bHidden;
        }
        const auto Still = std::find_if(Actors.begin(), Actors.end(), [](const AActor* Actor) { return Actor->IsHiddenInEditor(); });
        if (!bHidden && Still != Actors.end())
        {
            return Succeed(FormatText(FARO_TEXT("Editor", "OutSigueOculto", "{} sigue sin verse: está oculto un actor del que cuelga."),
                                      (*Still)->GetActorLabel()));
        }
        return Succeed(FormatText(bHidden ? FARO_TEXT("Editor", "OutOcultado", "Oculto en la vista 3D: {}.")
                                          : FARO_TEXT("Editor", "OutMostrado", "Visible en la vista 3D: {}."),
                                  Names));
    }

    FOutlinerResult FOutlinerModel::SetLocked(const TArray<FOutlinerRef>& Refs, bool bLocked)
    {
        const TArray<AActor*> Actors = GetActors(Refs);
        if (Actors.empty())
        {
            return Fail(FARO_TEXT("Editor", "OutSinActores", "Elige antes un actor o una carpeta con actores.").ToString());
        }
        const FString Names = JoinLabels(Refs);
        const FScopedTransaction Transaction(History,
                                             FormatText(bLocked ? FARO_TEXT("Editor", "HistBloquear", "Bloquear {}")
                                                                : FARO_TEXT("Editor", "HistDesbloquear", "Desbloquear {}"),
                                                        Names),
                                             Actors);
        for (AActor* Actor : Actors)
        {
            Actor->bLockedInEditor = bLocked;
        }
        return Succeed(FormatText(bLocked ? FARO_TEXT("Editor", "OutBloqueadoYa", "Bloqueado: {}. No se podrá mover, editar ni eliminar.")
                                          : FARO_TEXT("Editor", "OutDesbloqueado", "Desbloqueado: {}."),
                                  Names));
    }
}
