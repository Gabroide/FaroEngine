// EditorLayout.cpp — reparto de espacio y reglas de la distribución (ver EditorLayout.h).
#include "EditorLayout.h"

#include <algorithm>
#include <cmath>

namespace Faro::Editor
{
    namespace
    {
        constexpr int32 ZoneIndex(EDockZone Zone) { return static_cast<int32>(Zone); }
        constexpr int32 SplitterIndex(ESplitterId Id) { return static_cast<int32>(Id); }

        // Distribución inicial, parecida a la de otros editores para que resulte familiar.
        constexpr EDockZone DefaultZones[EditorPanelCount] = {
            EDockZone::Center,      // Viewport
            EDockZone::Left,        // Outliner
            EDockZone::Right,       // Details
            EDockZone::Bottom,      // ContentBrowser
            EDockZone::BottomRight, // OutputLog
            EDockZone::Left,        // History: pestaña junto al Outliner
            EDockZone::Center,      // Graph: pestaña junto al Viewport
            EDockZone::Center,      // Widget: igual
            EDockZone::Center,      // Animation: igual
            EDockZone::Center,      // Effects: igual
            EDockZone::Bottom,      // Sequencer: abajo, para ver a la vez el viewport con su vista previa
            EDockZone::Bottom,      // Performance: abajo, para ver las medidas mientras se juega en el viewport
        };

        float ClampSize(float Value)
        {
            // NaN o valores absurdos de un archivo editado a mano vuelven al mínimo.
            if (!(Value >= MinSideZoneDip))
            {
                return MinSideZoneDip;
            }
            return std::min(Value, MaxZoneDip);
        }

        // Una fila de zonas: algunas de tamaño fijo y una flexible que se queda con el resto.
        struct FRowSlot
        {
            EDockZone Zone;
            bool bFixed;
            float DesiredDip;
        };
    }

    FEditorLayout FEditorLayout::MakeDefault()
    {
        FEditorLayout Layout;
        for (int32 Index = 0; Index < EditorPanelCount; ++Index)
        {
            FPanelPlacement Placement;
            Placement.Panel = static_cast<EEditorPanelId>(Index);
            Placement.Zone = DefaultZones[Index];
            Placement.bVisible = true;
            // Una pestaña activa por zona: el Historial empieza detrás del Outliner, y el Grafo, la Interfaz, la Animación y los Efectos detrás del viewport, y el Secuenciador y el Rendimiento detrás del Content Browser.
            Placement.bSelected = Placement.Panel != EEditorPanelId::History && Placement.Panel != EEditorPanelId::Graph &&
                                  Placement.Panel != EEditorPanelId::Widget && Placement.Panel != EEditorPanelId::Animation && Placement.Panel != EEditorPanelId::Effects &&
                                  Placement.Panel != EEditorPanelId::Sequencer && Placement.Panel != EEditorPanelId::Performance;
            Layout.Panels.push_back(Placement);
        }
        return Layout;
    }

    void FEditorLayout::Sanitize()
    {
        // Cada panel una sola vez y con valores de enumeración válidos (el primero gana).
        TArray<FPanelPlacement> Clean;
        bool bSeen[EditorPanelCount] = {};
        for (const FPanelPlacement& Placement : Panels)
        {
            const int32 PanelIndex = static_cast<int32>(Placement.Panel);
            const int32 Zone = ZoneIndex(Placement.Zone);
            if (PanelIndex < 0 || PanelIndex >= EditorPanelCount || bSeen[PanelIndex] || Zone < 0 ||
                Zone >= DockZoneCount)
            {
                continue;
            }
            bSeen[PanelIndex] = true;
            Clean.push_back(Placement);
        }
        // Un panel que falta (archivo de una versión anterior) vuelve a su sitio de fábrica.
        for (int32 Index = 0; Index < EditorPanelCount; ++Index)
        {
            if (!bSeen[Index])
            {
                FPanelPlacement Placement;
                Placement.Panel = static_cast<EEditorPanelId>(Index);
                Placement.Zone = DefaultZones[Index];
                Clean.push_back(Placement);
            }
        }
        Panels = std::move(Clean);

        // Exactamente una pestaña seleccionada (y visible) por zona ocupada.
        for (int32 Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            FPanelPlacement* FirstVisible = nullptr;
            bool bHasSelection = false;
            for (FPanelPlacement& Placement : Panels)
            {
                if (ZoneIndex(Placement.Zone) != Zone)
                {
                    continue;
                }
                if (!Placement.bVisible || bHasSelection)
                {
                    Placement.bSelected = false;
                    continue;
                }
                if (FirstVisible == nullptr)
                {
                    FirstVisible = &Placement;
                }
                bHasSelection = Placement.bSelected;
            }
            if (!bHasSelection && FirstVisible != nullptr)
            {
                FirstVisible->bSelected = true;
            }
        }

        LeftWidth = ClampSize(LeftWidth);
        RightWidth = ClampSize(RightWidth);
        BottomHeight = ClampSize(BottomHeight);
        BottomRightWidth = ClampSize(BottomRightWidth);
        ContentTreeWidth = ClampSize(ContentTreeWidth);
    }

