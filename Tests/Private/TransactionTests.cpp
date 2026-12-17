// TransactionTests.cpp — deshacer y rehacer (etapa 07B).
//
// "Exactamente" se comprueba comparando el nivel entero, propiedad a propiedad y bit a bit, con una
// fotografía tomada en su momento. No basta con mirar la posición: un error en un grupo, en el
// orden del nivel o en el último decimal de una rotación también cuenta.
#include "Components/LightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Details/DetailsModel.h"
#include "GameFramework/Level.h"
#include "GameFramework/World.h"
#include "String/TextLocalization.h"
#include "TestFramework.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"
#include "Viewport/KeyboardEdit.h"

using namespace Faro;
using namespace Faro::Editor;

namespace TransactionTestTypes
{
    // Con datos que no son la transformación, para probar listas, textos y enumeraciones.
    class ATransactionTestActor : public AActor
    {
        FARO_CLASS(ATransactionTestActor, AActor)
    public:
        FARO_PROPERTY("Prueba", TArray<int32>, Numbers) = {1, 2};
        FARO_PROPERTY("Prueba", FString, Caption) = "ñandú";
        FARO_PROPERTY("Prueba", double, Precise) = 0.1;
    };
    FARO_IMPLEMENT_CLASS(ATransactionTestActor);

    struct FLevelPhoto
    {
        TArray<FActorSnapshot> Actors;
        TArray<TArray<FName>> Groups;
        TArray<FName> Selection;
        TArray<FTransform> WorldTransforms; // estado derivado: también debe volver
        friend bool operator==(const FLevelPhoto& A, const FLevelPhoto& B)
        {
            if (A.Actors != B.Actors || A.Groups != B.Groups || A.Selection != B.Selection ||
                A.WorldTransforms.size() != B.WorldTransforms.size())
            {
                return false;
            }
            for (size_t Index = 0; Index < A.WorldTransforms.size(); ++Index)
            {
                const FTransform& X = A.WorldTransforms[Index];
                const FTransform& Y = B.WorldTransforms[Index];
                if (X.Translation.X != Y.Translation.X || X.Translation.Y != Y.Translation.Y || X.Translation.Z != Y.Translation.Z ||
                    X.Rotation.X != Y.Rotation.X || X.Rotation.Y != Y.Rotation.Y || X.Rotation.Z != Y.Rotation.Z ||
                    X.Rotation.W != Y.Rotation.W || X.Scale3D.X != Y.Scale3D.X || X.Scale3D.Y != Y.Scale3D.Y || X.Scale3D.Z != Y.Scale3D.Z)
                {
                    return false;
                }
            }
            return true;
        }
    };

    struct FFixture
    {
        FFixture() { World.Initialize(300.0f); }

        [[nodiscard]] AActor* Get(std::string_view Name) const { return World.GetWorld()->FindActor(FName(Name)); }
        [[nodiscard]] FLevelPhoto Photo() const
        {
            FLevelPhoto Result;
            for (const AActor* Actor : World.GetAllActors())
            {
                Result.Actors.push_back(FActorSnapshot::Capture(*Actor));
                Result.WorldTransforms.push_back(Actor->GetActorTransform());
            }
            for (size_t Group = 0; Group < World.GetGroupCount(); ++Group)
            {
                TArray<FName>& Names = Result.Groups.emplace_back();
                for (const AActor* Actor : World.GetGroupMembers(static_cast<int32>(Group)))
                {
                    Names.push_back(Actor->GetName());
                }
            }
            for (const AActor* Actor : World.GetSelection().Get())
            {
                Result.Selection.push_back(Actor->GetName());
            }
            return Result;
        }
        bool Move(std::string_view Name, const FVector3& Delta, FString MergeKey = {}, bool bMerge = false)
        {
            AActor* Actor = Get(Name);
            History.Begin("Mover", {Actor}, std::move(MergeKey), bMerge);
            Actor->SetActorLocation(Actor->GetActorLocation() + Delta);
            return History.End();
        }

