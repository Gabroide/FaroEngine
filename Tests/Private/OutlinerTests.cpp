// OutlinerTests.cpp — World Outliner y edición múltiple (etapa 07C).
//
// Criterio de la etapa: todas las operaciones se pueden deshacer. Cada prueba fotografía el árbol y las
// transformaciones mundiales antes y después, deshace, rehace y compara.
#include <string>

#include "Components/SceneComponent.h"
#include "Details/DetailsModel.h"
#include "GameFramework/World.h"
#include "Outliner/OutlinerModel.h"
#include "String/TextLocalization.h"
#include "TestFramework.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using namespace Faro::Editor;

namespace OutlinerTestTypes
{
    struct FOutlinerFixture
    {
        FOutlinerFixture()
        {
            FTextLocalization::SetCurrentCulture("es");
            World.Initialize(300.0f); // Faro_1, Faro_2 y Faro_3 en Y -300, 0 y 300
        }

        [[nodiscard]] AActor* Get(std::string_view Name) const { return World.GetWorld()->FindActor(FName(Name)); }
        [[nodiscard]] static FOutlinerRef Ref(std::string_view Name) { return {EOutlinerItem::Actor, FString(), FName(Name)}; }
        [[nodiscard]] static FOutlinerRef Folder(std::string_view Path) { return FOutlinerRef::ForFolder(FString(Path)); }

        // Una línea por elemento, con un punto por nivel: "..Faro_1 (oculto)".
        [[nodiscard]] std::string Tree() const
        {
            std::string Result;
            for (const FOutlinerNode& Node : Model.Build())
            {
                Result += std::string(static_cast<size_t>(Node.Depth), '.') + std::string(Node.Text.View()) + "\n";
            }
            return Result;
        }
        // Además del árbol, dónde está cada actor en el mundo, bit a bit.
        [[nodiscard]] std::string Photo() const
        {
            std::string Result = Tree();
            for (const AActor* Actor : World.GetAllActors())
            {
                const FTransform Transform = Actor->GetActorTransform();
                Result += std::format("{} {} {} {} / {} / {} {} {} {}\n", Actor->GetName().ToString().View(), Transform.Translation.X,
                                      Transform.Translation.Y, Transform.Translation.Z, Transform.Scale3D.X, Transform.Rotation.X,
                                      Transform.Rotation.Y, Transform.Rotation.Z, Transform.Rotation.W);
                Result += std::format("{} {} {}\n", Actor->Location.X, Actor->Location.Y, Actor->Location.Z);
            }
            return Result;
        }
        // Hace el cambio y comprueba que es un solo paso, que deshacer vuelve al principio y que
        // rehacer vuelve al final.
        template <typename TChange>
        FOutlinerResult Check(const TChange& Change)
        {
            const std::string Before = Photo();
            const int32 Steps = History.GetPosition();
            const FOutlinerResult Result = Change();
            const std::string After = Photo();
            FARO_EXPECT(!Result.Message.IsEmpty());
            if (!Result.bSuccess)
            {
                FARO_EXPECT(Before == After);
                FARO_EXPECT(History.GetPosition() == Steps);
                return Result;
            }
            FARO_EXPECT(Before != After);
            FARO_EXPECT(History.GetPosition() == Steps + 1);
            FARO_EXPECT(History.Undo());
            FARO_EXPECT(Photo() == Before);
            FARO_EXPECT(History.Redo());
            FARO_EXPECT(Photo() == After);
            return Result;
        }

        FEditorWorld World;
        FTransactionHistory History{World};
        FOutlinerModel Model{World, &History};
    };

    const FDetailsRow& FindDetailsRow(const FDetailsModel& Model, std::string_view Name)
    {
        for (const FDetailsRow& Row : Model.GetRows())
        {
            if (Row.Name.View() == Name)
            {
                return Row;
            }
        }
        checkf(false, "No existe la fila {}", Name);
        return Model.GetRows().front();
    }
}
using namespace OutlinerTestTypes;

