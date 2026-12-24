// SceneDescription.cpp — ver SceneDescription.h.
#include "Viewport/SceneDescription.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numeric>

#include "String/Text.h"

namespace Faro::Editor
{
    namespace
    {
        // Patrón traducido con marcadores {}; si la traducción los trae mal, el patrón tal cual
        // (un texto raro se oye; una excepción tumbaría el editor).
        template <typename... TArgs>
        FString Fmt(const FText& Pattern, const TArgs&... Args)
        {
            const FString PatternText = Pattern.ToString();
            try
            {
                return FString(std::vformat(PatternText.View(), std::make_format_args(Args...)));
            }
            catch (const std::format_error&)
            {
                return PatternText;
            }
        }

        // Une frases con un espacio: cada una ya termina en punto.
        FString JoinSentences(const TArray<FString>& Sentences)
        {
            FString Result;
            for (const FString& Sentence : Sentences)
            {
                if (Sentence.IsEmpty())
                {
                    continue;
                }
                Result = Result.IsEmpty() ? Sentence : FString::Printf("{} {}", Result, Sentence);
            }
            return Result;
        }

        float DistanceToCamera(const FSceneActorInfo& Actor, const FSceneCamera& Camera)
        {
            return FVector3::Distance(Camera.Position, GetBoxCenter(Actor.Box));
        }

        // Índices de All ordenados del más cercano a la cámara al más lejano (empate: por nombre).
        TArray<size_t> SortByDistance(const TArray<FSceneActorInfo>& All, const FSceneCamera& Camera)
        {
            TArray<size_t> Order(All.size());
            std::iota(Order.begin(), Order.end(), size_t{0});
            std::stable_sort(Order.begin(), Order.end(), [&](size_t A, size_t B) {
                const float DistanceA = DistanceToCamera(All[A], Camera);
                const float DistanceB = DistanceToCamera(All[B], Camera);
                if (FMath::Abs(DistanceA - DistanceB) > 0.5f)
                {
                    return DistanceA < DistanceB;
                }
                return NaturalLess(All[A].Name, All[B].Name);
            });
            return Order;
        }

        // "Faro_2 (seleccionado), a 3 metros: 3 metros delante".
        FString DescribeListedActor(const FSceneActorInfo& Actor, const FSceneCamera& Camera)
        {
            const FString Name = Actor.bSelected ? Fmt(FARO_TEXT("Editor", "EscenaNombreSeleccionado", "{} (seleccionado)"), Actor.Name)
                                                 : Actor.Name;
            return FString::Printf("{}, {}", Name, DescribeRelativeToCamera(Actor.Box, Camera));
        }
    }

    bool BoxesOverlap(const FWorldBox& A, const FWorldBox& B, float Tolerance) noexcept
    {
        const auto Depth = [](float MinA, float MaxA, float MinB, float MaxB) { return FMath::Min(MaxA, MaxB) - FMath::Max(MinA, MinB); };
        return Depth(A.Min.X, A.Max.X, B.Min.X, B.Max.X) > Tolerance && Depth(A.Min.Y, A.Max.Y, B.Min.Y, B.Max.Y) > Tolerance &&
               Depth(A.Min.Z, A.Max.Z, B.Min.Z, B.Max.Z) > Tolerance;
    }

    FVector3 GetBoxCenter(const FWorldBox& Box) noexcept
    {
        return (Box.Min + Box.Max) * 0.5f;
    }

    TArray<FString> FindOverlappingNames(const TArray<FSceneActorInfo>& All, size_t Index)
    {
        TArray<FString> Names;
        if (Index >= All.size())
        {
            return Names;
        }
        for (size_t Other = 0; Other < All.size(); ++Other)
        {
            if (Other != Index && BoxesOverlap(All[Index].Box, All[Other].Box))
            {
                Names.push_back(All[Other].Name);
            }
        }
        return Names;
    }

