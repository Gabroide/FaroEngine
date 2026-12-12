// Gizmo.cpp — gizmos del viewport (ver Gizmo.h).
#include "Viewport/Gizmo.h"

#include <cmath>

namespace Faro::Editor
{
    namespace
    {
        // Proporciones de las asas respecto al largo del gizmo.
        constexpr float ShaftStart = 0.15f; // el tramo junto al centro se deja libre para el asa central
        constexpr float ArrowBase = 0.75f;
        constexpr float ArrowRadius = 0.07f;
        constexpr float ScaleCubeAt = 0.92f;
        constexpr float CubeHalf = 0.07f;
        constexpr float RingRadius = 0.9f;
        constexpr int RingSegments = 48;
        constexpr int ConeSegments = 14;
        constexpr float HighlightWidthFactor = 1.8f;
        constexpr float LetterSize = 0.11f; // alto de la letra del eje, respecto al largo del gizmo
        // Arrastre con el ratón en pantalla cuando la geometría no sirve (eje de punta, anillo de canto).
        constexpr float FallbackDegreesPerPixel = 0.5f;

        [[nodiscard]] float& Component(FVector3& V, int Index) noexcept
        {
            return Index == 0 ? V.X : (Index == 1 ? V.Y : V.Z);
        }
        [[nodiscard]] float Component(const FVector3& V, int Index) noexcept
        {
            return Index == 0 ? V.X : (Index == 1 ? V.Y : V.Z);
        }

        [[nodiscard]] int AxisIndex(EGizmoAxis Axis) noexcept
        {
            return Axis == EGizmoAxis::X ? 0 : (Axis == EGizmoAxis::Y ? 1 : 2);
        }

        // Dos vectores perpendiculares a Axis y entre sí (para anillos y conos).
        void MakeBasis(const FVector3& Axis, FVector3& OutU, FVector3& OutV) noexcept
        {
            const FVector3 Helper = FMath::Abs(Axis.Z) < 0.9f ? FVector3::Up : FVector3::Forward;
            OutU = FVector3::Cross(Axis, Helper).GetSafeNormal();
            OutV = FVector3::Cross(Axis, OutU).GetSafeNormal();
        }

        [[nodiscard]] float DistanceToSegment(const FVector2& Point, const FVector2& A, const FVector2& B) noexcept
        {
            const FVector2 Segment = B - A;
            const float LengthSquared = Segment.LengthSquared();
            const float T = LengthSquared > 1.e-6f ? FMath::Clamp(FVector2::Dot(Point - A, Segment) / LengthSquared, 0.0f, 1.0f) : 0.0f;
            return (Point - (A + Segment * T)).Length();
        }

        // Distancia en píxeles del puntero a un segmento del mundo (enorme si no se puede proyectar).
        [[nodiscard]] float ScreenDistance(const FViewportView& View, const FVector2& Mouse, const FVector3& A, const FVector3& B) noexcept
        {
            FVector2 PixelA;
            FVector2 PixelB;
            if (!View.Project(A, PixelA) || !View.Project(B, PixelB))
            {
                return 1.e9f;
            }
            return DistanceToSegment(Mouse, PixelA, PixelB);
        }

        [[nodiscard]] float GizmoLengthAt(const FGizmoSettings& Settings, const FViewportView& View, const FVector3& Origin) noexcept
        {
            return Settings.SizePixels * View.WorldPerPixel(Origin);
        }

        void PushVertex(TArray<Renderer::FOverlayVertex>& Out, const FVector3& Position, const FLinearColor& Color)
        {
            Out.push_back({{Position.X, Position.Y, Position.Z}, {Color.R, Color.G, Color.B, Color.A}});
        }

        void PushTriangle(TArray<Renderer::FOverlayVertex>& Out, const FVector3& A, const FVector3& B, const FVector3& C,
                          const FLinearColor& Color)
        {
            PushVertex(Out, A, Color);
            PushVertex(Out, B, Color);
            PushVertex(Out, C, Color);
        }

