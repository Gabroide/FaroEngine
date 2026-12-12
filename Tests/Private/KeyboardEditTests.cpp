// KeyboardEditTests.cpp — etapa 06B: edición del viewport solo con teclado. Orden de recorrido
// (distancia y nombre natural), salida por los extremos (sin trampa de foco), búsqueda por
// nombre, pasos de mover/rotar/escalar, suelo y superficies, números escritos a mano, textos
// anunciados y, con el mundo del editor, grupos y duplicados. Incluye el criterio de
// aceptación: colocar tres actores en posiciones exactas usando solo las órdenes del teclado.
#include <cmath>

#include "GameFramework/Actor.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"
#include "Viewport/EditorWorld.h"
#include "Viewport/KeyboardEdit.h"

using namespace Faro;
using namespace Faro::Editor;

FARO_TEST(KeyboardEdit, OrdenNaturalDeNombres)
{
    FARO_EXPECT(NaturalLess(FString("Faro_2"), FString("Faro_10")));
    FARO_EXPECT(!NaturalLess(FString("Faro_10"), FString("Faro_2")));
    FARO_EXPECT(NaturalLess(FString("arco"), FString("Barco")));     // sin mayúsculas
    FARO_EXPECT(NaturalLess(FString("Faro_02"), FString("Faro_3")));  // ceros a la izquierda
    FARO_EXPECT(NaturalLess(FString("Faro"), FString("Faro_1")));     // prefijo antes
}

FARO_TEST(KeyboardEdit, RecorridoSaleSinTrampa)
{
    FARO_EXPECT(StepTraversal(3, INDEX_NONE, true) == 0);
    FARO_EXPECT(StepTraversal(3, INDEX_NONE, false) == 2);
    FARO_EXPECT(StepTraversal(3, 0, true) == 1);
    FARO_EXPECT(StepTraversal(3, 2, true) == INDEX_NONE); // tras el último, el foco sale
    FARO_EXPECT(StepTraversal(3, 0, false) == INDEX_NONE);
    FARO_EXPECT(StepTraversal(0, INDEX_NONE, true) == INDEX_NONE);
}

FARO_TEST(KeyboardEdit, PasosDelTeclado)
{
    const FNudgeSteps Steps;
    FARO_EXPECT_NEAR(GetNudgeAmount(Steps, EGizmoMode::Translate, false), 10.0f, 1.e-5f);
    FARO_EXPECT_NEAR(GetNudgeAmount(Steps, EGizmoMode::Translate, true), 1.0f, 1.e-5f);
    FARO_EXPECT_NEAR(GetNudgeAmount(Steps, EGizmoMode::Rotate, false), 15.0f, 1.e-5f);
    FARO_EXPECT_NEAR(GetNudgeAmount(Steps, EGizmoMode::Scale, true), 0.01f, 1.e-6f);

    FGizmoSettings Settings;
    const FTransform Start(FQuat::Identity, {100.0f, 0.0f, 0.0f});
    const FTransform Moved = ApplyNudge(Start, Start.Translation, Start.Rotation, Settings, ENudgeAxis::Z, 25.0f);
    FARO_EXPECT((Moved.Translation - FVector3(100.0f, 0.0f, 25.0f)).IsNearlyZero(1.e-3f));

    // Con ejes del actor girado 90° en Z, "X del actor" es el Y del mundo.
    Settings.Space = EGizmoSpace::Local;
    const FQuat Turned = FQuat::MakeFromRotator({0.0f, 90.0f, 0.0f});
    const FTransform Local = ApplyNudge(FTransform(Turned, FVector3::Zero), FVector3::Zero, Turned, Settings, ENudgeAxis::X, 10.0f);
    FARO_EXPECT((Local.Translation - FVector3(0.0f, 10.0f, 0.0f)).IsNearlyZero(1.e-3f));

    Settings.Space = EGizmoSpace::World;
    Settings.Mode = EGizmoMode::Rotate;
    const FTransform Rotated = ApplyNudge(FTransform::Identity, FVector3::Zero, FQuat::Identity, Settings, ENudgeAxis::Z, 45.0f);
    FARO_EXPECT_NEAR(Rotated.Rotation.Rotator().Yaw, 45.0f, 0.01f);

    Settings.Mode = EGizmoMode::Scale;
    FTransform Scaled = ApplyNudge(FTransform::Identity, FVector3::Zero, FQuat::Identity, Settings, ENudgeAxis::Y, 0.5f);
    FARO_EXPECT_NEAR(Scaled.Scale3D.Y, 1.5f, 1.e-5f);
    Scaled = ApplyNudge(Scaled, FVector3::Zero, FQuat::Identity, Settings, ENudgeAxis::Y, -10.0f);
    FARO_EXPECT_NEAR(Scaled.Scale3D.Y, MinNudgeScale, 1.e-6f); // nunca llega a cero
}