        FEditorWorld World;
        FTransactionHistory History{World};
    };

    const FDetailsRow& RowOf(const FDetailsModel& Model, std::string_view Name)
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
using namespace TransactionTestTypes;

FARO_TEST(Transaction, VeinteCambiosMezcladosVanYVuelven)
{
    FTextLocalization::SetCurrentCulture("es");
    FFixture F;
    FEditorWorld& World = F.World;
    FTransactionHistory& History = F.History;
    FEditorSelection& Selection = World.GetSelection();
    Selection.Set({F.Get("Faro_1")});

    TArray<FLevelPhoto> Photos{F.Photo()};
    const auto Do = [&](std::string_view Label, const TArray<AActor*>& Touched, const auto& Change) {
        History.Begin(FString(Label), Touched);
        Change();
        FARO_EXPECT(History.End());
        Photos.push_back(F.Photo());
    };
    const auto Edit = [&](std::string_view Name, std::string_view Row, std::string_view Text) {
        AActor* Actor = F.Get(Name);
        Do("Cambiar", {Actor}, [&] {
            FDetailsModel Model;
            Model.SetActor(Actor);
            FARO_EXPECT(Model.SetFromText(RowOf(Model, Row), FString(Text)).bChanged);
        });
    };
    // Ángulos y factores "feos" a propósito: son los que delatan un redondeo.
    const auto Spin = [&](AActor* Actor, float Angle, const FVector3& Scale) {
        FTransform Transform = Actor->GetActorTransform();
        Transform.Rotation = FRotator(Angle, Angle * 1.7f, -Angle / 3.0f).Quaternion() * Transform.Rotation;
        Transform.Scale3D = Scale;
        Actor->SetActorTransform(Transform);
    };

    AActor* One = F.Get("Faro_1");
    AActor* Two = F.Get("Faro_2");
    AActor* Three = F.Get("Faro_3");
    Do("Mover", {One}, [&] { One->SetActorLocation({0.1f, 33.333f, -7.7f}); });                        // 1
    Do("Rotar", {One}, [&] { Spin(One, 33.3f, {1.0f, 1.0f, 1.0f}); });                                 // 2
    Do("Agrupar", {}, [&] { World.GroupActors({One, Two}); });                                         // 3
    Do("Escalar", {One, Two}, [&] { Spin(One, 7.1f, {0.3f, 1.1f, 2.0f}); Spin(Two, 1.3f, {3, 3, 3}); }); // 4
    Do("Crear", {}, [&] { Selection.Set({World.SpawnMeshActor({10.5f, 0.0f, 0.0f})}); });              // 5: Faro_4
    Edit("Faro_4", "Ubicación Z", "12,345");                                                           // 6
    Do("Duplicar", {}, [&] { Selection.Set(World.DuplicateActors({One, Two}, {10, 10, 0})); });        // 7: Faro_5, Faro_6 en grupo
    Do("Eliminar", {Two}, [&] { World.DestroyActors({Two}); });                                        // 8: deshace el grupo 1
    Edit("Faro_3", "Rotación, guiñada", "45");                                                          // 9
    Do("Añadir componente", {Three}, [&] {                                                             // 10
        auto* Light = static_cast<ULightComponent*>(Three->AddComponent(ULightComponent::StaticClass(), "Luz"));
        Light->SetRelativeLocation({1.0f, 2.0f, 3.0f});
    });
    Do("Mover", {Three}, [&] { Spin(Three, 81.7f, {1.5f, 1.5f, 1.5f}); });                             // 11: arrastra la luz
    Do("Crear otro", {}, [&] {                                                                         // 12
        World.GetWorld()->SpawnActor<ATransactionTestActor>({5, 6, 7}, {}, {.Name = "Prueba"});
    });
    Do("Lista", {F.Get("Prueba")}, [&] {                                                               // 13
        static_cast<ATransactionTestActor*>(F.Get("Prueba"))->Numbers = {5, 4, 3, 2, 1};
    });
    Edit("Prueba", "Caption", "año «nuevo»");                                                          // 14
    Do("Desagrupar", {}, [&] { World.UngroupActors({F.Get("Faro_5")}); });                             // 15
    Do("Quitar componente", {Three}, [&] { Three->FindComponentByName("Luz")->DestroyComponent(); });  // 16
    Do("Eliminar varios", {One, Three, F.Get("Prueba")}, [&] {                                         // 17
        World.DestroyActors({One, Three, F.Get("Prueba")});
    });
    Do("Crear", {}, [&] { World.SpawnMeshActor({-3.3f, 0.0f, 0.0f}); });                               // 18: reutiliza Faro_1
    Do("Agrupar", {}, [&] { World.GroupActors({F.Get("Faro_1"), F.Get("Faro_4"), F.Get("Faro_6")}); }); // 19
    Do("Mover", {F.Get("Faro_1"), F.Get("Faro_6")}, [&] {                                              // 20
        F.Get("Faro_1")->SetActorLocation({1.0f / 3.0f, 0.0f, 0.0f});
        Spin(F.Get("Faro_6"), 0.7f, {0.1f, 0.2f, 0.3f});
    });
    FARO_EXPECT(History.Num() == 20 && History.GetPosition() == 20);

    // La selección de cada foto es la de JUSTO DESPUÉS de su cambio; al deshacer se repone la de
    // JUSTO ANTES del cambio deshecho, que aquí es la misma.
    for (int32 Round = 0; Round < 2; ++Round)
    {
        for (int32 Step = 19; Step >= 0; --Step)
        {
            FARO_EXPECT(History.Undo());
            FARO_EXPECT(F.Photo() == Photos[static_cast<size_t>(Step)]);
        }
        FARO_EXPECT(!History.CanUndo() && !History.Undo());
        for (int32 Step = 1; Step <= 20; ++Step)
        {
            FARO_EXPECT(History.Redo());
            FARO_EXPECT(F.Photo() == Photos[static_cast<size_t>(Step)]);
        }
        FARO_EXPECT(!History.CanRedo() && !History.Redo());
    }
    // Saltos largos, como al elegir un punto en el panel Historial.
    for (const int32 Step : {3, 17, 8, 0, 20, 11})
    {
        FARO_EXPECT(History.GoTo(Step) && History.GetPosition() == Step);
        FARO_EXPECT(F.Photo() == Photos[static_cast<size_t>(Step)]);
    }
}

FARO_TEST(Transaction, SinCambiosNoDejaRastro)
{
    FFixture F;
    FARO_EXPECT(!F.Move("Faro_1", {0, 0, 0}));
    F.History.Begin("Seleccionar", {});
    F.World.GetSelection().Set({F.Get("Faro_2")}); // seleccionar no es un cambio del nivel
    FARO_EXPECT(!F.History.End());
    FARO_EXPECT(F.History.Num() == 0 && !F.History.CanUndo());
}

FARO_TEST(Transaction, UnCambioNuevoDescartaLoDeshecho)
{
    FFixture F;
    F.Move("Faro_1", {1, 0, 0});
    F.Move("Faro_1", {2, 0, 0});
    FARO_EXPECT(F.History.Undo());
    // Un intento que no cambia nada conserva lo que se podía rehacer.
    FARO_EXPECT(!F.Move("Faro_2", {0, 0, 0}) && F.History.CanRedo());
    FARO_EXPECT(F.Move("Faro_2", {0, 0, 5}));
    FARO_EXPECT(!F.History.CanRedo() && F.History.Num() == 2);
}

FARO_TEST(Transaction, TeclaMantenidaEsUnSoloPaso)
{
    FFixture F;
    const FLevelPhoto Start = F.Photo();
    F.Move("Faro_1", {1, 0, 0}, "X", false);
    F.Move("Faro_1", {1, 0, 0}, "X", true);
    F.Move("Faro_1", {1, 0, 0}, "X", true);
    FARO_EXPECT(F.History.Num() == 1);
    const FLevelPhoto Held = F.Photo();
    F.Move("Faro_1", {1, 0, 0}, "X", false); // otra pulsación: otro paso
    F.Move("Faro_1", {0, 1, 0}, "Y", true);  // otra orden: nunca se mezcla
    FARO_EXPECT(F.History.Num() == 3);
    FARO_EXPECT(F.History.GoTo(1) && F.Photo() == Held);
    FARO_EXPECT(F.History.Undo() && F.Photo() == Start);
    FARO_EXPECT(F.History.Redo() && F.Photo() == Held);

    // Tras deshacer no se amplía lo anterior, aunque la tecla siga pulsada: es un paso nuevo.
    F.Move("Faro_1", {1, 0, 0}, "X", true);
    FARO_EXPECT(F.History.Num() == 2);
}

FARO_TEST(Transaction, CancelarDejaTodoComoEstaba)
{
    FFixture F;
    AActor* One = F.Get("Faro_1");
    One->SetActorRotation({12.3f, 45.6f, 78.9f});
    const FLevelPhoto Start = F.Photo();
    F.History.Begin("Arrastrar", {One});
    for (int32 Step = 0; Step < 50; ++Step)
    {
        FTransform Transform = One->GetActorTransform();
        Transform.Rotation = FRotator(0.0f, 1.1f, 0.0f).Quaternion() * Transform.Rotation;
        One->SetActorTransform(Transform);
    }
    FARO_EXPECT(F.History.IsOpen() && !F.History.CanUndo());
    F.History.Cancel();
    FARO_EXPECT(F.Photo() == Start && F.Get("Faro_1") == One);
    FARO_EXPECT(!F.History.IsOpen() && F.History.Num() == 0);
}

FARO_TEST(Transaction, AnidadaEsUnSoloPaso)
{
    FFixture F;
    const FLevelPhoto Start = F.Photo();
    {
        const FScopedTransaction Outer(&F.History, "Todo", {F.Get("Faro_1")});
        F.Get("Faro_1")->SetActorLocation({9, 9, 9});
        F.Move("Faro_2", {1, 1, 1});
    }
    FARO_EXPECT(F.History.Num() == 1 && F.History.GetLabel(0) == FString("Todo"));
    FARO_EXPECT(F.History.Undo() && F.Photo() == Start);
}

FARO_TEST(Transaction, LimiteOlvidaLoMasAntiguo)
{
    FFixture F;
    for (size_t Index = 0; Index < FTransactionHistory::MaxTransactions + 5; ++Index)
    {
        F.Move("Faro_1", {1, 0, 0});
    }
    FARO_EXPECT(F.History.Num() == static_cast<int32>(FTransactionHistory::MaxTransactions) && F.History.IsTruncated());
    FARO_EXPECT(F.History.GoTo(0));
    FARO_EXPECT_NEAR(F.Get("Faro_1")->GetActorLocation().X, 5.0f, 0.001f);
    F.History.Clear();
    FARO_EXPECT(F.History.Num() == 0 && !F.History.IsTruncated());
}

FARO_TEST(Transaction, NombresDeLosCambios)
{
    FTextLocalization::SetCurrentCulture("es");
    FFixture F;
    const FText Pattern = FARO_TEXT("Editor", "HistMover", "Mover {}");
    FARO_EXPECT(MakeChangeLabel(Pattern, {F.Get("Faro_3")}) == FString("Mover Faro_3"));
    FARO_EXPECT(MakeChangeLabel(Pattern, {F.Get("Faro_3"), F.Get("Faro_1")}) == FString("Mover 2 actores"));
    F.History.Begin(MakeChangeLabel(Pattern, {F.Get("Faro_3")}), {F.Get("Faro_3")});
    F.Get("Faro_3")->SetActorLocation({1, 2, 3});
    F.History.End();
    FARO_EXPECT(F.History.GetUndoLabel() == FString("Mover Faro_3") && F.History.GetRedoLabel().IsEmpty());
    F.History.Undo();
    FARO_EXPECT(F.History.GetRedoLabel() == FString("Mover Faro_3") && F.History.GetUndoLabel().IsEmpty());
}