    FPanelPlacement* FEditorLayout::Find(EEditorPanelId Panel)
    {
        for (FPanelPlacement& Placement : Panels)
        {
            if (Placement.Panel == Panel)
            {
                return &Placement;
            }
        }
        return nullptr;
    }

    const FPanelPlacement* FEditorLayout::Find(EEditorPanelId Panel) const
    {
        return const_cast<FEditorLayout*>(this)->Find(Panel);
    }

    TArray<EEditorPanelId> FEditorLayout::GetVisiblePanels(EDockZone Zone) const
    {
        TArray<EEditorPanelId> Result;
        for (const FPanelPlacement& Placement : Panels)
        {
            if (Placement.Zone == Zone && Placement.bVisible)
            {
                Result.push_back(Placement.Panel);
            }
        }
        return Result;
    }

    bool FEditorLayout::IsZoneOccupied(EDockZone Zone) const
    {
        return std::any_of(Panels.begin(), Panels.end(),
                           [Zone](const FPanelPlacement& P) { return P.Zone == Zone && P.bVisible; });
    }

    bool FEditorLayout::GetSelectedPanel(EDockZone Zone, EEditorPanelId& OutPanel) const
    {
        for (const FPanelPlacement& Placement : Panels)
        {
            if (Placement.Zone == Zone && Placement.bVisible && Placement.bSelected)
            {
                OutPanel = Placement.Panel;
                return true;
            }
        }
        return false;
    }

    void FEditorLayout::SelectPanel(EEditorPanelId Panel)
    {
        FPanelPlacement* Target = Find(Panel);
        if (Target == nullptr || !Target->bVisible)
        {
            return;
        }
        for (FPanelPlacement& Placement : Panels)
        {
            if (Placement.Zone == Target->Zone)
            {
                Placement.bSelected = false;
            }
        }
        Target->bSelected = true;
    }

    void FEditorLayout::MovePanel(EEditorPanelId Panel, EDockZone Zone)
    {
        auto It = std::find_if(Panels.begin(), Panels.end(), [Panel](const FPanelPlacement& P) { return P.Panel == Panel; });
        if (It == Panels.end())
        {
            return;
        }
        FPanelPlacement Moved = *It;
        Panels.erase(It);
        Moved.Zone = Zone;
        Moved.bVisible = true;
        Panels.push_back(Moved);
        SelectPanel(Panel);
        Sanitize(); // la zona de origen necesita otra pestaña seleccionada
    }

    void FEditorLayout::SetPanelVisible(EEditorPanelId Panel, bool bVisible)
    {
        if (FPanelPlacement* Placement = Find(Panel))
        {
            Placement->bVisible = bVisible;
            if (bVisible)
            {
                SelectPanel(Panel);
            }
            Sanitize();
        }
    }

    float FEditorLayout::GetSplitterValue(ESplitterId Splitter) const
    {
        switch (Splitter)
        {
        case ESplitterId::LeftCenter: return LeftWidth;
        case ESplitterId::CenterRight: return RightWidth;
        case ESplitterId::TopBottom: return BottomHeight;
        case ESplitterId::BottomSplit: return BottomRightWidth;
        }
        return 0.0f;
    }

    void FEditorLayout::SetSplitterValue(ESplitterId Splitter, float ValueDip)
    {
        const float Value = ClampSize(ValueDip);
        switch (Splitter)
        {
        case ESplitterId::LeftCenter: LeftWidth = Value; break;
        case ESplitterId::CenterRight: RightWidth = Value; break;
        case ESplitterId::TopBottom: BottomHeight = Value; break;
        case ESplitterId::BottomSplit: BottomRightWidth = Value; break;
        }
    }