FARO_TEST(KeyboardEdit, SueloYSuperficie)
{
    const FWorldBox Floating{{-50.0f, -50.0f, 120.0f}, {50.0f, 50.0f, 220.0f}};
    FARO_EXPECT_NEAR(ComputeFloorOffset(Floating), -120.0f, 1.e-4f);
    const FWorldBox Sunk{{0.0f, 0.0f, -30.0f}, {10.0f, 10.0f, 10.0f}};
    FARO_EXPECT_NEAR(ComputeFloorOffset(Sunk), 30.0f, 1.e-4f);

    // Una mesa debajo (tapa a 80 cm) y otra caja al lado que no se solapa: cae sobre la mesa.
    const TArray<FWorldBox> Others = {{{-100.0f, -100.0f, 0.0f}, {100.0f, 100.0f, 80.0f}},
                                      {{500.0f, 500.0f, 0.0f}, {600.0f, 600.0f, 300.0f}},
                                      // Por encima de la base: no es "debajo".
                                      {{-10.0f, -10.0f, 300.0f}, {10.0f, 10.0f, 320.0f}}};
    FARO_EXPECT_NEAR(ComputeSurfaceOffset(Floating, Others), 80.0f - 120.0f, 1.e-4f);
    // Sin nada debajo, el suelo.
    FARO_EXPECT_NEAR(ComputeSurfaceOffset(Floating, {}), -120.0f, 1.e-4f);
}

FARO_TEST(KeyboardEdit, NumerosYTextos)
{
    float Value = 0.0f;
    FARO_EXPECT(TryParseEditorNumber(FString(" 150 "), Value) && Value == 150.0f);
    FARO_EXPECT(TryParseEditorNumber(FString("-2,5"), Value) && Value == -2.5f);
    FARO_EXPECT(TryParseEditorNumber(FString("0.25"), Value) && Value == 0.25f);
    FARO_EXPECT(!TryParseEditorNumber(FString(""), Value));
    FARO_EXPECT(!TryParseEditorNumber(FString("12 cm"), Value));
    FARO_EXPECT(!TryParseEditorNumber(FString("abc"), Value));
    FARO_EXPECT(!TryParseEditorNumber(FString("1e40"), Value)); // no cabe en float

    FARO_EXPECT(FormatEditorNumber(150.0f) == FString("150"));
    FARO_EXPECT(FormatEditorNumber(-0.01f) == FString("0"));
    FARO_EXPECT(FormatEditorNumber(1.25f).Contains(","));
    FARO_EXPECT(DescribeMovedTo(FString("Cubo_3"), {150.0f, 0.0f, 50.0f}) == FString("Cubo_3 movido a X 150, Y 0, Z 50 centímetros."));
}

