// SonarComponent.h — USonarComponent: "¿qué tengo alrededor?", para juegos que se juegan sin ver.
//
// Lanza rayos en horizontal desde los pies del personaje y dice, para cada dirección, a qué distancia hay
// algo y QUÉ es para quien camina: no es lo mismo una pared que un escalón que se sube solo. El juego
// decide cómo contarlo: con voz (DescribeScan), con sonidos según la distancia o con vibración.
//
// Solo cuenta lo que cierra el paso a un personaje; las zonas de detección no se notan. Cada dirección usa
// rayos a varias alturas, porque uno solo pasaría por debajo de una mesa o por encima de un bordillo.
//
//   for (const FSonarHit& Hit : Sonar->Scan()) { ... }
//
// No lanza nada por su cuenta: es barato si no se usa. Con los valores de serie, un barrido completo son
// menos de doscientos rayos. Solo funciona al jugar, que es cuando existen los cuerpos físicos.
#pragma once

#include "Components/SceneComponent.h"
#include "PropertyUnits.h"

namespace Faro
{
    class UPrimitiveComponent;

    // Clear: nada hasta MaxDistance. Step: se sube andando. Drop: el suelo se acaba o cae de golpe.
    // Movable: lo mueve el juego o la física (una puerta, una caja).
    FARO_ENUM(ESonarObstacle, uint8, Clear, Wall, Step, Ramp, Drop, Character, Movable);

    [[nodiscard]] FText GetSonarObstacleDisplayName(ESonarObstacle Type);

    // Para decir dónde está algo: "delante a la derecha" (grados respecto a delante, positivo a la derecha) y
    // "5 metros".
    [[nodiscard]] FString DescribeRelativeAngle(float Angle);
    [[nodiscard]] FString DescribeMeters(float Centimeters);

    struct FSonarHit
    {
        ESonarObstacle Type = ESonarObstacle::Clear;
        // Respecto a la dirección "delante", en grados: negativo a la izquierda.
        float Angle = 0.0f;
        // En centímetros, desde el centro del personaje. Sin obstáculo, la distancia explorada.
        float Distance = 0.0f;
        // Altura sobre los pies. Solo en los escalones.
        float Height = 0.0f;
        FVector3 Location;
        // nullptr si está libre o es un desnivel. No guardar: puede destruirse en cualquier momento.
        UPrimitiveComponent* Component = nullptr;
    };

    class USonarComponent : public USceneComponent
    {
        FARO_CLASS(USonarComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USonarComponent", "sonar"),
                           FARO_TEXT("Tipos", "USonarComponent.Description",
                                     "Mide a qué distancia hay paredes, escalones, rampas, desniveles u objetos, para jugar sin ver."))
    public:
        FARO_PROPERTY("Sonar", float, MaxDistance,
                      .Units(PropertyUnits::Centimeters()).Min(10).Step(100)
                      .Tooltip(FARO_TEXT("Sonar", "MaxDistance.Tooltip", "Hasta dónde explora."))) = 1000.0f;
        FARO_PROPERTY("Sonar", float, FanAngle,
                      .Units(PropertyUnits::Degrees()).Range(0, 360).Step(15)
                      .Tooltip(FARO_TEXT("Sonar", "FanAngle.Tooltip", "Ángulo total que abarca el barrido, centrado delante."))) = 180.0f;
        FARO_PROPERTY("Sonar", int32, DirectionCount,
                      .Range(1, 36)
                      .Tooltip(FARO_TEXT("Sonar", "DirectionCount.Tooltip", "En cuántas direcciones se reparte el barrido."))) = 5;
        FARO_PROPERTY("Sonar", float, BodyHeight,
                      .Units(PropertyUnits::Centimeters()).Min(10).Step(10)
                      .Tooltip(FARO_TEXT("Sonar", "BodyHeight.Tooltip", "Altura de quien camina. Lo que quede más alto no estorba."))) = 180.0f;
        FARO_PROPERTY("Sonar", float, StepHeight,
                      .Units(PropertyUnits::Centimeters()).Min(0).Step(5)
                      .Tooltip(FARO_TEXT("Sonar", "StepHeight.Tooltip", "Hasta esta altura, un obstáculo es un escalón y no una pared."))) = 45.0f;
        FARO_PROPERTY("Sonar", float, WalkableSlope,
                      .Units(PropertyUnits::Degrees()).Range(0, 89).Step(5)
                      .Tooltip(FARO_TEXT("Sonar", "WalkableSlope.Tooltip", "Hasta esta inclinación, una cuesta es una rampa y no una pared."))) = 45.0f;
        FARO_PROPERTY("Sonar", float, DropHeight,
                      .Units(PropertyUnits::Centimeters()).Min(1).Step(10)
                      .Tooltip(FARO_TEXT("Sonar", "DropHeight.Tooltip", "Caída a partir de la cual se avisa de un desnivel."))) = 100.0f;

        // Angle: grados respecto a delante, positivo a la derecha. La variante con ForwardYaw sirve para que
        // "delante" sea hacia donde mira la cámara y no el cuerpo.
        [[nodiscard]] FSonarHit Ping(float Angle = 0.0f) const;
        [[nodiscard]] FSonarHit Ping(float Angle, float ForwardYaw) const;
        // De izquierda a derecha.
        [[nodiscard]] TArray<FSonarHit> Scan() const;
        [[nodiscard]] TArray<FSonarHit> Scan(float ForwardYaw) const;

        // "delante, pared a 2,5 metros".
        [[nodiscard]] static FString DescribeHit(const FSonarHit& Hit);
        // Primero lo de delante y luego lo demás; las direcciones libres, juntas al final.
        [[nodiscard]] static FString DescribeScan(const TArray<FSonarHit>& Hits);
    };
}
