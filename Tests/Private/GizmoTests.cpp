// GizmoTests.cpp — etapa 06A: conversiones mundo ↔ pantalla del viewport, detección de asas,
// arrastre de los gizmos con y sin ajuste a rejilla, selección del editor y, con WARP, el búfer
// de identificadores (clic, recuadro y oclusión) y la superposición.
#include <algorithm>
#include <cmath>

#include "GameFramework/Actor.h"
#include "GameFramework/World.h"
#include "MeshScene.h"
#include "Object/GarbageCollector.h"
#include "OverlayRenderer.h"
#include "Paths.h"
#include "PickingPass.h"
#include "RenderDevice.h"
#include "ShaderLibrary.h"
#include "TestFramework.h"
#include "Viewport/EditorWorld.h"
#include "Viewport/Gizmo.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    // Cámara a 10 m por detrás del origen mirando hacia +X: Y queda a la derecha en pantalla y Z arriba.
    FViewportView MakeTestView(Renderer::ECameraProjection Projection = Renderer::ECameraProjection::Perspective)
    {
        FViewportView View;
        View.Camera.Position = {-1000.0f, 0.0f, 0.0f};
        View.Camera.Projection = Projection;
        View.Camera.OrthoHeight = 800.0f;
        View.Width = 800.0f;
        View.Height = 600.0f;
        return View;
    }

    FVector2 ProjectOrZero(const FViewportView& View, const FVector3& Point)
    {
        FVector2 Pixel;
        return View.Project(Point, Pixel) ? Pixel : FVector2{};
    }

    float GizmoLength(const FGizmoSettings& Settings, const FViewportView& View)
    {
        return Settings.SizePixels * View.WorldPerPixel(FVector3::Zero);
    }

    bool InitWarp(Renderer::FRenderDevice& Device)
    {
        Renderer::FRenderDeviceDesc Desc;
        Desc.bUseWarp = true;
        Desc.bDebugLayer = true;
        return Device.Initialize(Desc);
    }
}

FARO_TEST(Gizmo, ProyectarYRayoSonInversos)
{
    for (const auto Projection : {Renderer::ECameraProjection::Perspective, Renderer::ECameraProjection::Orthographic})
    {
        const FViewportView View = MakeTestView(Projection);
        FVector2 Center;
        FARO_EXPECT(View.Project(FVector3::Zero, Center));
        FARO_EXPECT_NEAR(Center.X, 400.0f, 0.01f);
        FARO_EXPECT_NEAR(Center.Y, 300.0f, 0.01f);
        // +Y a la derecha, +Z arriba (la Y de pantalla crece hacia abajo).
        FARO_EXPECT(ProjectOrZero(View, {0, 100, 0}).X > 400.0f);
        FARO_EXPECT(ProjectOrZero(View, {0, 0, 100}).Y < 300.0f);
        // El rayo de un píxel pasa por el punto que se proyecta en él.
        const FVector2 Pixel{123.0f, 456.0f};
        FVector3 Origin;
        FVector3 Direction;
        View.ScreenRay(Pixel, Origin, Direction);
        const FVector2 Back = ProjectOrZero(View, Origin + Direction * 700.0f);
        FARO_EXPECT_NEAR(Back.X, Pixel.X, 0.05f);
        FARO_EXPECT_NEAR(Back.Y, Pixel.Y, 0.05f);
    }
    // Detrás de la cámara no hay píxel.
    FVector2 Ignored;
    FARO_EXPECT(!MakeTestView().Project({-2000, 0, 0}, Ignored));
}

FARO_TEST(Gizmo, AjusteARejilla)
{
    FARO_EXPECT_NEAR(SnapValue(14.0f, 10.0f), 10.0f);
    FARO_EXPECT_NEAR(SnapValue(15.5f, 10.0f), 20.0f);
    FARO_EXPECT_NEAR(SnapValue(-7.0f, 15.0f), -0.0f);
    FARO_EXPECT_NEAR(SnapValue(1.13f, 0.25f), 1.25f);
    FARO_EXPECT_NEAR(SnapValue(3.3f, 0.0f), 3.3f); // paso 0: sin ajuste
}

