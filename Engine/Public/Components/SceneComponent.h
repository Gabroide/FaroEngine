// SceneComponent.h — USceneComponent: un componente con posición que se engancha a otros.
//
// Los componentes de escena forman un ÁRBOL: cada uno puede tener un padre (AttachParent) y
// varios hijos. Su transformación se guarda RELATIVA al padre (RelativeLocation/Rotation/Scale3D)
// y la MUNDIAL se calcula componiendo con la del padre:
//
//     Mundial(hijo) = Relativa(hijo) * Enganche(padre)
//
// "Enganche" suele ser la transformación mundial del padre, pero un padre puede ofrecer otro punto
// (GetSocketTransform): el brazo de cámara engancha a sus hijos en el EXTREMO del brazo.
//
// La transformación mundial se recalcula EN EL ACTO en cuanto cambia algo (la propia relativa o la
// de cualquier antecesor) y se propaga a todo el subárbol. Es la opción simple y predecible: lo que
// lees con GetComponentTransform siempre está al día. Si se escribe una propiedad Relative* a mano
// (reflexión, editor, carga de JSON), hay que llamar después a UpdateComponentToWorld.
//
// El componente raíz de un actor (AActor::GetRootComponent) ES la transformación del actor: mover
// el actor mueve la raíz y todo lo enganchado a ella.
//
// Nota de exactitud: igual que FTransform, la composición es exacta con escala uniforme; con
// escala no uniforme y rotación en el padre, el hijo no se deforma (no hay cizalla).
#pragma once

#include "Components/ActorComponent.h"
#include "PropertyUnits.h"
#include "Containers/Array.h"
#include "Delegate.h"
#include "Math/Transform.h"

namespace Faro
{
    // Cómo se queda un componente al engancharlo a un padre.
    //  KeepRelative: conserva su transformación relativa (salta a la posición que eso dé bajo el padre).
    //  KeepWorld:    conserva su sitio en el mundo (se recalcula la relativa).
    //  SnapToTarget: se coloca exactamente en el punto de enganche del padre (posición y rotación
    //                relativas a cero; la escala relativa se conserva).
    FARO_ENUM(EAttachmentRule, uint8, KeepRelative, KeepWorld, SnapToTarget);
    // Cómo se queda al desengancharlo: con la relativa como nueva mundial, o en su sitio.
    FARO_ENUM(EDetachmentRule, uint8, KeepRelative, KeepWorld);

    [[nodiscard]] FText GetAttachmentRuleDisplayName(EAttachmentRule Rule);

    class USceneComponent : public UActorComponent
    {
        FARO_CLASS(USceneComponent, UActorComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USceneComponent", "componente de escena"),
                           FARO_TEXT("Tipos", "USceneComponent.Description",
                                     "Componente con posición, rotación y escala. Se engancha a otros y se mueve con ellos."))
    public:
        FARO_PROPERTY("Transformación", FVector3, RelativeLocation,
                      .Units(PropertyUnits::Centimeters()).Step(10)
                      .Tooltip(FARO_TEXT("Componente", "RelativeLocation.Tooltip", "Posición respecto al padre, en centímetros.")));
        FARO_PROPERTY("Transformación", FRotator, RelativeRotation,
                      .Units(PropertyUnits::Degrees()).Step(5)
                      .Tooltip(FARO_TEXT("Componente", "RelativeRotation.Tooltip", "Orientación respecto al padre, en grados.")));
        FARO_PROPERTY("Transformación", FVector3, RelativeScale3D,
                      .Min(0.01).Step(0.1)
                      .Tooltip(FARO_TEXT("Componente", "RelativeScale3D.Tooltip", "Escala respecto al padre."))) = FVector3::One;
        FARO_PROPERTY("Representación", bool, bVisible,
                      .Tooltip(FARO_TEXT("Componente", "bVisible.Tooltip", "Si es falso, no se dibuja ni ilumina."))) = true;