        void AddCone(const FVector3& Base, const FVector3& Apex, float Radius, const FLinearColor& Color, TArray<Renderer::FOverlayVertex>& Out)
        {
            FVector3 U;
            FVector3 V;
            MakeBasis((Apex - Base).GetSafeNormal(), U, V);
            for (int Index = 0; Index < ConeSegments; ++Index)
            {
                const float A0 = FMath::TwoPi * static_cast<float>(Index) / ConeSegments;
                const float A1 = FMath::TwoPi * static_cast<float>(Index + 1) / ConeSegments;
                const FVector3 P0 = Base + (U * FMath::Cos(A0) + V * FMath::Sin(A0)) * Radius;
                const FVector3 P1 = Base + (U * FMath::Cos(A1) + V * FMath::Sin(A1)) * Radius;
                PushTriangle(Out, Apex, P0, P1, Color);
                PushTriangle(Out, Base, P1, P0, Color);
            }
        }

        void AddBox(const FVector3& Center, const FVector3 Axes[3], float Half, const FLinearColor& Color, TArray<Renderer::FOverlayVertex>& Out)
        {
            FVector3 Corners[8];
            for (int Index = 0; Index < 8; ++Index)
            {
                Corners[Index] = Center + Axes[0] * ((Index & 1) ? Half : -Half) + Axes[1] * ((Index & 2) ? Half : -Half) +
                                 Axes[2] * ((Index & 4) ? Half : -Half);
            }
            // Seis caras: para cada eje, la cara del mínimo y la del máximo (sin descarte de caras,
            // el sentido de giro no importa).
            static constexpr int Faces[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};
            for (const auto& Face : Faces)
            {
                PushTriangle(Out, Corners[Face[0]], Corners[Face[1]], Corners[Face[2]], Color);
                PushTriangle(Out, Corners[Face[0]], Corners[Face[2]], Corners[Face[3]], Color);
            }
        }

        void AddOutlinedLine(const FViewportView& View, const FVector3& A, const FVector3& B, float Pixels, float OutlinePixels,
                             const FLinearColor& Color, const FLinearColor& Outline, TArray<Renderer::FOverlayVertex>& Out)
        {
            AddThickLine(View, A, B, Pixels + 2.0f * OutlinePixels, Outline, Out);
            AddThickLine(View, A, B, Pixels, Color, Out);
        }

        void AddRing(const FViewportView& View, const FVector3& Center, const FVector3& Axis, float Radius, float Pixels, float OutlinePixels,
                     const FLinearColor& Color, const FLinearColor& Outline, TArray<Renderer::FOverlayVertex>& Out)
        {
            FVector3 U;
            FVector3 V;
            MakeBasis(Axis, U, V);
            // Primero todo el contorno y después todo el color: así el contorno de un tramo no
            // tapa el color del tramo vecino en las juntas.
            for (int Pass = 0; Pass < 2; ++Pass)
            {
                for (int Index = 0; Index < RingSegments; ++Index)
                {
                    const float A0 = FMath::TwoPi * static_cast<float>(Index) / RingSegments;
                    const float A1 = FMath::TwoPi * static_cast<float>(Index + 1) / RingSegments;
                    const FVector3 P0 = Center + (U * FMath::Cos(A0) + V * FMath::Sin(A0)) * Radius;
                    const FVector3 P1 = Center + (U * FMath::Cos(A1) + V * FMath::Sin(A1)) * Radius;
                    if (Pass == 0)
                    {
                        AddThickLine(View, P0, P1, Pixels + 2.0f * OutlinePixels, Outline, Out);
                    }
                    else
                    {
                        AddThickLine(View, P0, P1, Pixels, Color, Out);
                    }
                }
            }
        }
    }