FARO_TEST(Gizmo, DeteccionDeAsas)
{
    const FViewportView View = MakeTestView();
    FGizmoSettings Settings;
    const float Length = GizmoLength(Settings, View);
    const FTransform Pivot;
    FARO_EXPECT(HitTestGizmo(Settings, View, Pivot, ProjectOrZero(View, {0, Length * 0.6f, 0})) == EGizmoAxis::Y);
    FARO_EXPECT(HitTestGizmo(Settings, View, Pivot, ProjectOrZero(View, {0, 0, Length * 0.95f})) == EGizmoAxis::Z);
    FARO_EXPECT(HitTestGizmo(Settings, View, Pivot, {400.0f, 300.0f}) == EGizmoAxis::Center);
    FARO_EXPECT(HitTestGizmo(Settings, View, Pivot, {20.0f, 20.0f}) == EGizmoAxis::None);
    // A unos píxeles de la flecha (dentro de la tolerancia) todavía se agarra.
    FVector2 NearY = ProjectOrZero(View, {0, Length * 0.6f, 0});
    NearY.Y += Settings.HitPixels - 1.0f;
    FARO_EXPECT(HitTestGizmo(Settings, View, Pivot, NearY) == EGizmoAxis::Y);

    // Rotar: el anillo del eje X (que mira a la cámara) es un círculo alrededor del centro.
    Settings.Mode = EGizmoMode::Rotate;
    FARO_EXPECT(HitTestGizmo(Settings, View, Pivot, ProjectOrZero(View, {0, Length * 0.9f * 0.7071f, Length * 0.9f * 0.7071f})) ==
                EGizmoAxis::X);
    // Sin asa central al rotar. (Justo en el centro no se prueba: los anillos Y y Z se ven de
    // canto y pasan por él como dos líneas; en diagonal, dentro del anillo X, no hay nada.)
    FARO_EXPECT(HitTestGizmo(Settings, View, Pivot, {440.0f, 260.0f}) == EGizmoAxis::None);

    // Ejes locales: un actor girado 90 grados tiene su X donde el mundo tiene la Y.
    Settings.Space = EGizmoSpace::Local;
    FVector3 Axes[3];
    GetGizmoAxes(Settings, FRotator(0.0f, 90.0f, 0.0f).Quaternion(), Axes);
    FARO_EXPECT((Axes[0] - FVector3::Right).IsNearlyZero(1.e-3f));
    Settings.Space = EGizmoSpace::World;
    GetGizmoAxes(Settings, FRotator(0.0f, 90.0f, 0.0f).Quaternion(), Axes);
    FARO_EXPECT((Axes[0] - FVector3::Forward).IsNearlyZero(1.e-3f));
    Settings.Mode = EGizmoMode::Scale; // escalar usa siempre los del actor
    GetGizmoAxes(Settings, FRotator(0.0f, 90.0f, 0.0f).Quaternion(), Axes);
    FARO_EXPECT((Axes[0] - FVector3::Right).IsNearlyZero(1.e-3f));
}