    FLayoutGeometry FEditorLayout::ComputeGeometry(const FLayoutRect& Client, float DpiScale) const
    {
        FLayoutGeometry Geometry;
        const float Scale = DpiScale > 0.0f ? DpiScale : 1.0f;
        auto ToPx = [Scale](float Dip) { return static_cast<int32>(std::lround(Dip * Scale)); };
        auto ToDip = [Scale](int32 Px) { return static_cast<float>(Px) / Scale; };
        const int32 Thickness = std::max(3, ToPx(SplitterThicknessDip));

        bool bOccupied[DockZoneCount] = {};
        for (int32 Zone = 0; Zone < DockZoneCount; ++Zone)
        {
            bOccupied[Zone] = IsZoneOccupied(static_cast<EDockZone>(Zone));
        }
        const bool bTopRow = bOccupied[0] || bOccupied[1] || bOccupied[2];
        const bool bBottomRow = bOccupied[3] || bOccupied[4];

        // 1) Reparto vertical entre filas.
        int32 TopHeight = Client.Height;
        int32 BottomRowHeight = 0;
        if (bTopRow && bBottomRow)
        {
            const int32 Available = std::max(0, Client.Height - Thickness);
            const int32 MinPx = ToPx(MinRowDip);
            const int32 MaxPx = std::max(MinPx, Available - MinPx);
            BottomRowHeight = std::min(std::clamp(ToPx(BottomHeight), MinPx, MaxPx), Available);
            TopHeight = Available - BottomRowHeight;

            FSplitterGeometry& Splitter = Geometry.Splitters[SplitterIndex(ESplitterId::TopBottom)];
            Splitter.bVisible = true;
            Splitter.Rect = {Client.X, Client.Y + TopHeight, Client.Width, Thickness};
            Splitter.bSizesAfter = true;
            Splitter.Value = ToDip(BottomRowHeight);
            Splitter.MinValue = MinRowDip;
            Splitter.MaxValue = std::max(MinRowDip, ToDip(MaxPx));
        }
        else if (bBottomRow)
        {
            TopHeight = 0;
            BottomRowHeight = Client.Height;
        }

        // 2) Reparto horizontal de una fila. La zona flexible es la primera ocupada de la lista
        //    de preferencia; las demás ocupadas tienen tamaño fijo.
        auto LayoutRow = [&](const FRowSlot* Slots, int32 SlotCount, const EDockZone* FlexPreference,
                             int32 FlexCount, int32 Y, int32 Height)
        {
            EDockZone Flex = EDockZone::Center;
            bool bAnyFlex = false;
            for (int32 Index = 0; Index < FlexCount; ++Index)
            {
                if (bOccupied[ZoneIndex(FlexPreference[Index])])
                {
                    Flex = FlexPreference[Index];
                    bAnyFlex = true;
                    break;
                }
            }
            if (!bAnyFlex)
            {
                return;
            }

            // Zonas presentes en orden de izquierda a derecha.
            FRowSlot Present[3];
            int32 PresentCount = 0;
            for (int32 Index = 0; Index < SlotCount; ++Index)
            {
                if (bOccupied[ZoneIndex(Slots[Index].Zone)])
                {
                    Present[PresentCount] = Slots[Index];
                    Present[PresentCount].bFixed = Slots[Index].Zone != Flex;
                    ++PresentCount;
                }
            }

            const int32 Available = std::max(0, Client.Width - Thickness * (PresentCount - 1));
            const int32 MinSidePx = ToPx(MinSideZoneDip);
            const int32 MinFlexPx = ToPx(MinFlexZoneDip);

            // Anchos fijos: cada uno cabe dejando sitio al flexible y al mínimo de los otros fijos.
            int32 Widths[3] = {};
            int32 MaxWidths[3] = {};
            int32 FixedCount = 0;
            for (int32 Index = 0; Index < PresentCount; ++Index)
            {
                FixedCount += Present[Index].bFixed ? 1 : 0;
            }
            // Primera pasada: cada fijo entre su mínimo y lo que dejan el flexible y los mínimos
            // de los otros fijos.
            const int32 FixedBudget = std::max(0, Available - MinFlexPx);
            const int32 SingleMax = std::max(MinSidePx, FixedBudget - (FixedCount - 1) * MinSidePx);
            int32 UsedByFixed = 0;
            for (int32 Index = 0; Index < PresentCount; ++Index)
            {
                if (Present[Index].bFixed)
                {
                    Widths[Index] = std::clamp(ToPx(Present[Index].DesiredDip), MinSidePx, SingleMax);
                    UsedByFixed += Widths[Index];
                }
            }
            // Segunda pasada: si entre todos no caben, se recorta empezando por el último. Con
            // la ventana diminuta se permite bajar de los mínimos (antes que salirse de ella).
            for (int32 Index = PresentCount - 1; Index >= 0 && UsedByFixed > FixedBudget; --Index)
            {
                if (Present[Index].bFixed)
                {
                    const int32 Excess = UsedByFixed - FixedBudget;
                    const int32 Cut = std::min(Excess, std::max(0, Widths[Index] - MinSidePx));
                    Widths[Index] -= Cut;
                    UsedByFixed -= Cut;
                }
            }
            for (int32 Index = PresentCount - 1; Index >= 0 && UsedByFixed > Available; --Index)
            {
                if (Present[Index].bFixed)
                {
                    const int32 Cut = std::min(UsedByFixed - Available, Widths[Index]);
                    Widths[Index] -= Cut;
                    UsedByFixed -= Cut;
                }
            }
            // Máximo de cada separador: lo que deja el flexible con los demás fijos como están.
            for (int32 Index = 0; Index < PresentCount; ++Index)
            {
                if (Present[Index].bFixed)
                {
                    MaxWidths[Index] = std::max(MinSidePx, FixedBudget - (UsedByFixed - Widths[Index]));
                }
            }
            for (int32 Index = 0; Index < PresentCount; ++Index)
            {
                if (!Present[Index].bFixed)
                {
                    Widths[Index] = std::max(0, Available - UsedByFixed);
                }
            }

            int32 X = Client.X;
            for (int32 Index = 0; Index < PresentCount; ++Index)
            {
                const int32 Zone = ZoneIndex(Present[Index].Zone);
                Geometry.Zones[Zone] = {X, Y, Widths[Index], Height};
                Geometry.bZoneVisible[Zone] = true;
                X += Widths[Index];
                if (Index + 1 < PresentCount)
                {
                    // El separador dimensiona la zona fija del par (nunca son las dos flexibles).
                    const bool bSizesBefore = Present[Index].bFixed;
                    const int32 SizedIndex = bSizesBefore ? Index : Index + 1;
                    const EDockZone SizedZone = Present[SizedIndex].Zone;
                    const ESplitterId Id = SizedZone == EDockZone::Left    ? ESplitterId::LeftCenter
                                           : SizedZone == EDockZone::Right ? ESplitterId::CenterRight
                                                                           : ESplitterId::BottomSplit;
                    FSplitterGeometry& Splitter = Geometry.Splitters[SplitterIndex(Id)];
                    Splitter.bVisible = true;
                    Splitter.Rect = {X, Y, Thickness, Height};
                    Splitter.Before = Present[Index].Zone;
                    Splitter.After = Present[Index + 1].Zone;
                    Splitter.bSizesAfter = !bSizesBefore;
                    Splitter.Value = ToDip(Widths[SizedIndex]);
                    Splitter.MinValue = MinSideZoneDip;
                    Splitter.MaxValue = std::max(MinSideZoneDip, ToDip(MaxWidths[SizedIndex]));
                    X += Thickness;
                }
            }
        };

        const FRowSlot TopSlots[3] = {
            {EDockZone::Left, true, LeftWidth},
            {EDockZone::Center, false, 0.0f},
            {EDockZone::Right, true, RightWidth},
        };
        const EDockZone TopFlex[3] = {EDockZone::Center, EDockZone::Right, EDockZone::Left};
        LayoutRow(TopSlots, 3, TopFlex, 3, Client.Y, TopHeight);

        const FRowSlot BottomSlots[2] = {
            {EDockZone::Bottom, false, 0.0f},
            {EDockZone::BottomRight, true, BottomRightWidth},
        };
        const EDockZone BottomFlex[2] = {EDockZone::Bottom, EDockZone::BottomRight};
        const int32 BottomY = Client.Y + Client.Height - BottomRowHeight;
        LayoutRow(BottomSlots, 2, BottomFlex, 2, BottomY, BottomRowHeight);

        return Geometry;
    }