        // --- Transformación relativa ------------------------------------------------------------
        [[nodiscard]] FTransform GetRelativeTransform() const { return FTransform(RelativeRotation, RelativeLocation, RelativeScale3D); }
        void SetRelativeLocation(const FVector3& NewLocation);
        void SetRelativeRotation(const FRotator& NewRotation);
        void SetRelativeScale3D(const FVector3& NewScale);
        void SetRelativeLocationAndRotation(const FVector3& NewLocation, const FRotator& NewRotation);
        void SetRelativeTransform(const FTransform& NewTransform);
        void AddRelativeLocation(const FVector3& Delta) { SetRelativeLocation(RelativeLocation + Delta); }

        // --- Transformación mundial -------------------------------------------------------------
        [[nodiscard]] const FTransform& GetComponentTransform() const noexcept { return ComponentToWorld; }
        [[nodiscard]] FVector3 GetComponentLocation() const noexcept { return ComponentToWorld.Translation; }
        [[nodiscard]] FRotator GetComponentRotation() const { return ComponentToWorld.Rotation.Rotator(); }
        [[nodiscard]] FQuat GetComponentQuat() const noexcept { return ComponentToWorld.Rotation; }
        [[nodiscard]] FVector3 GetComponentScale() const noexcept { return ComponentToWorld.Scale3D; }
        [[nodiscard]] FVector3 GetForwardVector() const { return ComponentToWorld.Rotation.GetAxisX(); }
        [[nodiscard]] FVector3 GetRightVector() const { return ComponentToWorld.Rotation.GetAxisY(); }
        [[nodiscard]] FVector3 GetUpVector() const { return ComponentToWorld.Rotation.GetAxisZ(); }

        // Calculan la relativa necesaria para quedar en ese sitio del mundo bajo el padre actual.
        void SetWorldLocation(const FVector3& NewLocation);
        void SetWorldRotation(const FRotator& NewRotation);
        void SetWorldLocationAndRotation(const FVector3& NewLocation, const FRotator& NewRotation);
        void SetWorldTransform(const FTransform& NewTransform);

        // Punto donde se enganchan los hijos, en coordenadas del mundo. Por defecto, el propio
        // componente; los derivados lo redefinen (extremo del brazo de cámara).
        [[nodiscard]] virtual FTransform GetSocketTransform() const { return ComponentToWorld; }

        // --- Jerarquía --------------------------------------------------------------------------
        // Falso (y aviso en el registro) si Parent es nulo, es este mismo componente, se está
        // destruyendo o es descendiente de este (eso crearía un ciclo).
        bool AttachToComponent(USceneComponent* Parent, EAttachmentRule Rule = EAttachmentRule::KeepRelative);
        void DetachFromComponent(EDetachmentRule Rule = EDetachmentRule::KeepWorld);

        [[nodiscard]] USceneComponent* GetAttachParent() const noexcept { return AttachParent; }
        [[nodiscard]] const TArray<USceneComponent*>& GetAttachChildren() const noexcept { return AttachChildren; }
        // Hijos directos o todo el subárbol (en profundidad, en orden de enganche).
        [[nodiscard]] TArray<USceneComponent*> GetChildrenComponents(bool bIncludeAllDescendants) const;
        // ¿Es Other un antecesor (padre, abuelo...) de este componente?
        [[nodiscard]] bool IsAttachedTo(const USceneComponent* Other) const noexcept;
        // Visible y con todos sus antecesores visibles.
        [[nodiscard]] bool IsVisibleInHierarchy() const noexcept;
        void SetVisibility(bool bNewVisibility) noexcept { bVisible = bNewVisibility; }

        // Recalcula la transformación mundial desde la relativa y la propaga a los hijos.
        void UpdateComponentToWorld();

        // Avisa tras cada cambio de la transformación mundial (propia o heredada de un antecesor).
        TMulticastDelegate<USceneComponent*> OnTransformUpdated;

        void AddReferencedObjects(FReferenceCollector& Collector) override;
        // Recalcula la transformación mundial y la de los hijos.
        void PostEditChangeProperty(FName PropertyName) override;

    protected:
        void OnRegister() override;
        void OnComponentDestroyed() override;
        // Para derivados que cambian su punto de enganche sin moverse (el brazo con retardo).
        void UpdateChildTransforms();

    private:
        void SetRelativeFromWorld(const FTransform& NewWorld);

        FTransform ComponentToWorld;
        USceneComponent* AttachParent = nullptr;
        TArray<USceneComponent*> AttachChildren;
    };
}