FARO_TEST(Gizmo, MoverPorUnEjeConYSinRejilla)
{
    const FViewportView View = MakeTestView();
    FGizmoSettings Settings;
    const float Length = GizmoLength(Settings, View);
    const FTransform Pivot(FQuat::Identity, {0.0f, 3.0f, 0.0f});
    const FVector3 Grab = Pivot.Translation + FVector3(0, Length * 0.5f, 0);

    Settings.bSnap = false;
    FGizmoDrag Drag;
    FARO_EXPECT(Drag.Begin(Settings, View, EGizmoAxis::Y, Pivot, ProjectOrZero(View, Grab)));
    FGizmoDelta Delta = Drag.Update(View, ProjectOrZero(View, Grab + FVector3(0, 37.0f, 0)));
    FARO_EXPECT_NEAR(Delta.Translation.Y, 37.0f, 0.05f);
    FARO_EXPECT_NEAR(Delta.Translation.X, 0.0f, 0.001f);
    FARO_EXPECT_NEAR(Delta.Translation.Z, 0.0f, 0.001f);
    // Volver al punto de partida deja el cambio a cero (se calcula desde el inicio).
    Delta = Drag.Update(View, ProjectOrZero(View, Grab));
    FARO_EXPECT(Delta.Translation.IsNearlyZero(0.01f));

    // Con rejilla y ejes del mundo, la coordenada final cae en múltiplos de 10: 3 + 37 → 40.
    Settings.bSnap = true;
    FARO_EXPECT(Drag.Begin(Settings, View, EGizmoAxis::Y, Pivot, ProjectOrZero(View, Grab)));
    Delta = Drag.Update(View, ProjectOrZero(View, Grab + FVector3(0, 37.0f, 0)));
    FARO_EXPECT_NEAR(Pivot.Translation.Y + Delta.Translation.Y, 40.0f, 0.01f);
    // Con ejes del actor se ajusta el recorrido: 37 → 40, así que 3 + 40 = 43.
    Settings.Space = EGizmoSpace::Local;
    FARO_EXPECT(Drag.Begin(Settings, View, EGizmoAxis::Y, Pivot, ProjectOrZero(View, Grab)));
    Delta = Drag.Update(View, ProjectOrZero(View, Grab + FVector3(0, 37.0f, 0)));
    FARO_EXPECT_NEAR(Delta.Translation.Y, 40.0f, 0.01f);

    // Asa central: en el plano de la pantalla (Y y Z aquí), con rejilla en cada coordenada.
    Settings.Space = EGizmoSpace::World;
    FARO_EXPECT(Drag.Begin(Settings, View, EGizmoAxis::Center, Pivot, ProjectOrZero(View, Pivot.Translation)));
    Delta = Drag.Update(View, ProjectOrZero(View, Pivot.Translation + FVector3(0, 45.0f, -18.0f))); // 3 + 45 = 48 → 50
    const FVector3 Final = Pivot.Translation + Delta.Translation;
    FARO_EXPECT_NEAR(Final.Y, 50.0f, 0.01f);
    FARO_EXPECT_NEAR(Final.Z, -20.0f, 0.01f);
    FARO_EXPECT_NEAR(Final.X, 0.0f, 0.01f);
}