    namespace
    {
        // Letra del eje dibujada con trazos de cara a la cámara (sin fuentes: es geometría como el
        // resto del gizmo). Coordenadas de cada trazo en un cuadrado de -0,5 a 0,5.
        void AddAxisLetter(const FViewportView& View, const FVector3& Center, int AxisIndexValue, float Size, float Pixels,
                           float OutlinePixels, const FLinearColor& Color, const FLinearColor& Outline,
                           TArray<Renderer::FOverlayVertex>& Out)
        {
            struct FStroke
            {
                float X0, Y0, X1, Y1;
            };
            static constexpr FStroke X[] = {{-0.5f, -0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f, -0.5f}};
            static constexpr FStroke Y[] = {{-0.5f, 0.5f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, -0.5f}};
            static constexpr FStroke Z[] = {{-0.5f, 0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, 0.5f, -0.5f}};
            const FStroke* Strokes = AxisIndexValue == 0 ? X : (AxisIndexValue == 1 ? Y : Z);
            const int Count = AxisIndexValue == 0 ? 2 : 3;
            const FVector3 Right = View.Camera.GetRight() * Size;
            const FVector3 Up = View.Camera.GetUp() * Size;
            for (int Pass = 0; Pass < 2; ++Pass)
            {
                for (int Index = 0; Index < Count; ++Index)
                {
                    const FStroke& S = Strokes[Index];
                    const FVector3 A = Center + Right * S.X0 + Up * S.Y0;
                    const FVector3 B = Center + Right * S.X1 + Up * S.Y1;
                    if (Pass == 0)
                    {
                        AddThickLine(View, A, B, Pixels + 2.0f * OutlinePixels, Outline, Out);
                    }
                    else
                    {
                        AddThickLine(View, A, B, Pixels, Color, Out);
                    }
                }
            }
        }
    }

    float SnapValue(float Value, float Step) noexcept
    {
        return Step > 0.0f ? std::round(Value / Step) * Step : Value;
    }

    void GetGizmoAxes(const FGizmoSettings& Settings, const FQuat& ActorRotation, FVector3 OutAxes[3]) noexcept
    {
        const bool bLocal = Settings.Space == EGizmoSpace::Local || Settings.Mode == EGizmoMode::Scale;
        OutAxes[0] = bLocal ? ActorRotation.GetAxisX() : FVector3::Forward;
        OutAxes[1] = bLocal ? ActorRotation.GetAxisY() : FVector3::Right;
        OutAxes[2] = bLocal ? ActorRotation.GetAxisZ() : FVector3::Up;
    }

    EGizmoAxis HitTestGizmo(const FGizmoSettings& Settings, const FViewportView& View, const FTransform& Pivot, const FVector2& Mouse)
    {
        const FVector3 Origin = Pivot.Translation;
        const float Length = GizmoLengthAt(Settings, View, Origin);
        FVector3 Axes[3];
        GetGizmoAxes(Settings, Pivot.Rotation, Axes);

        // El asa central gana si el puntero está encima: es pequeña y está rodeada por las demás.
        if (Settings.Mode != EGizmoMode::Rotate)
        {
            FVector2 CenterPixel;
            if (View.Project(Origin, CenterPixel) && (Mouse - CenterPixel).Length() <= Settings.HitPixels * 1.4f)
            {
                return EGizmoAxis::Center;
            }
        }

        EGizmoAxis Best = EGizmoAxis::None;
        float BestDistance = Settings.HitPixels;
        for (int Index = 0; Index < 3; ++Index)
        {
            float Distance = 1.e9f;
            if (Settings.Mode == EGizmoMode::Rotate)
            {
                FVector3 U;
                FVector3 V;
                MakeBasis(Axes[Index], U, V);
                for (int Segment = 0; Segment < RingSegments; ++Segment)
                {
                    const float A0 = FMath::TwoPi * static_cast<float>(Segment) / RingSegments;
                    const float A1 = FMath::TwoPi * static_cast<float>(Segment + 1) / RingSegments;
                    const FVector3 P0 = Origin + (U * FMath::Cos(A0) + V * FMath::Sin(A0)) * (Length * RingRadius);
                    const FVector3 P1 = Origin + (U * FMath::Cos(A1) + V * FMath::Sin(A1)) * (Length * RingRadius);
                    Distance = FMath::Min(Distance, ScreenDistance(View, Mouse, P0, P1));
                }
            }
            else
            {
                Distance = ScreenDistance(View, Mouse, Origin + Axes[Index] * (Length * ShaftStart), Origin + Axes[Index] * Length);
            }
            if (Distance <= BestDistance)
            {
                BestDistance = Distance;
                Best = static_cast<EGizmoAxis>(static_cast<int>(EGizmoAxis::X) + Index);
            }
        }
        return Best;
    }