    FString JoinWithAnd(const TArray<FString>& Items)
    {
        if (Items.empty())
        {
            return FString();
        }
        if (Items.size() == 1)
        {
            return Items.front();
        }
        const TArray<FString> Head(Items.begin(), Items.end() - 1);
        return FString::Printf("{}{}{}", FString::Join(Head, ", "), FARO_TEXT("Editor", "ListaY", " y ").ToString(), Items.back());
    }

    FString DescribeDistance(float Centimeters)
    {
        const float Value = FMath::Abs(Centimeters);
        if (Value >= 100.0f)
        {
            const FString Number = FormatEditorNumber(Value / 100.0f);
            return Number == "1" ? Fmt(FARO_TEXT("Editor", "DistanciaUnMetro", "{} metro"), Number)
                                 : Fmt(FARO_TEXT("Editor", "DistanciaMetros", "{} metros"), Number);
        }
        const FString Number = FormatEditorNumber(std::round(Value));
        return Number == "1" ? Fmt(FARO_TEXT("Editor", "DistanciaUnCentimetro", "{} centímetro"), Number)
                             : Fmt(FARO_TEXT("Editor", "DistanciaCentimetros", "{} centímetros"), Number);
    }

    FString DescribeOffset(const FVector3& Offset, const FSceneCamera& Camera)
    {
        // Componentes en los ejes de la cámara, en el orden fijo en que se dicen.
        const float Along[3] = {FVector3::Dot(Offset, Camera.Forward), FVector3::Dot(Offset, Camera.Right), FVector3::Dot(Offset, Camera.Up)};
        const FText Positive[3] = {FARO_TEXT("Editor", "DireccionDelante", "delante"), FARO_TEXT("Editor", "DireccionDerecha", "a la derecha"),
                                   FARO_TEXT("Editor", "DireccionEncima", "por encima")};
        const FText Negative[3] = {FARO_TEXT("Editor", "DireccionDetras", "detrás"), FARO_TEXT("Editor", "DireccionIzquierda", "a la izquierda"),
                                   FARO_TEXT("Editor", "DireccionDebajo", "por debajo")};
        const float Largest = FMath::Max(FMath::Abs(Along[0]), FMath::Max(FMath::Abs(Along[1]), FMath::Abs(Along[2])));
        // Una sola unidad para toda la frase (la del mayor): "3 metros a la izquierda y 0,4 por encima".
        const bool bMeters = Largest >= 100.0f;
        TArray<FString> Parts;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const float Value = bMeters ? FMath::Abs(Along[Axis]) / 100.0f : std::round(FMath::Abs(Along[Axis]));
            const FString Number = FormatEditorNumber(Value);
            if (Number == "0")
            {
                continue; // se redondea a cero: decirlo solo estorba
            }
            const FString Direction = (Along[Axis] >= 0.0f ? Positive[Axis] : Negative[Axis]).ToString();
            if (Parts.empty())
            {
                const bool bOne = Number == "1";
                const FText Unit = bMeters ? (bOne ? FARO_TEXT("Editor", "UnidadMetro", "metro") : FARO_TEXT("Editor", "UnidadMetros", "metros"))
                                           : (bOne ? FARO_TEXT("Editor", "UnidadCentimetro", "centímetro")
                                                   : FARO_TEXT("Editor", "UnidadCentimetros", "centímetros"));
                Parts.push_back(Fmt(FARO_TEXT("Editor", "DesplazamientoPrimero", "{} {} {}"), Number, Unit.ToString(), Direction));
            }
            else
            {
                Parts.push_back(Fmt(FARO_TEXT("Editor", "DesplazamientoResto", "{} {}"), Number, Direction));
            }
        }
        if (Parts.empty())
        {
            return FARO_TEXT("Editor", "EnLaCamara", "en la posición de la cámara").ToString();
        }
        return JoinWithAnd(Parts);
    }

    FString DescribeRelativeToCamera(const FWorldBox& Box, const FSceneCamera& Camera)
    {
        const FVector3 Offset = GetBoxCenter(Box) - Camera.Position;
        return Fmt(FARO_TEXT("Editor", "RelativoCamara", "a {}: {}"), DescribeDistance(Offset.Length()), DescribeOffset(Offset, Camera));
    }

    FString DescribeScene(const TArray<FSceneActorInfo>& All, const FSceneCamera& Camera, size_t MaxListed)
    {
        if (All.empty())
        {
            return FARO_TEXT("Editor", "EscenaVacia", "El nivel está vacío. Insertar crea un actor en el centro de la vista.").ToString();
        }
        const TArray<size_t> Order = SortByDistance(All, Camera);
        const size_t Selected = static_cast<size_t>(std::count_if(All.begin(), All.end(), [](const FSceneActorInfo& A) { return A.bSelected; }));
        TArray<FString> Sentences;
        Sentences.push_back(All.size() == 1 ? FARO_TEXT("Editor", "EscenaUnActor", "Nivel con 1 actor.").ToString()
                                            : Fmt(FARO_TEXT("Editor", "EscenaActores", "Nivel con {} actores, {} seleccionados."), All.size(), Selected));
        Sentences.push_back(Fmt(FARO_TEXT("Editor", "EscenaMasCercano", "El más cercano: {}."), DescribeListedActor(All[Order[0]], Camera)));
        if (Order.size() > 1)
        {
            TArray<FString> Rest;
            const size_t Listed = FMath::Min(Order.size(), FMath::Max(MaxListed, size_t{1}));
            for (size_t Position = 1; Position < Listed; ++Position)
            {
                Rest.push_back(DescribeListedActor(All[Order[Position]], Camera));
            }
            if (!Rest.empty())
            {
                Sentences.push_back(Fmt(FARO_TEXT("Editor", "EscenaDespues", "Después: {}."), FString::Join(Rest, "; ")));
            }
            if (Order.size() > Listed)
            {
                Sentences.push_back(Fmt(FARO_TEXT("Editor", "EscenaYMas", "Y {} más, más lejos. Tab los recorre en este orden."),
                                        Order.size() - Listed));
            }
        }
        return JoinSentences(Sentences);
    }

    FString DescribeSelectionDetails(const TArray<FSceneActorInfo>& All, const TArray<size_t>& Selected, const FSceneCamera& Camera)
    {
        TArray<size_t> Valid;
        for (const size_t Index : Selected)
        {
            if (Index < All.size())
            {
                Valid.push_back(Index);
            }
        }
        if (Valid.empty())
        {
            return FARO_TEXT("Editor", "DetalleSinSeleccion", "Nada seleccionado. Tab recorre los actores y Ctrl+F busca uno por nombre.")
                .ToString();
        }
        const size_t PrimaryIndex = Valid.back();
        const FSceneActorInfo& Primary = All[PrimaryIndex];
        TArray<FString> Sentences;
        if (Valid.size() > 1)
        {
            Sentences.push_back(Fmt(FARO_TEXT("Editor", "DetalleVarios", "{} actores seleccionados; el principal es {}."), Valid.size(), Primary.Name));
        }
        Sentences.push_back(Fmt(FARO_TEXT("Editor", "DetalleTipo", "{}, {}, {}."), Primary.Name, Primary.TypeName,
                                DescribeRelativeToCamera(Primary.Box, Camera)));
        const FVector3& Location = Primary.Transform.Translation;
        const FRotator Rotation = Primary.Transform.Rotation.Rotator();
        const FVector3& Scale = Primary.Transform.Scale3D;
        Sentences.push_back(Fmt(FARO_TEXT("Editor", "DetallePosicion", "Posición X {}, Y {}, Z {} centímetros."), FormatEditorNumber(Location.X),
                                FormatEditorNumber(Location.Y), FormatEditorNumber(Location.Z)));
        Sentences.push_back(Fmt(FARO_TEXT("Editor", "DetalleRotacion", "Rotación: cabeceo {}, guiñada {}, alabeo {} grados."),
                                FormatEditorNumber(Rotation.Pitch), FormatEditorNumber(Rotation.Yaw), FormatEditorNumber(Rotation.Roll)));
        Sentences.push_back(Fmt(FARO_TEXT("Editor", "DetalleEscala", "Escala X {}, Y {}, Z {}."), FormatEditorNumber(Scale.X),
                                FormatEditorNumber(Scale.Y), FormatEditorNumber(Scale.Z)));
        const FVector3 Size = Primary.Box.Max - Primary.Box.Min;
        Sentences.push_back(Fmt(FARO_TEXT("Editor", "DetalleTamano", "Mide {} de fondo, {} de ancho y {} de alto."), DescribeDistance(Size.X),
                                DescribeDistance(Size.Y), DescribeDistance(Size.Z)));
        Sentences.push_back(Primary.Components.empty()
                                ? FARO_TEXT("Editor", "DetalleSinComponentes", "Sin componentes.").ToString()
                                : Fmt(FARO_TEXT("Editor", "DetalleComponentes", "Componentes: {}."), JoinWithAnd(Primary.Components)));
        for (const FString& Collision : Primary.Collisions)
        {
            Sentences.push_back(FString::Printf("{}.", Collision));
        }
        const TArray<FString> Overlaps = FindOverlappingNames(All, PrimaryIndex);
        Sentences.push_back(Overlaps.empty() ? FARO_TEXT("Editor", "DetalleSinSolapes", "No se solapa con ningún actor.").ToString()
                                             : Fmt(FARO_TEXT("Editor", "DetalleSolapes", "Se solapa con {}."), JoinWithAnd(Overlaps)));
        if (Valid.size() > 1)
        {
            TArray<FString> Others;
            for (size_t Position = 0; Position + 1 < Valid.size(); ++Position)
            {
                Others.push_back(All[Valid[Position]].Name);
            }
            Sentences.push_back(Fmt(FARO_TEXT("Editor", "DetalleOtros", "También seleccionados: {}."), JoinWithAnd(Others)));
        }
        return JoinSentences(Sentences);
    }

    FString DescribeActorForAccessibility(const FSceneActorInfo& Actor, const FSceneCamera& Camera)
    {
        const FVector3& Location = Actor.Transform.Translation;
        FString Text = Fmt(FARO_TEXT("Editor", "AyudaActorUia", "{}. En X {}, Y {}, Z {} centímetros."),
                           DescribeRelativeToCamera(Actor.Box, Camera), FormatEditorNumber(Location.X), FormatEditorNumber(Location.Y),
                           FormatEditorNumber(Location.Z));
        for (const FString& Collision : Actor.Collisions)
        {
            Text = FString::Printf("{} {}.", Text, Collision);
        }
        return Text;
    }

    FString DescribeOverlapChange(const TArray<FString>& Before, const TArray<FString>& After)
    {
        if (After.empty())
        {
            return Before.empty() ? FString() : FARO_TEXT("Editor", "SolapeTerminado", "Ya no se solapa con ningún actor.").ToString();
        }
        if (After == Before)
        {
            return FString();
        }
        return Fmt(FARO_TEXT("Editor", "SolapeNuevo", "Se solapa con {}."), JoinWithAnd(After));
    }

    FSpatialCue ComputeSpatialCue(const FVector3& Offset, const FSceneCamera& Camera) noexcept
    {
        FSpatialCue Cue;
        const float Distance = Offset.Length();
        const FVector3 Direction = Offset.GetSafeNormal();
        if (Direction.IsNearlyZero())
        {
            return Cue; // en la propia cámara: centrado y a volumen completo
        }
        Cue.Pan = FMath::Clamp(FVector3::Dot(Direction, Camera.Right), -1.0f, 1.0f);
        // Media octava hacia arriba o hacia abajo como mucho: se distingue sin volverse chillón.
        Cue.Pitch = std::exp2(0.5f * FVector3::Dot(Direction, Camera.Up));
        // Más bajo con la distancia (a 50 m o más, un cuarto) y algo más bajo si está detrás:
        // con auriculares estéreo, delante y detrás suenan igual si no se marca de otro modo.
        Cue.Gain = FMath::Clamp(1.0f - Distance / 5000.0f, 0.25f, 1.0f);
        if (FVector3::Dot(Direction, Camera.Forward) < 0.0f)
        {
            Cue.Gain *= 0.6f;
            Cue.Pitch *= 0.85f;
        }
        return Cue;
    }
}