FARO_TEST(Gizmo, RotarYEscalar)
{
    const FViewportView View = MakeTestView();
    FGizmoSettings Settings;
    const float Length = GizmoLength(Settings, View);
    const float Radius = Length * 0.9f;
    const FTransform Pivot;

    // Del extremo +Y del anillo X al extremo +Z: un cuarto de vuelta positivo (Y gira hacia Z).
    Settings.Mode = EGizmoMode::Rotate;
    FGizmoDrag Drag;
    FARO_EXPECT(Drag.Begin(Settings, View, EGizmoAxis::X, Pivot, ProjectOrZero(View, {0, Radius, 0})));
    FGizmoDelta Delta = Drag.Update(View, ProjectOrZero(View, {0, Radius * 0.7071f, Radius * 0.7071f}));
    Delta = Drag.Update(View, ProjectOrZero(View, {0, 0, Radius}));
    FARO_EXPECT_NEAR(Delta.AngleDegrees, 90.0f, 0.01f);
    FARO_EXPECT((Delta.Rotation.RotateVector(FVector3::Right) - FVector3::Up).IsNearlyZero(1.e-3f));
    // Seguir hasta pasar de media vuelta no salta a negativo: el ángulo se acumula.
    Delta = Drag.Update(View, ProjectOrZero(View, {0, -Radius, 0}));
    Delta = Drag.Update(View, ProjectOrZero(View, {0, -Radius * 0.7071f, -Radius * 0.7071f}));
    FARO_EXPECT_NEAR(Delta.AngleDegrees, 225.0f, 0.01f);
    FARO_EXPECT(!Drag.Begin(Settings, View, EGizmoAxis::Center, Pivot, {400.0f, 300.0f})); // sin asa central

    // Varios actores giran alrededor del pivote como un bloque.
    const FGizmoDelta QuarterZ{.Rotation = FQuat(FVector3::Up, FMath::HalfPi), .AngleDegrees = 90.0f};
    const FTransform Moved = ApplyGizmoDelta(FTransform(FQuat::Identity, {100.0f, 0.0f, 0.0f}), FVector3::Zero, QuarterZ, EGizmoMode::Rotate);
    FARO_EXPECT((Moved.Translation - FVector3(0.0f, 100.0f, 0.0f)).IsNearlyZero(1.e-2f));
    FARO_EXPECT_NEAR(Moved.Rotation.Rotator().Yaw, 90.0f, 0.01f);

    // Escalar en Z: alargar el arrastre un gizmo entero dobla la escala (ajustada a 0,25).
    Settings.Mode = EGizmoMode::Scale;
    const FTransform Scaled(FQuat::Identity, FVector3::Zero, {1.0f, 1.0f, 1.0f});
    const FVector3 Grab{0, 0, Length * 0.92f};
    FARO_EXPECT(Drag.Begin(Settings, View, EGizmoAxis::Z, Scaled, ProjectOrZero(View, Grab)));
    Delta = Drag.Update(View, ProjectOrZero(View, Grab + FVector3(0, 0, Length * 0.97f)));
    FARO_EXPECT_NEAR(Delta.ScaleFactor.Z, 2.0f, 0.001f); // 1,97 → 2
    FARO_EXPECT_NEAR(Delta.ScaleFactor.X, 1.0f, 0.001f);
    // Hacia el centro y más allá no llega a cero ni a negativo: el mínimo es un paso de rejilla.
    Delta = Drag.Update(View, ProjectOrZero(View, {0, 0, -Length}));
    FARO_EXPECT_NEAR(Delta.ScaleFactor.Z, 0.25f, 0.001f);
    // Asa central: un tamaño de gizmo a la derecha dobla los tres ejes.
    FARO_EXPECT(Drag.Begin(Settings, View, EGizmoAxis::Center, Scaled, {400.0f, 300.0f}));
    Delta = Drag.Update(View, {400.0f + Settings.SizePixels, 300.0f});
    FARO_EXPECT((Delta.ScaleFactor - FVector3(2.0f)).IsNearlyZero(1.e-3f));
    const FTransform Applied = ApplyGizmoDelta(FTransform(FQuat::Identity, FVector3::Zero, {1.0f, 2.0f, 0.5f}), FVector3::Zero, Delta,
                                               EGizmoMode::Scale);
    FARO_EXPECT((Applied.Scale3D - FVector3(2.0f, 4.0f, 1.0f)).IsNearlyZero(1.e-3f));
}

FARO_TEST(Gizmo, GeometriaConFormaYResaltado)
{
    const FViewportView View = MakeTestView();
    FGizmoSettings Settings;
    const FGizmoColors Colors;
    for (const EGizmoMode Mode : {EGizmoMode::Translate, EGizmoMode::Rotate, EGizmoMode::Scale})
    {
        Settings.Mode = Mode;
        TArray<Renderer::FOverlayVertex> Plain;
        TArray<Renderer::FOverlayVertex> Highlighted;
        BuildGizmoGeometry(Settings, View, FTransform(), EGizmoAxis::None, Colors, Plain);
        BuildGizmoGeometry(Settings, View, FTransform(), EGizmoAxis::Y, Colors, Highlighted);
        FARO_EXPECT(!Plain.empty() && Plain.size() % 3 == 0);
        FARO_EXPECT(Plain.size() == Highlighted.size()); // misma forma, otro grosor y color
        // El asa resaltada usa el color de resalte (y no solo: es más gruesa).
        const bool bHasHighlight = std::any_of(Highlighted.begin(), Highlighted.end(), [&](const Renderer::FOverlayVertex& V) {
            return V.Color[0] == Colors.Highlight.R && V.Color[1] == Colors.Highlight.G && V.Color[2] == Colors.Highlight.B;
        });
        FARO_EXPECT(bHasHighlight);
    }
    TArray<Renderer::FOverlayVertex> Box;
    FVector3 Corners[8];
    for (int Index = 0; Index < 8; ++Index)
    {
        Corners[Index] = {(Index & 1) ? 50.0f : -50.0f, (Index & 2) ? 50.0f : -50.0f, (Index & 4) ? 50.0f : -50.0f};
    }
    AddBoxOutline(View, Corners, 3.0f, 1.0f, {1, 1, 0}, {0, 0, 0}, Box);
    FARO_EXPECT(Box.size() == 12 * 2 * 6); // 12 aristas, contorno y color, dos triángulos cada una
}