    bool FGizmoDrag::Begin(const FGizmoSettings& InSettings, const FViewportView& View, EGizmoAxis InAxis, const FTransform& InPivot,
                           const FVector2& Mouse)
    {
        Axis = EGizmoAxis::None;
        if (InAxis == EGizmoAxis::None || (InAxis == EGizmoAxis::Center && InSettings.Mode == EGizmoMode::Rotate))
        {
            return false;
        }
        Settings = InSettings;
        Pivot = InPivot;
        StartMouse = Mouse;
        GizmoLength = FMath::Max(GizmoLengthAt(Settings, View, Pivot.Translation), 1.e-3f);
        bScreenFallback = false;
        AccumulatedRadians = 0.0f;
        FVector3 Axes[3];
        GetGizmoAxes(Settings, Pivot.Rotation, Axes);
        Axis = InAxis; // AxisParameter y PlaneHit lo necesitan ya fijado

        if (InAxis == EGizmoAxis::Center)
        {
            PlaneNormal = View.Camera.GetForward();
            if (Settings.Mode == EGizmoMode::Translate && !PlaneHit(View, Mouse, PlaneNormal, StartHit))
            {
                Axis = EGizmoAxis::None;
                return false;
            }
            return true;
        }

        Direction = Axes[AxisIndex(InAxis)];
        if (Settings.Mode == EGizmoMode::Rotate)
        {
            PlaneNormal = Direction;
            // Anillo casi de canto: el plano apenas se ve y la intersección daría saltos.
            bScreenFallback = FMath::Abs(FVector3::Dot(View.DirectionToViewer(Pivot.Translation), Direction)) < 0.12f;
            if (!bScreenFallback)
            {
                if (!PlaneHit(View, Mouse, PlaneNormal, StartHit))
                {
                    bScreenFallback = true;
                }
                else
                {
                    LastRingVector = StartHit - Pivot.Translation;
                }
            }
            return true;
        }

        // Mover o escalar en un eje: eje casi de punta hacia la cámara → movimiento en pantalla.
        FVector3 RayOrigin;
        FVector3 RayDirection;
        View.ScreenRay(Mouse, RayOrigin, RayDirection);
        bScreenFallback = FMath::Abs(FVector3::Dot(RayDirection, Direction)) > 0.98f;
        StartParameter = 0.0f;
        if (!bScreenFallback && !AxisParameter(View, Mouse, StartParameter))
        {
            bScreenFallback = true;
            StartParameter = 0.0f;
        }
        return true;
    }

    bool FGizmoDrag::AxisParameter(const FViewportView& View, const FVector2& Mouse, float& OutParameter) const
    {
        if (bScreenFallback)
        {
            // Proyección del movimiento del ratón sobre la flecha dibujada en pantalla.
            FVector2 Start;
            FVector2 End;
            if (!View.Project(Pivot.Translation, Start) || !View.Project(Pivot.Translation + Direction * GizmoLength, End))
            {
                return false;
            }
            const FVector2 Arrow = End - Start;
            if (Arrow.LengthSquared() < 1.0f)
            {
                OutParameter = 0.0f;
                return true;
            }
            OutParameter = FVector2::Dot(Mouse - StartMouse, Arrow) / Arrow.LengthSquared() * GizmoLength;
            return true;
        }
        // Punto del eje más cercano al rayo del puntero (dos rectas que se cruzan).
        FVector3 RayOrigin;
        FVector3 RayDirection;
        View.ScreenRay(Mouse, RayOrigin, RayDirection);
        const FVector3 W = Pivot.Translation - RayOrigin;
        const float B = FVector3::Dot(Direction, RayDirection);
        const float D = FVector3::Dot(Direction, W);
        const float E = FVector3::Dot(RayDirection, W);
        const float Denominator = 1.0f - B * B;
        if (Denominator < 1.e-4f)
        {
            return false;
        }
        OutParameter = (B * E - D) / Denominator;
        return true;
    }