    FResizeResult FEditorLayout::ResizeZone(EDockZone Zone, bool bHorizontal, float DeltaDip, const FLayoutRect& Client,
                                            float DpiScale)
    {
        FResizeResult Result;
        const FLayoutGeometry Geometry = ComputeGeometry(Client, DpiScale);
        if (!Geometry.bZoneVisible[ZoneIndex(Zone)])
        {
            return Result;
        }

        // Signo: +1 si el separador dimensiona esta zona (crecer = subir su valor), -1 si
        // dimensiona la vecina (crecer = bajar el de la vecina).
        int32 Sign = 0;
        ESplitterId Chosen = ESplitterId::LeftCenter;
        if (bHorizontal)
        {
            const ESplitterId Candidates[3] = {ESplitterId::LeftCenter, ESplitterId::CenterRight, ESplitterId::BottomSplit};
            for (ESplitterId Id : Candidates)
            {
                const FSplitterGeometry& Splitter = Geometry.Splitters[SplitterIndex(Id)];
                if (!Splitter.bVisible || (Splitter.Before != Zone && Splitter.After != Zone))
                {
                    continue;
                }
                const EDockZone Sized = Splitter.bSizesAfter ? Splitter.After : Splitter.Before;
                const int32 CandidateSign = Sized == Zone ? 1 : -1;
                // Se prefiere el borde que dimensiona la propia zona: es el que el usuario espera.
                if (Sign == 0 || (CandidateSign == 1 && Sign == -1))
                {
                    Sign = CandidateSign;
                    Chosen = Id;
                }
            }
        }
        else if (Geometry.Splitters[SplitterIndex(ESplitterId::TopBottom)].bVisible)
        {
            Chosen = ESplitterId::TopBottom;
            const bool bInBottomRow = Zone == EDockZone::Bottom || Zone == EDockZone::BottomRight;
            Sign = bInBottomRow ? 1 : -1;
        }

        if (Sign == 0)
        {
            return Result;
        }
        const FSplitterGeometry& Splitter = Geometry.Splitters[SplitterIndex(Chosen)];
        const float NewValue = std::clamp(Splitter.Value + static_cast<float>(Sign) * DeltaDip, Splitter.MinValue,
                                          Splitter.MaxValue);
        Result.bFound = true;
        Result.Splitter = Chosen;
        Result.bChanged = std::abs(NewValue - Splitter.Value) >= 0.5f;
        Result.NewValue = Result.bChanged ? NewValue : Splitter.Value;
        if (Result.bChanged)
        {
            SetSplitterValue(Chosen, NewValue);
        }
        return Result;
    }