FARO_TEST(Gizmo, SeleccionDelEditor)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    {
        FEditorWorld World;
        FARO_EXPECT(World.Initialize(300.0f, 3));
        TArray<AActor*> Actors;
        TArray<FMatrix44> Worlds;
        World.GatherMeshes(Actors, Worlds);
        FARO_EXPECT(Actors.size() == 3 && Worlds.size() == 3);
        FARO_EXPECT_NEAR(Worlds[0].GetOrigin().Y, -300.0f, 0.01f); // en fila, centrados en el origen
        FARO_EXPECT(Actors[1]->GetName() == FName("Faro_2"));

        FEditorSelection& Selection = World.GetSelection();
        Selection.ApplyClick(Actors[0], false);
        FARO_EXPECT(Selection.Num() == 1 && Selection.GetPrimary() == Actors[0]);
        Selection.ApplyClick(Actors[2], true); // Ctrl+clic añade y pasa a ser el principal
        FARO_EXPECT(Selection.Num() == 2 && Selection.GetPrimary() == Actors[2]);
        Selection.ApplyClick(nullptr, true); // Ctrl+clic en el vacío no pierde nada
        FARO_EXPECT(Selection.Num() == 2);
        Selection.ApplyClick(Actors[0], true); // Ctrl+clic sobre uno seleccionado lo quita
        FARO_EXPECT(Selection.Num() == 1 && !Selection.Contains(Actors[0]));
        Selection.ApplyBox({Actors[0], Actors[1]}, true);
        FARO_EXPECT(Selection.Num() == 3 && Selection.GetPrimary() == Actors[1]);
        Selection.ApplyBox({Actors[1]}, false);
        FARO_EXPECT(Selection.Num() == 1);
        Selection.ApplyClick(nullptr, false); // clic en el vacío deselecciona
        FARO_EXPECT(Selection.IsEmpty());

        // Eliminar saca de la selección; el nombre libre se reutiliza al crear.
        Selection.Set({Actors[1]});
        FARO_EXPECT(World.DestroyActors({Actors[1]}) == 1);
        FARO_EXPECT(Selection.IsEmpty() && World.GetActorCount() == 2);
        AActor* Created = World.SpawnMeshActor({10.0f, 20.0f, 0.0f});
        FARO_EXPECT(Created != nullptr && Created->GetName() == FName("Faro_2"));
        FARO_EXPECT((Created->GetActorLocation() - FVector3(10.0f, 20.0f, 0.0f)).IsNearlyZero());
    }
    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
}

