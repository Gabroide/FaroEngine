// EditorLayoutTests.cpp — modelo de distribución de paneles del editor (etapa 03A).
//
// El modelo es lógica pura (sin ventanas): se prueba el reparto de espacio, los límites, el
// redimensionado por teclado (Alt+Mayús+flechas) y el guardado en JSON.
#include "EditorLayout.h"
#include "Serialization/Serialization.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    const FLayoutRect Client{0, 0, 1600, 900};

    int32 Zone(EDockZone Z) { return static_cast<int32>(Z); }
    int32 Split(ESplitterId S) { return static_cast<int32>(S); }
}

FARO_TEST(EditorLayout, DefaultPlacesEveryPanelOnce)
{
    const FEditorLayout Layout = FEditorLayout::MakeDefault();
    FARO_EXPECT(Layout.Panels.size() == static_cast<size_t>(EditorPanelCount));
    for (int32 Z = 0; Z < DockZoneCount; ++Z)
    {
        FARO_EXPECT(Layout.IsZoneOccupied(static_cast<EDockZone>(Z)));
    }
    EEditorPanelId Selected = EEditorPanelId::Details;
    FARO_EXPECT(Layout.GetSelectedPanel(EDockZone::Center, Selected) && Selected == EEditorPanelId::Viewport);
    // El Historial comparte zona con el Outliner, que es la pestaña activa.
    FARO_EXPECT(Layout.GetSelectedPanel(EDockZone::Left, Selected) && Selected == EEditorPanelId::Outliner);
}

FARO_TEST(EditorLayout, GeometryCoversClientWithoutOverlap)
{
    const FEditorLayout Layout = FEditorLayout::MakeDefault();
    const FLayoutGeometry G = Layout.ComputeGeometry(Client, 1.0f);
    const FLayoutRect& L = G.Zones[Zone(EDockZone::Left)];
    const FLayoutRect& C = G.Zones[Zone(EDockZone::Center)];
    const FLayoutRect& R = G.Zones[Zone(EDockZone::Right)];
    const FSplitterGeometry& S1 = G.Splitters[Split(ESplitterId::LeftCenter)];
    const FSplitterGeometry& S2 = G.Splitters[Split(ESplitterId::CenterRight)];
    FARO_EXPECT(L.Width == 280 && R.Width == 340);
    FARO_EXPECT(S1.bVisible && S1.Rect.X == L.X + L.Width && C.X == S1.Rect.X + S1.Rect.Width);
    FARO_EXPECT(S2.bVisible && S2.Rect.X == C.X + C.Width && R.X + R.Width == Client.Width);
    const FLayoutRect& B = G.Zones[Zone(EDockZone::Bottom)];
    FARO_EXPECT(B.Height == 260 && B.Y + B.Height == Client.Height);
    FARO_EXPECT(G.Splitters[Split(ESplitterId::TopBottom)].bVisible);
    FARO_EXPECT(L.Height + B.Height + G.Splitters[Split(ESplitterId::TopBottom)].Rect.Height == Client.Height);
}

FARO_TEST(EditorLayout, GeometryScalesWithDpi)
{
    const FEditorLayout Layout = FEditorLayout::MakeDefault();
    const FLayoutGeometry G = Layout.ComputeGeometry({0, 0, 3200, 1800}, 2.0f);
    FARO_EXPECT(G.Zones[Zone(EDockZone::Left)].Width == 560);
    FARO_EXPECT(G.Splitters[Split(ESplitterId::LeftCenter)].Rect.Width == 12);
    FARO_EXPECT_NEAR(G.Splitters[Split(ESplitterId::LeftCenter)].Value, 280.0f, 0.01f);
}

FARO_TEST(EditorLayout, EmptyZoneCollapses)
{
    FEditorLayout Layout = FEditorLayout::MakeDefault();
    Layout.SetPanelVisible(EEditorPanelId::Outliner, false);
    Layout.SetPanelVisible(EEditorPanelId::History, false); // comparte zona con el Outliner (07B)
    const FLayoutGeometry G = Layout.ComputeGeometry(Client, 1.0f);
    FARO_EXPECT(!G.bZoneVisible[Zone(EDockZone::Left)]);
    FARO_EXPECT(!G.Splitters[Split(ESplitterId::LeftCenter)].bVisible);
    FARO_EXPECT(G.Zones[Zone(EDockZone::Center)].X == 0);

    // Sin fila inferior, la superior ocupa todo el alto.
    Layout.SetPanelVisible(EEditorPanelId::ContentBrowser, false);
    Layout.SetPanelVisible(EEditorPanelId::Sequencer, false); // comparte zona con el Content Browser (13D)
    Layout.SetPanelVisible(EEditorPanelId::Performance, false); // y el Rendimiento (15A)
    Layout.SetPanelVisible(EEditorPanelId::OutputLog, false);
    const FLayoutGeometry G2 = Layout.ComputeGeometry(Client, 1.0f);
    FARO_EXPECT(!G2.Splitters[Split(ESplitterId::TopBottom)].bVisible);
    FARO_EXPECT(G2.Zones[Zone(EDockZone::Center)].Height == Client.Height);
}