FARO_TEST(Outliner, ReparentarConservaElSitioYSeDeshace)
{
    FOutlinerFixture F;
    F.Get("Faro_3")->SetActorRotation(FRotator(10.0f, 37.0f, 5.0f));
    const FVector3 Where = F.Get("Faro_1")->GetActorLocation();
    const FOutlinerResult Result = F.Check([&] { return F.Model.Move({F.Ref("Faro_1")}, F.Ref("Faro_3")); });
    FARO_EXPECT(Result.bSuccess);
    FARO_EXPECT((F.Get("Faro_1")->GetActorLocation() - Where).Length() < 0.01f);
    FARO_EXPECT(F.Tree() == "Nivel del editor (3 actores)\n.Faro_2\n.Faro_3\n..Faro_1\n");

    // El hijo se mueve con el padre, y deshacer el movimiento devuelve a los dos.
    const std::string Before = F.Photo();
    {
        const FScopedTransaction Transaction(&F.History, "Mover", {F.Get("Faro_3")});
        F.Get("Faro_3")->SetActorLocation({11.0f, 7.3f, 0.1f});
    }
    FARO_EXPECT((F.Get("Faro_1")->GetActorLocation() - Where).Length() > 1.0f);
    F.History.Undo();
    FARO_EXPECT(F.Photo() == Before);

    // Ni ciclos ni dentro de sí mismo.
    FARO_EXPECT(!F.Check([&] { return F.Model.Move({F.Ref("Faro_3")}, F.Ref("Faro_1")); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Move({F.Ref("Faro_3")}, F.Ref("Faro_3")); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Move({F.Ref("Faro_1")}, F.Ref("Faro_3")); }).bSuccess); // ya está
    FARO_EXPECT(F.Check([&] { return F.Model.Move({F.Ref("Faro_1")}, {}); }).bSuccess);
    FARO_EXPECT(F.Get("Faro_1")->GetAttachParentActor() == nullptr);
}

FARO_TEST(Outliner, IntercambiarPadreEHijoSeDeshaceSinCiclo)
{
    FOutlinerFixture F;
    F.Model.Move({F.Ref("Faro_1")}, F.Ref("Faro_2"));
    const std::string Before = F.Photo();
    {
        const FScopedTransaction Transaction(&F.History, "Intercambiar", {F.Get("Faro_1"), F.Get("Faro_2")});
        F.Get("Faro_1")->DetachFromActor();
        F.Get("Faro_2")->AttachToActor(F.Get("Faro_1"), EAttachmentRule::KeepWorld);
    }
    const std::string After = F.Photo();
    F.History.Undo();
    FARO_EXPECT(F.Photo() == Before);
    F.History.Redo();
    FARO_EXPECT(F.Photo() == After);
}

FARO_TEST(Outliner, EliminarPadreSueltaALosHijosYDeshacerLosVuelveAEnganchar)
{
    FOutlinerFixture F;
    F.Get("Faro_2")->SetActorRotation(FRotator(0.0f, 33.0f, 12.0f));
    F.Model.Move({F.Ref("Faro_1")}, F.Ref("Faro_2"));
    F.Model.Move({F.Ref("Faro_3")}, F.Ref("Faro_1"));
    const FOutlinerResult Result = F.Check([&] { return F.Model.Delete({F.Ref("Faro_2")}); });
    FARO_EXPECT(Result.bSuccess);
    FARO_EXPECT(F.Tree() == "Nivel del editor (2 actores)\n.Faro_1\n..Faro_3\n");
    F.History.Undo();
    FARO_EXPECT(F.Get("Faro_3")->IsAttachedToActor(F.Get("Faro_2")));
    // Los tres a la vez: el orden en que se recrean no puede importar.
    FARO_EXPECT(F.Check([&] { return F.Model.Delete({F.Ref("Faro_1"), F.Ref("Faro_2"), F.Ref("Faro_3")}); }).bSuccess);
}

FARO_TEST(Outliner, CarpetasCrearMoverRenombrarYDeshacer)
{
    FOutlinerFixture F;
    const FOutlinerResult Port = F.Check([&] { return F.Model.CreateFolder({}); });
    FARO_EXPECT(Port.Created == F.Folder("Carpeta nueva"));
    FARO_EXPECT(F.Check([&] { return F.Model.Rename(Port.Created, "Puerto"); }).Created == F.Folder("Puerto"));
    const FOutlinerResult Dock = F.Check([&] { return F.Model.CreateFolder(F.Folder("Puerto")); });
    F.Model.Rename(Dock.Created, "Muelle");
    FARO_EXPECT(F.Check([&] { return F.Model.Move({F.Ref("Faro_1"), F.Ref("Faro_2")}, F.Folder("Puerto/Muelle")); }).bSuccess);
    FARO_EXPECT(F.Tree() == "Nivel del editor (3 actores)\n.Puerto (carpeta)\n..Muelle (carpeta)\n...Faro_1\n...Faro_2\n.Faro_3\n");

    // Renombrar la de fuera arrastra a la de dentro y a sus actores.
    FARO_EXPECT(F.Check([&] { return F.Model.Rename(F.Folder("Puerto"), "Costa"); }).bSuccess);
    FARO_EXPECT(F.Get("Faro_1")->FolderPath.View() == "Costa/Muelle");
    // Una carpeta no cabe en sí misma, ni en un actor; un nombre no puede llevar barra ni repetirse.
    FARO_EXPECT(!F.Check([&] { return F.Model.Move({F.Folder("Costa")}, F.Folder("Costa/Muelle")); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Move({F.Folder("Costa")}, F.Ref("Faro_3")); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Rename(F.Folder("Costa"), "a/b"); }).bSuccess);
    F.Model.CreateFolder({});
    FARO_EXPECT(!F.Check([&] { return F.Model.Rename(F.Folder("Carpeta nueva"), "COSTA"); }).bSuccess);

    // Mover la carpeta con un actor suyo elegido a la vez: el actor va dentro, no suelto.
    FARO_EXPECT(F.Check([&] { return F.Model.Move({F.Folder("Costa"), F.Ref("Faro_1")}, F.Folder("Carpeta nueva")); }).bSuccess);
    FARO_EXPECT(F.Get("Faro_1")->FolderPath.View() == "Carpeta nueva/Costa/Muelle");
    // Eliminar una carpeta conserva lo de dentro, un nivel más arriba.
    FARO_EXPECT(F.Check([&] { return F.Model.Delete({F.Folder("Carpeta nueva/Costa")}); }).bSuccess);
    FARO_EXPECT(F.Get("Faro_1")->FolderPath.View() == "Carpeta nueva/Muelle");
    FARO_EXPECT(F.Check([&] { return F.Model.Delete({F.Folder("Carpeta nueva"), F.Folder("Carpeta nueva/Muelle")}); }).bSuccess);
    FARO_EXPECT(F.Get("Faro_1")->FolderPath.IsEmpty());
    FARO_EXPECT(F.World.GetFolders().empty());
}

