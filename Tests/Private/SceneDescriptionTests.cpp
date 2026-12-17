// SceneDescriptionTests.cpp — etapa 06C: la escena contada en voz alta. Direcciones respecto a
// la cámara ("3 metros a la izquierda y 1 por encima"), distancias, solapes, descripción de la
// escena y de la selección, y la señal espacial (paneo, tono y volumen).
#include "TestFramework.h"
#include "Viewport/SceneDescription.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    // Cámara en el origen mirando a +X (derecha = +Y, arriba = +Z), como la vista por defecto.
    FSceneCamera MakeCamera()
    {
        return FSceneCamera{};
    }

    FSceneActorInfo MakeActor(const char* Name, const FVector3& Center, float HalfSize = 50.0f, bool bSelected = false)
    {
        FSceneActorInfo Actor;
        Actor.Name = FString(Name);
        Actor.TypeName = FString("actor");
        Actor.Transform = FTransform(Center);
        Actor.Box = {Center - FVector3(HalfSize, HalfSize, HalfSize), Center + FVector3(HalfSize, HalfSize, HalfSize)};
        Actor.Components = {FString("Malla (malla estática)")};
        Actor.bSelected = bSelected;
        return Actor;
    }
}

FARO_TEST(SceneDescription, DistanciasLegibles)
{
    FARO_EXPECT(DescribeDistance(320.0f) == FString("3,2 metros"));
    FARO_EXPECT(DescribeDistance(100.0f) == FString("1 metro"));
    FARO_EXPECT(DescribeDistance(40.2f) == FString("40 centímetros"));
    FARO_EXPECT(DescribeDistance(1.0f) == FString("1 centímetro"));
}

FARO_TEST(SceneDescription, DireccionRespectoALaCamara)
{
    const FSceneCamera Camera = MakeCamera();
    // El ejemplo de la etapa: 3 m a la izquierda (-Y) y 1 por encima (+Z).
    FARO_EXPECT(DescribeOffset({0.0f, -300.0f, 100.0f}, Camera) == FString("3 metros a la izquierda y 1 por encima"));
    // Los tres ejes, en orden fijo: delante/detrás, derecha/izquierda, encima/debajo.
    FARO_EXPECT(DescribeOffset({-400.0f, 250.0f, -100.0f}, Camera) == FString("4 metros detrás, 2,5 a la derecha y 1 por debajo"));
    // Lo que se redondea a cero no se dice; cerca, en centímetros.
    FARO_EXPECT(DescribeOffset({60.0f, 0.2f, 0.0f}, Camera) == FString("60 centímetros delante"));
    FARO_EXPECT(DescribeOffset(FVector3::Zero, Camera) == FString("en la posición de la cámara"));
    // Otra cámara: mirando a +Y, la derecha es -X.
    FSceneCamera Turned;
    Turned.Forward = {0.0f, 1.0f, 0.0f};
    Turned.Right = {-1.0f, 0.0f, 0.0f};
    FARO_EXPECT(DescribeOffset({-200.0f, 0.0f, 0.0f}, Turned) == FString("2 metros a la derecha"));
}

FARO_TEST(SceneDescription, SolapesYContacto)
{
    const FWorldBox A{{0.0f, 0.0f, 0.0f}, {100.0f, 100.0f, 100.0f}};
    const FWorldBox Inside{{50.0f, 50.0f, 50.0f}, {150.0f, 150.0f, 150.0f}};
    const FWorldBox OnTop{{0.0f, 0.0f, 100.0f}, {100.0f, 100.0f, 200.0f}}; // apoyado encima: se toca
    const FWorldBox Far{{500.0f, 0.0f, 0.0f}, {600.0f, 100.0f, 100.0f}};
    FARO_EXPECT(BoxesOverlap(A, Inside));
    FARO_EXPECT(!BoxesOverlap(A, OnTop));
    FARO_EXPECT(!BoxesOverlap(A, Far));

    const TArray<FSceneActorInfo> All = {MakeActor("Faro_1", {0.0f, 0.0f, 0.0f}), MakeActor("Faro_2", {60.0f, 0.0f, 0.0f}),
                                         MakeActor("Faro_3", {0.0f, 1000.0f, 0.0f}), MakeActor("Faro_4", {-60.0f, 0.0f, 0.0f})};
    const TArray<FString> Names = FindOverlappingNames(All, 0);
    FARO_EXPECT(Names.size() == 2u && Names[0] == FString("Faro_2") && Names[1] == FString("Faro_4"));
    FARO_EXPECT(JoinWithAnd({FString("A"), FString("B"), FString("C")}) == FString("A, B y C"));

    FARO_EXPECT(DescribeOverlapChange({}, {FString("Faro_2")}) == FString("Se solapa con Faro_2."));
    FARO_EXPECT(DescribeOverlapChange({FString("Faro_2")}, {FString("Faro_2")}).IsEmpty()); // sin cambios, silencio
    FARO_EXPECT(DescribeOverlapChange({FString("Faro_2")}, {}) == FString("Ya no se solapa con ningún actor."));
    FARO_EXPECT(DescribeOverlapChange({}, {}).IsEmpty());
}