    FText GetPanelDisplayName(EEditorPanelId Panel)
    {
        switch (Panel)
        {
        case EEditorPanelId::Viewport: return FARO_TEXT("Editor", "PanelViewport", "Viewport");
        case EEditorPanelId::Outliner: return FARO_TEXT("Editor", "PanelOutliner", "World Outliner");
        case EEditorPanelId::Details: return FARO_TEXT("Editor", "PanelDetails", "Detalles");
        case EEditorPanelId::ContentBrowser: return FARO_TEXT("Editor", "PanelContentBrowser", "Content Browser");
        case EEditorPanelId::OutputLog: return FARO_TEXT("Editor", "PanelOutputLog", "Output Log");
        case EEditorPanelId::History: return FARO_TEXT("Editor", "PanelHistory", "Historial");
        case EEditorPanelId::Graph: return FARO_TEXT("Editor", "PanelGraph", "Grafo");
        case EEditorPanelId::Widget: return FARO_TEXT("Editor", "PanelWidget", "Interfaz");
        case EEditorPanelId::Animation: return FARO_TEXT("Editor", "PanelAnimation", "Animación");
        case EEditorPanelId::Effects: return FARO_TEXT("Editor", "PanelEffects", "Efectos");
        case EEditorPanelId::Sequencer: return FARO_TEXT("Editor", "PanelSequencer", "Secuenciador");
        case EEditorPanelId::Performance: return FARO_TEXT("Editor", "PanelPerformance", "Rendimiento");
        }
        return FText::AsCultureInvariant("?");
    }

    FText GetZoneDisplayName(EDockZone Zone)
    {
        switch (Zone)
        {
        case EDockZone::Left: return FARO_TEXT("Editor", "ZonaIzquierda", "Izquierda");
        case EDockZone::Center: return FARO_TEXT("Editor", "ZonaCentro", "Centro");
        case EDockZone::Right: return FARO_TEXT("Editor", "ZonaDerecha", "Derecha");
        case EDockZone::Bottom: return FARO_TEXT("Editor", "ZonaAbajo", "Abajo");
        case EDockZone::BottomRight: return FARO_TEXT("Editor", "ZonaAbajoDerecha", "Abajo a la derecha");
        }
        return FText::AsCultureInvariant("?");
    }
}
