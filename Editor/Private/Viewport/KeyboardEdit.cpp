// KeyboardEdit.cpp — ver KeyboardEdit.h.
#include "Viewport/KeyboardEdit.h"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <format>
#include <string>

#include "GameFramework/Actor.h"
#include "String/Text.h"

namespace Faro::Editor
{
    namespace
    {
        // Nombre en minúsculas y en UTF-16: towlower entiende tildes y eñes, el ASCII no.
        std::wstring LowerWide(const FString& Text)
        {
            std::wstring Wide = Text.ToWide();
            for (wchar_t& Char : Wide)
            {
                Char = static_cast<wchar_t>(std::towlower(Char));
            }
            return Wide;
        }

        FString NameOf(const AActor* Actor) { return Actor->GetName().ToString(); }
    }

    bool NaturalLess(const FString& A, const FString& B)
    {
        const std::wstring Left = LowerWide(A);
        const std::wstring Right = LowerWide(B);
        size_t I = 0;
        size_t J = 0;
        while (I < Left.size() && J < Right.size())
        {
            if (std::iswdigit(Left[I]) && std::iswdigit(Right[J]))
            {
                // Tramo de cifras: se compara como número (sin ceros a la izquierda, por longitud
                // y luego cifra a cifra), así no hay desbordamiento con nombres larguísimos.
                size_t EndI = I;
                size_t EndJ = J;
                while (EndI < Left.size() && std::iswdigit(Left[EndI]))
                {
                    ++EndI;
                }
                while (EndJ < Right.size() && std::iswdigit(Right[EndJ]))
                {
                    ++EndJ;
                }
                size_t StartI = I;
                size_t StartJ = J;
                while (StartI + 1 < EndI && Left[StartI] == L'0')
                {
                    ++StartI;
                }
                while (StartJ + 1 < EndJ && Right[StartJ] == L'0')
                {
                    ++StartJ;
                }
                const size_t LengthI = EndI - StartI;
                const size_t LengthJ = EndJ - StartJ;
                if (LengthI != LengthJ)
                {
                    return LengthI < LengthJ;
                }
                const int Compare = Left.compare(StartI, LengthI, Right, StartJ, LengthJ);
                if (Compare != 0)
                {
                    return Compare < 0;
                }
                I = EndI;
                J = EndJ;
                continue;
            }
            if (Left[I] != Right[J])
            {
                return Left[I] < Right[J];
            }
            ++I;
            ++J;
        }
        if ((Left.size() - I) != (Right.size() - J))
        {
            return (Left.size() - I) < (Right.size() - J);
        }
        // Iguales sin mayúsculas: se desempata con el texto original para tener un orden total.
        return A.View() < B.View();
    }

    TArray<AActor*> SortForTraversal(const TArray<AActor*>& Actors, ETraversalOrder Order, const FVector3& CameraLocation)
    {
        TArray<AActor*> Sorted = Actors;
        if (Order == ETraversalOrder::Name)
        {
            std::stable_sort(Sorted.begin(), Sorted.end(), [](const AActor* A, const AActor* B) { return NaturalLess(NameOf(A), NameOf(B)); });
            return Sorted;
        }
        std::stable_sort(Sorted.begin(), Sorted.end(), [&CameraLocation](const AActor* A, const AActor* B) {
            const float DistanceA = (A->GetActorLocation() - CameraLocation).Length();
            const float DistanceB = (B->GetActorLocation() - CameraLocation).Length();
            // Medio centímetro de margen: dos actores a la misma distancia no bailan de orden por
            // errores de redondeo cuando la cámara se mueve un poco.
            if (FMath::Abs(DistanceA - DistanceB) > 0.5f)
            {
                return DistanceA < DistanceB;
            }
            return NaturalLess(NameOf(A), NameOf(B));
        });
        return Sorted;
    }

    int32 StepTraversal(int32 Count, int32 Current, bool bForward) noexcept
    {
        if (Count <= 0)
        {
            return INDEX_NONE;
        }
        if (Current < 0 || Current >= Count)
        {
            return bForward ? 0 : Count - 1;
        }
        const int32 Next = Current + (bForward ? 1 : -1);
        return (Next < 0 || Next >= Count) ? INDEX_NONE : Next;
    }

    TArray<AActor*> FilterActorsByName(const TArray<AActor*>& Actors, const FString& Query)
    {
        const std::wstring Needle = LowerWide(Query.TrimStartAndEnd());
        TArray<AActor*> Result;
        for (AActor* Actor : Actors)
        {
            if (Needle.empty() || LowerWide(NameOf(Actor)).find(Needle) != std::wstring::npos)
            {
                Result.push_back(Actor);
            }
        }
        std::stable_sort(Result.begin(), Result.end(), [](const AActor* A, const AActor* B) { return NaturalLess(NameOf(A), NameOf(B)); });
        return Result;
    }

    float GetNudgeAmount(const FNudgeSteps& Steps, EGizmoMode Mode, bool bFine) noexcept
    {
        const float Base = Mode == EGizmoMode::Translate ? Steps.Move : (Mode == EGizmoMode::Rotate ? Steps.RotateDegrees : Steps.Scale);
        return bFine && Steps.FineDivisor > 0.0f ? Base / Steps.FineDivisor : Base;
    }

