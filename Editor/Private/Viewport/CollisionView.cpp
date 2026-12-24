// CollisionView.cpp — ver CollisionView.h.
#include "Viewport/CollisionView.h"

#include <algorithm>
#include <cmath>

#include "GameFramework/Actor.h"
#include "Object/Object.h"
#include "Serialization/BinarySerializer.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    namespace
    {
        Physics::ECollisionResponse GetPlayerResponse(const UPrimitiveComponent& Component)
        {
            return Physics::GetCombinedResponse(Component.GetCollisionResponses(), Physics::GetProfileResponses(Physics::ECollisionProfile::Pawn));
        }

        // Reparte un contorno en trozos y se queda con los que tocan: todos, uno sí y otro no, o uno de cada cuatro.
        struct FOutlineBuilder
        {
            TArray<FCollisionSegment>& Out;
            Physics::FPose Pose;
            int32 KeepEvery = 1;

            void Line(const FVector3& A, const FVector3& B) const
            {
                // Impar: la raya empieza y acaba en las esquinas, que son lo que da la forma.
                const int32 Pieces = KeepEvery == 1 ? 1 : (KeepEvery == 2 ? 9 : 17);
                for (int32 Index = 0; Index < Pieces; Index += KeepEvery)
                {
                    const float T0 = static_cast<float>(Index) / static_cast<float>(Pieces);
                    const float T1 = static_cast<float>(Index + 1) / static_cast<float>(Pieces);
                    Out.push_back({Pose.TransformPoint(A + (B - A) * T0), Pose.TransformPoint(A + (B - A) * T1)});
                }
            }
            // Arco de Start a Start + Sweep radianes en el plano de U y V.
            void Arc(const FVector3& Center, const FVector3& U, const FVector3& V, float Radius, float Start, float Sweep) const
            {
                const int32 Pieces = static_cast<int32>(std::ceil(32.0f * Sweep / FMath::TwoPi));
                const auto At = [&](int32 Index) {
                    const float Angle = Start + Sweep * static_cast<float>(Index) / static_cast<float>(Pieces);
                    return Pose.TransformPoint(Center + (U * std::cos(Angle) + V * std::sin(Angle)) * Radius);
                };
                for (int32 Index = 0; Index < Pieces; Index += KeepEvery)
                {
                    Out.push_back({At(Index), At(Index + 1)});
                }
            }
        };

        const FVector3 AxisX(1, 0, 0);
        const FVector3 AxisY(0, 1, 0);
        const FVector3 AxisZ(0, 0, 1);

        // Las formas que se pueden quitar: todas las del actor menos su raíz.
        TArray<UPrimitiveComponent*> GetRemovable(const AActor& Actor)
        {
            TArray<UPrimitiveComponent*> Result;
            for (UActorComponent* Component : Actor.GetComponents())
            {
                auto* Primitive = Component != nullptr && !Component->IsBeingDestroyed() ? Cast<UPrimitiveComponent>(Component) : nullptr;
                if (Primitive != nullptr && static_cast<const USceneComponent*>(Primitive) != Actor.GetRootComponent())
                {
                    Result.push_back(Primitive);
                }
            }
            return Result;
        }

        FName MakeCollisionName(const AActor& Actor)
        {
            FName Name("Colision");
            for (int32 Number = 2; Actor.FindComponentByName(Name) != nullptr; ++Number)
            {
                Name = FName(FString::Printf("Colision_{}", Number));
            }
            return Name;
        }
    }

    FString DescribeCollision(const UPrimitiveComponent& Component)
    {
        const Physics::ECollisionResponse Response = GetPlayerResponse(Component);
        const FString Effect = (Response == Physics::ECollisionResponse::Block ? FARO_TEXT("Editor", "ColisionBloquea", "bloquea al jugador")
                                : Response == Physics::ECollisionResponse::Overlap
                                    ? FARO_TEXT("Editor", "ColisionDetecta", "detecta al jugador sin bloquearlo")
                                    : FARO_TEXT("Editor", "ColisionIgnora", "no afecta al jugador"))
                                   .ToString();
        const Physics::FShapePtr Shape = Component.BuildCollisionShape();
        if (Shape != nullptr && Shape->GetType() == Physics::EShapeType::Box)
        {
            const FVector3 Size = static_cast<const Physics::FBoxShape&>(*Shape).GetHalfExtent() * 2.0f;
            return FormatText(FARO_TEXT("Editor", "ColisionCaja", "Caja de colisión, {} por {} por {} centímetros, {}"), FormatEditorNumber(Size.X),
                              FormatEditorNumber(Size.Y), FormatEditorNumber(Size.Z), Effect);
        }
        if (Shape != nullptr && Shape->GetType() == Physics::EShapeType::Sphere)
        {
            return FormatText(FARO_TEXT("Editor", "ColisionEsfera", "Esfera de colisión, {} centímetros de radio, {}"),
                              FormatEditorNumber(static_cast<const Physics::FSphereShape&>(*Shape).GetRadius()), Effect);
        }
        if (Shape != nullptr && Shape->GetType() == Physics::EShapeType::Capsule)
        {
            const auto& Capsule = static_cast<const Physics::FCapsuleShape&>(*Shape);
            return FormatText(FARO_TEXT("Editor", "ColisionCapsula", "Cápsula de colisión, {} centímetros de radio y {} de alto, {}"),
                              FormatEditorNumber(Capsule.GetRadius()),
                              FormatEditorNumber((Capsule.GetSegmentHalfLength() + Capsule.GetRadius()) * 2.0f), Effect);
        }
        return FARO_TEXT("Editor", "ColisionNoValida", "Forma de colisión con medidas no válidas: no hará nada al jugar").ToString();
    }

    TArray<FCollisionSegment> BuildCollisionOutline(const UPrimitiveComponent& Component)
    {
        TArray<FCollisionSegment> Segments;
        const Physics::FShapePtr Shape = Component.BuildCollisionShape();
        if (Shape == nullptr)
        {
            return Segments;
        }
        const Physics::ECollisionResponse Response = GetPlayerResponse(Component);
        const FOutlineBuilder Builder{Segments,
                                      {Component.GetComponentLocation(), Component.GetComponentQuat()},
                                      Response == Physics::ECollisionResponse::Block     ? 1
                                      : Response == Physics::ECollisionResponse::Overlap ? 2
                                                                                         : 4};
        switch (Shape->GetType())
        {
        case Physics::EShapeType::Box:
        {
            const FVector3 H = static_cast<const Physics::FBoxShape&>(*Shape).GetHalfExtent();
            const auto Corner = [&H](int32 Bits) {
                return FVector3((Bits & 1) ? H.X : -H.X, (Bits & 2) ? H.Y : -H.Y, (Bits & 4) ? H.Z : -H.Z);
            };
            for (int32 Bits = 0; Bits < 8; ++Bits)
            {
                for (const int32 Axis : {1, 2, 4})
                {
                    if ((Bits & Axis) == 0)
                    {
                        Builder.Line(Corner(Bits), Corner(Bits | Axis));
                    }
                }
            }
            break;
        }
        case Physics::EShapeType::Sphere:
        {
            const float Radius = static_cast<const Physics::FSphereShape&>(*Shape).GetRadius();
            Builder.Arc(FVector3::Zero, AxisX, AxisY, Radius, 0.0f, FMath::TwoPi);
            Builder.Arc(FVector3::Zero, AxisX, AxisZ, Radius, 0.0f, FMath::TwoPi);
            Builder.Arc(FVector3::Zero, AxisY, AxisZ, Radius, 0.0f, FMath::TwoPi);
            break;
        }
        case Physics::EShapeType::Capsule:
        {
            const auto& Capsule = static_cast<const Physics::FCapsuleShape&>(*Shape);
            const float Radius = Capsule.GetRadius();
            const FVector3 Top(0.0f, 0.0f, Capsule.GetSegmentHalfLength());
            Builder.Arc(Top, AxisX, AxisY, Radius, 0.0f, FMath::TwoPi);
            Builder.Arc(-Top, AxisX, AxisY, Radius, 0.0f, FMath::TwoPi);
            for (const FVector3& Side : {AxisX, AxisY})
            {
                Builder.Arc(Top, Side, AxisZ, Radius, 0.0f, FMath::Pi);
                Builder.Arc(-Top, Side, AxisZ, Radius, FMath::Pi, FMath::Pi);
                Builder.Line(Side * Radius - Top, Side * Radius + Top);
                Builder.Line(Side * -Radius - Top, Side * -Radius + Top);
            }
            break;
        }
        default:
            break; // Convexas y mallas: ningún componente las crea todavía.
        }
        return Segments;
    }

    void AddCollisionOutline(const FViewportView& View, const UPrimitiveComponent& Component, float Pixels, float OutlinePixels,
                             const FLinearColor& Color, const FLinearColor& Outline, TArray<Renderer::FOverlayVertex>& Out)
    {
        const TArray<FCollisionSegment> Segments = BuildCollisionOutline(Component);
        // Primero todo el contorno y después todo el color: así un tramo no tapa al vecino en las juntas.
        for (const FCollisionSegment& Segment : Segments)
        {
            AddThickLine(View, Segment.A, Segment.B, Pixels + 2.0f * OutlinePixels, Outline, Out);
        }
        for (const FCollisionSegment& Segment : Segments)
        {
            AddThickLine(View, Segment.A, Segment.B, Pixels, Color, Out);
        }
    }

    UPrimitiveComponent* AddCollision(AActor& Actor, ECollisionShapeKind Kind, const FVector3 Corners[8])
    {
        const FTransform Transform = Actor.GetActorTransform();
        FVector3 Min(1.e30f);
        FVector3 Max(-1.e30f);
        for (int32 Index = 0; Index < 8; ++Index)
        {
            const FVector3 Local = Transform.InverseTransformPosition(Corners[Index]);
            Min = {FMath::Min(Min.X, Local.X), FMath::Min(Min.Y, Local.Y), FMath::Min(Min.Z, Local.Z)};
            Max = {FMath::Max(Max.X, Local.X), FMath::Max(Max.Y, Local.Y), FMath::Max(Max.Z, Local.Z)};
        }
        // Una malla plana (un cartel) daría una caja sin grosor, que no es válida.
        const FVector3 Half = (Max - Min) * 0.5f;
        const FVector3 Extent(FMath::Max(Half.X, 0.5f), FMath::Max(Half.Y, 0.5f), FMath::Max(Half.Z, 0.5f));
        // La esfera y la cápsula solo admiten una escala por eje redondo (la menor): se deshace aquí para que
        // el tamaño final en el mundo sea el de la malla.
        const FVector3 Scale(FMath::Max(std::abs(Transform.Scale3D.X), 1.0e-3f), FMath::Max(std::abs(Transform.Scale3D.Y), 1.0e-3f),
                             FMath::Max(std::abs(Transform.Scale3D.Z), 1.0e-3f));
        const FVector3 World = Extent * Scale;

        const UClass& Class = Kind == ECollisionShapeKind::Box      ? UBoxComponent::StaticClass()
                              : Kind == ECollisionShapeKind::Sphere ? USphereComponent::StaticClass()
                                                                    : UCapsuleComponent::StaticClass();
        auto* Component = Cast<UPrimitiveComponent>(Actor.AddComponent(Class, MakeCollisionName(Actor)));
        if (Component == nullptr)
        {
            return nullptr;
        }
        if (Actor.GetRootComponent() != nullptr && static_cast<USceneComponent*>(Component) != Actor.GetRootComponent())
        {
            Component->AttachToComponent(Actor.GetRootComponent(), EAttachmentRule::KeepRelative);
            Component->SetRelativeLocation((Min + Max) * 0.5f);
        }
        if (auto* Box = Cast<UBoxComponent>(Component))
        {
            Box->SetBoxExtent(Extent);
        }
        else if (auto* Sphere = Cast<USphereComponent>(Component))
        {
            Sphere->SetSphereRadius(std::max({World.X, World.Y, World.Z}) / std::min({Scale.X, Scale.Y, Scale.Z}));
        }
        else if (auto* Capsule = Cast<UCapsuleComponent>(Component))
        {
            const float Radius = FMath::Max(World.X, World.Y);
            Capsule->SetCapsuleSize(Radius / FMath::Min(Scale.X, Scale.Y), FMath::Max(World.Z, Radius) / Scale.Z);
        }
        return Component;
    }

    bool HasRemovableCollision(const AActor& Actor) { return !GetRemovable(Actor).empty(); }

    int32 RemoveCollision(AActor& Actor)
    {
        const TArray<UPrimitiveComponent*> Removable = GetRemovable(Actor);
        for (UPrimitiveComponent* Component : Removable)
        {
            Component->DestroyComponent();
        }
        return static_cast<int32>(Removable.size());
    }

    void CopyCollision(const AActor& Source, AActor& Target)
    {
        for (const UPrimitiveComponent* Original : GetRemovable(Source))
        {
            CopyComponent(*Original, Target);
        }
    }

    void CopyComponent(const USceneComponent& Original, AActor& Target)
    {
        const UClass& Class = Original.GetClass();
        auto* Copy = Cast<USceneComponent>(Target.AddComponent(Class, Original.GetName()));
        if (Copy == nullptr)
        {
            return;
        }
        if (Target.GetRootComponent() != nullptr)
        {
            Copy->AttachToComponent(Target.GetRootComponent(), EAttachmentRule::KeepRelative);
        }
        // dynamic_cast<void*>: la reflexión espera la dirección del objeto completo.
        if (!FBinarySerializer::Load(FBinarySerializer::Save(Class, dynamic_cast<const void*>(&Original)), Class, dynamic_cast<void*>(Copy)))
        {
            FARO_LOG(LogObject, Error, "No se pudieron copiar las propiedades de {}.", Original.GetName());
        }
        for (const FProperty* Property : Class.GetProperties())
        {
            Copy->PostEditChangeProperty(Property->GetName()); // Rehace lo que se deriva de los valores.
        }
    }
}