FARO_TEST(Outliner, RenombrarNoRompeElHistorial)
{
    FOutlinerFixture F;
    {
        const FScopedTransaction Transaction(&F.History, "Mover", {F.Get("Faro_1")});
        F.Get("Faro_1")->SetActorLocation({5.0f, 6.0f, 7.0f});
    }
    FARO_EXPECT(F.Check([&] { return F.Model.Rename(F.Ref("Faro_1"), "  Torre vieja "); }).bSuccess);
    FARO_EXPECT(F.Get("Faro_1")->GetActorLabel().View() == "Torre vieja");
    FARO_EXPECT(!F.Check([&] { return F.Model.Rename(F.Ref("Faro_2"), "torre VIEJA"); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Rename(F.Ref("Faro_2"), "   "); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Rename({}, "Nivel"); }).bSuccess);
    // Deshacer el movimiento anterior sigue encontrando al actor.
    F.History.GoTo(0);
    FARO_EXPECT(F.Get("Faro_1")->GetActorLocation().Z == 0.0f);
    // Un actor nuevo no toma la etiqueta de otro.
    F.Model.Rename(F.Ref("Faro_2"), "Faro_4");
    FARO_EXPECT(F.World.SpawnMeshActor(FVector3::Zero)->GetActorLabel().View() == "Faro_5");
}

FARO_TEST(Outliner, OcultarAfectaALosHijosYBloquearImpideCambios)
{
    FOutlinerFixture F;
    F.Model.Move({F.Ref("Faro_1")}, F.Ref("Faro_2"));
    FARO_EXPECT(F.Check([&] { return F.Model.SetHidden({F.Ref("Faro_2")}, true); }).bSuccess);
    FARO_EXPECT(F.World.GetVisibleActors().size() == 1);
    TArray<AActor*> Drawn;
    TArray<FMatrix44> Matrices;
    F.World.GatherMeshes(Drawn, Matrices);
    FARO_EXPECT(Drawn.size() == 1 && Drawn.front() == F.Get("Faro_3"));
    FARO_EXPECT(F.Tree() == "Nivel del editor (3 actores)\n.Faro_2 (oculto)\n..Faro_1 (oculto con su padre)\n.Faro_3\n");
    F.Check([&] { return F.Model.SetHidden({F.Ref("Faro_2")}, false); });

    FARO_EXPECT(F.Check([&] { return F.Model.SetLocked({F.Ref("Faro_3")}, true); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Delete({F.Ref("Faro_3"), F.Ref("Faro_1")}); }).bSuccess);
    FARO_EXPECT(!F.Check([&] { return F.Model.Move({F.Ref("Faro_3")}, F.Ref("Faro_1")); }).bSuccess);
    FDetailsModel Details;
    Details.SetActor(F.Get("Faro_3"));
    FARO_EXPECT(Details.IsLocked());
    FARO_EXPECT(!Details.SetFromText(FindDetailsRow(Details, "Ubicación X"), "5").bSuccess);
    FARO_EXPECT(F.Check([&] { return F.Model.SetLocked({F.Ref("Faro_3")}, false); }).bSuccess);
    FARO_EXPECT(!Details.IsCurrent()); // el panel rehace sus controles
}