    bool FGizmoDrag::PlaneHit(const FViewportView& View, const FVector2& Mouse, const FVector3& Normal, FVector3& OutHit) const
    {
        FVector3 RayOrigin;
        FVector3 RayDirection;
        View.ScreenRay(Mouse, RayOrigin, RayDirection);
        const float Facing = FVector3::Dot(RayDirection, Normal);
        if (FMath::Abs(Facing) < 1.e-4f)
        {
            return false;
        }
        const float Distance = FVector3::Dot(Pivot.Translation - RayOrigin, Normal) / Facing;
        OutHit = RayOrigin + RayDirection * Distance;
        return true;
    }

    FGizmoDelta FGizmoDrag::Update(const FViewportView& View, const FVector2& Mouse)
    {
        FGizmoDelta Delta;
        if (!IsActive())
        {
            return Delta;
        }
        const float ScaleMinimum = Settings.bSnap ? Settings.ScaleSnap : 0.01f;

        if (Settings.Mode == EGizmoMode::Translate)
        {
            if (Axis == EGizmoAxis::Center)
            {
                FVector3 Hit;
                if (!PlaneHit(View, Mouse, PlaneNormal, Hit))
                {
                    return Delta;
                }
                Delta.Translation = Hit - StartHit;
                if (Settings.bSnap)
                {
                    FVector3 Target = Pivot.Translation + Delta.Translation;
                    for (int Index = 0; Index < 3; ++Index)
                    {
                        Component(Target, Index) = SnapValue(Component(Target, Index), Settings.TranslateSnap);
                    }
                    Delta.Translation = Target - Pivot.Translation;
                }
                return Delta;
            }
            float Parameter = 0.0f;
            if (!AxisParameter(View, Mouse, Parameter))
            {
                return Delta;
            }
            float Distance = Parameter - StartParameter;
            if (Settings.bSnap)
            {
                if (Settings.Space == EGizmoSpace::World)
                {
                    // Ejes del mundo: la coordenada final cae en la rejilla (como en Unreal).
                    const float Start = FVector3::Dot(Pivot.Translation, Direction);
                    Distance = SnapValue(Start + Distance, Settings.TranslateSnap) - Start;
                }
                else
                {
                    // Ejes del actor: la rejilla del mundo no tiene sentido; se ajusta el recorrido.
                    Distance = SnapValue(Distance, Settings.TranslateSnap);
                }
            }
            Delta.Translation = Direction * Distance;
            return Delta;
        }

        if (Settings.Mode == EGizmoMode::Rotate)
        {
            float Degrees = 0.0f;
            if (bScreenFallback)
            {
                Degrees = (Mouse.X - StartMouse.X) * FallbackDegreesPerPixel;
            }
            else
            {
                FVector3 Hit;
                if (PlaneHit(View, Mouse, PlaneNormal, Hit))
                {
                    // Ángulo entre el vector anterior y el actual (con signo alrededor del eje),
                    // acumulado: así se pueden dar varias vueltas sin que salte a -180 al pasar de 180.
                    const FVector3 Current = Hit - Pivot.Translation;
                    if (!Current.IsNearlyZero() && !LastRingVector.IsNearlyZero())
                    {
                        AccumulatedRadians += FMath::Atan2(FVector3::Dot(FVector3::Cross(LastRingVector, Current), Direction),
                                                           FVector3::Dot(LastRingVector, Current));
                    }
                    LastRingVector = Current;
                }
                Degrees = FMath::RadiansToDegrees(AccumulatedRadians);
            }
            if (Settings.bSnap)
            {
                Degrees = SnapValue(Degrees, Settings.RotateSnapDegrees);
            }
            Delta.AngleDegrees = Degrees;
            Delta.Rotation = FQuat(Direction, FMath::DegreesToRadians(Degrees));
            return Delta;
        }

        // Escalar.
        if (Axis == EGizmoAxis::Center)
        {
            // Derecha o arriba agranda; un tamaño de gizmo de recorrido dobla la escala.
            const float Factor = FMath::Max(1.0f + ((Mouse.X - StartMouse.X) - (Mouse.Y - StartMouse.Y)) / Settings.SizePixels, 0.01f);
            for (int Index = 0; Index < 3; ++Index)
            {
                const float Start = Component(Pivot.Scale3D, Index);
                float Scaled = Start * Factor;
                if (Settings.bSnap)
                {
                    Scaled = SnapValue(Scaled, Settings.ScaleSnap);
                }
                Scaled = FMath::Max(Scaled, ScaleMinimum);
                Component(Delta.ScaleFactor, Index) = FMath::Abs(Start) > 1.e-6f ? Scaled / Start : 1.0f;
            }
            return Delta;
        }
        float Parameter = 0.0f;
        if (!AxisParameter(View, Mouse, Parameter))
        {
            return Delta;
        }
        const int Index = AxisIndex(Axis);
        const float Start = Component(Pivot.Scale3D, Index);
        float Scaled = Start * (1.0f + (Parameter - StartParameter) / GizmoLength);
        if (Settings.bSnap)
        {
            Scaled = SnapValue(Scaled, Settings.ScaleSnap);
        }
        Scaled = FMath::Max(Scaled, ScaleMinimum);
        Component(Delta.ScaleFactor, Index) = FMath::Abs(Start) > 1.e-6f ? Scaled / Start : 1.0f;
        return Delta;
    }

