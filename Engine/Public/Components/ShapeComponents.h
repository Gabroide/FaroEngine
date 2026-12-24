// ShapeComponents.h — componentes con forma simple: caja, esfera y cápsula.
//
// No se dibujan: dan cuerpo a lo que otro componente dibuja (una malla enganchada a ellos) o hacen de
// zona invisible que detecta quién entra. Las medidas se multiplican por la escala del componente.
#pragma once

#include "Components/PrimitiveComponent.h"

namespace Faro
{
    class UBoxComponent : public UPrimitiveComponent
    {
        FARO_CLASS(UBoxComponent, UPrimitiveComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UBoxComponent", "caja de colisión"),
                           FARO_TEXT("Tipos", "UBoxComponent.Description", "Forma de colisión de caja. No se ve al jugar."))
    public:
        FARO_PROPERTY("Forma", FVector3, BoxExtent,
                      .Units(PropertyUnits::Centimeters()).Min(0.1).Step(5)
                      .Tooltip(FARO_TEXT("Componente", "BoxExtent.Tooltip", "Mitad del largo, del ancho y del alto."))) = FVector3(50.0f);

        void SetBoxExtent(const FVector3& NewExtent);

    protected:
        [[nodiscard]] Physics::FShapePtr CreateCollisionShape() const override;
    };

    class USphereComponent : public UPrimitiveComponent
    {
        FARO_CLASS(USphereComponent, UPrimitiveComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USphereComponent", "esfera de colisión"),
                           FARO_TEXT("Tipos", "USphereComponent.Description", "Forma de colisión de esfera. No se ve al jugar."))
    public:
        FARO_PROPERTY("Forma", float, SphereRadius,
                      .Units(PropertyUnits::Centimeters()).Min(0.1).Step(5)
                      .Tooltip(FARO_TEXT("Componente", "SphereRadius.Tooltip",
                                         "Radio de la esfera. Con escala desigual se usa la menor."))) = 50.0f;

        void SetSphereRadius(float NewRadius);

    protected:
        [[nodiscard]] Physics::FShapePtr CreateCollisionShape() const override;
    };

    class UCapsuleComponent : public UPrimitiveComponent
    {
        FARO_CLASS(UCapsuleComponent, UPrimitiveComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UCapsuleComponent", "cápsula de colisión"),
                           FARO_TEXT("Tipos", "UCapsuleComponent.Description",
                                     "Forma de colisión de cápsula vertical, la habitual para personajes. No se ve al jugar."))
    public:
        FARO_PROPERTY("Forma", float, CapsuleRadius,
                      .Units(PropertyUnits::Centimeters()).Min(0.1).Step(5)
                      .Tooltip(FARO_TEXT("Componente", "CapsuleRadius.Tooltip", "Radio de la cápsula."))) = 35.0f;
        FARO_PROPERTY("Forma", float, CapsuleHalfHeight,
                      .Units(PropertyUnits::Centimeters()).Min(0.1).Step(5)
                      .Tooltip(FARO_TEXT("Componente", "CapsuleHalfHeight.Tooltip",
                                         "Mitad de la altura total, con los extremos redondos incluidos."))) = 90.0f;

        void SetCapsuleSize(float NewRadius, float NewHalfHeight);

    protected:
        [[nodiscard]] Physics::FShapePtr CreateCollisionShape() const override;
    };
}