FARO_TEST(EditorLayout, CenterEmptyGivesSpaceToRight)
{
    FEditorLayout Layout = FEditorLayout::MakeDefault();
    Layout.SetPanelVisible(EEditorPanelId::Viewport, false);
    Layout.SetPanelVisible(EEditorPanelId::Graph, false); // comparte zona con el viewport (11C)
    Layout.SetPanelVisible(EEditorPanelId::Widget, false); // y la Interfaz (12C)
    Layout.SetPanelVisible(EEditorPanelId::Animation, false); // y la Animación (13B)
    Layout.SetPanelVisible(EEditorPanelId::Effects, false); // y los Efectos (13C)
    const FLayoutGeometry G = Layout.ComputeGeometry(Client, 1.0f);
    const FLayoutRect& R = G.Zones[Zone(EDockZone::Right)];
    FARO_EXPECT(R.X + R.Width == Client.Width && R.Width > 340);
    const FSplitterGeometry& S = G.Splitters[Split(ESplitterId::LeftCenter)];
    FARO_EXPECT(S.bVisible && S.Before == EDockZone::Left && S.After == EDockZone::Right && !S.bSizesAfter);
}

FARO_TEST(EditorLayout, SizesClampToWindow)
{
    FEditorLayout Layout = FEditorLayout::MakeDefault();
    Layout.LeftWidth = 3000.0f;
    const FLayoutGeometry G = Layout.ComputeGeometry(Client, 1.0f);
    const int32 CenterWidth = G.Zones[Zone(EDockZone::Center)].Width;
    FARO_EXPECT(CenterWidth >= static_cast<int32>(MinFlexZoneDip));
    FARO_EXPECT(G.Splitters[Split(ESplitterId::LeftCenter)].Value <= G.Splitters[Split(ESplitterId::LeftCenter)].MaxValue);

    // Ventana diminuta: nada sale del área de cliente.
    const FLayoutGeometry Tiny = Layout.ComputeGeometry({0, 0, 200, 150}, 1.0f);
    for (int32 Z = 0; Z < DockZoneCount; ++Z)
    {
        const FLayoutRect& Rect = Tiny.Zones[Z];
        FARO_EXPECT(Rect.Width >= 0 && Rect.Height >= 0 && Rect.X + Rect.Width <= 200 && Rect.Y + Rect.Height <= 150);
    }
}

FARO_TEST(EditorLayout, ResizeZoneByKeyboard)
{
    FEditorLayout Layout = FEditorLayout::MakeDefault();
    // Agrandar el panel izquierdo mueve su propio borde.
    FResizeResult Result = Layout.ResizeZone(EDockZone::Left, true, 16.0f, Client, 1.0f);
    FARO_EXPECT(Result.bFound && Result.bChanged && Result.Splitter == ESplitterId::LeftCenter);
    FARO_EXPECT_NEAR(Layout.LeftWidth, 296.0f, 0.01f);

    // Agrandar el centro estrecha a un vecino.
    Result = Layout.ResizeZone(EDockZone::Center, true, 16.0f, Client, 1.0f);
    FARO_EXPECT(Result.bChanged && Result.Splitter == ESplitterId::LeftCenter);
    FARO_EXPECT_NEAR(Layout.LeftWidth, 280.0f, 0.01f);

    // Agrandar en vertical un panel de arriba encoge la fila inferior.
    Result = Layout.ResizeZone(EDockZone::Right, false, 20.0f, Client, 1.0f);
    FARO_EXPECT(Result.bChanged && Result.Splitter == ESplitterId::TopBottom);
    FARO_EXPECT_NEAR(Layout.BottomHeight, 240.0f, 0.01f);

    // En el límite: se encuentra el borde pero no cambia.
    Layout.LeftWidth = MinSideZoneDip;
    Result = Layout.ResizeZone(EDockZone::Left, true, -16.0f, Client, 1.0f);
    FARO_EXPECT(Result.bFound && !Result.bChanged);

    // Un panel solo en su fila no tiene borde horizontal que mover.
    Layout.SetPanelVisible(EEditorPanelId::OutputLog, false);
    Result = Layout.ResizeZone(EDockZone::Bottom, true, 16.0f, Client, 1.0f);
    FARO_EXPECT(!Result.bFound);
}