    FTransform ApplyGizmoDelta(const FTransform& Start, const FVector3& PivotLocation, const FGizmoDelta& Delta, EGizmoMode Mode)
    {
        FTransform Result = Start;
        switch (Mode)
        {
        case EGizmoMode::Translate:
            Result.Translation = Start.Translation + Delta.Translation;
            break;
        case EGizmoMode::Rotate:
            // Cada actor gira alrededor del pivote: con varios seleccionados, giran como un bloque.
            Result.Translation = PivotLocation + Delta.Rotation.RotateVector(Start.Translation - PivotLocation);
            Result.Rotation = (Delta.Rotation * Start.Rotation).GetNormalized();
            break;
        case EGizmoMode::Scale:
            Result.Scale3D = Start.Scale3D * Delta.ScaleFactor;
            break;
        }
        return Result;
    }

    void AddThickLine(const FViewportView& View, const FVector3& A, const FVector3& B, float Pixels, const FLinearColor& Color,
                      TArray<Renderer::FOverlayVertex>& Out)
    {
        const FVector3 Along = (B - A).GetSafeNormal();
        if (Along.IsNearlyZero())
        {
            return;
        }
        // Ancho perpendicular a la línea y a la mirada en cada extremo (cada uno a su escala de
        // píxel), y medio ancho de más por cada punta para que los tramos de un anillo encajen.
        const auto Side = [&](const FVector3& At, float& OutHalf) {
            OutHalf = View.WorldPerPixel(At) * Pixels * 0.5f;
            FVector3 Result = FVector3::Cross(Along, View.DirectionToViewer(At)).GetSafeNormal();
            return (Result.IsNearlyZero() ? View.Camera.GetUp() : Result) * OutHalf;
        };
        float HalfA = 0.0f;
        float HalfB = 0.0f;
        const FVector3 SideA = Side(A, HalfA);
        const FVector3 SideB = Side(B, HalfB);
        const FVector3 StartPoint = A - Along * HalfA;
        const FVector3 EndPoint = B + Along * HalfB;
        PushTriangle(Out, StartPoint - SideA, StartPoint + SideA, EndPoint + SideB, Color);
        PushTriangle(Out, StartPoint - SideA, EndPoint + SideB, EndPoint - SideB, Color);
    }