    FTransform ApplyNudge(const FTransform& Start, const FVector3& PivotLocation, const FQuat& PivotRotation, const FGizmoSettings& Settings,
                          ENudgeAxis Axis, float SignedAmount)
    {
        const int AxisIndex = static_cast<int>(Axis);
        FVector3 Axes[3];
        GetGizmoAxes(Settings, PivotRotation, Axes);
        FGizmoDelta Delta;
        switch (Settings.Mode)
        {
        case EGizmoMode::Translate:
            Delta.Translation = Axes[AxisIndex] * SignedAmount;
            return ApplyGizmoDelta(Start, PivotLocation, Delta, EGizmoMode::Translate);
        case EGizmoMode::Rotate:
            Delta.Rotation = FQuat(Axes[AxisIndex], FMath::DegreesToRadians(SignedAmount));
            Delta.AngleDegrees = SignedAmount;
            return ApplyGizmoDelta(Start, PivotLocation, Delta, EGizmoMode::Rotate);
        case EGizmoMode::Scale:
        default:
        {
            // Suma, no multiplica: 1 → 1,1 → 1,2 se lee y se deshace mejor que 1 → 1,1 → 1,21.
            FTransform Result = Start;
            float* Components[3] = {&Result.Scale3D.X, &Result.Scale3D.Y, &Result.Scale3D.Z};
            *Components[AxisIndex] = FMath::Max(MinNudgeScale, *Components[AxisIndex] + SignedAmount);
            return Result;
        }
        }
    }

    float ComputeFloorOffset(const FWorldBox& Box) noexcept { return -Box.Min.Z; }

    float ComputeSurfaceOffset(const FWorldBox& Box, const TArray<FWorldBox>& Others) noexcept
    {
        // Un centímetro de tolerancia: un actor que ya está apoyado (o hundido un pelo por
        // redondeo) sigue contando su apoyo como superficie de debajo.
        constexpr float Tolerance = 1.0f;
        float Surface = 0.0f; // el suelo
        for (const FWorldBox& Other : Others)
        {
            const bool bOverlapsXY = Other.Min.X < Box.Max.X && Other.Max.X > Box.Min.X && Other.Min.Y < Box.Max.Y && Other.Max.Y > Box.Min.Y;
            if (bOverlapsXY && Other.Max.Z <= Box.Min.Z + Tolerance)
            {
                Surface = FMath::Max(Surface, Other.Max.Z);
            }
        }
        return Surface - Box.Min.Z;
    }

    bool TryParseEditorNumber(const FString& Text, float& OutValue)
    {
        std::string Clean(Text.TrimStartAndEnd().View());
        if (Clean.empty())
        {
            return false;
        }
        std::replace(Clean.begin(), Clean.end(), ',', '.');
        size_t Used = 0;
        float Value = 0.0f;
        try
        {
            Value = std::stof(Clean, &Used);
        }
        catch (const std::exception&)
        {
            return false;
        }
        if (Used != Clean.size() || !std::isfinite(Value))
        {
            return false;
        }
        OutValue = Value;
        return true;
    }

    FString FormatEditorNumber(float Value)
    {
        const float Rounded = std::round(Value * 10.0f) / 10.0f;
        if (FMath::Abs(Rounded - std::round(Rounded)) < 0.05f)
        {
            // Sin "-0": un valor que se redondea a cero se dice "0".
            const long Whole = std::lround(Rounded);
            return FString::Printf("{}", Whole);
        }
        return FString::Printf("{:.1f}", Rounded).Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
    }

    namespace
    {
        // Patrón traducido con cuatro marcadores; si la traducción los trae mal, el patrón tal cual.
        FString Format4(const FText& Pattern, const FString& Name, float A, float B, float C)
        {
            const FString PatternText = Pattern.ToString();
            const FString TextA = FormatEditorNumber(A);
            const FString TextB = FormatEditorNumber(B);
            const FString TextC = FormatEditorNumber(C);
            try
            {
                return FString(std::vformat(PatternText.View(), std::make_format_args(Name, TextA, TextB, TextC)));
            }
            catch (const std::format_error&)
            {
                return PatternText;
            }
        }
    }

    FString DescribeMovedTo(const FString& Name, const FVector3& Location)
    {
        return Format4(FARO_TEXT("Editor", "MovidoA", "{} movido a X {}, Y {}, Z {} centímetros."), Name, Location.X, Location.Y, Location.Z);
    }

    FString DescribeRotatedTo(const FString& Name, const FRotator& Rotation)
    {
        return Format4(FARO_TEXT("Editor", "GiradoA", "{} girado. Cabeceo {}, guiñada {}, alabeo {} grados."), Name, Rotation.Pitch,
                       Rotation.Yaw, Rotation.Roll);
    }

    FString DescribeScaledTo(const FString& Name, const FVector3& Scale)
    {
        return Format4(FARO_TEXT("Editor", "EscaladoA", "{} escalado a X {}, Y {}, Z {}."), Name, Scale.X, Scale.Y, Scale.Z);
    }
}