FARO_TEST(SceneDescription, DescribirEscena)
{
    const FSceneCamera Camera = MakeCamera();
    FARO_EXPECT(DescribeScene({}, Camera).Contains("vacío"));
    const TArray<FSceneActorInfo> All = {MakeActor("Faro_1", {800.0f, 0.0f, 0.0f}), MakeActor("Faro_2", {300.0f, -300.0f, 100.0f}, 50.0f, true),
                                         MakeActor("Faro_3", {1500.0f, 0.0f, 0.0f})};
    const FString Text = DescribeScene(All, Camera);
    FARO_EXPECT(Text.Contains("Nivel con 3 actores, 1 seleccionados."));
    // El más cercano primero, con su dirección; luego los demás por distancia.
    FARO_EXPECT(Text.Contains("El más cercano: Faro_2 (seleccionado), a 4,4 metros: 3 metros delante, 3 a la izquierda y 1 por encima."));
    FARO_EXPECT(Text.Contains("Después: Faro_1, a 8 metros: 8 metros delante; Faro_3, a 15 metros: 15 metros delante."));
    // Con un tope, el resto se cuenta.
    FARO_EXPECT(DescribeScene(All, Camera, 2).Contains("Y 1 más"));
}

FARO_TEST(SceneDescription, DescribirSeleccion)
{
    const FSceneCamera Camera = MakeCamera();
    TArray<FSceneActorInfo> All = {MakeActor("Faro_1", {300.0f, 0.0f, 0.0f}), MakeActor("Faro_2", {340.0f, 0.0f, 0.0f}),
                                   MakeActor("Faro_3", {300.0f, 500.0f, 0.0f})};
    FARO_EXPECT(DescribeSelectionDetails(All, {}, Camera).Contains("Nada seleccionado"));
    const FString One = DescribeSelectionDetails(All, {0}, Camera);
    FARO_EXPECT(One.Contains("Faro_1, actor, a 3 metros: 3 metros delante."));
    FARO_EXPECT(One.Contains("Posición X 300, Y 0, Z 0 centímetros."));
    FARO_EXPECT(One.Contains("Escala X 1, Y 1, Z 1."));
    FARO_EXPECT(One.Contains("Mide 1 metro de fondo, 1 metro de ancho y 1 metro de alto."));
    FARO_EXPECT(One.Contains("Componentes: Malla (malla estática)."));
    FARO_EXPECT(One.Contains("Se solapa con Faro_2."));
    const FString Clear = DescribeSelectionDetails(All, {2}, Camera);
    FARO_EXPECT(Clear.Contains("No se solapa con ningún actor."));
    // Varios: el último es el principal y se nombran los demás.
    const FString Many = DescribeSelectionDetails(All, {2, 0}, Camera);
    FARO_EXPECT(Many.Contains("2 actores seleccionados; el principal es Faro_1."));
    FARO_EXPECT(Many.Contains("También seleccionados: Faro_3."));
}

FARO_TEST(SceneDescription, SenalEspacial)
{
    const FSceneCamera Camera = MakeCamera();
    const FSpatialCue Left = ComputeSpatialCue({100.0f, -1000.0f, 0.0f}, Camera);
    const FSpatialCue Right = ComputeSpatialCue({100.0f, 1000.0f, 0.0f}, Camera);
    const FSpatialCue Ahead = ComputeSpatialCue({500.0f, 0.0f, 0.0f}, Camera);
    const FSpatialCue Above = ComputeSpatialCue({100.0f, 0.0f, 1000.0f}, Camera);
    const FSpatialCue Behind = ComputeSpatialCue({-500.0f, 0.0f, 0.0f}, Camera);
    const FSpatialCue FarAway = ComputeSpatialCue({8000.0f, 0.0f, 0.0f}, Camera);
    FARO_EXPECT(Left.Pan < -0.9f);
    FARO_EXPECT(Right.Pan > 0.9f);
    FARO_EXPECT_NEAR(Ahead.Pan, 0.0f, 1.e-4f);
    FARO_EXPECT(Above.Pitch > 1.3f);
    FARO_EXPECT(Behind.Gain < Ahead.Gain && Behind.Pitch < 1.0f);
    FARO_EXPECT_NEAR(FarAway.Gain, 0.25f, 1.e-4f);
}