    void BuildGizmoGeometry(const FGizmoSettings& Settings, const FViewportView& View, const FTransform& Pivot, EGizmoAxis Highlight,
                            const FGizmoColors& Colors, TArray<Renderer::FOverlayVertex>& Out)
    {
        const FVector3 Origin = Pivot.Translation;
        const float Length = GizmoLengthAt(Settings, View, Origin);
        const float PixelWorld = View.WorldPerPixel(Origin);
        const float OutlineWorld = Settings.OutlinePixels * PixelWorld;
        FVector3 Axes[3];
        GetGizmoAxes(Settings, Pivot.Rotation, Axes);

        // El asa resaltada se dibuja la última, encima de las demás.
        int Order[3] = {0, 1, 2};
        if (Highlight >= EGizmoAxis::X && Highlight <= EGizmoAxis::Z)
        {
            const int Last = AxisIndex(Highlight);
            int Write = 0;
            for (int Index = 0; Index < 3; ++Index)
            {
                if (Index != Last)
                {
                    Order[Write++] = Index;
                }
            }
            Order[2] = Last;
        }

        for (const int Index : Order)
        {
            const bool bHighlighted = Highlight == static_cast<EGizmoAxis>(static_cast<int>(EGizmoAxis::X) + Index);
            const FLinearColor& Color = bHighlighted ? Colors.Highlight : Colors.Axis[Index];
            const float Pixels = Settings.LinePixels * (bHighlighted ? HighlightWidthFactor : 1.0f);
            const FVector3& Axis = Axes[Index];
            switch (Settings.Mode)
            {
            case EGizmoMode::Translate:
            {
                // Flecha: asta y punta cónica (con un cono algo mayor detrás como contorno).
                const float Radius = Length * ArrowRadius * (bHighlighted ? 1.25f : 1.0f);
                AddOutlinedLine(View, Origin + Axis * (Length * ShaftStart), Origin + Axis * (Length * ArrowBase), Pixels,
                                Settings.OutlinePixels, Color, Colors.Outline, Out);
                AddCone(Origin + Axis * (Length * ArrowBase - OutlineWorld), Origin + Axis * (Length + 2.0f * OutlineWorld),
                        Radius + 1.5f * OutlineWorld, Colors.Outline, Out);
                AddCone(Origin + Axis * (Length * ArrowBase), Origin + Axis * Length, Radius, Color, Out);
                break;
            }
            case EGizmoMode::Scale:
            {
                // Asta con un cubo en la punta: forma distinta de la flecha de mover.
                const float Half = Length * CubeHalf * (bHighlighted ? 1.25f : 1.0f);
                AddOutlinedLine(View, Origin + Axis * (Length * ShaftStart), Origin + Axis * (Length * (ScaleCubeAt - CubeHalf)), Pixels,
                                Settings.OutlinePixels, Color, Colors.Outline, Out);
                AddBox(Origin + Axis * (Length * ScaleCubeAt), Axes, Half + OutlineWorld, Colors.Outline, Out);
                AddBox(Origin + Axis * (Length * ScaleCubeAt), Axes, Half, Color, Out);
                break;
            }
            case EGizmoMode::Rotate:
                AddRing(View, Origin, Axis, Length * RingRadius, Pixels, Settings.OutlinePixels, Color, Colors.Outline, Out);
                break;
            }

            // Letra del eje: más allá de la punta (mover, escalar) o junto al anillo (rotar). Así el
            // eje se reconoce sin distinguir colores y también con alto contraste.
            FVector3 LetterAt = Origin + Axis * (Length * 1.18f);
            if (Settings.Mode == EGizmoMode::Rotate)
            {
                FVector3 U;
                FVector3 V;
                MakeBasis(Axis, U, V);
                LetterAt = Origin + (U + V).GetSafeNormal() * (Length * RingRadius * 1.15f);
            }
            AddAxisLetter(View, LetterAt, Index, Length * LetterSize, FMath::Max(2.0f, Settings.LinePixels * 0.7f), Settings.OutlinePixels,
                          Color, Colors.Outline, Out);
        }

        // Asa central: cuadrado de cara a la cámara (mover en pantalla) o cubo (escala uniforme).
        const bool bCenterHighlighted = Highlight == EGizmoAxis::Center;
        const FLinearColor& CenterColor = bCenterHighlighted ? Colors.Highlight : Colors.Center;
        const float CenterHalf = Settings.HitPixels * PixelWorld * (bCenterHighlighted ? 1.0f : 0.75f);
        if (Settings.Mode == EGizmoMode::Translate)
        {
            const FVector3 Right = View.Camera.GetRight();
            const FVector3 Up = View.Camera.GetUp();
            const auto Square = [&](float Half, const FLinearColor& Color) {
                const FVector3 A = Origin + (-Right - Up) * Half;
                const FVector3 B = Origin + (Right - Up) * Half;
                const FVector3 C = Origin + (Right + Up) * Half;
                const FVector3 D = Origin + (-Right + Up) * Half;
                PushTriangle(Out, A, B, C, Color);
                PushTriangle(Out, A, C, D, Color);
            };
            Square(CenterHalf + OutlineWorld, Colors.Outline);
            Square(CenterHalf, CenterColor);
        }
        else if (Settings.Mode == EGizmoMode::Scale)
        {
            AddBox(Origin, Axes, CenterHalf + OutlineWorld, Colors.Outline, Out);
            AddBox(Origin, Axes, CenterHalf, CenterColor, Out);
        }
    }