FARO_TEST(Gizmo, BufferDeIdentificadoresConWarp)
{
    Renderer::FRenderDevice Device;
    Renderer::FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    {
        Renderer::FMeshScene Scene;
        FString Error;
        FARO_EXPECT(Scene.LoadMesh(FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf", Error));
        FARO_EXPECT(Scene.Initialize(Device, Shaders));
        Renderer::FPickingPass Picking;
        FARO_EXPECT(Picking.Initialize(Device, Shaders));

        // Tres faros: dos a los lados y un tercero justo detrás del primero (tapado por él).
        const Renderer::FMeshData& Data = Scene.GetMesh().GetData();
        const float Radius = Data.GetBoundsRadius();
        const FVector3 Center = Data.GetBoundsCenter();
        const TArray<FMatrix44> Worlds = {FMatrix44::MakeTranslation({0.0f, -Radius * 1.5f, 0.0f}),
                                          FMatrix44::MakeTranslation({0.0f, Radius * 1.5f, 0.0f}),
                                          FMatrix44::MakeTranslation({Radius * 4.0f, -Radius * 1.5f, 0.0f})};
        const TArray<const Renderer::FStaticMesh*> Meshes(Worlds.size(), &Scene.GetMesh());
        FViewportView View;
        View.Width = 160.0f;
        View.Height = 120.0f;
        View.Camera.Position = Center + FVector3(-Radius * 8.0f, 0.0f, 0.0f); // mirando hacia +X
        View.Camera.FarZ = Radius * 40.0f;
        const FMatrix44 ViewProjection = View.GetViewProjection();
        const auto PickAt = [&](const FVector3& Point, TArray<uint32>& Out) {
            FVector2 Pixel;
            FARO_EXPECT(View.Project(Point, Pixel));
            const auto X = static_cast<uint32>(Pixel.X);
            const auto Y = static_cast<uint32>(Pixel.Y);
            return Picking.Pick(Device.GetDevice(), Device.GetContext(), Meshes, Worlds, ViewProjection, 160, 120,
                                {X, Y, X + 1, Y + 1}, Out);
        };
        TArray<uint32> Hits;
        FARO_EXPECT(PickAt(Center + FVector3(0.0f, -Radius * 1.5f, 0.0f), Hits));
        FARO_EXPECT(Hits.size() == 1 && Hits[0] == 0); // el de delante, no el que tapa
        FARO_EXPECT(PickAt(Center + FVector3(0.0f, Radius * 1.5f, 0.0f), Hits));
        FARO_EXPECT(Hits.size() == 1 && Hits[0] == 1);
        // Una esquina: cielo, nada.
        FARO_EXPECT(Picking.Pick(Device.GetDevice(), Device.GetContext(), Meshes, Worlds, ViewProjection, 160, 120, {0, 0, 2, 2}, Hits));
        FARO_EXPECT(Hits.empty());
        // Recuadro de toda la vista: los visibles, sin repetir y en orden. (El de detrás puede asomar
        // por los huecos de la linterna: la selección es exactamente lo que se ve.)
        FARO_EXPECT(Picking.Pick(Device.GetDevice(), Device.GetContext(), Meshes, Worlds, ViewProjection, 160, 120,
                                 {0, 0, 1000, 1000}, Hits));
        FARO_EXPECT(Hits.size() >= 2 && Hits[0] == 0 && Hits[1] == 1 && std::is_sorted(Hits.begin(), Hits.end()));
    }
}

FARO_TEST(Gizmo, SuperposicionConWarp)
{
    Renderer::FRenderDevice Device;
    Renderer::FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    {
        Renderer::FOverlayRenderer Overlay;
        FARO_EXPECT(Overlay.Initialize(Device, Shaders));
        Renderer::FRenderTarget Target;
        FARO_EXPECT(Target.Create(Device.GetDevice(), 32, 32, true));
        ID3D11DeviceContext* Context = Device.GetContext();
        Target.Bind(Context);
        Target.Clear(Context, {0.0f, 0.0f, 0.0f, 1.0f});
        // Recuadro de pantalla en la mitad izquierda: borde blanco de 2 px y relleno rojo opaco.
        FViewportView View;
        View.Width = 32.0f;
        View.Height = 32.0f;
        Renderer::FOverlayBatch Batch;
        Batch.Transform = FMatrix44::Identity;
        AddScreenRectangle(View, {0.0f, 0.0f}, {16.0f, 32.0f}, 2.0f, {1.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, Batch.Triangles);
        Overlay.Render(Device.GetDevice(), Context, Batch);
        TArray<FColor> Pixels;
        FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels));
        const FColor Inside = Pixels[16 * 32 + 8];
        const FColor Edge = Pixels[16 * 32 + 0];
        const FColor Outside = Pixels[16 * 32 + 24];
        FARO_EXPECT(Inside.R == 255 && Inside.G == 0);
        FARO_EXPECT(Edge.R == 255 && Edge.G == 255 && Edge.B == 255);
        FARO_EXPECT(Outside.R == 0 && Outside.G == 0);
    }
}