FARO_TEST(KeyboardEdit, GruposDuplicadosYBusqueda)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    {
        FEditorWorld World;
        FARO_EXPECT(World.Initialize(300.0f, 3));
        const TArray<AActor*> Actors = World.GetAllActors();
        FARO_EXPECT(Actors.size() == 3);

        // Orden por distancia desde una cámara a la derecha (+Y): primero el de Y = 300.
        const TArray<AActor*> ByDistance = SortForTraversal(Actors, ETraversalOrder::Distance, {0.0f, 2000.0f, 0.0f});
        FARO_EXPECT(ByDistance.front() == Actors[2] && ByDistance.back() == Actors[0]);
        const TArray<AActor*> ByName = SortForTraversal(Actors, ETraversalOrder::Name, FVector3::Zero);
        FARO_EXPECT(ByName.front()->GetName() == FName("Faro_1"));

        FARO_EXPECT(FilterActorsByName(Actors, FString("faro_2")).size() == 1);
        FARO_EXPECT(FilterActorsByName(Actors, FString("FARO")).size() == 3);
        FARO_EXPECT(FilterActorsByName(Actors, FString("nada")).empty());

        // Grupo de dos: tocar uno selecciona ambos, con el tocado como principal.
        FARO_EXPECT(World.GroupActors({Actors[0], Actors[1]}) == 2);
        FARO_EXPECT(World.GroupActors({Actors[2]}) == 0); // uno solo no agrupa
        World.ApplyClickWithGroups(Actors[1], false);
        FEditorSelection& Selection = World.GetSelection();
        FARO_EXPECT(Selection.Num() == 2 && Selection.GetPrimary() == Actors[1]);
        World.ApplyClickWithGroups(Actors[2], true);
        FARO_EXPECT(Selection.Num() == 3 && Selection.GetPrimary() == Actors[2]);
        World.ApplyClickWithGroups(Actors[0], true); // Ctrl+clic quita el grupo entero
        FARO_EXPECT(Selection.Num() == 1 && Selection.GetPrimary() == Actors[2]);
        World.ApplyBoxWithGroups({Actors[0]}, false);
        FARO_EXPECT(Selection.Num() == 2 && Selection.GetPrimary() == Actors[0]);

        // Duplicar el grupo entero crea otro grupo con las copias, desplazadas.
        const TArray<AActor*> Copies = World.DuplicateActors({Actors[0], Actors[1]}, {0.0f, 0.0f, 100.0f});
        FARO_EXPECT(Copies.size() == 2 && World.GetGroupCount() == 2);
        FARO_EXPECT(Copies[0]->GetName() == FName("Faro_4"));
        FARO_EXPECT(((Copies[0]->GetActorLocation() - Actors[0]->GetActorLocation()) - FVector3(0.0f, 0.0f, 100.0f)).IsNearlyZero(1.e-3f));
        FARO_EXPECT(World.FindGroup(Copies[0]) == World.FindGroup(Copies[1]) && World.FindGroup(Copies[0]) != World.FindGroup(Actors[0]));

        // Desagrupar y eliminar mantienen los grupos coherentes.
        FARO_EXPECT(World.UngroupActors({Actors[0]}) == 1 && World.GetGroupCount() == 1);
        FARO_EXPECT(World.DestroyActors({Copies[0]}) == 1);
        FARO_EXPECT(World.GetGroupCount() == 0); // un grupo de uno ya no agrupa
    }
    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
}

// Criterio de aceptación de 06B: tres actores en posiciones exactas solo con teclado. Se
// simula la secuencia de órdenes que haría el panel: Tab elige, las flechas mueven a pasos
// (normal y fino) y Fin alinea con el suelo.
FARO_TEST(KeyboardEdit, TresActoresEnPosicionesExactas)
{
    FEditorWorld World;
    FARO_EXPECT(World.Initialize(300.0f, 3));
    const TArray<AActor*> Order = SortForTraversal(World.GetAllActors(), ETraversalOrder::Name, FVector3::Zero);
    const FVector3 Targets[3] = {{150.0f, 0.0f, 50.0f}, {-200.0f, 310.0f, 0.0f}, {0.0f, -95.0f, 120.0f}};
    const FNudgeSteps Steps;
    const FGizmoSettings Settings; // mover, ejes del mundo
    int32 Current = INDEX_NONE;
    for (const FVector3& Target : Targets)
    {
        Current = StepTraversal(static_cast<int32>(Order.size()), Current, true); // Tab
        World.SelectWithGroup(Order[static_cast<size_t>(Current)]);
        AActor* Actor = World.GetSelection().GetPrimary();
        FARO_EXPECT(Actor != nullptr);
        const ENudgeAxis Axes[3] = {ENudgeAxis::X, ENudgeAxis::Y, ENudgeAxis::Z};
        for (int AxisIndex = 0; AxisIndex < 3; ++AxisIndex)
        {
            const float* Wanted = &Target.X + AxisIndex;
            // Pasos normales mientras quepan y finos para el resto (como haría una persona).
            for (int Guard = 0; Guard < 1000; ++Guard)
            {
                const FVector3 Location = Actor->GetActorLocation();
                const float Remaining = *Wanted - *(&Location.X + AxisIndex);
                if (FMath::Abs(Remaining) < 0.01f)
                {
                    break;
                }
                const bool bFine = FMath::Abs(Remaining) < GetNudgeAmount(Steps, EGizmoMode::Translate, false) - 0.01f;
                const float Amount = GetNudgeAmount(Steps, EGizmoMode::Translate, bFine) * (Remaining > 0.0f ? 1.0f : -1.0f);
                const FTransform Start = Actor->GetActorTransform();
                Actor->SetActorTransform(ApplyNudge(Start, Start.Translation, Start.Rotation, Settings, Axes[AxisIndex], Amount));
            }
        }
        FARO_EXPECT((Actor->GetActorLocation() - Target).IsNearlyZero(0.05f));
    }
    // Tras el tercero, Tab deja salir el foco de la vista.
    FARO_EXPECT(StepTraversal(static_cast<int32>(Order.size()), Current, true) == INDEX_NONE);
}