    void AddBoxOutline(const FViewportView& View, const FVector3 Corners[8], float Pixels, float OutlinePixels, const FLinearColor& Color,
                       const FLinearColor& Outline, TArray<Renderer::FOverlayVertex>& Out)
    {
        for (int Pass = 0; Pass < 2; ++Pass)
        {
            for (int Index = 0; Index < 8; ++Index)
            {
                for (const int Bit : {1, 2, 4})
                {
                    if ((Index & Bit) == 0)
                    {
                        if (Pass == 0)
                        {
                            AddThickLine(View, Corners[Index], Corners[Index | Bit], Pixels + 2.0f * OutlinePixels, Outline, Out);
                        }
                        else
                        {
                            AddThickLine(View, Corners[Index], Corners[Index | Bit], Pixels, Color, Out);
                        }
                    }
                }
            }
        }
    }

    void AddScreenRectangle(const FViewportView& View, const FVector2& A, const FVector2& B, float EdgePixels, const FLinearColor& Fill,
                            const FLinearColor& Edge, TArray<Renderer::FOverlayVertex>& Out)
    {
        const auto ToNdc = [&](float X, float Y) {
            return FVector3(2.0f * X / View.Width - 1.0f, 1.0f - 2.0f * Y / View.Height, 0.0f);
        };
        const auto Rect = [&](float X0, float Y0, float X1, float Y1, const FLinearColor& Color) {
            PushTriangle(Out, ToNdc(X0, Y0), ToNdc(X1, Y0), ToNdc(X1, Y1), Color);
            PushTriangle(Out, ToNdc(X0, Y0), ToNdc(X1, Y1), ToNdc(X0, Y1), Color);
        };
        const float Left = FMath::Min(A.X, B.X);
        const float Right = FMath::Max(A.X, B.X);
        const float Top = FMath::Min(A.Y, B.Y);
        const float Bottom = FMath::Max(A.Y, B.Y);
        Rect(Left, Top, Right, Bottom, Fill);
        Rect(Left, Top, Right, Top + EdgePixels, Edge);
        Rect(Left, Bottom - EdgePixels, Right, Bottom, Edge);
        Rect(Left, Top, Left + EdgePixels, Bottom, Edge);
        Rect(Right - EdgePixels, Top, Right, Bottom, Edge);
    }
}