FARO_TEST(EditorLayout, MovePanelCreatesTabs)
{
    FEditorLayout Layout = FEditorLayout::MakeDefault();
    Layout.MovePanel(EEditorPanelId::Details, EDockZone::Left);
    const TArray<EEditorPanelId> Left = Layout.GetVisiblePanels(EDockZone::Left);
    FARO_EXPECT(Left.size() == 3 && Left[2] == EEditorPanelId::Details);
    EEditorPanelId Selected = EEditorPanelId::Viewport;
    FARO_EXPECT(Layout.GetSelectedPanel(EDockZone::Left, Selected) && Selected == EEditorPanelId::Details);
    FARO_EXPECT(!Layout.IsZoneOccupied(EDockZone::Right));

    // Ocultar la pestaña seleccionada selecciona otra de la zona.
    Layout.SetPanelVisible(EEditorPanelId::Details, false);
    FARO_EXPECT(Layout.GetSelectedPanel(EDockZone::Left, Selected) && Selected == EEditorPanelId::Outliner);
}

FARO_TEST(EditorLayout, SanitizeRepairsBrokenFile)
{
    FEditorLayout Layout;
    FPanelPlacement Duplicate;
    Duplicate.Panel = EEditorPanelId::Outliner;
    Duplicate.Zone = EDockZone::Right;
    Layout.Panels = {Duplicate, Duplicate};
    Layout.LeftWidth = -5.0f;
    Layout.Sanitize();
    FARO_EXPECT(Layout.Panels.size() == static_cast<size_t>(EditorPanelCount));
    FARO_EXPECT(Layout.Find(EEditorPanelId::Outliner)->Zone == EDockZone::Right);
    FARO_EXPECT(Layout.Find(EEditorPanelId::Viewport) != nullptr);
    FARO_EXPECT_NEAR(Layout.LeftWidth, MinSideZoneDip, 0.01f);
    EEditorPanelId Selected = EEditorPanelId::Viewport;
    FARO_EXPECT(Layout.GetSelectedPanel(EDockZone::Right, Selected));
}

FARO_TEST(EditorLayout, SanitizeAddsNewPanelToOldFile)
{
    // Distribución guardada antes de existir el Historial: aparece como pestaña, sin quitar la activa.
    FEditorLayout Layout = FEditorLayout::MakeDefault();
    std::erase_if(Layout.Panels, [](const FPanelPlacement& Placement) { return Placement.Panel == EEditorPanelId::History; });
    Layout.Sanitize();
    EEditorPanelId Selected = EEditorPanelId::Viewport;
    FARO_EXPECT(Layout.GetVisiblePanels(EDockZone::Left).size() == 2);
    FARO_EXPECT(Layout.GetSelectedPanel(EDockZone::Left, Selected) && Selected == EEditorPanelId::Outliner);
}

FARO_TEST(EditorLayout, JsonRoundTrip)
{
    FEditorLayout Layout = FEditorLayout::MakeDefault();
    Layout.MovePanel(EEditorPanelId::OutputLog, EDockZone::Left);
    Layout.RightWidth = 412.0f;
    Layout.bMaximized = false;
    Layout.WindowWidth = 1024;

    const FString Json = FJsonSerializer::ToString(Layout);
    FEditorLayout Loaded;
    FString Error;
    FARO_EXPECT(FJsonSerializer::FromString(Json.View(), Loaded, &Error));
    FARO_EXPECT_NEAR(Loaded.RightWidth, 412.0f, 0.01f);
    FARO_EXPECT(!Loaded.bMaximized && Loaded.WindowWidth == 1024);
    FARO_EXPECT(Loaded.Find(EEditorPanelId::OutputLog)->Zone == EDockZone::Left);
    // Los enumerados se guardan por nombre: el archivo se puede leer y editar a mano.
    FARO_EXPECT(Json.Find("\"BottomRight\"") == INDEX_NONE);
    FARO_EXPECT(Json.Find("\"OutputLog\"") != INDEX_NONE);
}