FARO_TEST(Outliner, DuplicarConservaCarpetaYJerarquia)
{
    FOutlinerFixture F;
    F.Model.CreateFolder({});
    F.Model.Move({F.Ref("Faro_2")}, F.Folder("Carpeta nueva"));
    F.Model.Move({F.Ref("Faro_1")}, F.Ref("Faro_2"));
    const TArray<AActor*> Copies = F.World.DuplicateActors({F.Get("Faro_1"), F.Get("Faro_2")}, {10.0f, 0.0f, 0.0f});
    FARO_EXPECT(Copies.size() == 2);
    FARO_EXPECT(Copies[0]->GetAttachParentActor() == Copies[1]);
    FARO_EXPECT(Copies[1]->FolderPath.View() == "Carpeta nueva");
    FARO_EXPECT_NEAR(Copies[0]->GetActorLocation().X, 10.0f, 1.e-3f);
    // Seleccionados padre e hijo, solo el padre se mueve directamente.
    const TArray<AActor*> Top = FEditorWorld::GetTopmost({F.Get("Faro_1"), F.Get("Faro_2"), F.Get("Faro_3")});
    FARO_EXPECT(Top == (TArray<AActor*>{F.Get("Faro_2"), F.Get("Faro_3")}));
}

FARO_TEST(Outliner, DetallesEditaVariosALaVez)
{
    FOutlinerFixture F;
    const TArray<AActor*> All{F.Get("Faro_1"), F.Get("Faro_2"), F.Get("Faro_3")};
    FDetailsModel Details;
    Details.SetActors(All);
    const FDetailsRow& X = FindDetailsRow(Details, "Ubicación X");
    const FDetailsRow& Y = FindDetailsRow(Details, "Ubicación Y");
    FARO_EXPECT(!Details.IsMixed(X));
    FARO_EXPECT(Details.IsMixed(Y));
    FARO_EXPECT(Details.GetValueText(Y).View() == "Valores múltiples");
    FARO_EXPECT(Details.DescribeRow(Y).Contains("Valores múltiples"));

    const std::string Before = F.Photo();
    {
        const FScopedTransaction Transaction(&F.History, "Cambiar", Details.GetActors());
        FARO_EXPECT(Details.SetFromText(Y, "25").bChanged);
    }
    for (const AActor* Actor : All)
    {
        FARO_EXPECT_NEAR(Actor->GetActorLocation().Y, 25.0f, 1.e-3f);
    }
    FARO_EXPECT(!Details.IsMixed(Y));
    FARO_EXPECT(F.History.GetPosition() == 1);
    F.History.Undo();
    FARO_EXPECT(F.Photo() == Before);

    // Un valor que no vale no cambia a ninguno.
    FARO_EXPECT(!Details.SetFromText(Y, "hola").bSuccess);
    FARO_EXPECT(F.Photo() == Before);

    // Casilla con valores distintos.
    F.Get("Faro_2")->bCanEverTick = false;
    const FDetailsRow& TickRow = FindDetailsRow(Details, "Puede hacer tick");
    FARO_EXPECT(Details.IsMixed(TickRow));
    FARO_EXPECT(Details.SetBool(TickRow, true).bChanged);
    FARO_EXPECT(!Details.IsMixed(TickRow) && F.Get("Faro_2")->bCanEverTick);
}

FARO_TEST(Outliner, DetallesConPadreEHijoNoMueveDosVeces)
{
    FOutlinerFixture F;
    F.Model.Move({F.Ref("Faro_1")}, F.Ref("Faro_2"));
    // El hijo primero y también de principal: en los dos casos cada uno avanza un solo paso.
    for (const TArray<AActor*>& Order : {TArray<AActor*>{F.Get("Faro_1"), F.Get("Faro_2")}, TArray<AActor*>{F.Get("Faro_2"), F.Get("Faro_1")}})
    {
        FDetailsModel Details;
        Details.SetActors(Order);
        const FDetailsRow& X = FindDetailsRow(Details, "Ubicación X");
        FARO_EXPECT(Details.SetFromText(X, "100").bSuccess);
        FARO_EXPECT_NEAR(F.Get("Faro_1")->GetActorLocation().X, 100.0f, 1.e-3f);
        FARO_EXPECT_NEAR(F.Get("Faro_2")->GetActorLocation().X, 100.0f, 1.e-3f);
        FARO_EXPECT(Details.StepNumber(X, 1.0).bSuccess);
        FARO_EXPECT_NEAR(F.Get("Faro_1")->GetActorLocation().X, 110.0f, 1.e-3f);
        FARO_EXPECT_NEAR(F.Get("Faro_2")->GetActorLocation().X, 110.0f, 1.e-3f);
    }
}
